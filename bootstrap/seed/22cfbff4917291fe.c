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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kk1slciupfb_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km7q0ie45th_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; void * f1; void * f2; } gm_tbbqefuhv2r8h;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
typedef struct { uint32_t f0; uint32_t f1; gm_b16_8 f2; gm_tl874t2atnlh3 f3; uint32_t f4; } gm_t0ut88vjdgrt1;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; } gm_t9d4sf0vqn7dt;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbbqefuhv2r8h) == 24 && _Alignof(gm_tbbqefuhv2r8h) == 8 && offsetof(gm_tbbqefuhv2r8h, f0) == 0 && offsetof(gm_tbbqefuhv2r8h, f1) == 8 && offsetof(gm_tbbqefuhv2r8h, f2) == 16, "layout of `Arm`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_tdgfduqjheqdm;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tep2drsl9408b;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; uint64_t f3; } gm_thddbqb6snabm;
typedef struct { void * f0; uint64_t f1; gm_t88rcucg1b7uk f2; uint8_t pe[4]; } gm_thmtnsd6bt9t0;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[3]; gm_tl874t2atnlh3 f3; gm_t9qkh0rsooc8d f4; uint8_t pe[3]; } gm_tmb01slovb6mb;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; } gm_tplpbqf3duvn3;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
_Static_assert(sizeof(gm_t0ut88vjdgrt1) == 40 && _Alignof(gm_t0ut88vjdgrt1) == 8 && offsetof(gm_t0ut88vjdgrt1, f0) == 0 && offsetof(gm_t0ut88vjdgrt1, f1) == 4 && offsetof(gm_t0ut88vjdgrt1, f2) == 8 && offsetof(gm_t0ut88vjdgrt1, f3) == 24 && offsetof(gm_t0ut88vjdgrt1, f4) == 36, "layout of `MonoRequest`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { gm_tiilmfd16v3fc f0; gm_b16_8 f1; } gm_t1cs2fjnrqap1;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t0ut88vjdgrt1 f0; uint8_t f1; uint8_t pe[7]; } gm_t4fb05ktf8oll;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_tpe1hv3fekn05 v1; } f1; } gm_t4lnf71mruqpt;
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
typedef struct { void * f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t7bjbmukv26e7;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t9d4sf0vqn7dt) == 16 && _Alignof(gm_t9d4sf0vqn7dt) == 4 && offsetof(gm_t9d4sf0vqn7dt, f0) == 0 && offsetof(gm_t9d4sf0vqn7dt, f1) == 4, "layout of `(u32, Span)`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; gm_tl874t2atnlh3 f3; uint8_t f4; uint8_t p5[3]; void * f5; gm_b16_8 f6; void * f7; } gm_tblkd491pk4cr;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { gm_tibupt4dmcqai f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; gm_t79rbdv4rafe5 f2; uint8_t f3; uint8_t pe[7]; } gm_tcfiotghd1s5k;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tdgfduqjheqdm) == 64 && _Alignof(gm_tdgfduqjheqdm) == 8 && offsetof(gm_tdgfduqjheqdm, f0) == 0 && offsetof(gm_tdgfduqjheqdm, f1) == 8 && offsetof(gm_tdgfduqjheqdm, f2) == 24 && offsetof(gm_tdgfduqjheqdm, f3) == 40 && offsetof(gm_tdgfduqjheqdm, f4) == 48 && offsetof(gm_tdgfduqjheqdm, f5) == 56, "layout of `FnDef`");
typedef struct { gm_tep2drsl9408b f0; uint8_t f1; uint8_t pe[7]; } gm_tdlpv0q69lov1;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tep2drsl9408b) == 24 && _Alignof(gm_tep2drsl9408b) == 8 && offsetof(gm_tep2drsl9408b, f0) == 0 && offsetof(gm_tep2drsl9408b, f1) == 16, "layout of `(addr: string, t: Ty)`");
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thddbqb6snabm) == 48 && _Alignof(gm_thddbqb6snabm) == 8 && offsetof(gm_thddbqb6snabm, f0) == 0 && offsetof(gm_thddbqb6snabm, f1) == 16 && offsetof(gm_thddbqb6snabm, f2) == 24 && offsetof(gm_thddbqb6snabm, f3) == 40, "layout of `(string, u64, string, u64)`");
_Static_assert(sizeof(gm_thmtnsd6bt9t0) == 24 && _Alignof(gm_thmtnsd6bt9t0) == 8 && offsetof(gm_thmtnsd6bt9t0, f0) == 0 && offsetof(gm_thmtnsd6bt9t0, f1) == 8 && offsetof(gm_thmtnsd6bt9t0, f2) == 16, "layout of `(d: ^const Expr, module: usize, struct_ty: Ty)`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tmb01slovb6mb) == 40 && _Alignof(gm_tmb01slovb6mb) == 8 && offsetof(gm_tmb01slovb6mb, f0) == 0 && offsetof(gm_tmb01slovb6mb, f1) == 16 && offsetof(gm_tmb01slovb6mb, f2) == 20 && offsetof(gm_tmb01slovb6mb, f3) == 24 && offsetof(gm_tmb01slovb6mb, f4) == 36, "layout of `LocalDecl`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tdgfduqjheqdm f1; } gm_tok4i1lm7guma;
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tplpbqf3duvn3) == 8 && _Alignof(gm_tplpbqf3duvn3) == 4 && offsetof(gm_tplpbqf3duvn3, f0) == 0 && offsetof(gm_tplpbqf3duvn3, f1) == 4, "layout of `WithSlot`");
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
_Static_assert(sizeof(gm_t1cs2fjnrqap1) == 40 && _Alignof(gm_t1cs2fjnrqap1) == 8 && offsetof(gm_t1cs2fjnrqap1, f0) == 0 && offsetof(gm_t1cs2fjnrqap1, f1) == 24, "layout of `HandlerLit`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4fb05ktf8oll) == 48 && _Alignof(gm_t4fb05ktf8oll) == 8 && offsetof(gm_t4fb05ktf8oll, f0) == 0 && offsetof(gm_t4fb05ktf8oll, f1) == 40, "layout of `?MonoRequest`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4lnf71mruqpt) == 32 && _Alignof(gm_t4lnf71mruqpt) == 8 && offsetof(gm_t4lnf71mruqpt, f0) == 0 && offsetof(gm_t4lnf71mruqpt, f1) == 8, "layout of `HandlerValue`");
_Static_assert(sizeof(gm_t7bjbmukv26e7) == 64 && _Alignof(gm_t7bjbmukv26e7) == 8 && offsetof(gm_t7bjbmukv26e7, f0) == 0 && offsetof(gm_t7bjbmukv26e7, f1) == 8 && offsetof(gm_t7bjbmukv26e7, f2) == 24 && offsetof(gm_t7bjbmukv26e7, f3) == 48, "layout of `WhenItems`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tblkd491pk4cr) == 144 && _Alignof(gm_tblkd491pk4cr) == 8 && offsetof(gm_tblkd491pk4cr, f0) == 0 && offsetof(gm_tblkd491pk4cr, f1) == 16 && offsetof(gm_tblkd491pk4cr, f2) == 56 && offsetof(gm_tblkd491pk4cr, f3) == 96 && offsetof(gm_tblkd491pk4cr, f4) == 108 && offsetof(gm_tblkd491pk4cr, f5) == 112 && offsetof(gm_tblkd491pk4cr, f6) == 120 && offsetof(gm_tblkd491pk4cr, f7) == 136, "layout of `MonoCx`");
_Static_assert(sizeof(gm_tcfiotghd1s5k) == 88 && _Alignof(gm_tcfiotghd1s5k) == 8 && offsetof(gm_tcfiotghd1s5k, f0) == 0 && offsetof(gm_tcfiotghd1s5k, f1) == 24 && offsetof(gm_tcfiotghd1s5k, f2) == 40 && offsetof(gm_tcfiotghd1s5k, f3) == 80, "layout of `TestDecl`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdlpv0q69lov1) == 32 && _Alignof(gm_tdlpv0q69lov1) == 8 && offsetof(gm_tdlpv0q69lov1, f0) == 0 && offsetof(gm_tdlpv0q69lov1, f1) == 24, "layout of `?(variants: []VariantDef, tag: Ty)`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
typedef struct { gm_tet9guhev5r4u f0; uint8_t f1; uint8_t pe[7]; } gm_teqc715vjig79;
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t419mo45g7j0a v0; void * v1; } f1; } gm_th1g69d7vpipg;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tv2uf4leil5hq v0; gm_t7bjbmukv26e7 v1; void * v2; gm_tcfiotghd1s5k v3; void * v4; } f1; } gm_tkoope2qgegd9;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; uint64_t f2; gm_b16_8 f3; gm_t88rcucg1b7uk f4; uint8_t p5[4]; gm_tnpifv20irnph f5; gm_b16_8 f6; gm_tqu3m2l3n8mnc f7; uint8_t f8; uint8_t p9[3]; gm_t9805qtonbsag f9; uint8_t p10[4]; uint64_t f10; gm_b16_8 f11; gm_b16_8 f12; gm_b16_8 f13; } gm_tl3kk5hlfr2df;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; gm_t428ue2u3hf5g v1; } f1; } gm_toa2vhe3l4hfr;
_Static_assert(sizeof(gm_tok4i1lm7guma) == 72 && _Alignof(gm_tok4i1lm7guma) == 8 && offsetof(gm_tok4i1lm7guma, f0) == 0 && offsetof(gm_tok4i1lm7guma, f1) == 8, "layout of `Slot(u32, FnDef)`");
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_teqc715vjig79) == 64 && _Alignof(gm_teqc715vjig79) == 8 && offsetof(gm_teqc715vjig79, f0) == 0 && offsetof(gm_teqc715vjig79, f1) == 56, "layout of `?IntrinsicExpr`");
_Static_assert(sizeof(gm_th1g69d7vpipg) == 40 && _Alignof(gm_th1g69d7vpipg) == 8 && offsetof(gm_th1g69d7vpipg, f0) == 0 && offsetof(gm_th1g69d7vpipg, f1) == 8, "layout of `WriteSink`");
_Static_assert(sizeof(gm_tkoope2qgegd9) == 96 && _Alignof(gm_tkoope2qgegd9) == 8 && offsetof(gm_tkoope2qgegd9, f0) == 0 && offsetof(gm_tkoope2qgegd9, f1) == 8, "layout of `ItemKind`");
_Static_assert(sizeof(gm_tl3kk5hlfr2df) == 200 && _Alignof(gm_tl3kk5hlfr2df) == 8 && offsetof(gm_tl3kk5hlfr2df, f0) == 0 && offsetof(gm_tl3kk5hlfr2df, f1) == 16 && offsetof(gm_tl3kk5hlfr2df, f2) == 32 && offsetof(gm_tl3kk5hlfr2df, f3) == 40 && offsetof(gm_tl3kk5hlfr2df, f4) == 56 && offsetof(gm_tl3kk5hlfr2df, f5) == 64 && offsetof(gm_tl3kk5hlfr2df, f6) == 80 && offsetof(gm_tl3kk5hlfr2df, f7) == 96 && offsetof(gm_tl3kk5hlfr2df, f8) == 128 && offsetof(gm_tl3kk5hlfr2df, f9) == 132 && offsetof(gm_tl3kk5hlfr2df, f10) == 144 && offsetof(gm_tl3kk5hlfr2df, f11) == 152 && offsetof(gm_tl3kk5hlfr2df, f12) == 168 && offsetof(gm_tl3kk5hlfr2df, f13) == 184, "layout of `FnSig`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_toa2vhe3l4hfr) == 40 && _Alignof(gm_toa2vhe3l4hfr) == 8 && offsetof(gm_toa2vhe3l4hfr, f0) == 0 && offsetof(gm_toa2vhe3l4hfr, f1) == 8, "layout of `GenericArg`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { gm_tbil905j7kv47 f0; uint8_t f1; uint8_t pe[7]; } gm_tttf9il9dihkp;
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; gm_th2lqbo77pvsc f2; gm_b16_8 f3; gm_t9qkh0rsooc8d f4; uint8_t p5[7]; gm_tkoope2qgegd9 f5; } gm_tvpnktv5fo8nl;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; gm_t5sshbe29di0m v1; uint8_t v2; } f1; } gm_thpk8dcp27dtj;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { uint64_t f0; gm_tvpnktv5fo8nl f1; } gm_tp8h583g7s5hd;
_Static_assert(sizeof(gm_tttf9il9dihkp) == 56 && _Alignof(gm_tttf9il9dihkp) == 8 && offsetof(gm_tttf9il9dihkp, f0) == 0 && offsetof(gm_tttf9il9dihkp, f1) == 48, "layout of `?Int`");
_Static_assert(sizeof(gm_tvpnktv5fo8nl) == 160 && _Alignof(gm_tvpnktv5fo8nl) == 8 && offsetof(gm_tvpnktv5fo8nl, f0) == 0 && offsetof(gm_tvpnktv5fo8nl, f1) == 4 && offsetof(gm_tvpnktv5fo8nl, f2) == 16 && offsetof(gm_tvpnktv5fo8nl, f3) == 40 && offsetof(gm_tvpnktv5fo8nl, f4) == 56 && offsetof(gm_tvpnktv5fo8nl, f5) == 64, "layout of `Item`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; uint32_t v3; gm_tiilmfd16v3fc v4; gm_tnpifv20irnph v5; uint32_t v6; gm_tcc1rq4n1avb2 v7; gm_t88rcucg1b7uk v8; gm_thpk8dcp27dtj v9; uint64_t v10; gm_t88rcucg1b7uk v11; } f1; } gm_t6c63nqn0p47o;
_Static_assert(sizeof(gm_thpk8dcp27dtj) == 104 && _Alignof(gm_thpk8dcp27dtj) == 8 && offsetof(gm_thpk8dcp27dtj, f0) == 0 && offsetof(gm_thpk8dcp27dtj, f1) == 8, "layout of `Untyped`");
typedef struct { gm_t2utdmquh0c0o f0; uint8_t f1; uint8_t pe[7]; } gm_ti1avd5ndt85c;
_Static_assert(sizeof(gm_tp8h583g7s5hd) == 168 && _Alignof(gm_tp8h583g7s5hd) == 8 && offsetof(gm_tp8h583g7s5hd, f0) == 0 && offsetof(gm_tp8h583g7s5hd, f1) == 8, "layout of `OtherItem`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
_Static_assert(sizeof(gm_t6c63nqn0p47o) == 112 && _Alignof(gm_t6c63nqn0p47o) == 8 && offsetof(gm_t6c63nqn0p47o, f0) == 0 && offsetof(gm_t6c63nqn0p47o, f1) == 8, "layout of `DeclValue`");
_Static_assert(sizeof(gm_ti1avd5ndt85c) == 72 && _Alignof(gm_ti1avd5ndt85c) == 8 && offsetof(gm_ti1avd5ndt85c, f0) == 0 && offsetof(gm_ti1avd5ndt85c, f1) == 64, "layout of `?ExprKind`");
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
struct gm_fr_bits_expr_a8kj0e2 {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* elems */
    gm_t0mglksrkfa5e l9; /* f */
    void * ret;
};
struct gm_fr_bits_lr3of4i {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint64_t ret;
};
struct gm_fr_check_inline_n7kskmb {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* seen */
    gm_trqfvmjtt4sij l5; /* work */
    gm_trqfvmjtt4sij l9; /* calls */
    gm_b0_1 ret;
};
struct gm_fr_check_program_rltsqqp {
    gm_frame h;
    gm_tp8h583g7s5hd l6; /* o */
    gm_teqc715vjig79 l8; /* i */
    gm_tet9guhev5r4u l9; /* x */
    gm_tet9guhev5r4u l10; /* x */
    gm_b0_1 ret;
};
struct gm_fr_collect_calls_7s68jhs {
    gm_frame h;
    void * l1; /* out */
    gm_b0_1 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_effect_name_prpp0ip {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_6trg8r7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_73v4ttb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8fnsr5h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_c3qnk0a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_crpekm1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fa4sjvq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fh7svmj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_he774nl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s65n31g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_e31atda {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_j1us2cq {
    gm_frame h;
    gm_tdgfduqjheqdm l2; /* default */
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_error_89glhjr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_hashed_eb1cg4d {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_k5ap8tj {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_teeh1mt {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_main_ob90gra {
    gm_frame h;
    gm_tl3kk5hlfr2df l4; /* sig */
    gm_b0_1 ret;
};
struct gm_fr_find_ovslcai {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_pair_ddtpbq9 {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_fn_1e9rruf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_b1hf3tu_27 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_44 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_emcf3vn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_o05n5oo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_5k1v0hr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_afagrs5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e79cvtl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ht23jk8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jhm2032 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l251doo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_le00do2 {
    gm_frame h;
    gm_thddbqb6snabm l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_mlqiori {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_r4smojn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ra91g4n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_from_int_ofjuoqh {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* i */
    gm_t5sshbe29di0m ret;
};
struct gm_fr_from_u128_pgnduj3 {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* z */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_u64_6b0rbab {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_u64_ud13q5v {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_get_espvf96 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_7ncmhk5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_u7jqgq8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_has_param_u9t0efs {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_is_unit_n83ttnb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_aggregate_qtgp1pm {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* elems */
    void * ret;
};
struct gm_fr_key_eq_7nhp7gb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_td9pjmr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_expr_c16s87l {
    gm_frame h;
    gm_tbil905j7kv47 l5; /* i */
    gm_trqfvmjtt4sij l16; /* elems */
    gm_trqfvmjtt4sij l25; /* fields */
    gm_t0mglksrkfa5e l28; /* f */
    void * ret;
};
struct gm_fr_key_hash_nkn0rq8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_len_value_expr_cr94882 {
    gm_frame h;
    void * ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7l73vjb {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_af74s0q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_oalq03d {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_p9s2t99 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vmvl81b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lookup_59juqoo {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_mono_cond_pats_armprh7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_mono_cx_msi2ev2 {
    gm_frame h;
    gm_tblkd491pk4cr ret;
};
struct gm_fr_mono_expr_p8qb7fe {
    gm_frame h;
    void * l0; /* s */
    void * l1; /* mc */
    gm_tbil905j7kv47 l22; /* v */
    gm_tbil905j7kv47 l33; /* v */
    gm_t710lsrq1m8gk l44; /* w */
    gm_trqfvmjtt4sij l51; /* kept */
    gm_trqfvmjtt4sij l74; /* generic_specs */
    gm_t710lsrq1m8gk l84; /* x */
    gm_b0_1 ret;
};
struct gm_fr_mono_fn_aj1vgri {
    gm_frame h;
    gm_trqfvmjtt4sij l9; /* args */
    gm_tl3kk5hlfr2df l13; /* sig */
    gm_trqfvmjtt4sij l14; /* params */
    gm_t5v0c8ia6a5mo l17; /* p */
    gm_t5v0c8ia6a5mo l18; /* q */
    gm_tdgfduqjheqdm l19; /* def */
    gm_trqfvmjtt4sij l21; /* locals */
    gm_tmb01slovb6mb l24; /* l */
    gm_tmb01slovb6mb l25; /* x */
    uint32_t ret;
};
struct gm_fr_mono_handler_38b78qh {
    gm_frame h;
    gm_t1cs2fjnrqap1 l4; /* lit */
    gm_trqfvmjtt4sij l6; /* clauses */
    uint32_t ret;
};
struct gm_fr_mono_pat_lipeb0h {
    gm_frame h;
    void * l0; /* s */
    void * l1; /* mc */
    gm_b0_1 ret;
};
struct gm_fr_mono_ty_atcu0jn {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_monomorphize_21k6pku {
    gm_frame h;
    gm_t0ut88vjdgrt1 l1; /* req */
    gm_b0_1 ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_pop_7vc0ftk {
    gm_frame h;
    gm_t0ut88vjdgrt1 l2; /* x */
    gm_t4fb05ktf8oll ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_produce_instance_kcqgj3e {
    gm_frame h;
    gm_t0ut88vjdgrt1 l1; /* req */
    gm_tdgfduqjheqdm l2; /* def */
    gm_trqfvmjtt4sij l5; /* map */
    gm_trqfvmjtt4sij l12; /* locals */
    gm_tblkd491pk4cr l13; /* mc */
    gm_tmb01slovb6mb l16; /* l */
    gm_tmb01slovb6mb l17; /* x */
    gm_tmb01slovb6mb l21; /* l */
    gm_b0_1 ret;
};
struct gm_fr_push_1ncolkq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_am7bo0v {
    gm_frame h;
    gm_tmb01slovb6mb l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_bu0mlkm {
    gm_frame h;
    gm_t1cs2fjnrqap1 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_tu9od693vb52r l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_h69n5fi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_o8u01sh {
    gm_frame h;
    gm_t5v0c8ia6a5mo l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_s5vr2a2 {
    gm_frame h;
    gm_toa2vhe3l4hfr l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_33kejrs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_3pvr70r {
    gm_frame h;
    gm_tdgfduqjheqdm l2; /* v */
    gm_b0_1 ret;
};
struct gm_fr_regrow_1sqb3ir {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_4mbcm9u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_7sj41hq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8l7j2k6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8r12kcb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_o08qncv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_set_inst_def_tcpabg0 {
    gm_frame h;
    gm_tdgfduqjheqdm l2; /* d */
    gm_b0_1 ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_int_ub6npub {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* v */
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_subst_eref_kf9o1q5 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* args */
    gm_toa2vhe3l4hfr l6; /* a */
    gm_toa2vhe3l4hfr l8; /* v */
    gm_tiilmfd16v3fc ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_to_f32_8bnhsji {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    float ret;
};
struct gm_fr_to_f64_4avhrht {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    double ret;
};
struct gm_fr_to_float_o1iop8t {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    double ret;
};
struct gm_fr_u8_ty_afkvj25 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_ohk62mc {
    gm_frame h;
    void * ret;
};
struct gm_fr_unsupported_t7lgvp9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_untyped_float_m6lbr0g {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    gm_t2utdmquh0c0o ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_write_decimal_ke367ab {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint64_t gm_f_bit_len_d9k8v6t(const void * a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_bit_width_b7ofh2h(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_bits_expr_a8kj0e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, unsigned __int128 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_bits_expr_a8kj0e2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, unsigned __int128 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_bits_field_int_hsuiapn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, unsigned __int128 a2, uint32_t a3);
__attribute__((aligned(4))) void gm_f_bits_field_int_hsuiapn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, unsigned __int128 a2, uint32_t a3);
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0);
__attribute__((aligned(4))) unsigned __int128 gm_f_bits_mask_7inh0vn(uint32_t a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_l1kjtap(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_bodies_qrmq5ll(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_bodies_qrmq5ll_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_consts_fsj0q4a(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_consts_fsj0q4a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_continuations_ukkdj9c(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_continuations_ukkdj9c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_dangling_addresses_9hre1eh(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_dangling_addresses_9hre1eh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_dead_values_26sda9g(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_dead_values_26sda9g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_decl_breaks_pk9cnmn(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_decl_breaks_pk9cnmn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_declared_defaults_m12p6ao(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_declared_defaults_m12p6ao_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_escapes_brb2os4(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_escapes_brb2os4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_handler_clauses_n3lq2s1(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_handler_clauses_n3lq2s1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_inline_n7kskmb(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_inline_n7kskmb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_len_exprs_m8s6m0h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_toceffb697p0u a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_len_exprs_m8s6m0h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_toceffb697p0u a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_program_rltsqqp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_program_rltsqqp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_check_spec_4vp7jhg(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_check_spec_4vp7jhg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_static_assert_s4f7i6i(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_tl874t2atnlh3 a3, gm_toceffb697p0u a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_static_assert_s4f7i6i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_tl874t2atnlh3 a3, gm_toceffb697p0u a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_tests_ogqv9b0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_tests_ogqv9b0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void * gm_f_clone_expr_af0u1qc(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_clone_expr_af0u1qc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_collect_calls_7s68jhs(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_collect_calls_7s68jhs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_compile_error_qlau792(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_compile_error_qlau792_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_computed_expr_k563gpl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_computed_expr_k563gpl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_handlers_c3ac89r(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_handlers_c3ac89r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_default_for_instance_hujhr3b(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint32_t a3, void * a4);
__attribute__((aligned(4))) void * gm_f_default_for_instance_hujhr3b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint32_t a3, void * a4);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6trg8r7(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8fnsr5h(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c3qnk0a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_crpekm1(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fh7svmj(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s65n31g(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_j1us2cq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_j1us2cq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) double gm_f_f16_value_42vkfhl(uint16_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_eb1cg4d(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_k5ap8tj(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_teeh1mt(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_find_main_ob90gra(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_find_main_ob90gra_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ovslcai(void * a0, void * a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_find_pair_ddtpbq9(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_1e9rruf(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_27(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_44(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_emcf3vn(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_o05n5oo(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_for_each_subpat_arlrtrm(void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_3tlgo2e(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_3tlgo2e_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_afagrs5(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_afagrs5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ht23jk8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ht23jk8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jhm2032(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jhm2032_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l251doo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l251doo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_le00do2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_le00do2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mlqiori(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mlqiori_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r4smojn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r4smojn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ra91g4n(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ra91g4n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_forward_call_qat9d2e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_forward_call_qat9d2e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_u7jqgq8(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_u7jqgq8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_handlers_of_type_5gareb4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_handlers_of_type_5gareb4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_41b084m(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_instantiate_35r5pb2(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) uint32_t gm_f_instantiate_35r5pb2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) uint8_t gm_f_int_fits_imbqv0c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_int_fits_imbqv0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_int_limit_nncqn56(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_int_limit_nncqn56_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_ambient_m41pl1e(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_key_aggregate_qtgp1pm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_key_aggregate_qtgp1pm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_key_expr_c16s87l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_key_expr_c16s87l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_key_int_pqscuvn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_key_int_pqscuvn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_key_raw_sd13llf(gm_b16_8 a0);
__attribute__((aligned(4))) uint64_t gm_f_key_variant_38791aa(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_len_value_expr_cr94882(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_len_value_expr_cr94882_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7l73vjb(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7l73vjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_af74s0q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_af74s0q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_oalq03d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_oalq03d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vmvl81b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vmvl81b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_59juqoo(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mono_cond_pats_armprh7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mono_cond_pats_armprh7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_mono_cx_msi2ev2(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_tl874t2atnlh3 a1, void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_mono_cx_msi2ev2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_tl874t2atnlh3 a1, void * a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_mono_expr_p8qb7fe(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mono_expr_p8qb7fe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) uint32_t gm_f_mono_fn_aj1vgri(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_mono_fn_aj1vgri_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_mono_handler_38b78qh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_mono_handler_38b78qh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mono_pat_lipeb0h(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mono_pat_lipeb0h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_mono_ty_atcu0jn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_mono_ty_atcu0jn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_monomorphize_21k6pku(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_monomorphize_21k6pku_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_names_params_oiufeim(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7);
__attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7);
__attribute__((aligned(4))) void * gm_f_new_u1gvj7k(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_u1gvj7k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint64_t gm_f_pack_ieee_sssgvfm(void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint64_t gm_f_pack_ieee_sssgvfm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_7vc0ftk(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_produce_instance_kcqgj3e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_produce_instance_kcqgj3e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1ncolkq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1ncolkq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_am7bo0v(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_am7bo0v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bu0mlkm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bu0mlkm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5vr2a2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5vr2a2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_3pvr70r(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_3pvr70r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4mbcm9u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4mbcm9u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8l7j2k6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8l7j2k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8r12kcb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8r12kcb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o08qncv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o08qncv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_native_uses_bp1o3c3(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_native_uses_bp1o3c3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_resolve_write_e97fjom(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_resolve_write_e97fjom_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_inst_def_tcpabg0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_inst_def_tcpabg0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) uint8_t gm_f_share_instance_1q66m8k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_share_instance_1q66m8k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_soa_expand_3sslcgg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_soa_expand_3sslcgg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_static_assert_k8dt551(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_static_assert_k8dt551_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_subst_a2s1mb3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_subst_a2s1mb3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_subst_effects_jnlbu5m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_subst_effects_jnlbu5m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_subst_eref_kf9o1q5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_subst_eref_kf9o1q5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_template_params_6stj17b(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_template_params_6stj17b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) float gm_f_to_f32_8bnhsji(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) float gm_f_to_f32_8bnhsji_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1);
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_type_size_ok_tr1llg4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint8_t gm_f_type_size_ok_tr1llg4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_union_variants_a7khaqp(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void * gm_f_unit_ohk62mc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) void * gm_f_unit_ohk62mc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
extern const gm_c3t36dlh4g5_t gm_c3t36dlh4g5[1] __attribute__((aligned(8)));
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const gm_kk1slciupfb_t gm_kk1slciupfb[1] __attribute__((aligned(8)));
extern const gm_km7q0ie45th_t gm_km7q0ie45th[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0ug1ukauk3l9[74];
extern const uint8_t gm_s5r4lidhg0cfv[64];
extern const uint8_t gm_s6d960pgtv3l9[26];
extern const uint8_t gm_s92lujmr0a2c3[35];
extern const uint8_t gm_savtbnmf9bjnr[17];
extern const uint8_t gm_sbfr1qrcvp774[59];
extern const uint8_t gm_sd2s2op6i577j[36];
extern const uint8_t gm_sdcigk5ajbcfi[68];
extern const uint8_t gm_sfrcaft0lo33k[60];
extern const uint8_t gm_sg3a8rmfq3j12[50];
extern const uint8_t gm_shhlfsve4gvoq[72];
extern const uint8_t gm_sig8ahbvm8eb8[10];
extern const uint8_t gm_sisvmc7d4huip[14];
extern const uint8_t gm_sl85qrve5cdud[31];
extern const uint8_t gm_sl9i9hcgkt8fd[97];
extern const uint8_t gm_smhs805pum0dn[26];
extern const uint8_t gm_snikjq3vkoue5[14];
extern const uint8_t gm_sog4rksrmsqd2[5];
extern const uint8_t gm_soo4rtckloi4d[13];
extern const uint8_t gm_sq7c24l9r5rti[118];
extern const uint8_t gm_srar03v1ldkqi[49];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src5eu5l4a7gv6s[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const gm_tmpl gm_tpl606t7k5n88ss;
extern const gm_tmpl gm_tpl6rgl0akrj87c;
extern const gm_tmpl gm_tpl7ilj5n9objtq;
extern const gm_tmpl gm_tpl9ibjmfjq0iar;
extern const gm_tmpl gm_tpla5rqmr49dnnk;
extern const gm_tmpl gm_tplgavllsav46n0;
extern const gm_tmpl gm_tpli8blk453jgvg;
extern const gm_tmpl gm_tpll8q455cp9mhi;
extern const gm_tmpl gm_tplnko388ar3ptd;
extern const gm_tmpl gm_tplvle6f1rmlmjh;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits_lr3of4i F;
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_bit_len_d9k8v6t(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    uint64_t t3 = (uint64_t)t2;
    F.ret = t3;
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
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_bmj0um5 F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_f_deinit_v2ik7pl(t3);
    void * t4 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t4), ((uint8_t)0));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_v2ik7pl F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)8ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6trg8r7(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_6trg8r7 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_84b0b46 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8fnsr5h(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8fnsr5h F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c3qnk0a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_c3qnk0a F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_crpekm1(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_crpekm1 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fa4sjvq F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 152)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fh7svmj(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fh7svmj F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_he774nl F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_rcd2jln F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s65n31g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s65n31g F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 12)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_entry_e31atda F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 517u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_k5ap8tj(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_7ncmhk5((void *)NULL, cx, NULL, t28);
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
    uint32_t t64 = gm_l2;
    gm_tcc1rq4n1avb2 t65;
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_entry_e31atda F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 517u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_k5ap8tj(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_7ncmhk5_sso7d0d((void *)NULL, cx, NULL, t28);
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
    uint32_t t64 = gm_l2;
    gm_tcc1rq4n1avb2 t65;
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_j1us2cq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_entry_j1us2cq F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 637u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_eb1cg4d(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 72);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 72) + 8);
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
        gm_b0_1 t29 = gm_f_grow_u7jqgq8((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 72);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        uint32_t t63 = gm_l1;
        gm_tdgfduqjheqdm t64 = GM_LD(gm_tdgfduqjheqdm, ((uint8_t *)a2));
        gm_tok4i1lm7guma t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_tdgfduqjheqdm, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tok4i1lm7guma, ((uint8_t *)t62), t65);
    }
    {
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_j1us2cq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_entry_j1us2cq F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 637u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_eb1cg4d(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 72);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 72) + 8);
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
        gm_b0_1 t29 = gm_f_grow_u7jqgq8_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 72);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        uint32_t t63 = gm_l1;
        gm_tdgfduqjheqdm t64 = GM_LD(gm_tdgfduqjheqdm, ((uint8_t *)a2));
        gm_tok4i1lm7guma t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_tdgfduqjheqdm, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tok4i1lm7guma, ((uint8_t *)t62), t65);
    }
    {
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_eb1cg4d(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_eb1cg4d F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 72);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_k5ap8tj(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_k5ap8tj F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_teeh1mt(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_teeh1mt F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 24);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_7nhp7gb(t60, t61);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ovslcai(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_ovslcai F;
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
    uint64_t t11 = gm_f_key_hash_odgtuo9(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_teeh1mt(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_1e9rruf(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_1e9rruf F;
    void * gm_l0; /* x */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_collect_calls_7s68jhs *)((&F.h)->up))->l1));
    gm_b0_1 t4 = gm_f_collect_calls_7s68jhs((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_27(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_27 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_44(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_44 F;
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
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_emcf3vn(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_emcf3vn F;
    void * gm_l0; /* q */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mono_pat_lipeb0h *)((&F.h)->up))->l0));
    void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mono_pat_lipeb0h *)((&F.h)->up))->l1));
    void * t4 = gm_l0;
    gm_b0_1 t5 = gm_f_mono_pat_lipeb0h((void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_o05n5oo(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_o05n5oo F;
    void * gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mono_expr_p8qb7fe *)((&F.h)->up))->l0));
    void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mono_expr_p8qb7fe *)((&F.h)->up))->l1));
    void * t4 = gm_l0;
    gm_b0_1 t5 = gm_f_mono_expr_p8qb7fe((void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_5k1v0hr F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_savtbnmf9bjnr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvle6f1rmlmjh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_5k1v0hr F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_savtbnmf9bjnr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvle6f1rmlmjh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_afagrs5(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_afagrs5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdcigk5ajbcfi));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(67));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl606t7k5n88ss), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_afagrs5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_afagrs5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdcigk5ajbcfi));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(67));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl606t7k5n88ss), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ht23jk8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ht23jk8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0ug1ukauk3l9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(73));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnko388ar3ptd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ht23jk8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ht23jk8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0ug1ukauk3l9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(73));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnko388ar3ptd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jhm2032(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jhm2032 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbfr1qrcvp774));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6rgl0akrj87c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jhm2032_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jhm2032 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbfr1qrcvp774));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6rgl0akrj87c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l251doo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_l251doo F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg3a8rmfq3j12));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli8blk453jgvg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l251doo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_l251doo F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg3a8rmfq3j12));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli8blk453jgvg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_le00do2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_le00do2 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl9i9hcgkt8fd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(96));
    gm_b16_8 t3 = gm_f_format_3tlgo2e((void *)NULL, cx, NULL, &(*(gm_thddbqb6snabm *)((uint8_t *)a0)), ((void *)&gm_tpla5rqmr49dnnk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_le00do2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_le00do2 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl9i9hcgkt8fd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(96));
    gm_b16_8 t3 = gm_f_format_3tlgo2e_sso7d0d((void *)NULL, cx, NULL, &(*(gm_thddbqb6snabm *)((uint8_t *)a0)), ((void *)&gm_tpla5rqmr49dnnk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mlqiori(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mlqiori F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s92lujmr0a2c3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(34));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7ilj5n9objtq), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mlqiori_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mlqiori F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s92lujmr0a2c3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(34));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7ilj5n9objtq), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r4smojn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_r4smojn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5r4lidhg0cfv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(63));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgavllsav46n0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r4smojn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_r4smojn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5r4lidhg0cfv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(63));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgavllsav46n0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ra91g4n(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ra91g4n F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shhlfsve4gvoq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9ibjmfjq0iar), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ra91g4n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ra91g4n F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shhlfsve4gvoq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9ibjmfjq0iar), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
    gm_tbil905j7kv47 t3;
    gm_f_one_08qg1op((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t2);
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
    gm_tbil905j7kv47 t3;
    gm_f_one_08qg1op_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t2);
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_sso7d0d((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u64_6b0rbab((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u64_6b0rbab_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_espvf96 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 193u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_ovslcai(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tf5srh4mp4b3i t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 24) + 16));
    gm_tf5srh4mp4b3i t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[8] = 1;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7ncmhk5 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_27));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7ncmhk5 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_27));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_u7jqgq8(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_u7jqgq8 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)72ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_44));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_u7jqgq8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_u7jqgq8 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)72ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_44));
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_param_u9t0efs F;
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 317, 57);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)1ULL));
    uint8_t t8 = (!(t7 == ((uint8_t)0ULL)));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2) {
    struct gm_fr_int_ci6airg F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* signed */
    uint16_t gm_l2; /* bits */
    GM_STACK_CHECK(&F, 94u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    uint16_t t4 = gm_l2;
    gm_tjcj4j2gbh6c8 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(uint16_t, ((uint8_t *)&t5 + 2), t4);
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t6);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2) {
    struct gm_fr_int_ci6airg F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* signed */
    uint16_t gm_l2; /* bits */
    GM_STACK_CHECK(&F, 94u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    uint16_t t4 = gm_l2;
    gm_tjcj4j2gbh6c8 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(uint16_t, ((uint8_t *)&t5 + 2), t4);
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t6);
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
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_7nhp7gb F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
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
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t13));
    uint8_t t15 = (gm_eq0iqiubfm7e(((uint8_t *)&t12), ((uint8_t *)&t14)));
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
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_odgtuo9 F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 137u);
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
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash0iqiubfm7e(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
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
inline __attribute__((aligned(4))) void gm_f_list_7l73vjb(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7l73vjb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_crpekm1();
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
inline __attribute__((aligned(4))) void gm_f_list_7l73vjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7l73vjb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_crpekm1();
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
inline __attribute__((aligned(4))) void gm_f_list_af74s0q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_af74s0q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_he774nl();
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
inline __attribute__((aligned(4))) void gm_f_list_af74s0q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_af74s0q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_he774nl();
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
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
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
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
inline __attribute__((aligned(4))) void gm_f_list_oalq03d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_oalq03d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8fnsr5h();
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
inline __attribute__((aligned(4))) void gm_f_list_oalq03d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_oalq03d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8fnsr5h();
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
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p9s2t99 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6trg8r7();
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
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p9s2t99 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6trg8r7();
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
inline __attribute__((aligned(4))) void gm_f_list_vmvl81b(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vmvl81b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fh7svmj();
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
inline __attribute__((aligned(4))) void gm_f_list_vmvl81b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vmvl81b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fh7svmj();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb_2();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb_2();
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_59juqoo(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lookup_59juqoo F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* name */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 200));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 200) + 8));
    uint64_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcc2qutubarto1, 557, 78);
    void * t6 = (void *)((((uint8_t *)t3) + (uintptr_t)t5 * 192) + 56);
    gm_b16_8 t7 = gm_l2;
    gm_tf5srh4mp4b3i t8 = gm_f_get_espvf96(t6, t7);
    F.ret = t8;
    goto gm_fret;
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
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_9bc97fd F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_t2utdmquh0c0o t4 = GM_LD(gm_t2utdmquh0c0o, ((uint8_t *)&F.l1));
    gm_tu9od693vb52r t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_km7q0ie45th)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t6;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_9bc97fd F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_t2utdmquh0c0o t4 = GM_LD(gm_t2utdmquh0c0o, ((uint8_t *)&F.l1));
    gm_tu9od693vb52r t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2_sso7d0d((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_km7q0ie45th)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t6;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mono_pat_lipeb0h(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_mono_pat_lipeb0h F;
    void * gm_l2; /* p */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l2;
    void * t3 = F.l0;
    void * t4 = gm_l2;
    gm_t88rcucg1b7uk t5 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t4));
    void * t6 = F.l1;
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)t6));
    gm_t88rcucg1b7uk t8 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t3, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)t2), t8);
    void * t9 = gm_l2;
    gm_closure t10 = ((gm_closure){(void *)gm_f_fn_emcf3vn, (void *)&F.h, cx});
    gm_f_for_each_subpat_arlrtrm(t9, t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mono_pat_lipeb0h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_mono_pat_lipeb0h F;
    void * gm_l2; /* p */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l2;
    void * t3 = F.l0;
    void * t4 = gm_l2;
    gm_t88rcucg1b7uk t5 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t4));
    void * t6 = F.l1;
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)t6));
    gm_t88rcucg1b7uk t8 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t3, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)t2), t8);
    void * t9 = gm_l2;
    gm_closure t10 = ((gm_closure){(void *)gm_f_fn_emcf3vn, (void *)&F.h, cx});
    gm_f_for_each_subpat_arlrtrm(t9, t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_monomorphize_21k6pku(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_monomorphize_21k6pku F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4fb05ktf8oll gm_l2;
    {
        for (;;) {
            {
                void * t5 = gm_l0;
                void * t6 = (void *)(((uint8_t *)t5) + 1488);
                gm_f_pop_7vc0ftk((void *)&gm_l2, t6);
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l2))[40] != 0);
            if (!t7) {
                goto gm_lb1;
            }
            {
                memmove(((uint8_t *)&F.l1), ((uint8_t *)&gm_l2), 40);
            }
            {
                void * t8 = gm_l0;
                gm_b0_1 t9 = gm_f_produce_instance_kcqgj3e((void *)NULL, cx, NULL, t8, &(*(gm_t0ut88vjdgrt1 *)((uint8_t *)&F.l1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_monomorphize_21k6pku_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_monomorphize_21k6pku F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4fb05ktf8oll gm_l2;
    {
        for (;;) {
            {
                void * t5 = gm_l0;
                void * t6 = (void *)(((uint8_t *)t5) + 1488);
                gm_f_pop_7vc0ftk((void *)&gm_l2, t6);
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l2))[40] != 0);
            if (!t7) {
                goto gm_lb1;
            }
            {
                memmove(((uint8_t *)&F.l1), ((uint8_t *)&gm_l2), 40);
            }
            {
                void * t8 = gm_l0;
                gm_b0_1 t9 = gm_f_produce_instance_kcqgj3e_sso7d0d((void *)NULL, cx, NULL, t8, &(*(gm_t0ut88vjdgrt1 *)((uint8_t *)&F.l1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_7vc0ftk(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_7vc0ftk F;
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
        memset(&(*(gm_t4fb05ktf8oll *)gm_out), 0, sizeof (*(gm_t4fb05ktf8oll *)gm_out));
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
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 40), 40);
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
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_t0ut88vjdgrt1 t27 = GM_LD(gm_t0ut88vjdgrt1, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4fb05ktf8oll *)gm_out) + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4fb05ktf8oll *)gm_out) + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4fb05ktf8oll *)gm_out) + 44, 0);
        GM_ST(gm_t0ut88vjdgrt1, ((uint8_t *)&(*(gm_t4fb05ktf8oll *)gm_out)), t27);
        ((uint8_t *)&(*(gm_t4fb05ktf8oll *)gm_out))[40] = 1;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1ncolkq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_push_1ncolkq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_crpekm1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_o08qncv((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1ncolkq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_push_1ncolkq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_crpekm1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_o08qncv_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_am7bo0v(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_am7bo0v F;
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
        gm_b16_8 t9 = gm_f_empty_slice_6trg8r7();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8r12kcb((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_am7bo0v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_am7bo0v F;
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
        gm_b16_8 t9 = gm_f_empty_slice_6trg8r7();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8r12kcb_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bu0mlkm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bu0mlkm F;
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
        gm_b16_8 t9 = gm_f_empty_slice_c3qnk0a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8l7j2k6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bu0mlkm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bu0mlkm F;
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
        gm_b16_8 t9 = gm_f_empty_slice_c3qnk0a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8l7j2k6_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1) {
    struct gm_fr_push_h69n5fi F;
    void * gm_l0; /* l */
    gm_tplpbqf3duvn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8fnsr5h();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1sqb3ir((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tplpbqf3duvn3 t15 = gm_l1;
    GM_ST(gm_tplpbqf3duvn3, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1) {
    struct gm_fr_push_h69n5fi F;
    void * gm_l0; /* l */
    gm_tplpbqf3duvn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8fnsr5h();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1sqb3ir_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tplpbqf3duvn3 t15 = gm_l1;
    GM_ST(gm_tplpbqf3duvn3, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o8u01sh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_he774nl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7sj41hq((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o8u01sh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_he774nl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7sj41hq_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5vr2a2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_s5vr2a2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fh7svmj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4mbcm9u((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5vr2a2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_s5vr2a2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fh7svmj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4mbcm9u_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_put_33kejrs F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_e31atda((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint32_t t7 = gm_l2;
        GM_ST(uint32_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_put_33kejrs F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_e31atda_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint32_t t7 = gm_l2;
        GM_ST(uint32_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_3pvr70r(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_put_3pvr70r F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_tdgfduqjheqdm t4 = GM_LD(gm_tdgfduqjheqdm, ((uint8_t *)a2));
        gm_f_entry_j1us2cq((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)a2), 64);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_3pvr70r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_put_3pvr70r F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_tdgfduqjheqdm t4 = GM_LD(gm_tdgfduqjheqdm, ((uint8_t *)a2));
        gm_f_entry_j1us2cq_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)a2), 64);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1sqb3ir F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1sqb3ir F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4mbcm9u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4mbcm9u F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4mbcm9u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4mbcm9u F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7sj41hq F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7sj41hq F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8l7j2k6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8l7j2k6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8l7j2k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8l7j2k6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8r12kcb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8r12kcb F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8r12kcb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8r12kcb F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j4iu2lk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j4iu2lk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o08qncv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_o08qncv F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o08qncv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_o08qncv F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_inst_def_tcpabg0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_set_inst_def_tcpabg0 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 2448);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_put_3pvr70r((void *)NULL, cx, NULL, t3, t4, &(*(gm_tdgfduqjheqdm *)((uint8_t *)a2)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_inst_def_tcpabg0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_set_inst_def_tcpabg0 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 2448);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_put_3pvr70r_sso7d0d((void *)NULL, cx, NULL, t3, t4, &(*(gm_tdgfduqjheqdm *)((uint8_t *)a2)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
    gm_b16_8 t5 = gm_f_show_kmjeh8s_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_show_int_ub6npub F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        uint8_t t3 = (t2 <= ((uint64_t)512ULL));
        if (t3) {
            gm_b16_8 t4 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
            F.ret = t5;
            goto gm_fret;
        }
    }
    {
        uint64_t t6 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        gm_t4ce0jd3tdro4 t7;
        GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t6);
        gm_b16_8 t8 = gm_f_format_5k1v0hr((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        F.ret = t9;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_show_int_ub6npub F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        uint8_t t3 = (t2 <= ((uint64_t)512ULL));
        if (t3) {
            gm_b16_8 t4 = gm_f_to_decimal_8bshn5b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
            F.ret = t5;
            goto gm_fret;
        }
    }
    {
        uint64_t t6 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        gm_t4ce0jd3tdro4 t7;
        GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t6);
        gm_b16_8 t8 = gm_f_format_5k1v0hr_sso7d0d((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        F.ret = t9;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_decimal_8bshn5b F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t6 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t6;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_decimal_8bshn5b F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t6 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t6;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) float gm_f_to_f32_8bnhsji(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f32_8bnhsji F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)24ULL), ((uint32_t)8ULL), ((int64_t)127LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t3 = (uint32_t)t2;
    float t4;
    memset(&t4, 0, sizeof t4); memcpy(&t4, ((uint8_t *)&t3), sizeof t4 < 4 ? sizeof t4 : 4);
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
inline __attribute__((aligned(4))) float gm_f_to_f32_8bnhsji_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f32_8bnhsji F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)24ULL), ((uint32_t)8ULL), ((int64_t)127LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t3 = (uint32_t)t2;
    float t4;
    memset(&t4, 0, sizeof t4); memcpy(&t4, ((uint8_t *)&t3), sizeof t4 < 4 ? sizeof t4 : 4);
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
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f64_4avhrht F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)53ULL), ((uint32_t)11ULL), ((int64_t)1023LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3;
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t2), sizeof t3 < 8 ? sizeof t3 : 8);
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
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f64_4avhrht F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)53ULL), ((uint32_t)11ULL), ((int64_t)1023LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3;
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t2), sizeof t3 < 8 ? sizeof t3 : 8);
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
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1) {
    struct gm_fr_to_float_o1iop8t F;
    uint16_t gm_l1; /* bits */
    GM_STACK_CHECK(&F, 62u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint16_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint16_t)16ULL)));
    if (t3) {
        uint64_t t4 = gm_f_pack_ieee_sssgvfm((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)), ((uint32_t)11ULL), ((uint32_t)5ULL), ((int64_t)15LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint16_t t5 = (uint16_t)t4;
        double t6 = gm_f_f16_value_42vkfhl(t5);
        F.ret = t6;
        goto gm_fret;
    }
    uint16_t t7 = gm_l1;
    uint8_t t8 = ((t7 == ((uint16_t)32ULL)));
    if (t8) {
        float t9 = gm_f_to_f32_8bnhsji((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        double t10 = (double)t9;
        F.ret = t10;
        goto gm_fret;
    }
    double t11 = gm_f_to_f64_4avhrht((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1) {
    struct gm_fr_to_float_o1iop8t F;
    uint16_t gm_l1; /* bits */
    GM_STACK_CHECK(&F, 62u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint16_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint16_t)16ULL)));
    if (t3) {
        uint64_t t4 = gm_f_pack_ieee_sssgvfm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)), ((uint32_t)11ULL), ((uint32_t)5ULL), ((int64_t)15LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint16_t t5 = (uint16_t)t4;
        double t6 = gm_f_f16_value_42vkfhl(t5);
        F.ret = t6;
        goto gm_fret;
    }
    uint16_t t7 = gm_l1;
    uint8_t t8 = ((t7 == ((uint16_t)32ULL)));
    if (t8) {
        float t9 = gm_f_to_f32_8bnhsji_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        double t10 = (double)t9;
        F.ret = t10;
        goto gm_fret;
    }
    double t11 = gm_f_to_f64_4avhrht_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_u8_ty_afkvj25 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t2, ((uint8_t)0), ((uint16_t)8ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_u8_ty_afkvj25 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t2, ((uint8_t)0), ((uint16_t)8ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_2age34u F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_f_empty_slice_rcd2jln();
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    gm_b16_8 t5 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_t6j6smj7qoctu t7;
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 16), t6);
    gm_tlehlk3mrhb8h t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 48, 0);
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)12ULL));
    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t8 + 8), t7);
    gm_t88rcucg1b7uk t9 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t9;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_2age34u F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_f_empty_slice_rcd2jln();
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    gm_b16_8 t5 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_t6j6smj7qoctu t7;
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 16), t6);
    gm_tlehlk3mrhb8h t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 48, 0);
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)12ULL));
    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t8 + 8), t7);
    gm_t88rcucg1b7uk t9 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t9;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_unit_ohk62mc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_unit_ohk62mc F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_empty_slice_g3tddrb_2();
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_t2utdmquh0c0o t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t5);
    void * t8 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t4, &t7, t6);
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
inline __attribute__((aligned(4))) void * gm_f_unit_ohk62mc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_unit_ohk62mc F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_empty_slice_g3tddrb_2();
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_t2utdmquh0c0o t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t5);
    void * t8 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t4, &t7, t6);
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
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_untyped_float_m6lbr0g F;
    GM_STACK_CHECK(&F, 8u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_u1gvj7k((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kk1slciupfb)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t2utdmquh0c0o *)gm_out), 0, sizeof (*(gm_t2utdmquh0c0o *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t2utdmquh0c0o *)gm_out) + 0), ((uint8_t)2ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t2utdmquh0c0o *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_untyped_float_m6lbr0g F;
    GM_STACK_CHECK(&F, 8u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_u1gvj7k_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kk1slciupfb)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t2utdmquh0c0o *)gm_out), 0, sizeof (*(gm_t2utdmquh0c0o *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t2utdmquh0c0o *)gm_out) + 0), ((uint8_t)2ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t2utdmquh0c0o *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_usize_ty_qnrd30f F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)1ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_usize_ty_qnrd30f F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)1ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_decimal_ke367ab F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    void * t2 = gm_l1;
    gm_b0_1 t3 = gm_f_write_oagjfvs((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t2, ((uint32_t)10ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_decimal_ke367ab F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    void * t2 = gm_l1;
    gm_b0_1 t3 = gm_f_write_oagjfvs_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t2, ((uint32_t)10ULL));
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
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    h = gm_mix_bytes(h, d, n);
    return h;
}
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint32_t, v));
}
__attribute__((aligned(4))) void * gm_f_bits_expr_a8kj0e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, unsigned __int128 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_bits_expr_a8kj0e2 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    unsigned __int128 gm_l2; /* raw */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_b16_8 gm_l4; /* fields */
    uint32_t gm_l6; /* at */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l10; /* w */
    unsigned __int128 gm_l11; /* x */
    void * gm_l12; /* v */
    GM_STACK_CHECK(&F, 1066u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l13;
    gm_t9805qtonbsag gm_l14;
    uint8_t gm_l15;
    gm_tkn42u7na3t81 gm_l16;
    void * gm_l17;
    {
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l1;
        gm_f_struct_fields_chqu3it((void *)&gm_l13, t10, GM_CONV(gm_csguankko4lmhd, t11));
    }
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
    if (t12) {
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
        gm_l4 = t13;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_vp1djv1_2((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t14;
    }
    gm_l6 = ((uint32_t)0ULL);
    gm_b16_8 t15 = gm_l4;
    gm_l7 = t15;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l8;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t21 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)t19) + (uintptr_t)t21 * 40), 40);
                        void * t22 = gm_l0;
                        gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                        gm_t9805qtonbsag t24 = gm_f_bit_width_b7ofh2h(t22, GM_CONV(gm_csguankko4lmhd, t23));
                        gm_l14 = t24;
                        uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l14))[4] != 0);
                        if (t25) {
                            uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)&gm_l14));
                            gm_l10 = t26;
                        } else {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
                        unsigned __int128 t27 = gm_l2;
                        uint32_t t28 = gm_l6;
                        unsigned __int128 t29 = (unsigned __int128)t28;
                        unsigned __int128 n30 = (unsigned __int128)t29;
                        if (n30 >= 128) gm_trap_shift((uint64_t)n30, "u128", gm_src5eu5l4a7gv6s, 196, 15);
                        unsigned __int128 t31 = (unsigned __int128)(t27 >> (int)n30);
                        uint32_t t32 = gm_l10;
                        unsigned __int128 t33 = gm_f_bits_mask_7inh0vn(t32);
                        unsigned __int128 t34 = (unsigned __int128)(t31 & t33);
                        gm_l11 = t34;
                        uint32_t t35 = gm_l6;
                        uint32_t t36 = gm_l10;
                        uint32_t r37; bool o38 = __builtin_add_overflow(t35, t36, &r37);
                        if (o38) gm_trap("integer overflow in `+`", gm_src5eu5l4a7gv6s, 197, 9);
                        uint32_t t39 = r37;
                        gm_l6 = t39;
                        void * t40 = gm_l0;
                        gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                        gm_tkn42u7na3t81 t42 = gm_f_bits_struct_ty_l1kjtap(t40, GM_CONV(gm_csguankko4lmhd, t41));
                        gm_l16 = t42;
                        {
                            {
                                uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                                if (t43) {
                                    goto gm_lb7;
                                }
                                gm_l15 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l15 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 198, 12);
                        }
gm_lb6:;
                        uint8_t t44 = gm_l15;
                        if (t44) {
                            void * t45 = gm_l0;
                            gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                            unsigned __int128 t47 = gm_l11;
                            gm_tl874t2atnlh3 t48 = gm_l3;
                            void * t49 = gm_f_bits_expr_a8kj0e2((void *)NULL, cx, NULL, t45, t46, t47, t48);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l17 = t49;
                            uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l17)) != 0);
                            if (t50) {
                                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                gm_l12 = t51;
                            } else {
                                F.ret = ((void *)0);
                                goto gm_fret;
                            }
                            void * t52 = (void *)((uint8_t *)&F.l5);
                            void * t53 = gm_l12;
                            gm_b0_1 t54 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t52, &(*(gm_tu9od693vb52r *)((uint8_t *)t53)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t55 = gm_l0;
                            void * t56 = (void *)(((uint8_t *)t55) + 8);
                            gm_t88rcucg1b7uk t57 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                            gm_tlehlk3mrhb8h t58;
                            gm_f_kind_jcnt4hm((void *)&t58, t56, GM_CONV(gm_csguankko4lmhd, t57));
                            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&t58) + 0));
                            uint8_t t60 = (uint8_t)((t59 == ((uint8_t)4ULL)));
                            gm_tlehlk3mrhb8h t61;
                            memset(&t61, 0, sizeof t61);
                            GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)4ULL));
                            if (t60) {
                                void * t62 = (void *)((uint8_t *)&F.l5);
                                gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                unsigned __int128 t64 = gm_l11;
                                uint8_t t65 = ((t64 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
                                gm_tl874t2atnlh3 t66 = gm_l3;
                                gm_t2utdmquh0c0o t67;
                                memset(&t67, 0, sizeof t67);
                                GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)3ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t67 + 8), t65);
                                void * t68 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t63, &t67, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t69 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t62, &(*(gm_tu9od693vb52r *)((uint8_t *)t68)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t70 = (void *)((uint8_t *)&F.l5);
                                gm_t88rcucg1b7uk t71 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                void * t72 = gm_l0;
                                gm_t88rcucg1b7uk t73 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                unsigned __int128 t74 = gm_l11;
                                uint32_t t75 = gm_l10;
                                gm_tbil905j7kv47 t76;
                                gm_f_bits_field_int_hsuiapn((void *)&t76, (void *)NULL, cx, NULL, t72, t73, t74, t75);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t77 = gm_l3;
                                gm_t2utdmquh0c0o t78;
                                GM_ST(uint8_t, (uint8_t *)&t78 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t78 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t78 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t78 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t78 + 8), t76);
                                void * t79 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t71, &t78, t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t80 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t70, &(*(gm_tu9od693vb52r *)((uint8_t *)t79)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 194, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t81 = gm_l8;
            uint64_t t82 = (uint64_t)((uint64_t)t81 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t82;
        }
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t83 = gm_l1;
        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_tl874t2atnlh3 t85 = gm_l3;
        gm_t2utdmquh0c0o t86;
        memset(&t86, 0, sizeof t86);
        GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)36ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t86 + 8), t84);
        void * t87 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t83, &t86, t85);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t87;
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
__attribute__((aligned(4))) void * gm_f_bits_expr_a8kj0e2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, unsigned __int128 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_bits_expr_a8kj0e2 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    unsigned __int128 gm_l2; /* raw */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_b16_8 gm_l4; /* fields */
    uint32_t gm_l6; /* at */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l10; /* w */
    unsigned __int128 gm_l11; /* x */
    void * gm_l12; /* v */
    GM_STACK_CHECK(&F, 1066u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l13;
    gm_t9805qtonbsag gm_l14;
    uint8_t gm_l15;
    gm_tkn42u7na3t81 gm_l16;
    void * gm_l17;
    {
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l1;
        gm_f_struct_fields_chqu3it((void *)&gm_l13, t10, GM_CONV(gm_csguankko4lmhd, t11));
    }
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
    if (t12) {
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
        gm_l4 = t13;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t14;
    }
    gm_l6 = ((uint32_t)0ULL);
    gm_b16_8 t15 = gm_l4;
    gm_l7 = t15;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l8;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t21 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)t19) + (uintptr_t)t21 * 40), 40);
                        void * t22 = gm_l0;
                        gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                        gm_t9805qtonbsag t24 = gm_f_bit_width_b7ofh2h(t22, GM_CONV(gm_csguankko4lmhd, t23));
                        gm_l14 = t24;
                        uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l14))[4] != 0);
                        if (t25) {
                            uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)&gm_l14));
                            gm_l10 = t26;
                        } else {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
                        unsigned __int128 t27 = gm_l2;
                        uint32_t t28 = gm_l6;
                        unsigned __int128 t29 = (unsigned __int128)t28;
                        unsigned __int128 n30 = (unsigned __int128)t29;
                        if (n30 >= 128) gm_trap_shift((uint64_t)n30, "u128", gm_src5eu5l4a7gv6s, 196, 15);
                        unsigned __int128 t31 = (unsigned __int128)(t27 >> (int)n30);
                        uint32_t t32 = gm_l10;
                        unsigned __int128 t33 = gm_f_bits_mask_7inh0vn(t32);
                        unsigned __int128 t34 = (unsigned __int128)(t31 & t33);
                        gm_l11 = t34;
                        uint32_t t35 = gm_l6;
                        uint32_t t36 = gm_l10;
                        uint32_t r37; bool o38 = __builtin_add_overflow(t35, t36, &r37);
                        if (o38) gm_trap("integer overflow in `+`", gm_src5eu5l4a7gv6s, 197, 9);
                        uint32_t t39 = r37;
                        gm_l6 = t39;
                        void * t40 = gm_l0;
                        gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                        gm_tkn42u7na3t81 t42 = gm_f_bits_struct_ty_l1kjtap(t40, GM_CONV(gm_csguankko4lmhd, t41));
                        gm_l16 = t42;
                        {
                            {
                                uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                                if (t43) {
                                    goto gm_lb7;
                                }
                                gm_l15 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l15 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 198, 12);
                        }
gm_lb6:;
                        uint8_t t44 = gm_l15;
                        if (t44) {
                            void * t45 = gm_l0;
                            gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                            unsigned __int128 t47 = gm_l11;
                            gm_tl874t2atnlh3 t48 = gm_l3;
                            void * t49 = gm_f_bits_expr_a8kj0e2_sso7d0d((void *)NULL, cx, NULL, t45, t46, t47, t48);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l17 = t49;
                            uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l17)) != 0);
                            if (t50) {
                                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                gm_l12 = t51;
                            } else {
                                F.ret = ((void *)0);
                                goto gm_fret;
                            }
                            void * t52 = (void *)((uint8_t *)&F.l5);
                            void * t53 = gm_l12;
                            gm_b0_1 t54 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t52, &(*(gm_tu9od693vb52r *)((uint8_t *)t53)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t55 = gm_l0;
                            void * t56 = (void *)(((uint8_t *)t55) + 8);
                            gm_t88rcucg1b7uk t57 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                            gm_tlehlk3mrhb8h t58;
                            gm_f_kind_jcnt4hm((void *)&t58, t56, GM_CONV(gm_csguankko4lmhd, t57));
                            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&t58) + 0));
                            uint8_t t60 = (uint8_t)((t59 == ((uint8_t)4ULL)));
                            gm_tlehlk3mrhb8h t61;
                            memset(&t61, 0, sizeof t61);
                            GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)4ULL));
                            if (t60) {
                                void * t62 = (void *)((uint8_t *)&F.l5);
                                gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                unsigned __int128 t64 = gm_l11;
                                uint8_t t65 = ((t64 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
                                gm_tl874t2atnlh3 t66 = gm_l3;
                                gm_t2utdmquh0c0o t67;
                                memset(&t67, 0, sizeof t67);
                                GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)3ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t67 + 8), t65);
                                void * t68 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t63, &t67, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t69 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t62, &(*(gm_tu9od693vb52r *)((uint8_t *)t68)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t70 = (void *)((uint8_t *)&F.l5);
                                gm_t88rcucg1b7uk t71 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                void * t72 = gm_l0;
                                gm_t88rcucg1b7uk t73 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                unsigned __int128 t74 = gm_l11;
                                uint32_t t75 = gm_l10;
                                gm_tbil905j7kv47 t76;
                                gm_f_bits_field_int_hsuiapn_sso7d0d((void *)&t76, (void *)NULL, cx, NULL, t72, t73, t74, t75);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t77 = gm_l3;
                                gm_t2utdmquh0c0o t78;
                                GM_ST(uint8_t, (uint8_t *)&t78 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t78 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t78 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t78 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t78 + 8), t76);
                                void * t79 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t71, &t78, t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t80 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t70, &(*(gm_tu9od693vb52r *)((uint8_t *)t79)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 194, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t81 = gm_l8;
            uint64_t t82 = (uint64_t)((uint64_t)t81 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t82;
        }
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t83 = gm_l1;
        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_tl874t2atnlh3 t85 = gm_l3;
        gm_t2utdmquh0c0o t86;
        memset(&t86, 0, sizeof t86);
        GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)36ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t86 + 8), t84);
        void * t87 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t83, &t86, t85);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t87;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_inline_n7kskmb(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_inline_n7kskmb F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    gm_t9d4sf0vqn7dt gm_l3; /* inl */
    uint8_t gm_l6; /* recursive */
    uint32_t gm_l7; /* g */
    void * gm_l8; /* body */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint32_t gm_l12; /* c */
    GM_STACK_CHECK(&F, 694u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9805qtonbsag gm_l13;
    uint8_t gm_l14;
    gm_tf5srh4mp4b3i gm_l15;
    void * t18 = gm_l0;
    gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t18) + 912));
    gm_l1 = t19;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l2;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t25 = gm_l2;
                {
                    {
                        gm_t9d4sf0vqn7dt t26 = GM_LD(gm_t9d4sf0vqn7dt, (((uint8_t *)t23) + (uintptr_t)t25 * 16));
                        gm_l3 = t26;
                        {
                            gm_trqfvmjtt4sij t27;
                            gm_f_list_go2qg0b((void *)&t27, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l4 = t27;
                        }
                        {
                            gm_trqfvmjtt4sij t28;
                            gm_f_list_go2qg0b((void *)&t28, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l5 = t28;
                        }
                        void * t29 = (void *)((uint8_t *)&F.l5);
                        uint32_t t30 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        gm_b0_1 t31 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t29, t30);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l6 = ((uint8_t)0);
                        {
                            for (;;) {
                                void * t32 = (void *)((uint8_t *)&F.l5);
                                gm_t9805qtonbsag t33 = gm_f_pop_570g79n(t32);
                                gm_l13 = t33;
                                uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l13))[4] != 0);
                                if (!t34) {
                                    goto gm_lb6;
                                }
                                uint32_t t35 = GM_LD(uint32_t, ((uint8_t *)&gm_l13));
                                gm_l7 = t35;
                                {
                                    void * t36 = gm_l0;
                                    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 496));
                                    uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t36) + 496) + 8));
                                    uint32_t t39 = gm_l7;
                                    if ((uintptr_t)t39 >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)t39, t38, gm_src5eu5l4a7gv6s, 546, 21);
                                    uint8_t t40 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t37) + (uintptr_t)t39 * 64) + 40)) != 0);
                                    if (t40) {
                                        void * t41 = GM_LD(void *, ((((uint8_t *)t37) + (uintptr_t)t39 * 64) + 40));
                                        gm_l8 = t41;
                                    } else {
                                        goto gm_lb8;
                                    }
                                    gm_trqfvmjtt4sij t42;
                                    gm_f_list_go2qg0b((void *)&t42, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l9 = t42;
                                    void * t43 = gm_l8;
                                    void * t44 = (void *)((uint8_t *)&F.l9);
                                    gm_b0_1 t45 = gm_f_collect_calls_7s68jhs((void *)NULL, cx, NULL, t43, t44);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                                    gm_l10 = t46;
                                    gm_l11 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t47 = gm_l11;
                                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            uint8_t t49 = (t47 < t48);
                                            if (!t49) {
                                                goto gm_lb9;
                                            }
                                            {
                                                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                uint64_t t52 = gm_l11;
                                                {
                                                    {
                                                        uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)t50) + (uintptr_t)t52 * 4));
                                                        gm_l12 = t53;
                                                        uint32_t t54 = gm_l12;
                                                        uint32_t t55 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                                                        uint8_t t56 = ((t54 == t55));
                                                        if (t56) {
                                                            gm_l6 = ((uint8_t)1);
                                                        } else {
                                                            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                                                            gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                                                            uint32_t t59 = gm_l12;
                                                            gm_tf5srh4mp4b3i t60 = gm_f_index_of_41b084m(t58, t59);
                                                            gm_l15 = t60;
                                                            {
                                                                {
                                                                    uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                                                                    if (t61) {
                                                                        goto gm_lb15;
                                                                    }
                                                                    gm_l14 = ((uint8_t)1);
                                                                    goto gm_lb14;
                                                                }
gm_lb15:;
                                                                {
                                                                    gm_l14 = ((uint8_t)0);
                                                                    goto gm_lb14;
                                                                }
gm_lb16:;
                                                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 552, 27);
                                                            }
gm_lb14:;
                                                            uint8_t t62 = gm_l14;
                                                            if (t62) {
                                                                void * t63 = (void *)((uint8_t *)&F.l4);
                                                                uint32_t t64 = gm_l12;
                                                                gm_b0_1 t65 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t63, t64);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                void * t66 = (void *)((uint8_t *)&F.l5);
                                                                uint32_t t67 = gm_l12;
                                                                gm_b0_1 t68 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t66, t67);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 549, 13);
                                                }
gm_lb12:;
                                            }
gm_lb11:;
                                            uint64_t t69 = gm_l11;
                                            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                                            gm_l11 = t70;
                                        }
                                    }
gm_lb9:;
                                }
gm_lb8:;
                            }
                        }
gm_lb6:;
                        uint8_t t71 = gm_l6;
                        if (t71) {
                            void * t72 = gm_l0;
                            gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 4));
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 456));
                            uint64_t t76 = GM_LD(uint64_t, ((((uint8_t *)t74) + 456) + 8));
                            uint32_t t77 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                            if ((uintptr_t)t77 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t77, t76, gm_src5eu5l4a7gv6s, 559, 116);
                            gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)t75) + (uintptr_t)t77 * 200));
                            gm_tnpifv20irnph t79;
                            GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t78);
                            gm_b16_8 t80 = gm_f_format_ra91g4n((void *)NULL, cx, NULL, t79);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&t80));
                            gm_b0_1 t82 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t72, t73, t81);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 540, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t83 = gm_l2;
            uint64_t t84 = (uint64_t)((uint64_t)t83 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t84;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_inline_n7kskmb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_inline_n7kskmb F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    gm_t9d4sf0vqn7dt gm_l3; /* inl */
    uint8_t gm_l6; /* recursive */
    uint32_t gm_l7; /* g */
    void * gm_l8; /* body */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint32_t gm_l12; /* c */
    GM_STACK_CHECK(&F, 694u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9805qtonbsag gm_l13;
    uint8_t gm_l14;
    gm_tf5srh4mp4b3i gm_l15;
    void * t18 = gm_l0;
    gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t18) + 912));
    gm_l1 = t19;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l2;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t25 = gm_l2;
                {
                    {
                        gm_t9d4sf0vqn7dt t26 = GM_LD(gm_t9d4sf0vqn7dt, (((uint8_t *)t23) + (uintptr_t)t25 * 16));
                        gm_l3 = t26;
                        {
                            gm_trqfvmjtt4sij t27;
                            gm_f_list_go2qg0b_sso7d0d((void *)&t27, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l4 = t27;
                        }
                        {
                            gm_trqfvmjtt4sij t28;
                            gm_f_list_go2qg0b_sso7d0d((void *)&t28, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l5 = t28;
                        }
                        void * t29 = (void *)((uint8_t *)&F.l5);
                        uint32_t t30 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        gm_b0_1 t31 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t29, t30);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l6 = ((uint8_t)0);
                        {
                            for (;;) {
                                void * t32 = (void *)((uint8_t *)&F.l5);
                                gm_t9805qtonbsag t33 = gm_f_pop_570g79n(t32);
                                gm_l13 = t33;
                                uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l13))[4] != 0);
                                if (!t34) {
                                    goto gm_lb6;
                                }
                                uint32_t t35 = GM_LD(uint32_t, ((uint8_t *)&gm_l13));
                                gm_l7 = t35;
                                {
                                    void * t36 = gm_l0;
                                    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 496));
                                    uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t36) + 496) + 8));
                                    uint32_t t39 = gm_l7;
                                    if ((uintptr_t)t39 >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)t39, t38, gm_src5eu5l4a7gv6s, 546, 21);
                                    uint8_t t40 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t37) + (uintptr_t)t39 * 64) + 40)) != 0);
                                    if (t40) {
                                        void * t41 = GM_LD(void *, ((((uint8_t *)t37) + (uintptr_t)t39 * 64) + 40));
                                        gm_l8 = t41;
                                    } else {
                                        goto gm_lb8;
                                    }
                                    gm_trqfvmjtt4sij t42;
                                    gm_f_list_go2qg0b_sso7d0d((void *)&t42, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l9 = t42;
                                    void * t43 = gm_l8;
                                    void * t44 = (void *)((uint8_t *)&F.l9);
                                    gm_b0_1 t45 = gm_f_collect_calls_7s68jhs_sso7d0d((void *)NULL, cx, NULL, t43, t44);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                                    gm_l10 = t46;
                                    gm_l11 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t47 = gm_l11;
                                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            uint8_t t49 = (t47 < t48);
                                            if (!t49) {
                                                goto gm_lb9;
                                            }
                                            {
                                                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                uint64_t t52 = gm_l11;
                                                {
                                                    {
                                                        uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)t50) + (uintptr_t)t52 * 4));
                                                        gm_l12 = t53;
                                                        uint32_t t54 = gm_l12;
                                                        uint32_t t55 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                                                        uint8_t t56 = ((t54 == t55));
                                                        if (t56) {
                                                            gm_l6 = ((uint8_t)1);
                                                        } else {
                                                            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                                                            gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                                                            uint32_t t59 = gm_l12;
                                                            gm_tf5srh4mp4b3i t60 = gm_f_index_of_41b084m(t58, t59);
                                                            gm_l15 = t60;
                                                            {
                                                                {
                                                                    uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                                                                    if (t61) {
                                                                        goto gm_lb15;
                                                                    }
                                                                    gm_l14 = ((uint8_t)1);
                                                                    goto gm_lb14;
                                                                }
gm_lb15:;
                                                                {
                                                                    gm_l14 = ((uint8_t)0);
                                                                    goto gm_lb14;
                                                                }
gm_lb16:;
                                                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 552, 27);
                                                            }
gm_lb14:;
                                                            uint8_t t62 = gm_l14;
                                                            if (t62) {
                                                                void * t63 = (void *)((uint8_t *)&F.l4);
                                                                uint32_t t64 = gm_l12;
                                                                gm_b0_1 t65 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t63, t64);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                void * t66 = (void *)((uint8_t *)&F.l5);
                                                                uint32_t t67 = gm_l12;
                                                                gm_b0_1 t68 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t66, t67);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 549, 13);
                                                }
gm_lb12:;
                                            }
gm_lb11:;
                                            uint64_t t69 = gm_l11;
                                            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                                            gm_l11 = t70;
                                        }
                                    }
gm_lb9:;
                                }
gm_lb8:;
                            }
                        }
gm_lb6:;
                        uint8_t t71 = gm_l6;
                        if (t71) {
                            void * t72 = gm_l0;
                            gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 4));
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 456));
                            uint64_t t76 = GM_LD(uint64_t, ((((uint8_t *)t74) + 456) + 8));
                            uint32_t t77 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                            if ((uintptr_t)t77 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t77, t76, gm_src5eu5l4a7gv6s, 559, 116);
                            gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)t75) + (uintptr_t)t77 * 200));
                            gm_tnpifv20irnph t79;
                            GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t78);
                            gm_b16_8 t80 = gm_f_format_ra91g4n_sso7d0d((void *)NULL, cx, NULL, t79);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&t80));
                            gm_b0_1 t82 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t72, t73, t81);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 540, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t83 = gm_l2;
            uint64_t t84 = (uint64_t)((uint64_t)t83 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t84;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_program_rltsqqp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2) {
    struct gm_fr_check_program_rltsqqp F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* root */
    uint8_t gm_l2; /* tests */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    void * gm_l7; /* e */
    gm_b16_8 gm_l11; /* args */
    uint64_t gm_l12; /* d */
    uint64_t gm_l13; /* d */
    GM_STACK_CHECK(&F, 1107u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l14;
    gm_tf5srh4mp4b3i gm_l15;
    gm_l4 = ((uint64_t)0ULL);
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 280) + 8));
    gm_l3 = t26;
    {
        for (;;) {
            uint64_t t27 = gm_l4;
            uint64_t t28 = gm_l3;
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t30 = gm_l4;
                        gm_l5 = t30;
                        void * t31 = gm_l0;
                        void * t32 = GM_LD(void *, ((uint8_t *)t31));
                        void * t33 = GM_LD(void *, (((uint8_t *)t32) + 280));
                        uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t32) + 280) + 8));
                        uint64_t t35 = gm_l5;
                        if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_src5eu5l4a7gv6s, 8, 14);
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t33) + (uintptr_t)t35 * 168), 168);
                        void * t36 = gm_l0;
                        void * t37 = GM_LD(void *, ((uint8_t *)t36));
                        void * t38 = GM_LD(void *, (((uint8_t *)t37) + 200));
                        uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 200) + 8));
                        uint64_t t40 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
                        if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_src5eu5l4a7gv6s, 9, 12);
                        uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t38) + (uintptr_t)t40 * 192) + 120));
                        if (t41) {
                            goto gm_lb3;
                        }
                        {
                            {
                                {
                                    {
                                        uint8_t t42 = GM_LD(uint8_t, (((((uint8_t *)&F.l6) + 8) + 64) + 0));
                                        uint8_t t43 = (uint8_t)(t42 == ((uint8_t)3ULL));
                                        if (!t43) {
                                            goto gm_lb9;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t44 = GM_LD(uint8_t, (((((uint8_t *)&F.l6) + 8) + 64) + 0));
                                        uint8_t t45 = (uint8_t)(t44 == ((uint8_t)2ULL));
                                        if (!t45) {
                                            goto gm_lb10;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t46 = GM_LD(uint8_t, (((((uint8_t *)&F.l6) + 8) + 64) + 0));
                                uint8_t t47 = (uint8_t)(t46 == ((uint8_t)4ULL));
                                if (!t47) {
                                    goto gm_lb11;
                                }
                                void * t48 = GM_LD(void *, (((((uint8_t *)&F.l6) + 8) + 64) + 8));
                                gm_l7 = t48;
                                memset(&F.l8, 0, sizeof F.l8);
                                {
                                    {
                                        {
                                            void * t49 = gm_l7;
                                            uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t49) + 8) + 0));
                                            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)48ULL));
                                            if (!t51) {
                                                goto gm_lb13;
                                            }
                                            memmove(((uint8_t *)&F.l9), ((((uint8_t *)t49) + 8) + 8), 56);
                                        }
                                        {
                                            gm_tet9guhev5r4u t52 = GM_LD(gm_tet9guhev5r4u, ((uint8_t *)&F.l9));
                                            GM_ST(uint8_t, (uint8_t *)&F.l8 + 57, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l8 + 58, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l8 + 60, 0);
                                            GM_ST(gm_tet9guhev5r4u, ((uint8_t *)&F.l8), t52);
                                            ((uint8_t *)&F.l8)[56] = 1;
                                        }
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                }
gm_lb12:;
                                uint8_t t53 = (uint8_t)((((uint8_t *)&F.l8))[56] != 0);
                                if (t53) {
                                    memmove(((uint8_t *)&F.l10), ((uint8_t *)&F.l8), 56);
                                } else {
                                    goto gm_lb3;
                                }
                                uint8_t t54 = (uint8_t)(((((uint8_t *)&F.l10) + 32))[16] != 0);
                                if (t54) {
                                    gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)&F.l10) + 32));
                                    gm_l11 = t55;
                                } else {
                                    gm_b16_8 t56 = gm_f_empty_slice_fa4sjvq();
                                    gm_l11 = t56;
                                }
                                {
                                    {
                                        gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                        gm_b16_8 t58;
                                        GM_ST(void *, (uint8_t *)&t58, (void *)(gm_snikjq3vkoue5));
                                        GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(13));
                                        uint8_t t59 = (gm_eq0iqiubfm7e(((uint8_t *)&t57), ((uint8_t *)&t58)));
                                        if (!t59) {
                                            goto gm_lb15;
                                        }
                                        void * t60 = gm_l0;
                                        uint64_t t61 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
                                        gm_b16_8 t62 = gm_l11;
                                        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                                        void * t64 = gm_l7;
                                        gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t64) + 80));
                                        void * t66 = gm_f_static_assert_k8dt551((void *)NULL, cx, NULL, t60, t61, t63, t65);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    {
                                        gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                        gm_b16_8 t68;
                                        GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sisvmc7d4huip));
                                        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(13));
                                        uint8_t t69 = (gm_eq0iqiubfm7e(((uint8_t *)&t67), ((uint8_t *)&t68)));
                                        if (!t69) {
                                            goto gm_lb16;
                                        }
                                        void * t70 = gm_l0;
                                        uint64_t t71 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
                                        gm_b16_8 t72 = gm_l11;
                                        gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                                        void * t74 = gm_l7;
                                        gm_tl874t2atnlh3 t75 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t74) + 80));
                                        gm_b0_1 t76 = gm_f_compile_error_qlau792((void *)NULL, cx, NULL, t70, t71, t73, t75);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb16:;
                                    {
                                        void * t77 = gm_l0;
                                        gm_tl874t2atnlh3 t78 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l6) + 8) + 4));
                                        gm_b16_8 t79;
                                        GM_ST(void *, (uint8_t *)&t79, (void *)(gm_sfrcaft0lo33k));
                                        GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(59));
                                        gm_b0_1 t80 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t77, t78, t79);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 17, 17);
                                }
gm_lb14:;
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                void * t81 = gm_l0;
                                gm_tl874t2atnlh3 t82 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l6) + 8) + 4));
                                gm_b16_8 t83;
                                GM_ST(void *, (uint8_t *)&t83, (void *)(gm_smhs805pum0dn));
                                GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(25));
                                gm_b0_1 t84 = gm_f_unsupported_t7lgvp9((void *)NULL, cx, NULL, t81, t82, t83);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb18:;
                            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 10, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 7, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t85 = gm_l4;
            uint64_t t86 = (uint64_t)((uint64_t)t85 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t86;
        }
    }
gm_lb1:;
    void * t87 = gm_l0;
    gm_b0_1 t88 = gm_f_declare_handlers_c3ac89r((void *)NULL, cx, NULL, t87);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t89 = gm_l2;
    if (t89) {
        void * t90 = gm_l0;
        uint64_t t91 = gm_l1;
        gm_b0_1 t92 = gm_f_check_tests_ogqv9b0((void *)NULL, cx, NULL, t90, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t93 = gm_l0;
        void * t94 = GM_LD(void *, ((uint8_t *)t93));
        gm_b16_8 t95 = GM_LD(gm_b16_8, ((((uint8_t *)t94) + 88) + 24));
        gm_b16_8 t96;
        GM_ST(void *, (uint8_t *)&t96, (void *)(gm_soo4rtckloi4d));
        GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(12));
        uint8_t t97 = (gm_eq0iqiubfm7e(((uint8_t *)&t95), ((uint8_t *)&t96)));
        if (t97) {
            {
                {
                    void * t98 = gm_l0;
                    void * t99 = GM_LD(void *, ((uint8_t *)t98));
                    uint64_t t100 = gm_l1;
                    gm_b16_8 t101;
                    GM_ST(void *, (uint8_t *)&t101, (void *)(gm_sog4rksrmsqd2));
                    GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(4));
                    gm_tf5srh4mp4b3i t102 = gm_f_lookup_59juqoo(t99, t100, t101);
                    gm_l14 = t102;
                    uint8_t t103 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
                    if (!t103) {
                        goto gm_lb20;
                    }
                    uint64_t t104 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                    gm_l12 = t104;
                    void * t105 = gm_l0;
                    void * t106 = gm_l0;
                    void * t107 = GM_LD(void *, ((uint8_t *)t106));
                    void * t108 = GM_LD(void *, (((uint8_t *)t107) + 240));
                    uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t107) + 240) + 8));
                    uint64_t t110 = gm_l12;
                    if ((uintptr_t)t110 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t110, t109, gm_src5eu5l4a7gv6s, 33, 21);
                    gm_tl874t2atnlh3 t111 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t108) + (uintptr_t)t110 * 216) + 16));
                    gm_b16_8 t112;
                    GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sq7c24l9r5rti));
                    GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(117));
                    gm_b0_1 t113 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t105, t111, t112);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb19;
                }
gm_lb20:;
            }
gm_lb19:;
        } else {
            {
                {
                    void * t114 = gm_l0;
                    void * t115 = GM_LD(void *, ((uint8_t *)t114));
                    uint64_t t116 = gm_l1;
                    gm_b16_8 t117;
                    GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sog4rksrmsqd2));
                    GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(4));
                    gm_tf5srh4mp4b3i t118 = gm_f_lookup_59juqoo(t115, t116, t117);
                    gm_l15 = t118;
                    uint8_t t119 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                    if (!t119) {
                        goto gm_lb22;
                    }
                    uint64_t t120 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                    gm_l13 = t120;
                    void * t121 = gm_l0;
                    uint64_t t122 = gm_l13;
                    gm_b0_1 t123 = gm_f_find_main_ob90gra((void *)NULL, cx, NULL, t121, t122);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb21;
                }
gm_lb22:;
                void * t124 = gm_l0;
                gm_tl874t2atnlh3 t125 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                gm_b16_8 t126;
                GM_ST(void *, (uint8_t *)&t126, (void *)(gm_srar03v1ldkqi));
                GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(48));
                gm_b0_1 t127 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t124, t125, t126);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb21:;
        }
    }
    void * t128 = gm_l0;
    gm_b0_1 t129 = gm_f_check_consts_fsj0q4a((void *)NULL, cx, NULL, t128);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t130 = gm_l0;
    gm_b0_1 t131 = gm_f_check_bodies_qrmq5ll((void *)NULL, cx, NULL, t130);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t132 = gm_l0;
    gm_b0_1 t133 = gm_f_check_handler_clauses_n3lq2s1((void *)NULL, cx, NULL, t132);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t134 = gm_l0;
    gm_b0_1 t135 = gm_f_check_bodies_qrmq5ll((void *)NULL, cx, NULL, t134);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t136 = gm_l0;
    gm_b0_1 t137 = gm_f_check_declared_defaults_m12p6ao((void *)NULL, cx, NULL, t136);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t138 = gm_l0;
    gm_b0_1 t139 = gm_f_check_bodies_qrmq5ll((void *)NULL, cx, NULL, t138);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t140 = gm_l0;
    gm_b0_1 t141 = gm_f_check_decl_breaks_pk9cnmn((void *)NULL, cx, NULL, t140);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t142 = gm_l0;
    gm_b0_1 t143 = gm_f_monomorphize_21k6pku((void *)NULL, cx, NULL, t142);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t144 = gm_l0;
    gm_b0_1 t145 = gm_f_check_inline_n7kskmb((void *)NULL, cx, NULL, t144);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t146 = gm_l0;
    gm_b0_1 t147 = gm_f_check_escapes_brb2os4((void *)NULL, cx, NULL, t146);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t148 = gm_l0;
    gm_b0_1 t149 = gm_f_check_dangling_addresses_9hre1eh((void *)NULL, cx, NULL, t148);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t150 = gm_l0;
    gm_b0_1 t151 = gm_f_check_dead_values_26sda9g((void *)NULL, cx, NULL, t150);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t152 = gm_l0;
    gm_b0_1 t153 = gm_f_check_continuations_ukkdj9c((void *)NULL, cx, NULL, t152);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t154 = gm_l0;
    void * t155 = GM_LD(void *, ((uint8_t *)t154));
    gm_b0_1 t156 = gm_f_report_native_uses_bp1o3c3((void *)NULL, cx, NULL, t155);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_program_rltsqqp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2) {
    struct gm_fr_check_program_rltsqqp F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* root */
    uint8_t gm_l2; /* tests */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    void * gm_l7; /* e */
    gm_b16_8 gm_l11; /* args */
    uint64_t gm_l12; /* d */
    uint64_t gm_l13; /* d */
    GM_STACK_CHECK(&F, 1107u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l14;
    gm_tf5srh4mp4b3i gm_l15;
    gm_l4 = ((uint64_t)0ULL);
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 280) + 8));
    gm_l3 = t26;
    {
        for (;;) {
            uint64_t t27 = gm_l4;
            uint64_t t28 = gm_l3;
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t30 = gm_l4;
                        gm_l5 = t30;
                        void * t31 = gm_l0;
                        void * t32 = GM_LD(void *, ((uint8_t *)t31));
                        void * t33 = GM_LD(void *, (((uint8_t *)t32) + 280));
                        uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t32) + 280) + 8));
                        uint64_t t35 = gm_l5;
                        if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_src5eu5l4a7gv6s, 8, 14);
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t33) + (uintptr_t)t35 * 168), 168);
                        void * t36 = gm_l0;
                        void * t37 = GM_LD(void *, ((uint8_t *)t36));
                        void * t38 = GM_LD(void *, (((uint8_t *)t37) + 200));
                        uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 200) + 8));
                        uint64_t t40 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
                        if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_src5eu5l4a7gv6s, 9, 12);
                        uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t38) + (uintptr_t)t40 * 192) + 120));
                        if (t41) {
                            goto gm_lb3;
                        }
                        {
                            {
                                {
                                    {
                                        uint8_t t42 = GM_LD(uint8_t, (((((uint8_t *)&F.l6) + 8) + 64) + 0));
                                        uint8_t t43 = (uint8_t)(t42 == ((uint8_t)3ULL));
                                        if (!t43) {
                                            goto gm_lb9;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t44 = GM_LD(uint8_t, (((((uint8_t *)&F.l6) + 8) + 64) + 0));
                                        uint8_t t45 = (uint8_t)(t44 == ((uint8_t)2ULL));
                                        if (!t45) {
                                            goto gm_lb10;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t46 = GM_LD(uint8_t, (((((uint8_t *)&F.l6) + 8) + 64) + 0));
                                uint8_t t47 = (uint8_t)(t46 == ((uint8_t)4ULL));
                                if (!t47) {
                                    goto gm_lb11;
                                }
                                void * t48 = GM_LD(void *, (((((uint8_t *)&F.l6) + 8) + 64) + 8));
                                gm_l7 = t48;
                                memset(&F.l8, 0, sizeof F.l8);
                                {
                                    {
                                        {
                                            void * t49 = gm_l7;
                                            uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t49) + 8) + 0));
                                            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)48ULL));
                                            if (!t51) {
                                                goto gm_lb13;
                                            }
                                            memmove(((uint8_t *)&F.l9), ((((uint8_t *)t49) + 8) + 8), 56);
                                        }
                                        {
                                            gm_tet9guhev5r4u t52 = GM_LD(gm_tet9guhev5r4u, ((uint8_t *)&F.l9));
                                            GM_ST(uint8_t, (uint8_t *)&F.l8 + 57, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l8 + 58, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l8 + 60, 0);
                                            GM_ST(gm_tet9guhev5r4u, ((uint8_t *)&F.l8), t52);
                                            ((uint8_t *)&F.l8)[56] = 1;
                                        }
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                }
gm_lb12:;
                                uint8_t t53 = (uint8_t)((((uint8_t *)&F.l8))[56] != 0);
                                if (t53) {
                                    memmove(((uint8_t *)&F.l10), ((uint8_t *)&F.l8), 56);
                                } else {
                                    goto gm_lb3;
                                }
                                uint8_t t54 = (uint8_t)(((((uint8_t *)&F.l10) + 32))[16] != 0);
                                if (t54) {
                                    gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)&F.l10) + 32));
                                    gm_l11 = t55;
                                } else {
                                    gm_b16_8 t56 = gm_f_empty_slice_fa4sjvq();
                                    gm_l11 = t56;
                                }
                                {
                                    {
                                        gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                        gm_b16_8 t58;
                                        GM_ST(void *, (uint8_t *)&t58, (void *)(gm_snikjq3vkoue5));
                                        GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(13));
                                        uint8_t t59 = (gm_eq0iqiubfm7e(((uint8_t *)&t57), ((uint8_t *)&t58)));
                                        if (!t59) {
                                            goto gm_lb15;
                                        }
                                        void * t60 = gm_l0;
                                        uint64_t t61 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
                                        gm_b16_8 t62 = gm_l11;
                                        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                                        void * t64 = gm_l7;
                                        gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t64) + 80));
                                        void * t66 = gm_f_static_assert_k8dt551_sso7d0d((void *)NULL, cx, NULL, t60, t61, t63, t65);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    {
                                        gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                        gm_b16_8 t68;
                                        GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sisvmc7d4huip));
                                        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(13));
                                        uint8_t t69 = (gm_eq0iqiubfm7e(((uint8_t *)&t67), ((uint8_t *)&t68)));
                                        if (!t69) {
                                            goto gm_lb16;
                                        }
                                        void * t70 = gm_l0;
                                        uint64_t t71 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
                                        gm_b16_8 t72 = gm_l11;
                                        gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                                        void * t74 = gm_l7;
                                        gm_tl874t2atnlh3 t75 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t74) + 80));
                                        gm_b0_1 t76 = gm_f_compile_error_qlau792_sso7d0d((void *)NULL, cx, NULL, t70, t71, t73, t75);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb16:;
                                    {
                                        void * t77 = gm_l0;
                                        gm_tl874t2atnlh3 t78 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l6) + 8) + 4));
                                        gm_b16_8 t79;
                                        GM_ST(void *, (uint8_t *)&t79, (void *)(gm_sfrcaft0lo33k));
                                        GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(59));
                                        gm_b0_1 t80 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t77, t78, t79);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 17, 17);
                                }
gm_lb14:;
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                void * t81 = gm_l0;
                                gm_tl874t2atnlh3 t82 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l6) + 8) + 4));
                                gm_b16_8 t83;
                                GM_ST(void *, (uint8_t *)&t83, (void *)(gm_smhs805pum0dn));
                                GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(25));
                                gm_b0_1 t84 = gm_f_unsupported_t7lgvp9_sso7d0d((void *)NULL, cx, NULL, t81, t82, t83);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb18:;
                            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 10, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 7, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t85 = gm_l4;
            uint64_t t86 = (uint64_t)((uint64_t)t85 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t86;
        }
    }
gm_lb1:;
    void * t87 = gm_l0;
    gm_b0_1 t88 = gm_f_declare_handlers_c3ac89r_sso7d0d((void *)NULL, cx, NULL, t87);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t89 = gm_l2;
    if (t89) {
        void * t90 = gm_l0;
        uint64_t t91 = gm_l1;
        gm_b0_1 t92 = gm_f_check_tests_ogqv9b0_sso7d0d((void *)NULL, cx, NULL, t90, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t93 = gm_l0;
        void * t94 = GM_LD(void *, ((uint8_t *)t93));
        gm_b16_8 t95 = GM_LD(gm_b16_8, ((((uint8_t *)t94) + 88) + 24));
        gm_b16_8 t96;
        GM_ST(void *, (uint8_t *)&t96, (void *)(gm_soo4rtckloi4d));
        GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(12));
        uint8_t t97 = (gm_eq0iqiubfm7e(((uint8_t *)&t95), ((uint8_t *)&t96)));
        if (t97) {
            {
                {
                    void * t98 = gm_l0;
                    void * t99 = GM_LD(void *, ((uint8_t *)t98));
                    uint64_t t100 = gm_l1;
                    gm_b16_8 t101;
                    GM_ST(void *, (uint8_t *)&t101, (void *)(gm_sog4rksrmsqd2));
                    GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(4));
                    gm_tf5srh4mp4b3i t102 = gm_f_lookup_59juqoo(t99, t100, t101);
                    gm_l14 = t102;
                    uint8_t t103 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
                    if (!t103) {
                        goto gm_lb20;
                    }
                    uint64_t t104 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                    gm_l12 = t104;
                    void * t105 = gm_l0;
                    void * t106 = gm_l0;
                    void * t107 = GM_LD(void *, ((uint8_t *)t106));
                    void * t108 = GM_LD(void *, (((uint8_t *)t107) + 240));
                    uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t107) + 240) + 8));
                    uint64_t t110 = gm_l12;
                    if ((uintptr_t)t110 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t110, t109, gm_src5eu5l4a7gv6s, 33, 21);
                    gm_tl874t2atnlh3 t111 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t108) + (uintptr_t)t110 * 216) + 16));
                    gm_b16_8 t112;
                    GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sq7c24l9r5rti));
                    GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(117));
                    gm_b0_1 t113 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t105, t111, t112);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb19;
                }
gm_lb20:;
            }
gm_lb19:;
        } else {
            {
                {
                    void * t114 = gm_l0;
                    void * t115 = GM_LD(void *, ((uint8_t *)t114));
                    uint64_t t116 = gm_l1;
                    gm_b16_8 t117;
                    GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sog4rksrmsqd2));
                    GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(4));
                    gm_tf5srh4mp4b3i t118 = gm_f_lookup_59juqoo(t115, t116, t117);
                    gm_l15 = t118;
                    uint8_t t119 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                    if (!t119) {
                        goto gm_lb22;
                    }
                    uint64_t t120 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                    gm_l13 = t120;
                    void * t121 = gm_l0;
                    uint64_t t122 = gm_l13;
                    gm_b0_1 t123 = gm_f_find_main_ob90gra_sso7d0d((void *)NULL, cx, NULL, t121, t122);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb21;
                }
gm_lb22:;
                void * t124 = gm_l0;
                gm_tl874t2atnlh3 t125 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                gm_b16_8 t126;
                GM_ST(void *, (uint8_t *)&t126, (void *)(gm_srar03v1ldkqi));
                GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(48));
                gm_b0_1 t127 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t124, t125, t126);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb21:;
        }
    }
    void * t128 = gm_l0;
    gm_b0_1 t129 = gm_f_check_consts_fsj0q4a_sso7d0d((void *)NULL, cx, NULL, t128);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t130 = gm_l0;
    gm_b0_1 t131 = gm_f_check_bodies_qrmq5ll_sso7d0d((void *)NULL, cx, NULL, t130);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t132 = gm_l0;
    gm_b0_1 t133 = gm_f_check_handler_clauses_n3lq2s1_sso7d0d((void *)NULL, cx, NULL, t132);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t134 = gm_l0;
    gm_b0_1 t135 = gm_f_check_bodies_qrmq5ll_sso7d0d((void *)NULL, cx, NULL, t134);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t136 = gm_l0;
    gm_b0_1 t137 = gm_f_check_declared_defaults_m12p6ao_sso7d0d((void *)NULL, cx, NULL, t136);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t138 = gm_l0;
    gm_b0_1 t139 = gm_f_check_bodies_qrmq5ll_sso7d0d((void *)NULL, cx, NULL, t138);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t140 = gm_l0;
    gm_b0_1 t141 = gm_f_check_decl_breaks_pk9cnmn_sso7d0d((void *)NULL, cx, NULL, t140);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t142 = gm_l0;
    gm_b0_1 t143 = gm_f_monomorphize_21k6pku_sso7d0d((void *)NULL, cx, NULL, t142);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t144 = gm_l0;
    gm_b0_1 t145 = gm_f_check_inline_n7kskmb_sso7d0d((void *)NULL, cx, NULL, t144);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t146 = gm_l0;
    gm_b0_1 t147 = gm_f_check_escapes_brb2os4_sso7d0d((void *)NULL, cx, NULL, t146);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t148 = gm_l0;
    gm_b0_1 t149 = gm_f_check_dangling_addresses_9hre1eh_sso7d0d((void *)NULL, cx, NULL, t148);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t150 = gm_l0;
    gm_b0_1 t151 = gm_f_check_dead_values_26sda9g_sso7d0d((void *)NULL, cx, NULL, t150);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t152 = gm_l0;
    gm_b0_1 t153 = gm_f_check_continuations_ukkdj9c_sso7d0d((void *)NULL, cx, NULL, t152);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t154 = gm_l0;
    void * t155 = GM_LD(void *, ((uint8_t *)t154));
    gm_b0_1 t156 = gm_f_report_native_uses_bp1o3c3_sso7d0d((void *)NULL, cx, NULL, t155);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_collect_calls_7s68jhs(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_collect_calls_7s68jhs F;
    void * gm_l0; /* e */
    uint32_t gm_l2; /* c */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)35ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint8_t t7 = GM_LD(uint8_t, (((((uint8_t *)t4) + 8) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, (((((uint8_t *)t4) + 8) + 8) + 8));
            gm_l2 = t9;
            void * t10 = F.l1;
            uint32_t t11 = gm_l2;
            gm_b0_1 t12 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t13 = gm_l0;
    gm_closure t14 = ((gm_closure){(void *)gm_f_fn_1e9rruf, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t13, t14);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_collect_calls_7s68jhs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_collect_calls_7s68jhs F;
    void * gm_l0; /* e */
    uint32_t gm_l2; /* c */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)35ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint8_t t7 = GM_LD(uint8_t, (((((uint8_t *)t4) + 8) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, (((((uint8_t *)t4) + 8) + 8) + 8));
            gm_l2 = t9;
            void * t10 = F.l1;
            uint32_t t11 = gm_l2;
            gm_b0_1 t12 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t13 = gm_l0;
    gm_closure t14 = ((gm_closure){(void *)gm_f_fn_1e9rruf, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t13, t14);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_find_main_ob90gra(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_find_main_ob90gra F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* id */
    gm_tl874t2atnlh3 gm_l2; /* span */
    uint32_t gm_l3; /* f */
    uint8_t gm_l5; /* ret_ok */
    gm_t88rcucg1b7uk gm_l6; /* ok */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tiilmfd16v3fc gm_l9; /* e */
    GM_STACK_CHECK(&F, 822u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t6c63nqn0p47o gm_l10;
    uint8_t gm_l11;
    gm_tlehlk3mrhb8h gm_l12;
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 240));
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 240) + 8));
    uint64_t t17 = gm_l1;
    if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_src5eu5l4a7gv6s, 571, 13);
    gm_tl874t2atnlh3 t18 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t15) + (uintptr_t)t17 * 216) + 16));
    gm_l2 = t18;
    void * t19 = gm_l0;
    uint64_t t20 = gm_l1;
    gm_f_resolve_decl_pus042v((void *)&gm_l10, (void *)NULL, cx, NULL, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)6ULL));
            if (!t22) {
                goto gm_lb2;
            }
            uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 8));
            gm_l3 = t23;
            void * t24 = gm_l0;
            void * t25 = GM_LD(void *, (((uint8_t *)t24) + 456));
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 456) + 8));
            uint32_t t27 = gm_l3;
            if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_src5eu5l4a7gv6s, 574, 20);
            memmove(((uint8_t *)&F.l4), (((uint8_t *)t25) + (uintptr_t)t27 * 200), 200);
            uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)&F.l4) + 40) + 8));
            uint8_t t29 = (t28 > ((uint64_t)0ULL));
            if (t29) {
                void * t30 = gm_l0;
                gm_tl874t2atnlh3 t31 = gm_l2;
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_sl85qrve5cdud));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(30));
                gm_b0_1 t33 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t30, t31, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t34 = gm_l0;
            void * t35 = (void *)(((uint8_t *)t34) + 8);
            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
            uint8_t t37 = gm_f_is_unit_n83ttnb(t35, GM_CONV(gm_csguankko4lmhd, t36));
            if (t37) {
                gm_l11 = ((uint8_t)1);
            } else {
                gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
                void * t39 = gm_l0;
                void * t40 = (void *)(((uint8_t *)t39) + 8);
                gm_t88rcucg1b7uk t41 = gm_f_u8_ty_afkvj25((void *)NULL, cx, NULL, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t42 = (gm_eq9m6mvtmgde(((uint8_t *)&t38), ((uint8_t *)&t41)));
                gm_l11 = t42;
            }
            uint8_t t43 = gm_l11;
            gm_l5 = t43;
            {
                {
                    void * t44 = gm_l0;
                    void * t45 = (void *)(((uint8_t *)t44) + 8);
                    gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
                    gm_f_kind_jcnt4hm((void *)&gm_l12, t45, GM_CONV(gm_csguankko4lmhd, t46));
                    uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)14ULL));
                    if (!t48) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l12) + 8) + 4));
                    gm_l6 = t49;
                    void * t50 = gm_l0;
                    void * t51 = (void *)(((uint8_t *)t50) + 8);
                    gm_t88rcucg1b7uk t52 = gm_l6;
                    uint8_t t53 = gm_f_is_unit_n83ttnb(t51, GM_CONV(gm_csguankko4lmhd, t52));
                    if (!t53) {
                        goto gm_lb4;
                    }
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            uint8_t t54 = gm_l5;
            uint8_t t55 = (uint8_t)!t54;
            if (t55) {
                void * t56 = gm_l0;
                gm_tl874t2atnlh3 t57 = gm_l2;
                void * t58 = gm_l0;
                gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
                gm_b16_8 t60 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t58, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t61;
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t60);
                gm_b16_8 t62 = gm_f_format_l251doo((void *)NULL, cx, NULL, t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                gm_b0_1 t64 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t56, t57, t63);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 64));
            gm_l7 = t65;
            gm_l8 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t66 = gm_l8;
                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint8_t t68 = (t66 < t67);
                    if (!t68) {
                        goto gm_lb5;
                    }
                    {
                        void * t69 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t71 = gm_l8;
                        {
                            {
                                memmove(((uint8_t *)&gm_l9), (((uint8_t *)t69) + (uintptr_t)t71 * 24), 24);
                                void * t72 = gm_l0;
                                uint32_t t73 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                uint8_t t74 = gm_f_is_ambient_m41pl1e(t72, t73);
                                uint8_t t75 = (uint8_t)!t74;
                                if (t75) {
                                    void * t76 = gm_l0;
                                    gm_tl874t2atnlh3 t77 = gm_l2;
                                    void * t78 = gm_l0;
                                    void * t79 = (void *)(((uint8_t *)t78) + 8);
                                    uint32_t t80 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                    gm_b16_8 t81 = gm_f_effect_name_prpp0ip(t79, t80);
                                    gm_tnpifv20irnph t82;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t82 + 0), t81);
                                    gm_b16_8 t83 = gm_f_format_jhm2032((void *)NULL, cx, NULL, t82);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
                                    gm_b0_1 t85 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t76, t77, t84);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 579, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t86 = gm_l8;
                    uint64_t t87 = (uint64_t)((uint64_t)t86 + (uint64_t)((uint64_t)1ULL));
                    gm_l8 = t87;
                }
            }
gm_lb5:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)12ULL));
            if (!t89) {
                goto gm_lb10;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            void * t90 = gm_l0;
            gm_tl874t2atnlh3 t91 = gm_l2;
            gm_b16_8 t92;
            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s6d960pgtv3l9));
            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(25));
            gm_b0_1 t93 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t90, t91, t92);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 572, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_find_main_ob90gra_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_find_main_ob90gra F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* id */
    gm_tl874t2atnlh3 gm_l2; /* span */
    uint32_t gm_l3; /* f */
    uint8_t gm_l5; /* ret_ok */
    gm_t88rcucg1b7uk gm_l6; /* ok */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tiilmfd16v3fc gm_l9; /* e */
    GM_STACK_CHECK(&F, 822u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t6c63nqn0p47o gm_l10;
    uint8_t gm_l11;
    gm_tlehlk3mrhb8h gm_l12;
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 240));
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 240) + 8));
    uint64_t t17 = gm_l1;
    if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_src5eu5l4a7gv6s, 571, 13);
    gm_tl874t2atnlh3 t18 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t15) + (uintptr_t)t17 * 216) + 16));
    gm_l2 = t18;
    void * t19 = gm_l0;
    uint64_t t20 = gm_l1;
    gm_f_resolve_decl_pus042v_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)6ULL));
            if (!t22) {
                goto gm_lb2;
            }
            uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 8));
            gm_l3 = t23;
            void * t24 = gm_l0;
            void * t25 = GM_LD(void *, (((uint8_t *)t24) + 456));
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 456) + 8));
            uint32_t t27 = gm_l3;
            if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_src5eu5l4a7gv6s, 574, 20);
            memmove(((uint8_t *)&F.l4), (((uint8_t *)t25) + (uintptr_t)t27 * 200), 200);
            uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)&F.l4) + 40) + 8));
            uint8_t t29 = (t28 > ((uint64_t)0ULL));
            if (t29) {
                void * t30 = gm_l0;
                gm_tl874t2atnlh3 t31 = gm_l2;
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_sl85qrve5cdud));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(30));
                gm_b0_1 t33 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t30, t31, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t34 = gm_l0;
            void * t35 = (void *)(((uint8_t *)t34) + 8);
            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
            uint8_t t37 = gm_f_is_unit_n83ttnb(t35, GM_CONV(gm_csguankko4lmhd, t36));
            if (t37) {
                gm_l11 = ((uint8_t)1);
            } else {
                gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
                void * t39 = gm_l0;
                void * t40 = (void *)(((uint8_t *)t39) + 8);
                gm_t88rcucg1b7uk t41 = gm_f_u8_ty_afkvj25_sso7d0d((void *)NULL, cx, NULL, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t42 = (gm_eq9m6mvtmgde(((uint8_t *)&t38), ((uint8_t *)&t41)));
                gm_l11 = t42;
            }
            uint8_t t43 = gm_l11;
            gm_l5 = t43;
            {
                {
                    void * t44 = gm_l0;
                    void * t45 = (void *)(((uint8_t *)t44) + 8);
                    gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
                    gm_f_kind_jcnt4hm((void *)&gm_l12, t45, GM_CONV(gm_csguankko4lmhd, t46));
                    uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)14ULL));
                    if (!t48) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l12) + 8) + 4));
                    gm_l6 = t49;
                    void * t50 = gm_l0;
                    void * t51 = (void *)(((uint8_t *)t50) + 8);
                    gm_t88rcucg1b7uk t52 = gm_l6;
                    uint8_t t53 = gm_f_is_unit_n83ttnb(t51, GM_CONV(gm_csguankko4lmhd, t52));
                    if (!t53) {
                        goto gm_lb4;
                    }
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            uint8_t t54 = gm_l5;
            uint8_t t55 = (uint8_t)!t54;
            if (t55) {
                void * t56 = gm_l0;
                gm_tl874t2atnlh3 t57 = gm_l2;
                void * t58 = gm_l0;
                gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
                gm_b16_8 t60 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t58, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t61;
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t60);
                gm_b16_8 t62 = gm_f_format_l251doo_sso7d0d((void *)NULL, cx, NULL, t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                gm_b0_1 t64 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t56, t57, t63);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 64));
            gm_l7 = t65;
            gm_l8 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t66 = gm_l8;
                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint8_t t68 = (t66 < t67);
                    if (!t68) {
                        goto gm_lb5;
                    }
                    {
                        void * t69 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t71 = gm_l8;
                        {
                            {
                                memmove(((uint8_t *)&gm_l9), (((uint8_t *)t69) + (uintptr_t)t71 * 24), 24);
                                void * t72 = gm_l0;
                                uint32_t t73 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                uint8_t t74 = gm_f_is_ambient_m41pl1e(t72, t73);
                                uint8_t t75 = (uint8_t)!t74;
                                if (t75) {
                                    void * t76 = gm_l0;
                                    gm_tl874t2atnlh3 t77 = gm_l2;
                                    void * t78 = gm_l0;
                                    void * t79 = (void *)(((uint8_t *)t78) + 8);
                                    uint32_t t80 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                    gm_b16_8 t81 = gm_f_effect_name_prpp0ip(t79, t80);
                                    gm_tnpifv20irnph t82;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t82 + 0), t81);
                                    gm_b16_8 t83 = gm_f_format_jhm2032_sso7d0d((void *)NULL, cx, NULL, t82);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
                                    gm_b0_1 t85 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t76, t77, t84);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 579, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t86 = gm_l8;
                    uint64_t t87 = (uint64_t)((uint64_t)t86 + (uint64_t)((uint64_t)1ULL));
                    gm_l8 = t87;
                }
            }
gm_lb5:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)12ULL));
            if (!t89) {
                goto gm_lb10;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            void * t90 = gm_l0;
            gm_tl874t2atnlh3 t91 = gm_l2;
            gm_b16_8 t92;
            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s6d960pgtv3l9));
            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(25));
            gm_b0_1 t93 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t90, t91, t92);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 572, 5);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_find_pair_ddtpbq9(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_pair_ddtpbq9 F;
    void * gm_l0; /* l */
    uint32_t gm_l1; /* from */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tcc1rq4n1avb2 gm_l4; /* p */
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
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 134, 5);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_1e9rruf(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_emcf3vn(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_o05n5oo(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void * gm_f_key_aggregate_qtgp1pm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_key_aggregate_qtgp1pm F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* fields */
    gm_b16_8 gm_l3; /* bytes */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l5; /* offs */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    gm_t88rcucg1b7uk gm_l10; /* f */
    uint64_t gm_l11; /* start */
    uint64_t gm_l12; /* end */
    void * gm_l13; /* x */
    GM_STACK_CHECK(&F, 751u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tbccvikg6b96e gm_l14;
    gm_tlcm4lvu3g1a8 gm_l15;
    gm_tbccvikg6b96e gm_l16;
    void * gm_l17;
    {
        void * t7 = gm_l0;
        gm_t88rcucg1b7uk t8 = gm_l1;
        gm_f_layout_a5ovnrm((void *)&gm_l14, (void *)NULL, cx, NULL, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 16));
    gm_l5 = t9;
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_vp1djv1_2((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t10;
    }
    gm_b16_8 t11 = gm_l2;
    gm_l7 = t11;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l8;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                uint64_t t15 = gm_l8;
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t18 = gm_l8;
                gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
                gm_tlcm4lvu3g1a8 t20;
                GM_ST(uint32_t, (uint8_t *)&t20 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t20 + 0), t15);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t20 + 8), t19);
                gm_l15 = t20;
                {
                    {
                        uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                        gm_l9 = t21;
                        gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l15) + 8));
                        gm_l10 = t22;
                        void * t23 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t25 = gm_l9;
                        if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_src5eu5l4a7gv6s, 215, 18);
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t23) + (uintptr_t)t25 * 8));
                        uint64_t t27 = (uint64_t)t26;
                        gm_l11 = t27;
                        {
                            uint64_t t28 = gm_l11;
                            void * t29 = gm_l0;
                            gm_t88rcucg1b7uk t30 = gm_l10;
                            gm_f_layout_a5ovnrm((void *)&gm_l16, (void *)NULL, cx, NULL, t29, t30);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t31 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                            uint64_t t32 = (uint64_t)t31;
                            uint64_t r33; bool o34 = __builtin_add_overflow(t28, t32, &r33);
                            if (o34) gm_trap("integer overflow in `+`", gm_src5eu5l4a7gv6s, 216, 16);
                            uint64_t t35 = r33;
                            gm_l12 = t35;
                        }
                        uint64_t t36 = gm_l12;
                        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t38 = (t36 > t37);
                        if (t38) {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
                        void * t39 = gm_l0;
                        gm_t88rcucg1b7uk t40 = gm_l10;
                        void * t41 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t43 = gm_l11;
                        uint64_t t44 = gm_l12;
                        uint64_t t45 = (uintptr_t)t43;
                        uint64_t t46 = (uintptr_t)t44;
                        if (t45 > t46 || t46 > (uintptr_t)t42) gm_trap_slice(t45, t46, t42, gm_src5eu5l4a7gv6s, 218, 29);
                        uint64_t t47 = ((uintptr_t)t44) - (uintptr_t)t43;
                        gm_b16_8 t48;
                        GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t41 + (uintptr_t)t43 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
                        gm_tl874t2atnlh3 t49 = gm_l4;
                        void * t50 = gm_f_key_expr_c16s87l((void *)NULL, cx, NULL, t39, t40, t48, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t50;
                        uint8_t t51 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l17)) != 0);
                        if (t51) {
                            void * t52 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            gm_l13 = t52;
                        } else {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
                        {
                            void * t53 = (void *)((uint8_t *)&F.l6);
                            void * t54 = gm_l13;
                            gm_b0_1 t55 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t53, &(*(gm_tu9od693vb52r *)((uint8_t *)t54)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 214, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t56 = gm_l8;
            uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t57;
        }
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t58 = gm_l1;
        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_tl874t2atnlh3 t60 = gm_l4;
        gm_t2utdmquh0c0o t61;
        memset(&t61, 0, sizeof t61);
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)36ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 8), t59);
        void * t62 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t58, &t61, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t62;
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
inline __attribute__((aligned(4))) void * gm_f_key_aggregate_qtgp1pm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_key_aggregate_qtgp1pm F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* fields */
    gm_b16_8 gm_l3; /* bytes */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l5; /* offs */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    gm_t88rcucg1b7uk gm_l10; /* f */
    uint64_t gm_l11; /* start */
    uint64_t gm_l12; /* end */
    void * gm_l13; /* x */
    GM_STACK_CHECK(&F, 751u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tbccvikg6b96e gm_l14;
    gm_tlcm4lvu3g1a8 gm_l15;
    gm_tbccvikg6b96e gm_l16;
    void * gm_l17;
    {
        void * t7 = gm_l0;
        gm_t88rcucg1b7uk t8 = gm_l1;
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 16));
    gm_l5 = t9;
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t10;
    }
    gm_b16_8 t11 = gm_l2;
    gm_l7 = t11;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l8;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                uint64_t t15 = gm_l8;
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t18 = gm_l8;
                gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
                gm_tlcm4lvu3g1a8 t20;
                GM_ST(uint32_t, (uint8_t *)&t20 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t20 + 0), t15);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t20 + 8), t19);
                gm_l15 = t20;
                {
                    {
                        uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                        gm_l9 = t21;
                        gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l15) + 8));
                        gm_l10 = t22;
                        void * t23 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t25 = gm_l9;
                        if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_src5eu5l4a7gv6s, 215, 18);
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t23) + (uintptr_t)t25 * 8));
                        uint64_t t27 = (uint64_t)t26;
                        gm_l11 = t27;
                        {
                            uint64_t t28 = gm_l11;
                            void * t29 = gm_l0;
                            gm_t88rcucg1b7uk t30 = gm_l10;
                            gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t29, t30);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t31 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                            uint64_t t32 = (uint64_t)t31;
                            uint64_t r33; bool o34 = __builtin_add_overflow(t28, t32, &r33);
                            if (o34) gm_trap("integer overflow in `+`", gm_src5eu5l4a7gv6s, 216, 16);
                            uint64_t t35 = r33;
                            gm_l12 = t35;
                        }
                        uint64_t t36 = gm_l12;
                        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t38 = (t36 > t37);
                        if (t38) {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
                        void * t39 = gm_l0;
                        gm_t88rcucg1b7uk t40 = gm_l10;
                        void * t41 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t43 = gm_l11;
                        uint64_t t44 = gm_l12;
                        uint64_t t45 = (uintptr_t)t43;
                        uint64_t t46 = (uintptr_t)t44;
                        if (t45 > t46 || t46 > (uintptr_t)t42) gm_trap_slice(t45, t46, t42, gm_src5eu5l4a7gv6s, 218, 29);
                        uint64_t t47 = ((uintptr_t)t44) - (uintptr_t)t43;
                        gm_b16_8 t48;
                        GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t41 + (uintptr_t)t43 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
                        gm_tl874t2atnlh3 t49 = gm_l4;
                        void * t50 = gm_f_key_expr_c16s87l_sso7d0d((void *)NULL, cx, NULL, t39, t40, t48, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t50;
                        uint8_t t51 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l17)) != 0);
                        if (t51) {
                            void * t52 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            gm_l13 = t52;
                        } else {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
                        {
                            void * t53 = (void *)((uint8_t *)&F.l6);
                            void * t54 = gm_l13;
                            gm_b0_1 t55 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t53, &(*(gm_tu9od693vb52r *)((uint8_t *)t54)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 214, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t56 = gm_l8;
            uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t57;
        }
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t58 = gm_l1;
        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_tl874t2atnlh3 t60 = gm_l4;
        gm_t2utdmquh0c0o t61;
        memset(&t61, 0, sizeof t61);
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)36ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 8), t59);
        void * t62 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t58, &t61, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t62;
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
__attribute__((aligned(4))) void * gm_f_key_expr_c16s87l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_key_expr_c16s87l F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* bytes */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    uint16_t gm_l6; /* bits */
    uint64_t gm_l7; /* raw */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint8_t gm_l11; /* c */
    double gm_l12; /* x */
    uint64_t gm_l13; /* n */
    gm_t88rcucg1b7uk gm_l14; /* elem */
    uint64_t gm_l15; /* size */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    void * gm_l20; /* x */
    gm_b16_8 gm_l21; /* fields */
    gm_tep2drsl9408b gm_l22; /* vs */
    uint64_t gm_l23; /* i */
    gm_b16_8 gm_l24; /* def */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    GM_STACK_CHECK(&F, 2271u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l29;
    gm_tlehlk3mrhb8h gm_l30;
    gm_tttf9il9dihkp gm_l31;
    uint8_t gm_l32;
    gm_tf5srh4mp4b3i gm_l33;
    gm_tbccvikg6b96e gm_l34;
    void * gm_l35;
    gm_tdlpv0q69lov1 gm_l36;
    uint8_t gm_l37;
    gm_tkn42u7na3t81 gm_l38;
    gm_th2lqbo77pvsc gm_l39;
    {
        void * t38 = gm_l0;
        void * t39 = (void *)(((uint8_t *)t38) + 8);
        gm_l4 = t39;
        void * t40 = gm_l4;
        gm_t88rcucg1b7uk t41 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l30, t40, GM_CONV(gm_csguankko4lmhd, t41));
        {
            {
                {
                    {
                        {
                            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)0ULL));
                            if (!t43) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)1ULL));
                            if (!t45) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)2ULL));
                            if (!t47) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    {
                        void * t48 = gm_l0;
                        gm_t88rcucg1b7uk t49 = gm_l1;
                        gm_b16_8 t50 = gm_l2;
                        gm_tcmkompbl09il t51;
                        GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t51 + 0), t49);
                        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 8), t50);
                        gm_t428ue2u3hf5g t52;
                        GM_ST(uint8_t, (uint8_t *)&t52 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t52 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t52 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tcmkompbl09il, ((uint8_t *)&t52 + 8), t51);
                        gm_f_key_int_pqscuvn((void *)&gm_l31, (void *)NULL, cx, NULL, t48, &t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l31))[48] != 0);
                    if (t53) {
                        memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l31), 48);
                    } else {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    {
                        gm_t88rcucg1b7uk t54 = gm_l1;
                        gm_tbil905j7kv47 t55 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l5));
                        gm_tl874t2atnlh3 t56 = gm_l3;
                        gm_t2utdmquh0c0o t57;
                        GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t57 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t57 + 8), t55);
                        void * t58 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t54, &t57, t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l29 = t58;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t60 = (uint8_t)(t59 == ((uint8_t)4ULL));
                    if (!t60) {
                        goto gm_lb7;
                    }
                    gm_t88rcucg1b7uk t61 = gm_l1;
                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint8_t t63 = (t62 > ((uint64_t)0ULL));
                    if (t63) {
                        void * t64 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)t64) + (uintptr_t)((uint64_t)0ULL) * 1));
                        uint8_t t67 = ((t66 == ((uint8_t)1ULL)));
                        gm_l32 = t67;
                    } else {
                        gm_l32 = ((uint8_t)0);
                    }
                    uint8_t t68 = gm_l32;
                    gm_tl874t2atnlh3 t69 = gm_l3;
                    gm_t2utdmquh0c0o t70;
                    memset(&t70, 0, sizeof t70);
                    GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)3ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t70 + 8), t68);
                    void * t71 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t61, &t70, t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t71;
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)3ULL));
                    if (!t73) {
                        goto gm_lb8;
                    }
                    uint16_t t74 = GM_LD(uint16_t, (((uint8_t *)&gm_l30) + 8));
                    gm_l6 = t74;
                    gm_l7 = ((uint64_t)0ULL);
                    void * t75 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t78 = (t77 < ((uint64_t)8ULL) ? t77 : ((uint64_t)8ULL));
                    uint64_t t79 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t80 = (uintptr_t)t78;
                    if (t79 > t80 || t80 > (uintptr_t)t76) gm_trap_slice(t79, t80, t76, gm_src5eu5l4a7gv6s, 153, 35);
                    uint64_t t81 = ((uintptr_t)t78) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t82;
                    GM_ST(void *, (uint8_t *)&t82, (void *)(((uint8_t *)t75 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(t81));
                    gm_l8 = t82;
                    gm_l9 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t83 = gm_l9;
                            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint8_t t85 = (t83 < t84);
                            if (!t85) {
                                goto gm_lb9;
                            }
                            {
                                uint64_t t86 = gm_l9;
                                void * t87 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t89 = gm_l9;
                                uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t87) + (uintptr_t)t89 * 1));
                                gm_tf5srh4mp4b3i t91;
                                GM_ST(uint8_t, (uint8_t *)&t91 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t91 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t91 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t91 + 0), t86);
                                GM_ST(uint8_t, ((uint8_t *)&t91 + 8), t90);
                                gm_l33 = t91;
                                {
                                    {
                                        uint64_t t92 = GM_LD(uint64_t, ((uint8_t *)&gm_l33));
                                        gm_l10 = t92;
                                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l33) + 8));
                                        gm_l11 = t93;
                                        uint64_t t94 = gm_l7;
                                        uint8_t t95 = gm_l11;
                                        uint64_t t96 = (uint64_t)t95;
                                        uint64_t t97 = gm_l10;
                                        uint64_t r98; bool o99 = __builtin_mul_overflow(t97, ((uint64_t)8ULL), &r98);
                                        if (o99) gm_trap("integer overflow in `*`", gm_src5eu5l4a7gv6s, 153, 85);
                                        uint64_t t100 = r98;
                                        uint64_t t101 = (uint64_t)t100;
                                        unsigned __int128 n102 = (unsigned __int128)t101;
                                        if (n102 >= 64) gm_trap_shift((uint64_t)n102, "u64", gm_src5eu5l4a7gv6s, 153, 71);
                                        uint64_t r103 = (uint64_t)((uint64_t)t96 << (int)n102);
                                        bool o104 = (uint64_t)(r103 >> (int)n102) != t96;
                                        if (o104) gm_trap("integer overflow in `<<`", gm_src5eu5l4a7gv6s, 153, 71);
                                        uint64_t t105 = r103;
                                        uint64_t t106 = (uint64_t)(t94 | t105);
                                        gm_l7 = t106;
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 153, 13);
                                }
gm_lb12:;
                            }
gm_lb11:;
                            uint64_t t107 = gm_l9;
                            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t108;
                        }
                    }
gm_lb9:;
                    {
                        {
                            uint16_t t109 = gm_l6;
                            uint8_t t110 = ((t109 == ((uint16_t)32ULL)));
                            if (!t110) {
                                goto gm_lb15;
                            }
                            uint64_t t111 = gm_l7;
                            uint32_t t112 = (uint32_t)t111;
                            float t113;
                            memset(&t113, 0, sizeof t113); memcpy(&t113, ((uint8_t *)&t112), sizeof t113 < 4 ? sizeof t113 : 4);
                            double t114 = (double)t113;
                            gm_l12 = t114;
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            uint16_t t115 = gm_l6;
                            uint8_t t116 = ((t115 == ((uint16_t)64ULL)));
                            if (!t116) {
                                goto gm_lb16;
                            }
                            uint64_t t117 = gm_l7;
                            double t118;
                            memset(&t118, 0, sizeof t118); memcpy(&t118, ((uint8_t *)&t117), sizeof t118 < 8 ? sizeof t118 : 8);
                            gm_l12 = t118;
                            goto gm_lb14;
                        }
gm_lb16:;
                        {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 154, 22);
                    }
gm_lb14:;
                    gm_t88rcucg1b7uk t119 = gm_l1;
                    double t120 = gm_l12;
                    gm_tl874t2atnlh3 t121 = gm_l3;
                    gm_t2utdmquh0c0o t122;
                    memset(&t122, 0, sizeof t122);
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t122 + 8), t120);
                    void * t123 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t119, &t122, t121);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t123;
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)11ULL));
                    if (!t125) {
                        goto gm_lb18;
                    }
                    uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    gm_l13 = t126;
                    gm_t88rcucg1b7uk t127 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l30) + 8) + 8));
                    gm_l14 = t127;
                    {
                        void * t128 = gm_l0;
                        gm_t88rcucg1b7uk t129 = gm_l14;
                        gm_f_layout_a5ovnrm((void *)&gm_l34, (void *)NULL, cx, NULL, t128, t129);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t130 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                    uint64_t t131 = (uint64_t)t130;
                    gm_l15 = t131;
                    {
                        gm_trqfvmjtt4sij t132;
                        gm_f_list_vp1djv1_2((void *)&t132, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l16 = t132;
                    }
                    gm_l18 = ((uint64_t)0ULL);
                    uint64_t t133 = gm_l13;
                    uint64_t t134 = (uint64_t)t133;
                    gm_l17 = t134;
                    {
                        for (;;) {
                            uint64_t t135 = gm_l18;
                            uint64_t t136 = gm_l17;
                            uint8_t t137 = (t135 < t136);
                            if (!t137) {
                                goto gm_lb19;
                            }
                            {
                                {
                                    {
                                        uint64_t t138 = gm_l18;
                                        gm_l19 = t138;
                                        uint64_t t139 = gm_l19;
                                        uint64_t r140; bool o141 = __builtin_add_overflow(t139, ((uint64_t)1ULL), &r140);
                                        if (o141) gm_trap("integer overflow in `+`", gm_src5eu5l4a7gv6s, 165, 21);
                                        uint64_t t142 = r140;
                                        uint64_t t143 = gm_l15;
                                        uint64_t r144; bool o145 = __builtin_mul_overflow(t142, t143, &r144);
                                        if (o145) gm_trap("integer overflow in `*`", gm_src5eu5l4a7gv6s, 165, 20);
                                        uint64_t t146 = r144;
                                        uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                        uint8_t t148 = (t146 > t147);
                                        if (t148) {
                                            F.ret = ((void *)0);
                                            goto gm_fret;
                                        }
                                        void * t149 = gm_l0;
                                        gm_t88rcucg1b7uk t150 = gm_l14;
                                        void * t151 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                        uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                        uint64_t t153 = gm_l19;
                                        uint64_t t154 = gm_l15;
                                        uint64_t r155; bool o156 = __builtin_mul_overflow(t153, t154, &r155);
                                        if (o156) gm_trap("integer overflow in `*`", gm_src5eu5l4a7gv6s, 166, 46);
                                        uint64_t t157 = r155;
                                        uint64_t t158 = gm_l19;
                                        uint64_t r159; bool o160 = __builtin_add_overflow(t158, ((uint64_t)1ULL), &r159);
                                        if (o160) gm_trap("integer overflow in `+`", gm_src5eu5l4a7gv6s, 166, 57);
                                        uint64_t t161 = r159;
                                        uint64_t t162 = gm_l15;
                                        uint64_t r163; bool o164 = __builtin_mul_overflow(t161, t162, &r163);
                                        if (o164) gm_trap("integer overflow in `*`", gm_src5eu5l4a7gv6s, 166, 56);
                                        uint64_t t165 = r163;
                                        uint64_t t166 = (uintptr_t)t157;
                                        uint64_t t167 = (uintptr_t)t165;
                                        if (t166 > t167 || t167 > (uintptr_t)t152) gm_trap_slice(t166, t167, t152, gm_src5eu5l4a7gv6s, 166, 40);
                                        uint64_t t168 = ((uintptr_t)t165) - (uintptr_t)t157;
                                        gm_b16_8 t169;
                                        GM_ST(void *, (uint8_t *)&t169, (void *)(((uint8_t *)t151 + (uintptr_t)t157 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t169 + 8, (uintptr_t)(t168));
                                        gm_tl874t2atnlh3 t170 = gm_l3;
                                        void * t171 = gm_f_key_expr_c16s87l((void *)NULL, cx, NULL, t149, t150, t169, t170);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l35 = t171;
                                        uint8_t t172 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l35)) != 0);
                                        if (t172) {
                                            void * t173 = GM_LD(void *, ((uint8_t *)&gm_l35));
                                            gm_l20 = t173;
                                        } else {
                                            F.ret = ((void *)0);
                                            goto gm_fret;
                                        }
                                        void * t174 = (void *)((uint8_t *)&F.l16);
                                        void * t175 = gm_l20;
                                        gm_b0_1 t176 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t174, &(*(gm_tu9od693vb52r *)((uint8_t *)t175)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb22;
                                    }
gm_lb23:;
                                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 164, 13);
                                }
gm_lb22:;
                            }
gm_lb21:;
                            uint64_t t177 = gm_l18;
                            uint64_t t178 = (uint64_t)((uint64_t)t177 + (uint64_t)((uint64_t)1ULL));
                            gm_l18 = t178;
                        }
                    }
gm_lb19:;
                    {
                        gm_t88rcucg1b7uk t179 = gm_l1;
                        gm_b16_8 t180 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                        gm_tl874t2atnlh3 t181 = gm_l3;
                        gm_t2utdmquh0c0o t182;
                        memset(&t182, 0, sizeof t182);
                        GM_ST(uint8_t, ((uint8_t *)&t182 + 0), ((uint8_t)37ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t182 + 8), t180);
                        void * t183 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t179, &t182, t181);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l29 = t183;
                    }
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t185 = (uint8_t)(t184 == ((uint8_t)12ULL));
                    if (!t185) {
                        goto gm_lb24;
                    }
                    gm_b16_8 t186 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
                    gm_l21 = t186;
                    void * t187 = gm_l0;
                    gm_t88rcucg1b7uk t188 = gm_l1;
                    gm_b16_8 t189 = gm_l21;
                    gm_b16_8 t190 = gm_l2;
                    gm_tl874t2atnlh3 t191 = gm_l3;
                    void * t192 = gm_f_key_aggregate_qtgp1pm((void *)NULL, cx, NULL, t187, t188, t189, t190, t191);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t192;
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t194 = (uint8_t)(t193 == ((uint8_t)17ULL));
                    if (!t194) {
                        goto gm_lb25;
                    }
                    {
                        {
                            {
                                void * t195 = gm_l0;
                                gm_t88rcucg1b7uk t196 = gm_l1;
                                gm_f_union_variants_a7khaqp((void *)&gm_l36, t195, GM_CONV(gm_csguankko4lmhd, t196));
                            }
                            uint8_t t197 = (uint8_t)((((uint8_t *)&gm_l36))[24] != 0);
                            if (!t197) {
                                goto gm_lb27;
                            }
                            {
                                memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l36), 24);
                            }
                            gm_b16_8 t198 = gm_l2;
                            uint64_t t199 = gm_f_key_variant_38791aa(t198);
                            gm_l23 = t199;
                            uint64_t t200 = gm_l23;
                            uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint8_t t202 = (t200 >= t201);
                            if (t202) {
                                F.ret = ((void *)0);
                                goto gm_fret;
                            }
                            {
                                gm_t88rcucg1b7uk t203 = gm_l1;
                                uint64_t t204 = gm_l23;
                                if (!((uint64_t)(t204) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src5eu5l4a7gv6s, 176, 68);
                                uint32_t t205 = (uint32_t)t204;
                                gm_ttggq7ng4kp3p t206;
                                GM_ST(uint32_t, (uint8_t *)&t206 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t206 + 0), t205);
                                GM_ST(void *, ((uint8_t *)&t206 + 8), ((void *)0));
                                gm_tl874t2atnlh3 t207 = gm_l3;
                                gm_t2utdmquh0c0o t208;
                                memset(&t208, 0, sizeof t208);
                                GM_ST(uint8_t, ((uint8_t *)&t208 + 0), ((uint8_t)39ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t208 + 8), t206);
                                void * t209 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t203, &t208, t207);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t209;
                                goto gm_fret;
                            }
                        }
gm_lb27:;
                    }
gm_lb26:;
                    void * t210 = gm_l0;
                    gm_t88rcucg1b7uk t211 = gm_l1;
                    gm_tkn42u7na3t81 t212 = gm_f_bits_struct_ty_l1kjtap(t210, GM_CONV(gm_csguankko4lmhd, t211));
                    gm_l38 = t212;
                    {
                        {
                            uint8_t t213 = (uint8_t)((((uint8_t *)&gm_l38))[4] != 0);
                            if (t213) {
                                goto gm_lb29;
                            }
                            gm_l37 = ((uint8_t)0);
                            goto gm_lb28;
                        }
gm_lb29:;
                        {
                            gm_l37 = ((uint8_t)1);
                            goto gm_lb28;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 178, 16);
                    }
gm_lb28:;
                    uint8_t t214 = gm_l37;
                    if (t214) {
                        void * t215 = gm_l0;
                        gm_t88rcucg1b7uk t216 = gm_l1;
                        gm_b16_8 t217 = gm_l2;
                        unsigned __int128 t218 = gm_f_key_raw_sd13llf(t217);
                        gm_tl874t2atnlh3 t219 = gm_l3;
                        void * t220 = gm_f_bits_expr_a8kj0e2((void *)NULL, cx, NULL, t215, t216, t218, t219);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t220;
                        goto gm_fret;
                    }
                    {
                        void * t221 = gm_l0;
                        gm_t88rcucg1b7uk t222 = gm_l1;
                        gm_f_struct_fields_chqu3it((void *)&gm_l39, t221, GM_CONV(gm_csguankko4lmhd, t222));
                    }
                    uint8_t t223 = (uint8_t)((((uint8_t *)&gm_l39))[16] != 0);
                    if (t223) {
                        gm_b16_8 t224 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l39));
                        gm_l24 = t224;
                    } else {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    {
                        gm_trqfvmjtt4sij t225;
                        gm_f_list_nof7vfj((void *)&t225, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l25 = t225;
                    }
                    gm_b16_8 t226 = gm_l24;
                    gm_l26 = t226;
                    gm_l27 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t227 = gm_l27;
                            uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                            uint8_t t229 = (t227 < t228);
                            if (!t229) {
                                goto gm_lb31;
                            }
                            {
                                void * t230 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                uint64_t t232 = gm_l27;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l28), (((uint8_t *)t230) + (uintptr_t)t232 * 40), 40);
                                        void * t233 = (void *)((uint8_t *)&F.l25);
                                        gm_t88rcucg1b7uk t234 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l28) + 16));
                                        gm_b0_1 t235 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t233, t234);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 181, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t236 = gm_l27;
                            uint64_t t237 = (uint64_t)((uint64_t)t236 + (uint64_t)((uint64_t)1ULL));
                            gm_l27 = t237;
                        }
                    }
gm_lb31:;
                    void * t238 = gm_l0;
                    gm_t88rcucg1b7uk t239 = gm_l1;
                    gm_b16_8 t240 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                    gm_b16_8 t241 = GM_LD(gm_b16_8, ((uint8_t *)&t240));
                    gm_b16_8 t242 = gm_l2;
                    gm_tl874t2atnlh3 t243 = gm_l3;
                    void * t244 = gm_f_key_aggregate_qtgp1pm((void *)NULL, cx, NULL, t238, t239, t241, t242, t243);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t244;
                    goto gm_lb1;
                }
gm_lb25:;
            }
            {
                {
                    gm_l29 = ((void *)0);
                    goto gm_lb1;
                }
gm_lb36:;
                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 145, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t245 = gm_l29;
        F.ret = t245;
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
__attribute__((aligned(4))) void * gm_f_key_expr_c16s87l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_key_expr_c16s87l F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* bytes */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    uint16_t gm_l6; /* bits */
    uint64_t gm_l7; /* raw */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint8_t gm_l11; /* c */
    double gm_l12; /* x */
    uint64_t gm_l13; /* n */
    gm_t88rcucg1b7uk gm_l14; /* elem */
    uint64_t gm_l15; /* size */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    void * gm_l20; /* x */
    gm_b16_8 gm_l21; /* fields */
    gm_tep2drsl9408b gm_l22; /* vs */
    uint64_t gm_l23; /* i */
    gm_b16_8 gm_l24; /* def */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    GM_STACK_CHECK(&F, 2271u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l29;
    gm_tlehlk3mrhb8h gm_l30;
    gm_tttf9il9dihkp gm_l31;
    uint8_t gm_l32;
    gm_tf5srh4mp4b3i gm_l33;
    gm_tbccvikg6b96e gm_l34;
    void * gm_l35;
    gm_tdlpv0q69lov1 gm_l36;
    uint8_t gm_l37;
    gm_tkn42u7na3t81 gm_l38;
    gm_th2lqbo77pvsc gm_l39;
    {
        void * t38 = gm_l0;
        void * t39 = (void *)(((uint8_t *)t38) + 8);
        gm_l4 = t39;
        void * t40 = gm_l4;
        gm_t88rcucg1b7uk t41 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l30, t40, GM_CONV(gm_csguankko4lmhd, t41));
        {
            {
                {
                    {
                        {
                            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)0ULL));
                            if (!t43) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)1ULL));
                            if (!t45) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)2ULL));
                            if (!t47) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    {
                        void * t48 = gm_l0;
                        gm_t88rcucg1b7uk t49 = gm_l1;
                        gm_b16_8 t50 = gm_l2;
                        gm_tcmkompbl09il t51;
                        GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t51 + 0), t49);
                        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 8), t50);
                        gm_t428ue2u3hf5g t52;
                        GM_ST(uint8_t, (uint8_t *)&t52 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t52 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t52 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tcmkompbl09il, ((uint8_t *)&t52 + 8), t51);
                        gm_f_key_int_pqscuvn_sso7d0d((void *)&gm_l31, (void *)NULL, cx, NULL, t48, &t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l31))[48] != 0);
                    if (t53) {
                        memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l31), 48);
                    } else {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    {
                        gm_t88rcucg1b7uk t54 = gm_l1;
                        gm_tbil905j7kv47 t55 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l5));
                        gm_tl874t2atnlh3 t56 = gm_l3;
                        gm_t2utdmquh0c0o t57;
                        GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t57 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t57 + 8), t55);
                        void * t58 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t54, &t57, t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l29 = t58;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t60 = (uint8_t)(t59 == ((uint8_t)4ULL));
                    if (!t60) {
                        goto gm_lb7;
                    }
                    gm_t88rcucg1b7uk t61 = gm_l1;
                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint8_t t63 = (t62 > ((uint64_t)0ULL));
                    if (t63) {
                        void * t64 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)t64) + (uintptr_t)((uint64_t)0ULL) * 1));
                        uint8_t t67 = ((t66 == ((uint8_t)1ULL)));
                        gm_l32 = t67;
                    } else {
                        gm_l32 = ((uint8_t)0);
                    }
                    uint8_t t68 = gm_l32;
                    gm_tl874t2atnlh3 t69 = gm_l3;
                    gm_t2utdmquh0c0o t70;
                    memset(&t70, 0, sizeof t70);
                    GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)3ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t70 + 8), t68);
                    void * t71 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t61, &t70, t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t71;
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)3ULL));
                    if (!t73) {
                        goto gm_lb8;
                    }
                    uint16_t t74 = GM_LD(uint16_t, (((uint8_t *)&gm_l30) + 8));
                    gm_l6 = t74;
                    gm_l7 = ((uint64_t)0ULL);
                    void * t75 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t78 = (t77 < ((uint64_t)8ULL) ? t77 : ((uint64_t)8ULL));
                    uint64_t t79 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t80 = (uintptr_t)t78;
                    if (t79 > t80 || t80 > (uintptr_t)t76) gm_trap_slice(t79, t80, t76, gm_src5eu5l4a7gv6s, 153, 35);
                    uint64_t t81 = ((uintptr_t)t78) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t82;
                    GM_ST(void *, (uint8_t *)&t82, (void *)(((uint8_t *)t75 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(t81));
                    gm_l8 = t82;
                    gm_l9 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t83 = gm_l9;
                            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint8_t t85 = (t83 < t84);
                            if (!t85) {
                                goto gm_lb9;
                            }
                            {
                                uint64_t t86 = gm_l9;
                                void * t87 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t89 = gm_l9;
                                uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t87) + (uintptr_t)t89 * 1));
                                gm_tf5srh4mp4b3i t91;
                                GM_ST(uint8_t, (uint8_t *)&t91 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t91 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t91 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t91 + 0), t86);
                                GM_ST(uint8_t, ((uint8_t *)&t91 + 8), t90);
                                gm_l33 = t91;
                                {
                                    {
                                        uint64_t t92 = GM_LD(uint64_t, ((uint8_t *)&gm_l33));
                                        gm_l10 = t92;
                                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l33) + 8));
                                        gm_l11 = t93;
                                        uint64_t t94 = gm_l7;
                                        uint8_t t95 = gm_l11;
                                        uint64_t t96 = (uint64_t)t95;
                                        uint64_t t97 = gm_l10;
                                        uint64_t r98; bool o99 = __builtin_mul_overflow(t97, ((uint64_t)8ULL), &r98);
                                        if (o99) gm_trap("integer overflow in `*`", gm_src5eu5l4a7gv6s, 153, 85);
                                        uint64_t t100 = r98;
                                        uint64_t t101 = (uint64_t)t100;
                                        unsigned __int128 n102 = (unsigned __int128)t101;
                                        if (n102 >= 64) gm_trap_shift((uint64_t)n102, "u64", gm_src5eu5l4a7gv6s, 153, 71);
                                        uint64_t r103 = (uint64_t)((uint64_t)t96 << (int)n102);
                                        bool o104 = (uint64_t)(r103 >> (int)n102) != t96;
                                        if (o104) gm_trap("integer overflow in `<<`", gm_src5eu5l4a7gv6s, 153, 71);
                                        uint64_t t105 = r103;
                                        uint64_t t106 = (uint64_t)(t94 | t105);
                                        gm_l7 = t106;
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 153, 13);
                                }
gm_lb12:;
                            }
gm_lb11:;
                            uint64_t t107 = gm_l9;
                            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t108;
                        }
                    }
gm_lb9:;
                    {
                        {
                            uint16_t t109 = gm_l6;
                            uint8_t t110 = ((t109 == ((uint16_t)32ULL)));
                            if (!t110) {
                                goto gm_lb15;
                            }
                            uint64_t t111 = gm_l7;
                            uint32_t t112 = (uint32_t)t111;
                            float t113;
                            memset(&t113, 0, sizeof t113); memcpy(&t113, ((uint8_t *)&t112), sizeof t113 < 4 ? sizeof t113 : 4);
                            double t114 = (double)t113;
                            gm_l12 = t114;
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            uint16_t t115 = gm_l6;
                            uint8_t t116 = ((t115 == ((uint16_t)64ULL)));
                            if (!t116) {
                                goto gm_lb16;
                            }
                            uint64_t t117 = gm_l7;
                            double t118;
                            memset(&t118, 0, sizeof t118); memcpy(&t118, ((uint8_t *)&t117), sizeof t118 < 8 ? sizeof t118 : 8);
                            gm_l12 = t118;
                            goto gm_lb14;
                        }
gm_lb16:;
                        {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 154, 22);
                    }
gm_lb14:;
                    gm_t88rcucg1b7uk t119 = gm_l1;
                    double t120 = gm_l12;
                    gm_tl874t2atnlh3 t121 = gm_l3;
                    gm_t2utdmquh0c0o t122;
                    memset(&t122, 0, sizeof t122);
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t122 + 8), t120);
                    void * t123 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t119, &t122, t121);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t123;
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)11ULL));
                    if (!t125) {
                        goto gm_lb18;
                    }
                    uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    gm_l13 = t126;
                    gm_t88rcucg1b7uk t127 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l30) + 8) + 8));
                    gm_l14 = t127;
                    {
                        void * t128 = gm_l0;
                        gm_t88rcucg1b7uk t129 = gm_l14;
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l34, (void *)NULL, cx, NULL, t128, t129);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t130 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                    uint64_t t131 = (uint64_t)t130;
                    gm_l15 = t131;
                    {
                        gm_trqfvmjtt4sij t132;
                        gm_f_list_vp1djv1_2_sso7d0d((void *)&t132, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l16 = t132;
                    }
                    gm_l18 = ((uint64_t)0ULL);
                    uint64_t t133 = gm_l13;
                    uint64_t t134 = (uint64_t)t133;
                    gm_l17 = t134;
                    {
                        for (;;) {
                            uint64_t t135 = gm_l18;
                            uint64_t t136 = gm_l17;
                            uint8_t t137 = (t135 < t136);
                            if (!t137) {
                                goto gm_lb19;
                            }
                            {
                                {
                                    {
                                        uint64_t t138 = gm_l18;
                                        gm_l19 = t138;
                                        uint64_t t139 = gm_l19;
                                        uint64_t r140; bool o141 = __builtin_add_overflow(t139, ((uint64_t)1ULL), &r140);
                                        if (o141) gm_trap("integer overflow in `+`", gm_src5eu5l4a7gv6s, 165, 21);
                                        uint64_t t142 = r140;
                                        uint64_t t143 = gm_l15;
                                        uint64_t r144; bool o145 = __builtin_mul_overflow(t142, t143, &r144);
                                        if (o145) gm_trap("integer overflow in `*`", gm_src5eu5l4a7gv6s, 165, 20);
                                        uint64_t t146 = r144;
                                        uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                        uint8_t t148 = (t146 > t147);
                                        if (t148) {
                                            F.ret = ((void *)0);
                                            goto gm_fret;
                                        }
                                        void * t149 = gm_l0;
                                        gm_t88rcucg1b7uk t150 = gm_l14;
                                        void * t151 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                        uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                        uint64_t t153 = gm_l19;
                                        uint64_t t154 = gm_l15;
                                        uint64_t r155; bool o156 = __builtin_mul_overflow(t153, t154, &r155);
                                        if (o156) gm_trap("integer overflow in `*`", gm_src5eu5l4a7gv6s, 166, 46);
                                        uint64_t t157 = r155;
                                        uint64_t t158 = gm_l19;
                                        uint64_t r159; bool o160 = __builtin_add_overflow(t158, ((uint64_t)1ULL), &r159);
                                        if (o160) gm_trap("integer overflow in `+`", gm_src5eu5l4a7gv6s, 166, 57);
                                        uint64_t t161 = r159;
                                        uint64_t t162 = gm_l15;
                                        uint64_t r163; bool o164 = __builtin_mul_overflow(t161, t162, &r163);
                                        if (o164) gm_trap("integer overflow in `*`", gm_src5eu5l4a7gv6s, 166, 56);
                                        uint64_t t165 = r163;
                                        uint64_t t166 = (uintptr_t)t157;
                                        uint64_t t167 = (uintptr_t)t165;
                                        if (t166 > t167 || t167 > (uintptr_t)t152) gm_trap_slice(t166, t167, t152, gm_src5eu5l4a7gv6s, 166, 40);
                                        uint64_t t168 = ((uintptr_t)t165) - (uintptr_t)t157;
                                        gm_b16_8 t169;
                                        GM_ST(void *, (uint8_t *)&t169, (void *)(((uint8_t *)t151 + (uintptr_t)t157 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t169 + 8, (uintptr_t)(t168));
                                        gm_tl874t2atnlh3 t170 = gm_l3;
                                        void * t171 = gm_f_key_expr_c16s87l_sso7d0d((void *)NULL, cx, NULL, t149, t150, t169, t170);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l35 = t171;
                                        uint8_t t172 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l35)) != 0);
                                        if (t172) {
                                            void * t173 = GM_LD(void *, ((uint8_t *)&gm_l35));
                                            gm_l20 = t173;
                                        } else {
                                            F.ret = ((void *)0);
                                            goto gm_fret;
                                        }
                                        void * t174 = (void *)((uint8_t *)&F.l16);
                                        void * t175 = gm_l20;
                                        gm_b0_1 t176 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t174, &(*(gm_tu9od693vb52r *)((uint8_t *)t175)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb22;
                                    }
gm_lb23:;
                                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 164, 13);
                                }
gm_lb22:;
                            }
gm_lb21:;
                            uint64_t t177 = gm_l18;
                            uint64_t t178 = (uint64_t)((uint64_t)t177 + (uint64_t)((uint64_t)1ULL));
                            gm_l18 = t178;
                        }
                    }
gm_lb19:;
                    {
                        gm_t88rcucg1b7uk t179 = gm_l1;
                        gm_b16_8 t180 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                        gm_tl874t2atnlh3 t181 = gm_l3;
                        gm_t2utdmquh0c0o t182;
                        memset(&t182, 0, sizeof t182);
                        GM_ST(uint8_t, ((uint8_t *)&t182 + 0), ((uint8_t)37ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t182 + 8), t180);
                        void * t183 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t179, &t182, t181);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l29 = t183;
                    }
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t185 = (uint8_t)(t184 == ((uint8_t)12ULL));
                    if (!t185) {
                        goto gm_lb24;
                    }
                    gm_b16_8 t186 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
                    gm_l21 = t186;
                    void * t187 = gm_l0;
                    gm_t88rcucg1b7uk t188 = gm_l1;
                    gm_b16_8 t189 = gm_l21;
                    gm_b16_8 t190 = gm_l2;
                    gm_tl874t2atnlh3 t191 = gm_l3;
                    void * t192 = gm_f_key_aggregate_qtgp1pm_sso7d0d((void *)NULL, cx, NULL, t187, t188, t189, t190, t191);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t192;
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t194 = (uint8_t)(t193 == ((uint8_t)17ULL));
                    if (!t194) {
                        goto gm_lb25;
                    }
                    {
                        {
                            {
                                void * t195 = gm_l0;
                                gm_t88rcucg1b7uk t196 = gm_l1;
                                gm_f_union_variants_a7khaqp((void *)&gm_l36, t195, GM_CONV(gm_csguankko4lmhd, t196));
                            }
                            uint8_t t197 = (uint8_t)((((uint8_t *)&gm_l36))[24] != 0);
                            if (!t197) {
                                goto gm_lb27;
                            }
                            {
                                memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l36), 24);
                            }
                            gm_b16_8 t198 = gm_l2;
                            uint64_t t199 = gm_f_key_variant_38791aa(t198);
                            gm_l23 = t199;
                            uint64_t t200 = gm_l23;
                            uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint8_t t202 = (t200 >= t201);
                            if (t202) {
                                F.ret = ((void *)0);
                                goto gm_fret;
                            }
                            {
                                gm_t88rcucg1b7uk t203 = gm_l1;
                                uint64_t t204 = gm_l23;
                                if (!((uint64_t)(t204) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src5eu5l4a7gv6s, 176, 68);
                                uint32_t t205 = (uint32_t)t204;
                                gm_ttggq7ng4kp3p t206;
                                GM_ST(uint32_t, (uint8_t *)&t206 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t206 + 0), t205);
                                GM_ST(void *, ((uint8_t *)&t206 + 8), ((void *)0));
                                gm_tl874t2atnlh3 t207 = gm_l3;
                                gm_t2utdmquh0c0o t208;
                                memset(&t208, 0, sizeof t208);
                                GM_ST(uint8_t, ((uint8_t *)&t208 + 0), ((uint8_t)39ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t208 + 8), t206);
                                void * t209 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t203, &t208, t207);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t209;
                                goto gm_fret;
                            }
                        }
gm_lb27:;
                    }
gm_lb26:;
                    void * t210 = gm_l0;
                    gm_t88rcucg1b7uk t211 = gm_l1;
                    gm_tkn42u7na3t81 t212 = gm_f_bits_struct_ty_l1kjtap(t210, GM_CONV(gm_csguankko4lmhd, t211));
                    gm_l38 = t212;
                    {
                        {
                            uint8_t t213 = (uint8_t)((((uint8_t *)&gm_l38))[4] != 0);
                            if (t213) {
                                goto gm_lb29;
                            }
                            gm_l37 = ((uint8_t)0);
                            goto gm_lb28;
                        }
gm_lb29:;
                        {
                            gm_l37 = ((uint8_t)1);
                            goto gm_lb28;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 178, 16);
                    }
gm_lb28:;
                    uint8_t t214 = gm_l37;
                    if (t214) {
                        void * t215 = gm_l0;
                        gm_t88rcucg1b7uk t216 = gm_l1;
                        gm_b16_8 t217 = gm_l2;
                        unsigned __int128 t218 = gm_f_key_raw_sd13llf(t217);
                        gm_tl874t2atnlh3 t219 = gm_l3;
                        void * t220 = gm_f_bits_expr_a8kj0e2_sso7d0d((void *)NULL, cx, NULL, t215, t216, t218, t219);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t220;
                        goto gm_fret;
                    }
                    {
                        void * t221 = gm_l0;
                        gm_t88rcucg1b7uk t222 = gm_l1;
                        gm_f_struct_fields_chqu3it((void *)&gm_l39, t221, GM_CONV(gm_csguankko4lmhd, t222));
                    }
                    uint8_t t223 = (uint8_t)((((uint8_t *)&gm_l39))[16] != 0);
                    if (t223) {
                        gm_b16_8 t224 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l39));
                        gm_l24 = t224;
                    } else {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    {
                        gm_trqfvmjtt4sij t225;
                        gm_f_list_nof7vfj_sso7d0d((void *)&t225, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l25 = t225;
                    }
                    gm_b16_8 t226 = gm_l24;
                    gm_l26 = t226;
                    gm_l27 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t227 = gm_l27;
                            uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                            uint8_t t229 = (t227 < t228);
                            if (!t229) {
                                goto gm_lb31;
                            }
                            {
                                void * t230 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                uint64_t t232 = gm_l27;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l28), (((uint8_t *)t230) + (uintptr_t)t232 * 40), 40);
                                        void * t233 = (void *)((uint8_t *)&F.l25);
                                        gm_t88rcucg1b7uk t234 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l28) + 16));
                                        gm_b0_1 t235 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t233, t234);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 181, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t236 = gm_l27;
                            uint64_t t237 = (uint64_t)((uint64_t)t236 + (uint64_t)((uint64_t)1ULL));
                            gm_l27 = t237;
                        }
                    }
gm_lb31:;
                    void * t238 = gm_l0;
                    gm_t88rcucg1b7uk t239 = gm_l1;
                    gm_b16_8 t240 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                    gm_b16_8 t241 = GM_LD(gm_b16_8, ((uint8_t *)&t240));
                    gm_b16_8 t242 = gm_l2;
                    gm_tl874t2atnlh3 t243 = gm_l3;
                    void * t244 = gm_f_key_aggregate_qtgp1pm_sso7d0d((void *)NULL, cx, NULL, t238, t239, t241, t242, t243);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t244;
                    goto gm_lb1;
                }
gm_lb25:;
            }
            {
                {
                    gm_l29 = ((void *)0);
                    goto gm_lb1;
                }
gm_lb36:;
                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 145, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t245 = gm_l29;
        F.ret = t245;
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
__attribute__((aligned(4))) void * gm_f_len_value_expr_cr94882(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_len_value_expr_cr94882 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_t88rcucg1b7uk gm_l3; /* u */
    uint32_t gm_l4; /* p */
    gm_t88rcucg1b7uk gm_l5; /* kt */
    gm_b16_8 gm_l6; /* bytes */
    gm_t9qkh0rsooc8d gm_l7; /* op */
    gm_t88rcucg1b7uk gm_l8; /* a */
    gm_t88rcucg1b7uk gm_l9; /* b */
    void * gm_l10; /* lhs */
    void * gm_l11; /* rhs */
    gm_ts6oqppjh0ba3 gm_l12; /* bop */
    GM_STACK_CHECK(&F, 660u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    void * gm_l15;
    void * gm_l16;
    void * t18 = gm_l0;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_t88rcucg1b7uk t20 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t20;
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_t88rcucg1b7uk t23 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l14, t22, GM_CONV(gm_csguankko4lmhd, t23));
    {
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)19ULL));
            if (!t25) {
                goto gm_lb2;
            }
            uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&gm_l14) + 8));
            gm_l4 = t26;
            gm_t88rcucg1b7uk t27 = gm_l3;
            uint32_t t28 = gm_l4;
            gm_tl874t2atnlh3 t29 = gm_l2;
            gm_t2utdmquh0c0o t30;
            memset(&t30, 0, sizeof t30);
            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)8ULL));
            GM_ST(uint32_t, ((uint8_t *)&t30 + 8), t28);
            void * t31 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t27, &t30, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t31;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)21ULL));
            if (!t33) {
                goto gm_lb3;
            }
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
            if (!t35) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l14) + 8) + 8));
            gm_l5 = t36;
            gm_b16_8 t37 = GM_LD(gm_b16_8, (((((uint8_t *)&gm_l14) + 8) + 8) + 8));
            gm_l6 = t37;
            void * t38 = gm_l0;
            gm_t88rcucg1b7uk t39 = gm_l5;
            gm_b16_8 t40 = gm_l6;
            gm_tl874t2atnlh3 t41 = gm_l2;
            void * t42 = gm_f_key_expr_c16s87l((void *)NULL, cx, NULL, t38, t39, t40, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t42;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)22ULL));
            if (!t44) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l14) + 8));
            gm_l7 = t45;
            gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l14) + 8) + 4));
            gm_l8 = t46;
            gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l14) + 8) + 8));
            gm_l9 = t47;
            void * t48 = gm_l0;
            gm_t88rcucg1b7uk t49 = gm_l8;
            gm_tl874t2atnlh3 t50 = gm_l2;
            void * t51 = gm_f_len_value_expr_cr94882((void *)NULL, cx, NULL, t48, t49, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t51;
            uint8_t t52 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
            if (t52) {
                void * t53 = GM_LD(void *, ((uint8_t *)&gm_l15));
                gm_l10 = t53;
            } else {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            void * t54 = gm_l0;
            gm_t88rcucg1b7uk t55 = gm_l9;
            gm_tl874t2atnlh3 t56 = gm_l2;
            void * t57 = gm_f_len_value_expr_cr94882((void *)NULL, cx, NULL, t54, t55, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t57;
            uint8_t t58 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
            if (t58) {
                void * t59 = GM_LD(void *, ((uint8_t *)&gm_l16));
                gm_l11 = t59;
            } else {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            {
                {
                    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t61 = (uint8_t)(t60 == ((uint8_t)0ULL));
                    if (!t61) {
                        goto gm_lb6;
                    }
                    gm_t9qkh0rsooc8d t62;
                    GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)0ULL));
                    gm_ts6oqppjh0ba3 t63;
                    GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t63 + 1), t62);
                    gm_l12 = t63;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)1ULL));
                    if (!t65) {
                        goto gm_lb7;
                    }
                    gm_t9qkh0rsooc8d t66;
                    GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)0ULL));
                    gm_ts6oqppjh0ba3 t67;
                    GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t67 + 1), t66);
                    gm_l12 = t67;
                    goto gm_lb5;
                }
gm_lb7:;
                {
                    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)2ULL));
                    if (!t69) {
                        goto gm_lb8;
                    }
                    gm_t9qkh0rsooc8d t70;
                    GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)0ULL));
                    gm_ts6oqppjh0ba3 t71;
                    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 1), t70);
                    gm_l12 = t71;
                    goto gm_lb5;
                }
gm_lb8:;
                {
                    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)5ULL));
                    if (!t73) {
                        goto gm_lb9;
                    }
                    gm_t9qkh0rsooc8d t74;
                    GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)0ULL));
                    gm_ts6oqppjh0ba3 t75;
                    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)3ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t75 + 1), t74);
                    gm_l12 = t75;
                    goto gm_lb5;
                }
gm_lb9:;
                {
                    uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)3ULL));
                    if (!t77) {
                        goto gm_lb10;
                    }
                    gm_ts6oqppjh0ba3 t78;
                    GM_ST(uint8_t, (uint8_t *)&t78 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)4ULL));
                    gm_l12 = t78;
                    goto gm_lb5;
                }
gm_lb10:;
                {
                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)4ULL));
                    if (!t80) {
                        goto gm_lb11;
                    }
                    gm_ts6oqppjh0ba3 t81;
                    GM_ST(uint8_t, (uint8_t *)&t81 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)5ULL));
                    gm_l12 = t81;
                    goto gm_lb5;
                }
gm_lb11:;
                {
                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)6ULL));
                    if (!t83) {
                        goto gm_lb12;
                    }
                    gm_ts6oqppjh0ba3 t84;
                    GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)6ULL));
                    gm_l12 = t84;
                    goto gm_lb5;
                }
gm_lb12:;
                {
                    uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)7ULL));
                    if (!t86) {
                        goto gm_lb13;
                    }
                    gm_ts6oqppjh0ba3 t87;
                    GM_ST(uint8_t, (uint8_t *)&t87 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)7ULL));
                    gm_l12 = t87;
                    goto gm_lb5;
                }
gm_lb13:;
                {
                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t89 = (uint8_t)(t88 == ((uint8_t)8ULL));
                    if (!t89) {
                        goto gm_lb14;
                    }
                    gm_ts6oqppjh0ba3 t90;
                    GM_ST(uint8_t, (uint8_t *)&t90 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)8ULL));
                    gm_l12 = t90;
                    goto gm_lb5;
                }
gm_lb14:;
                {
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)9ULL));
                    if (!t92) {
                        goto gm_lb15;
                    }
                    gm_ts6oqppjh0ba3 t93;
                    GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)9ULL));
                    gm_l12 = t93;
                    goto gm_lb5;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 234, 30);
            }
gm_lb5:;
            {
                gm_t88rcucg1b7uk t94 = gm_l3;
                gm_ts6oqppjh0ba3 t95 = gm_l12;
                void * t96 = gm_l10;
                void * t97 = gm_l11;
                gm_trl9d7m1k5lbd t98;
                GM_ST(uint16_t, (uint8_t *)&t98 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t98 + 4, 0);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t98 + 0), t95);
                GM_ST(void *, ((uint8_t *)&t98 + 8), t96);
                GM_ST(void *, ((uint8_t *)&t98 + 16), t97);
                gm_tl874t2atnlh3 t99 = gm_l2;
                gm_t2utdmquh0c0o t100;
                memset(&t100, 0, sizeof t100);
                GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)31ULL));
                GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t100 + 8), t98);
                void * t101 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t94, &t100, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t101;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_l13 = ((void *)0);
            goto gm_lb1;
        }
gm_lb16:;
        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 228, 5);
    }
gm_lb1:;
    void * t102 = gm_l13;
    F.ret = t102;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_len_value_expr_cr94882_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_len_value_expr_cr94882 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_t88rcucg1b7uk gm_l3; /* u */
    uint32_t gm_l4; /* p */
    gm_t88rcucg1b7uk gm_l5; /* kt */
    gm_b16_8 gm_l6; /* bytes */
    gm_t9qkh0rsooc8d gm_l7; /* op */
    gm_t88rcucg1b7uk gm_l8; /* a */
    gm_t88rcucg1b7uk gm_l9; /* b */
    void * gm_l10; /* lhs */
    void * gm_l11; /* rhs */
    gm_ts6oqppjh0ba3 gm_l12; /* bop */
    GM_STACK_CHECK(&F, 660u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    void * gm_l15;
    void * gm_l16;
    void * t18 = gm_l0;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_t88rcucg1b7uk t20 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t20;
    void * t21 = gm_l0;
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_t88rcucg1b7uk t23 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l14, t22, GM_CONV(gm_csguankko4lmhd, t23));
    {
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)19ULL));
            if (!t25) {
                goto gm_lb2;
            }
            uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&gm_l14) + 8));
            gm_l4 = t26;
            gm_t88rcucg1b7uk t27 = gm_l3;
            uint32_t t28 = gm_l4;
            gm_tl874t2atnlh3 t29 = gm_l2;
            gm_t2utdmquh0c0o t30;
            memset(&t30, 0, sizeof t30);
            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)8ULL));
            GM_ST(uint32_t, ((uint8_t *)&t30 + 8), t28);
            void * t31 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t27, &t30, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t31;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)21ULL));
            if (!t33) {
                goto gm_lb3;
            }
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
            if (!t35) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l14) + 8) + 8));
            gm_l5 = t36;
            gm_b16_8 t37 = GM_LD(gm_b16_8, (((((uint8_t *)&gm_l14) + 8) + 8) + 8));
            gm_l6 = t37;
            void * t38 = gm_l0;
            gm_t88rcucg1b7uk t39 = gm_l5;
            gm_b16_8 t40 = gm_l6;
            gm_tl874t2atnlh3 t41 = gm_l2;
            void * t42 = gm_f_key_expr_c16s87l_sso7d0d((void *)NULL, cx, NULL, t38, t39, t40, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t42;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)22ULL));
            if (!t44) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l14) + 8));
            gm_l7 = t45;
            gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l14) + 8) + 4));
            gm_l8 = t46;
            gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l14) + 8) + 8));
            gm_l9 = t47;
            void * t48 = gm_l0;
            gm_t88rcucg1b7uk t49 = gm_l8;
            gm_tl874t2atnlh3 t50 = gm_l2;
            void * t51 = gm_f_len_value_expr_cr94882_sso7d0d((void *)NULL, cx, NULL, t48, t49, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t51;
            uint8_t t52 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
            if (t52) {
                void * t53 = GM_LD(void *, ((uint8_t *)&gm_l15));
                gm_l10 = t53;
            } else {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            void * t54 = gm_l0;
            gm_t88rcucg1b7uk t55 = gm_l9;
            gm_tl874t2atnlh3 t56 = gm_l2;
            void * t57 = gm_f_len_value_expr_cr94882_sso7d0d((void *)NULL, cx, NULL, t54, t55, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t57;
            uint8_t t58 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
            if (t58) {
                void * t59 = GM_LD(void *, ((uint8_t *)&gm_l16));
                gm_l11 = t59;
            } else {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            {
                {
                    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t61 = (uint8_t)(t60 == ((uint8_t)0ULL));
                    if (!t61) {
                        goto gm_lb6;
                    }
                    gm_t9qkh0rsooc8d t62;
                    GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)0ULL));
                    gm_ts6oqppjh0ba3 t63;
                    GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t63 + 1), t62);
                    gm_l12 = t63;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)1ULL));
                    if (!t65) {
                        goto gm_lb7;
                    }
                    gm_t9qkh0rsooc8d t66;
                    GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)0ULL));
                    gm_ts6oqppjh0ba3 t67;
                    GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t67 + 1), t66);
                    gm_l12 = t67;
                    goto gm_lb5;
                }
gm_lb7:;
                {
                    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)2ULL));
                    if (!t69) {
                        goto gm_lb8;
                    }
                    gm_t9qkh0rsooc8d t70;
                    GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)0ULL));
                    gm_ts6oqppjh0ba3 t71;
                    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 1), t70);
                    gm_l12 = t71;
                    goto gm_lb5;
                }
gm_lb8:;
                {
                    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)5ULL));
                    if (!t73) {
                        goto gm_lb9;
                    }
                    gm_t9qkh0rsooc8d t74;
                    GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)0ULL));
                    gm_ts6oqppjh0ba3 t75;
                    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)3ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t75 + 1), t74);
                    gm_l12 = t75;
                    goto gm_lb5;
                }
gm_lb9:;
                {
                    uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)3ULL));
                    if (!t77) {
                        goto gm_lb10;
                    }
                    gm_ts6oqppjh0ba3 t78;
                    GM_ST(uint8_t, (uint8_t *)&t78 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)4ULL));
                    gm_l12 = t78;
                    goto gm_lb5;
                }
gm_lb10:;
                {
                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)4ULL));
                    if (!t80) {
                        goto gm_lb11;
                    }
                    gm_ts6oqppjh0ba3 t81;
                    GM_ST(uint8_t, (uint8_t *)&t81 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)5ULL));
                    gm_l12 = t81;
                    goto gm_lb5;
                }
gm_lb11:;
                {
                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)6ULL));
                    if (!t83) {
                        goto gm_lb12;
                    }
                    gm_ts6oqppjh0ba3 t84;
                    GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)6ULL));
                    gm_l12 = t84;
                    goto gm_lb5;
                }
gm_lb12:;
                {
                    uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)7ULL));
                    if (!t86) {
                        goto gm_lb13;
                    }
                    gm_ts6oqppjh0ba3 t87;
                    GM_ST(uint8_t, (uint8_t *)&t87 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)7ULL));
                    gm_l12 = t87;
                    goto gm_lb5;
                }
gm_lb13:;
                {
                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t89 = (uint8_t)(t88 == ((uint8_t)8ULL));
                    if (!t89) {
                        goto gm_lb14;
                    }
                    gm_ts6oqppjh0ba3 t90;
                    GM_ST(uint8_t, (uint8_t *)&t90 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)8ULL));
                    gm_l12 = t90;
                    goto gm_lb5;
                }
gm_lb14:;
                {
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)9ULL));
                    if (!t92) {
                        goto gm_lb15;
                    }
                    gm_ts6oqppjh0ba3 t93;
                    GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)9ULL));
                    gm_l12 = t93;
                    goto gm_lb5;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 234, 30);
            }
gm_lb5:;
            {
                gm_t88rcucg1b7uk t94 = gm_l3;
                gm_ts6oqppjh0ba3 t95 = gm_l12;
                void * t96 = gm_l10;
                void * t97 = gm_l11;
                gm_trl9d7m1k5lbd t98;
                GM_ST(uint16_t, (uint8_t *)&t98 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t98 + 4, 0);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t98 + 0), t95);
                GM_ST(void *, ((uint8_t *)&t98 + 8), t96);
                GM_ST(void *, ((uint8_t *)&t98 + 16), t97);
                gm_tl874t2atnlh3 t99 = gm_l2;
                gm_t2utdmquh0c0o t100;
                memset(&t100, 0, sizeof t100);
                GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)31ULL));
                GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t100 + 8), t98);
                void * t101 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t94, &t100, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t101;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_l13 = ((void *)0);
            goto gm_lb1;
        }
gm_lb16:;
        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 228, 5);
    }
gm_lb1:;
    void * t102 = gm_l13;
    F.ret = t102;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mono_cond_pats_armprh7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_mono_cond_pats_armprh7 F;
    void * gm_l0; /* s */
    void * gm_l1; /* mc */
    gm_b16_8 gm_l2; /* cond */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_tlr9dp305htm7 gm_l5; /* c */
    void * gm_l6; /* p */
    GM_STACK_CHECK(&F, 195u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t9 = gm_l2;
    gm_l3 = t9;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l4;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t15 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t13) + (uintptr_t)t15 * 24), 24);
                        {
                            {
                                uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
                                if (!t17) {
                                    goto gm_lb7;
                                }
                                void * t18 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                                gm_l6 = t18;
                                void * t19 = gm_l0;
                                void * t20 = gm_l1;
                                void * t21 = gm_l6;
                                gm_b0_1 t22 = gm_f_mono_pat_lipeb0h((void *)NULL, cx, NULL, t19, t20, t21);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 439, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t23 = gm_l4;
            uint64_t t24 = (uint64_t)((uint64_t)t23 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t24;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mono_cond_pats_armprh7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_mono_cond_pats_armprh7 F;
    void * gm_l0; /* s */
    void * gm_l1; /* mc */
    gm_b16_8 gm_l2; /* cond */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_tlr9dp305htm7 gm_l5; /* c */
    void * gm_l6; /* p */
    GM_STACK_CHECK(&F, 195u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t9 = gm_l2;
    gm_l3 = t9;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l4;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t15 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t13) + (uintptr_t)t15 * 24), 24);
                        {
                            {
                                uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
                                if (!t17) {
                                    goto gm_lb7;
                                }
                                void * t18 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                                gm_l6 = t18;
                                void * t19 = gm_l0;
                                void * t20 = gm_l1;
                                void * t21 = gm_l6;
                                gm_b0_1 t22 = gm_f_mono_pat_lipeb0h_sso7d0d((void *)NULL, cx, NULL, t19, t20, t21);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 439, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t23 = gm_l4;
            uint64_t t24 = (uint64_t)((uint64_t)t23 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t24;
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
inline __attribute__((aligned(4))) void gm_f_mono_cx_msi2ev2(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_tl874t2atnlh3 a1, void * a2, void * a3) {
    struct gm_fr_mono_cx_msi2ev2 F;
    gm_b16_8 gm_l0; /* map */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* locals */
    void * gm_l3; /* sites */
    GM_STACK_CHECK(&F, 200u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_b16_8 t2 = gm_l0;
    gm_trqfvmjtt4sij t3;
    gm_f_list_7l73vjb((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_7l73vjb((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t5 = gm_l1;
    void * t6 = gm_l2;
    gm_b16_8 t7 = gm_f_empty_slice_s65n31g();
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    void * t9 = gm_l3;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 109, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 110, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 16), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 56), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 96), t5);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 108), ((uint8_t)0));
    GM_ST(void *, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 112), t6);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 120), t8);
    GM_ST(void *, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 136), t9);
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
inline __attribute__((aligned(4))) void gm_f_mono_cx_msi2ev2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_tl874t2atnlh3 a1, void * a2, void * a3) {
    struct gm_fr_mono_cx_msi2ev2 F;
    gm_b16_8 gm_l0; /* map */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* locals */
    void * gm_l3; /* sites */
    GM_STACK_CHECK(&F, 200u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_b16_8 t2 = gm_l0;
    gm_trqfvmjtt4sij t3;
    gm_f_list_7l73vjb_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_7l73vjb_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t5 = gm_l1;
    void * t6 = gm_l2;
    gm_b16_8 t7 = gm_f_empty_slice_s65n31g();
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    void * t9 = gm_l3;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 109, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 110, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 16), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 56), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 96), t5);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 108), ((uint8_t)0));
    GM_ST(void *, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 112), t6);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 120), t8);
    GM_ST(void *, ((uint8_t *)&(*(gm_tblkd491pk4cr *)gm_out) + 136), t9);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mono_expr_p8qb7fe(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_mono_expr_p8qb7fe F;
    void * gm_l2; /* e */
    uint8_t gm_l3; /* had_param */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_tl874t2atnlh3 gm_l5; /* span */
    uint32_t gm_l6; /* p */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tl874t2atnlh3 gm_l9; /* x */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_tplpbqf3duvn3 gm_l12; /* b */
    void * gm_l13; /* v */
    uint32_t gm_l14; /* id */
    gm_b16_8 gm_l15; /* args */
    gm_t428ue2u3hf5g gm_l16; /* k */
    gm_t88rcucg1b7uk gm_l17; /* kt */
    gm_b16_8 gm_l18; /* bytes */
    void * gm_l19; /* v */
    uint32_t gm_l20; /* f */
    gm_b16_8 gm_l21; /* bytes */
    gm_t88rcucg1b7uk gm_l23; /* of */
    uint8_t gm_l24; /* align */
    gm_t88rcucg1b7uk gm_l25; /* ot */
    gm_tbccvikg6b96e gm_l26; /* l */
    gm_t88rcucg1b7uk gm_l27; /* of */
    uint64_t gm_l28; /* field */
    gm_t88rcucg1b7uk gm_l29; /* ot */
    gm_t88rcucg1b7uk gm_l30; /* of */
    uint8_t gm_l31; /* max */
    gm_t88rcucg1b7uk gm_l32; /* ot */
    gm_t88rcucg1b7uk gm_l34; /* of */
    gm_t88rcucg1b7uk gm_l35; /* ot */
    gm_t88rcucg1b7uk gm_l36; /* a */
    gm_t88rcucg1b7uk gm_l37; /* b */
    uint8_t gm_l38; /* negated */
    gm_t88rcucg1b7uk gm_l39; /* sa */
    gm_t88rcucg1b7uk gm_l40; /* sb */
    void * gm_l41; /* r */
    uint16_t gm_l42; /* bits */
    double gm_l43; /* x */
    uint64_t gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    uint64_t gm_l47; /* i */
    gm_b16_8 gm_l48; /* old */
    void * gm_l49; /* value */
    gm_b16_8 gm_l50; /* all */
    gm_b16_8 gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint32_t gm_l54; /* d */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    uint32_t gm_l57; /* o */
    void * gm_l58; /* w */
    uint32_t gm_l59; /* p */
    gm_b16_8 gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    gm_tl874t2atnlh3 gm_l62; /* x */
    uint32_t gm_l63; /* c */
    gm_b16_8 gm_l64; /* args */
    gm_tiilmfd16v3fc gm_l65; /* eref */
    uint32_t gm_l66; /* op */
    gm_b16_8 gm_l67; /* args */
    uint32_t gm_l68; /* c */
    uint32_t gm_l69; /* c */
    uint32_t gm_l70; /* h */
    void * gm_l71; /* w */
    gm_tiilmfd16v3fc gm_l72; /* eref */
    uint32_t gm_l73; /* op */
    void * gm_l75; /* w */
    uint64_t gm_l76; /* <tmp> */
    uint64_t gm_l77; /* <tmp> */
    uint64_t gm_l78; /* k */
    gm_b16_8 gm_l79; /* arms */
    gm_b16_8 gm_l80; /* <tmp> */
    uint64_t gm_l81; /* <tmp> */
    gm_tbbqefuhv2r8h gm_l82; /* a */
    gm_trl2khmuphncd gm_l83; /* x */
    void * gm_l85; /* w */
    gm_b16_8 gm_l86; /* <tmp> */
    uint64_t gm_l87; /* <tmp> */
    uint64_t gm_l88; /* k */
    gm_b16_8 gm_l89; /* msg */
    uint32_t gm_l90; /* id */
    gm_b16_8 gm_l91; /* args */
    uint32_t gm_l92; /* id */
    gm_b16_8 gm_l93; /* args */
    gm_thmtnsd6bt9t0 gm_l94; /* rec */
    uint32_t gm_l95; /* inst */
    gm_b16_8 gm_l96; /* args */
    gm_t88rcucg1b7uk gm_l97; /* src */
    uint64_t gm_l98; /* a */
    uint64_t gm_l99; /* b */
    GM_STACK_CHECK(&F, 8084u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l100;
    gm_tlehlk3mrhb8h gm_l101;
    void * gm_l102;
    gm_tlehlk3mrhb8h gm_l103;
    gm_tlehlk3mrhb8h gm_l104;
    void * gm_l105;
    uint8_t gm_l106;
    gm_tlehlk3mrhb8h gm_l107;
    uint64_t gm_l108;
    gm_tbccvikg6b96e gm_l109;
    gm_b16_8 gm_l110;
    gm_t2utdmquh0c0o gm_l111;
    gm_tttf9il9dihkp gm_l112;
    gm_t2utdmquh0c0o gm_l113;
    gm_t2utdmquh0c0o gm_l114;
    uint8_t gm_l115;
    gm_tlehlk3mrhb8h gm_l116;
    gm_b16_8 gm_l117;
    gm_t2utdmquh0c0o gm_l118;
    gm_ti1avd5ndt85c gm_l119;
    gm_th2lqbo77pvsc gm_l120;
    uint8_t gm_l121;
    gm_tlehlk3mrhb8h gm_l122;
    uint8_t gm_l123;
    gm_tbccvikg6b96e gm_l124;
    gm_tbccvikg6b96e gm_l125;
    {
        void * t125 = F.l0;
        void * t126 = (void *)(((uint8_t *)t125) + 8);
        void * t127 = gm_l2;
        gm_t88rcucg1b7uk t128 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t127));
        uint8_t t129 = gm_f_has_param_u9t0efs(t126, GM_CONV(gm_csguankko4lmhd, t128));
        gm_l3 = t129;
        void * t130 = gm_l2;
        void * t131 = F.l0;
        void * t132 = F.l1;
        void * t133 = gm_l2;
        gm_t88rcucg1b7uk t134 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t133));
        gm_t88rcucg1b7uk t135 = gm_f_mono_ty_atcu0jn((void *)NULL, cx, NULL, t131, t132, t134);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)t130), t135);
        void * t136 = gm_l2;
        gm_t88rcucg1b7uk t137 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t136));
        gm_l4 = t137;
        void * t138 = F.l1;
        gm_tl874t2atnlh3 t139 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t138) + 96));
        gm_l5 = t139;
        {
            {
                void * t140 = gm_l2;
                uint8_t t141 = GM_LD(uint8_t, ((((uint8_t *)t140) + 8) + 0));
                uint8_t t142 = (uint8_t)(t141 == ((uint8_t)8ULL));
                if (!t142) {
                    goto gm_lb2;
                }
                uint32_t t143 = GM_LD(uint32_t, ((((uint8_t *)t140) + 8) + 8));
                gm_l6 = t143;
                void * t144 = F.l1;
                gm_b16_8 t145 = GM_LD(gm_b16_8, (((uint8_t *)t144) + 120));
                gm_l7 = t145;
                gm_l8 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t147 = gm_l8;
                        uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint8_t t149 = (t147 < t148);
                        if (!t149) {
                            goto gm_lb3;
                        }
                        {
                            void * t150 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint64_t t152 = gm_l8;
                            {
                                {
                                    gm_tl874t2atnlh3 t153 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t150) + (uintptr_t)t152 * 12));
                                    gm_l9 = t153;
                                    uint32_t t154 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                    uint32_t t155 = gm_l6;
                                    uint8_t t156 = (!(t154 == t155));
                                    if (t156) {
                                        goto gm_lb5;
                                    }
                                    void * t157 = gm_l2;
                                    uint32_t t158 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 8));
                                    gm_t2utdmquh0c0o t159;
                                    memset(&t159, 0, sizeof t159);
                                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)15ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t159 + 8), t158);
                                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t157) + 8), t159);
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 262, 9);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint64_t t160 = gm_l8;
                        uint64_t t161 = (uint64_t)((uint64_t)t160 + (uint64_t)((uint64_t)1ULL));
                        gm_l8 = t161;
                    }
                }
gm_lb3:;
                void * t162 = F.l1;
                gm_b16_8 t163 = GM_LD(gm_b16_8, ((uint8_t *)t162));
                gm_l10 = t163;
                gm_l11 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t165 = gm_l11;
                        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint8_t t167 = (t165 < t166);
                        if (!t167) {
                            goto gm_lb8;
                        }
                        {
                            void * t168 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t170 = gm_l11;
                            {
                                {
                                    gm_tplpbqf3duvn3 t171 = GM_LD(gm_tplpbqf3duvn3, (((uint8_t *)t168) + (uintptr_t)t170 * 8));
                                    gm_l12 = t171;
                                    uint32_t t172 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                                    uint32_t t173 = gm_l6;
                                    uint8_t t174 = (!(t172 == t173));
                                    if (t174) {
                                        goto gm_lb10;
                                    }
                                    void * t175 = F.l0;
                                    void * t176 = (void *)(((uint8_t *)t175) + 8);
                                    gm_t88rcucg1b7uk t177 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 4));
                                    gm_f_kind_jcnt4hm((void *)&gm_l101, t176, GM_CONV(gm_csguankko4lmhd, t177));
                                    {
                                        {
                                            uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&gm_l101) + 0));
                                            uint8_t t179 = (uint8_t)(t178 == ((uint8_t)19ULL));
                                            if (!t179) {
                                                goto gm_lb14;
                                            }
                                            gm_l100 = ((uint8_t)1);
                                            goto gm_lb13;
                                        }
gm_lb14:;
                                        {
                                            uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)&gm_l101) + 0));
                                            uint8_t t181 = (uint8_t)(t180 == ((uint8_t)22ULL));
                                            if (!t181) {
                                                goto gm_lb15;
                                            }
                                            gm_l100 = ((uint8_t)1);
                                            goto gm_lb13;
                                        }
gm_lb15:;
                                        {
                                            gm_l100 = ((uint8_t)0);
                                            goto gm_lb13;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 271, 16);
                                    }
gm_lb13:;
                                    uint8_t t182 = gm_l100;
                                    if (t182) {
                                        {
                                            {
                                                void * t183 = F.l0;
                                                gm_t88rcucg1b7uk t184 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 4));
                                                void * t185 = gm_l2;
                                                gm_tl874t2atnlh3 t186 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t185) + 72));
                                                void * t187 = gm_f_len_value_expr_cr94882((void *)NULL, cx, NULL, t183, t184, t186);
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                gm_l102 = t187;
                                                uint8_t t188 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l102)) != 0);
                                                if (!t188) {
                                                    goto gm_lb18;
                                                }
                                                void * t189 = GM_LD(void *, ((uint8_t *)&gm_l102));
                                                gm_l13 = t189;
                                                void * t190 = gm_l2;
                                                void * t191 = gm_l13;
                                                memmove((((uint8_t *)t190) + 8), (((uint8_t *)t191) + 8), 64);
                                                goto gm_lb17;
                                            }
gm_lb18:;
                                        }
gm_lb17:;
                                        F.ret = GM_ZERO(gm_b0_1);
                                        goto gm_fret;
                                    }
                                    {
                                        {
                                            {
                                                void * t192 = F.l0;
                                                void * t193 = (void *)(((uint8_t *)t192) + 8);
                                                gm_t88rcucg1b7uk t194 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 4));
                                                gm_f_kind_jcnt4hm((void *)&gm_l103, t193, GM_CONV(gm_csguankko4lmhd, t194));
                                            }
                                            uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)&gm_l103) + 0));
                                            uint8_t t196 = (uint8_t)(t195 == ((uint8_t)23ULL));
                                            if (!t196) {
                                                goto gm_lb20;
                                            }
                                            uint32_t t197 = GM_LD(uint32_t, (((uint8_t *)&gm_l103) + 8));
                                            gm_l14 = t197;
                                            gm_b16_8 t198 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l103) + 8) + 8));
                                            gm_l15 = t198;
                                            {
                                                void * t199 = gm_l2;
                                                void * t200 = F.l0;
                                                uint32_t t201 = gm_l14;
                                                gm_b16_8 t202 = gm_l15;
                                                gm_tl874t2atnlh3 t203 = gm_l5;
                                                void * t204 = gm_f_computed_expr_k563gpl((void *)NULL, cx, NULL, t200, t201, t202, t203);
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                memmove((((uint8_t *)t199) + 8), (((uint8_t *)t204) + 8), 64);
                                            }
                                            F.ret = GM_ZERO(gm_b0_1);
                                            goto gm_fret;
                                        }
gm_lb20:;
                                    }
gm_lb19:;
                                    {
                                        {
                                            {
                                                void * t205 = F.l0;
                                                void * t206 = (void *)(((uint8_t *)t205) + 8);
                                                gm_t88rcucg1b7uk t207 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 4));
                                                gm_f_kind_jcnt4hm((void *)&gm_l104, t206, GM_CONV(gm_csguankko4lmhd, t207));
                                            }
                                            uint8_t t208 = GM_LD(uint8_t, (((uint8_t *)&gm_l104) + 0));
                                            uint8_t t209 = (uint8_t)(t208 == ((uint8_t)21ULL));
                                            if (!t209) {
                                                goto gm_lb22;
                                            }
                                            {
                                                memmove(((uint8_t *)&gm_l16), (((uint8_t *)&gm_l104) + 8), 32);
                                            }
                                            {
                                                {
                                                    uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
                                                    uint8_t t211 = (uint8_t)(t210 == ((uint8_t)0ULL));
                                                    if (!t211) {
                                                        goto gm_lb24;
                                                    }
                                                    gm_t88rcucg1b7uk t212 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l16) + 8));
                                                    gm_l17 = t212;
                                                    gm_b16_8 t213 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l16) + 8) + 8));
                                                    gm_l18 = t213;
                                                    {
                                                        {
                                                            void * t214 = F.l0;
                                                            gm_t88rcucg1b7uk t215 = gm_l17;
                                                            gm_b16_8 t216 = gm_l18;
                                                            void * t217 = gm_l2;
                                                            gm_tl874t2atnlh3 t218 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t217) + 72));
                                                            void * t219 = gm_f_key_expr_c16s87l((void *)NULL, cx, NULL, t214, t215, t216, t218);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll164;
                                                            }
                                                            gm_l105 = t219;
                                                            uint8_t t220 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l105)) != 0);
                                                            if (!t220) {
                                                                goto gm_lb26;
                                                            }
                                                            void * t221 = GM_LD(void *, ((uint8_t *)&gm_l105));
                                                            gm_l19 = t221;
                                                            void * t222 = gm_l2;
                                                            void * t223 = gm_l19;
                                                            memmove((((uint8_t *)t222) + 8), (((uint8_t *)t223) + 8), 64);
                                                            goto gm_lb25;
                                                        }
gm_lb26:;
                                                        void * t224 = F.l0;
                                                        void * t225 = gm_l2;
                                                        gm_tl874t2atnlh3 t226 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t225) + 72));
                                                        gm_b16_8 t227;
                                                        GM_ST(void *, (uint8_t *)&t227, (void *)(gm_sd2s2op6i577j));
                                                        GM_ST(uintptr_t, (uint8_t *)&t227 + 8, (uintptr_t)(35));
                                                        gm_b0_1 t228 = gm_f_unsupported_t7lgvp9((void *)NULL, cx, NULL, t224, t226, t227);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll164;
                                                        }
                                                    }
gm_lb25:;
                                                    goto gm_lb23;
                                                }
gm_lb24:;
                                                {
                                                    uint8_t t229 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
                                                    uint8_t t230 = (uint8_t)(t229 == ((uint8_t)1ULL));
                                                    if (!t230) {
                                                        goto gm_lb27;
                                                    }
                                                    uint32_t t231 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 8));
                                                    gm_l20 = t231;
                                                    void * t232 = gm_l2;
                                                    uint32_t t233 = gm_l20;
                                                    gm_t2utdmquh0c0o t234;
                                                    memset(&t234, 0, sizeof t234);
                                                    GM_ST(uint8_t, ((uint8_t *)&t234 + 0), ((uint8_t)27ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t234 + 8), t233);
                                                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t232) + 8), t234);
                                                    goto gm_lb23;
                                                }
gm_lb27:;
                                                {
                                                    uint8_t t235 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
                                                    uint8_t t236 = (uint8_t)(t235 == ((uint8_t)2ULL));
                                                    if (!t236) {
                                                        goto gm_lb28;
                                                    }
                                                    void * t237 = gm_l2;
                                                    gm_t2utdmquh0c0o t238;
                                                    memset(&t238, 0, sizeof t238);
                                                    GM_ST(uint8_t, ((uint8_t *)&t238 + 0), ((uint8_t)6ULL));
                                                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t237) + 8), t238);
                                                    goto gm_lb23;
                                                }
gm_lb28:;
                                                {
                                                    uint8_t t239 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
                                                    uint8_t t240 = (uint8_t)(t239 == ((uint8_t)3ULL));
                                                    if (!t240) {
                                                        goto gm_lb29;
                                                    }
                                                    gm_b16_8 t241 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
                                                    gm_l21 = t241;
                                                    void * t242 = gm_l2;
                                                    gm_b16_8 t243 = gm_l21;
                                                    gm_t2utdmquh0c0o t244;
                                                    memset(&t244, 0, sizeof t244);
                                                    GM_ST(uint8_t, ((uint8_t *)&t244 + 0), ((uint8_t)4ULL));
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t244 + 8), t243);
                                                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t242) + 8), t244);
                                                    goto gm_lb23;
                                                }
gm_lb29:;
                                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 280, 13);
                                            }
gm_lb23:;
                                            F.ret = GM_ZERO(gm_b0_1);
                                            goto gm_fret;
                                        }
gm_lb22:;
                                        goto gm_lb8;
                                    }
gm_lb21:;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 267, 9);
                            }
gm_lb11:;
                        }
gm_lb10:;
                        uint64_t t245 = gm_l11;
                        uint64_t t246 = (uint64_t)((uint64_t)t245 + (uint64_t)((uint64_t)1ULL));
                        gm_l11 = t246;
                    }
                }
                goto gm_ls247;
gm_ll164:;
                if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb8; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb10; }
                }
                goto gm_lad;
gm_ls247:;
gm_lb8:;
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                {
                    void * t248 = gm_l2;
                    uint8_t t249 = GM_LD(uint8_t, ((((uint8_t *)t248) + 8) + 0));
                    uint8_t t250 = (uint8_t)(t249 == ((uint8_t)0ULL));
                    if (!t250) {
                        goto gm_lb31;
                    }
                    memmove(((uint8_t *)&F.l22), ((((uint8_t *)t248) + 8) + 8), 48);
                }
                uint8_t t251 = gm_l3;
                if (!t251) {
                    goto gm_lb31;
                }
                {
                    void * t252 = F.l0;
                    void * t253 = (void *)(((uint8_t *)t252) + 8);
                    gm_t88rcucg1b7uk t254 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l107, t253, GM_CONV(gm_csguankko4lmhd, t254));
                }
                {
                    {
                        uint8_t t255 = GM_LD(uint8_t, (((uint8_t *)&gm_l107) + 0));
                        uint8_t t256 = (uint8_t)(t255 == ((uint8_t)3ULL));
                        if (!t256) {
                            goto gm_lb33;
                        }
                        gm_l106 = ((uint8_t)1);
                        goto gm_lb32;
                    }
gm_lb33:;
                    {
                        gm_l106 = ((uint8_t)0);
                        goto gm_lb32;
                    }
gm_lb34:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 298, 12);
                }
gm_lb32:;
                uint8_t t257 = gm_l106;
                if (t257) {
                    void * t258 = gm_l2;
                    gm_t5sshbe29di0m t259;
                    gm_f_from_int_ofjuoqh((void *)&t259, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t2utdmquh0c0o t260;
                    gm_f_untyped_float_m6lbr0g((void *)&t260, (void *)NULL, cx, NULL, &t259);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t258) + 8), t260);
                } else {
                    void * t261 = F.l0;
                    gm_t88rcucg1b7uk t262 = gm_l4;
                    uint8_t t263 = gm_f_int_fits_imbqv0c((void *)NULL, cx, NULL, t261, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)), t262);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t264 = (uint8_t)!t263;
                    if (t264) {
                        void * t265 = F.l0;
                        gm_tl874t2atnlh3 t266 = gm_l5;
                        gm_b16_8 t267 = gm_f_show_int_ub6npub((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t268 = F.l0;
                        gm_t88rcucg1b7uk t269 = gm_l4;
                        gm_b16_8 t270 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t268, t269);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t271;
                        GM_ST(gm_b16_8, ((uint8_t *)&t271 + 0), t267);
                        GM_ST(gm_b16_8, ((uint8_t *)&t271 + 16), t270);
                        gm_b16_8 t272 = gm_f_format_afagrs5((void *)NULL, cx, NULL, &t271);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t273 = GM_LD(gm_b16_8, ((uint8_t *)&t272));
                        gm_b0_1 t274 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t265, t266, t273);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                }
                goto gm_lb30;
            }
gm_lb31:;
        }
gm_lb30:;
        void * t275 = gm_l2;
        {
            {
                uint8_t t276 = GM_LD(uint8_t, ((((uint8_t *)t275) + 8) + 0));
                uint8_t t277 = (uint8_t)(t276 == ((uint8_t)9ULL));
                if (!t277) {
                    goto gm_lb36;
                }
                gm_t88rcucg1b7uk t278 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t275) + 8) + 8));
                gm_l23 = t278;
                uint8_t t279 = GM_LD(uint8_t, (((((uint8_t *)t275) + 8) + 8) + 4));
                gm_l24 = t279;
                void * t280 = F.l0;
                gm_t88rcucg1b7uk t281 = gm_l23;
                void * t282 = F.l1;
                gm_b16_8 t283 = GM_LD(gm_b16_8, ((uint8_t *)t282));
                gm_t88rcucg1b7uk t284 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t280, t281, t283);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l25 = t284;
                void * t285 = F.l0;
                void * t286 = (void *)(((uint8_t *)t285) + 8);
                gm_t88rcucg1b7uk t287 = gm_l25;
                uint8_t t288 = gm_f_has_param_u9t0efs(t286, GM_CONV(gm_csguankko4lmhd, t287));
                if (t288) {
                    void * t289 = gm_l2;
                    gm_t88rcucg1b7uk t290 = gm_l25;
                    uint8_t t291 = gm_l24;
                    gm_tkn42u7na3t81 t292;
                    GM_ST(uint8_t, (uint8_t *)&t292 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t292 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t292 + 0), t290);
                    GM_ST(uint8_t, ((uint8_t *)&t292 + 4), t291);
                    gm_t2utdmquh0c0o t293;
                    memset(&t293, 0, sizeof t293);
                    GM_ST(uint8_t, ((uint8_t *)&t293 + 0), ((uint8_t)9ULL));
                    GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t293 + 8), t292);
                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t289) + 8), t293);
                } else {
                    {
                        void * t294 = F.l0;
                        gm_t88rcucg1b7uk t295 = gm_l25;
                        gm_f_layout_a5ovnrm((void *)&gm_l26, (void *)NULL, cx, NULL, t294, t295);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t296 = gm_l2;
                        uint8_t t297 = gm_l24;
                        if (t297) {
                            uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                            gm_l108 = t298;
                        } else {
                            uint64_t t299 = GM_LD(uint64_t, ((uint8_t *)&gm_l26));
                            gm_l108 = t299;
                        }
                        uint64_t t300 = gm_l108;
                        gm_tbil905j7kv47 t301;
                        gm_f_from_u64_ud13q5v((void *)&t301, (void *)NULL, cx, NULL, t300);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t2utdmquh0c0o t302;
                        GM_ST(uint8_t, (uint8_t *)&t302 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t302 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t302 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t302 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t302 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t302 + 8), t301);
                        GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t296) + 8), t302);
                    }
                }
                goto gm_lb35;
            }
gm_lb36:;
            {
                uint8_t t303 = GM_LD(uint8_t, ((((uint8_t *)t275) + 8) + 0));
                uint8_t t304 = (uint8_t)(t303 == ((uint8_t)10ULL));
                if (!t304) {
                    goto gm_lb37;
                }
                gm_t88rcucg1b7uk t305 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t275) + 8) + 8));
                gm_l27 = t305;
                uint64_t t306 = GM_LD(uint64_t, (((((uint8_t *)t275) + 8) + 8) + 8));
                gm_l28 = t306;
                void * t307 = F.l0;
                gm_t88rcucg1b7uk t308 = gm_l27;
                void * t309 = F.l1;
                gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)t309));
                gm_t88rcucg1b7uk t311 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t307, t308, t310);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l29 = t311;
                void * t312 = F.l0;
                void * t313 = (void *)(((uint8_t *)t312) + 8);
                gm_t88rcucg1b7uk t314 = gm_l29;
                uint8_t t315 = gm_f_has_param_u9t0efs(t313, GM_CONV(gm_csguankko4lmhd, t314));
                if (t315) {
                    void * t316 = gm_l2;
                    gm_t88rcucg1b7uk t317 = gm_l29;
                    uint64_t t318 = gm_l28;
                    gm_tfbnciphf3261 t319;
                    GM_ST(uint32_t, (uint8_t *)&t319 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t319 + 0), t317);
                    GM_ST(uint64_t, ((uint8_t *)&t319 + 8), t318);
                    gm_t2utdmquh0c0o t320;
                    memset(&t320, 0, sizeof t320);
                    GM_ST(uint8_t, ((uint8_t *)&t320 + 0), ((uint8_t)10ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t320 + 8), t319);
                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t316) + 8), t320);
                } else {
                    void * t321 = gm_l2;
                    void * t322 = F.l0;
                    gm_t88rcucg1b7uk t323 = gm_l29;
                    gm_f_layout_a5ovnrm((void *)&gm_l109, (void *)NULL, cx, NULL, t322, t323);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t324 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l109) + 16));
                    gm_l110 = t324;
                    void * t325 = GM_LD(void *, ((uint8_t *)&gm_l110));
                    uint64_t t326 = GM_LD(uint64_t, (((uint8_t *)&gm_l110) + 8));
                    uint64_t t327 = gm_l28;
                    if ((uintptr_t)t327 >= (uintptr_t)(t326)) gm_trap_index((uintptr_t)t327, t326, gm_src5eu5l4a7gv6s, 319, 47);
                    uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)t325) + (uintptr_t)t327 * 8));
                    gm_tbil905j7kv47 t329;
                    gm_f_from_u64_ud13q5v((void *)&t329, (void *)NULL, cx, NULL, t328);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t2utdmquh0c0o t330;
                    GM_ST(uint8_t, (uint8_t *)&t330 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t330 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t330 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t330 + 56, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t330 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t330 + 8), t329);
                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t321) + 8), t330);
                }
                goto gm_lb35;
            }
gm_lb37:;
            {
                uint8_t t331 = GM_LD(uint8_t, ((((uint8_t *)t275) + 8) + 0));
                uint8_t t332 = (uint8_t)(t331 == ((uint8_t)11ULL));
                if (!t332) {
                    goto gm_lb38;
                }
                gm_t88rcucg1b7uk t333 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t275) + 8) + 8));
                gm_l30 = t333;
                uint8_t t334 = GM_LD(uint8_t, (((((uint8_t *)t275) + 8) + 8) + 4));
                gm_l31 = t334;
                void * t335 = F.l0;
                gm_t88rcucg1b7uk t336 = gm_l30;
                void * t337 = F.l1;
                gm_b16_8 t338 = GM_LD(gm_b16_8, ((uint8_t *)t337));
                gm_t88rcucg1b7uk t339 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t335, t336, t338);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l32 = t339;
                void * t340 = gm_l2;
                {
                    {
                        {
                            void * t341 = F.l0;
                            gm_t88rcucg1b7uk t342 = gm_l32;
                            uint8_t t343 = gm_l31;
                            gm_f_int_limit_nncqn56((void *)&gm_l112, (void *)NULL, cx, NULL, t341, t342, t343);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t344 = (uint8_t)((((uint8_t *)&gm_l112))[48] != 0);
                        if (!t344) {
                            goto gm_lb40;
                        }
                        {
                            memmove(((uint8_t *)&F.l33), ((uint8_t *)&gm_l112), 48);
                        }
                        {
                            gm_tbil905j7kv47 t345 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l33));
                            GM_ST(uint8_t, (uint8_t *)&gm_l111 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l111 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l111 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l111 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&gm_l111 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&gm_l111 + 8), t345);
                        }
                        goto gm_lb39;
                    }
gm_lb40:;
                    gm_t88rcucg1b7uk t346 = gm_l32;
                    uint8_t t347 = gm_l31;
                    gm_tkn42u7na3t81 t348;
                    GM_ST(uint8_t, (uint8_t *)&t348 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t348 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t348 + 0), t346);
                    GM_ST(uint8_t, ((uint8_t *)&t348 + 4), t347);
                    memset(&gm_l111, 0, sizeof gm_l111);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l111 + 0), ((uint8_t)11ULL));
                    GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&gm_l111 + 8), t348);
                }
gm_lb39:;
                memmove((((uint8_t *)t340) + 8), ((uint8_t *)&gm_l111), 64);
                goto gm_lb35;
            }
gm_lb38:;
            {
                uint8_t t349 = GM_LD(uint8_t, ((((uint8_t *)t275) + 8) + 0));
                uint8_t t350 = (uint8_t)(t349 == ((uint8_t)12ULL));
                if (!t350) {
                    goto gm_lb41;
                }
                gm_t88rcucg1b7uk t351 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t275) + 8) + 8));
                gm_l34 = t351;
                void * t352 = F.l0;
                gm_t88rcucg1b7uk t353 = gm_l34;
                void * t354 = F.l1;
                gm_b16_8 t355 = GM_LD(gm_b16_8, ((uint8_t *)t354));
                gm_t88rcucg1b7uk t356 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t352, t353, t355);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l35 = t356;
                void * t357 = gm_l2;
                void * t358 = F.l0;
                void * t359 = (void *)(((uint8_t *)t358) + 8);
                gm_t88rcucg1b7uk t360 = gm_l35;
                uint8_t t361 = gm_f_has_param_u9t0efs(t359, GM_CONV(gm_csguankko4lmhd, t360));
                if (t361) {
                    gm_t88rcucg1b7uk t362 = gm_l35;
                    memset(&gm_l113, 0, sizeof gm_l113);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l113 + 0), ((uint8_t)12ULL));
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l113 + 8), t362);
                } else {
                    void * t363 = F.l0;
                    gm_t88rcucg1b7uk t364 = gm_l35;
                    gm_b16_8 t365 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t363, t364);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&gm_l113, 0, sizeof gm_l113);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l113 + 0), ((uint8_t)4ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l113 + 8), t365);
                }
                memmove((((uint8_t *)t357) + 8), ((uint8_t *)&gm_l113), 64);
                goto gm_lb35;
            }
gm_lb41:;
            {
                uint8_t t366 = GM_LD(uint8_t, ((((uint8_t *)t275) + 8) + 0));
                uint8_t t367 = (uint8_t)(t366 == ((uint8_t)13ULL));
                if (!t367) {
                    goto gm_lb42;
                }
                gm_t88rcucg1b7uk t368 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t275) + 8) + 8));
                gm_l36 = t368;
                gm_t88rcucg1b7uk t369 = GM_LD(gm_t88rcucg1b7uk, (((((uint8_t *)t275) + 8) + 8) + 4));
                gm_l37 = t369;
                uint8_t t370 = GM_LD(uint8_t, (((((uint8_t *)t275) + 8) + 8) + 8));
                gm_l38 = t370;
                void * t371 = F.l0;
                gm_t88rcucg1b7uk t372 = gm_l36;
                void * t373 = F.l1;
                gm_b16_8 t374 = GM_LD(gm_b16_8, ((uint8_t *)t373));
                gm_t88rcucg1b7uk t375 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t371, t372, t374);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l39 = t375;
                void * t376 = F.l0;
                gm_t88rcucg1b7uk t377 = gm_l37;
                void * t378 = F.l1;
                gm_b16_8 t379 = GM_LD(gm_b16_8, ((uint8_t *)t378));
                gm_t88rcucg1b7uk t380 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t376, t377, t379);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l40 = t380;
                void * t381 = gm_l2;
                void * t382 = F.l0;
                void * t383 = (void *)(((uint8_t *)t382) + 8);
                gm_t88rcucg1b7uk t384 = gm_l39;
                uint8_t t385 = gm_f_has_param_u9t0efs(t383, GM_CONV(gm_csguankko4lmhd, t384));
                if (t385) {
                    gm_l115 = ((uint8_t)1);
                } else {
                    void * t386 = F.l0;
                    void * t387 = (void *)(((uint8_t *)t386) + 8);
                    gm_t88rcucg1b7uk t388 = gm_l40;
                    uint8_t t389 = gm_f_has_param_u9t0efs(t387, GM_CONV(gm_csguankko4lmhd, t388));
                    gm_l115 = t389;
                }
                uint8_t t390 = gm_l115;
                if (t390) {
                    gm_t88rcucg1b7uk t391 = gm_l39;
                    gm_t88rcucg1b7uk t392 = gm_l40;
                    uint8_t t393 = gm_l38;
                    gm_t3rcjibl8kkg4 t394;
                    GM_ST(uint8_t, (uint8_t *)&t394 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t394 + 10, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t394 + 0), t391);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t394 + 4), t392);
                    GM_ST(uint8_t, ((uint8_t *)&t394 + 8), t393);
                    memset(&gm_l114, 0, sizeof gm_l114);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l114 + 0), ((uint8_t)13ULL));
                    GM_ST(gm_t3rcjibl8kkg4, ((uint8_t *)&gm_l114 + 8), t394);
                } else {
                    gm_t88rcucg1b7uk t395 = gm_l39;
                    gm_t88rcucg1b7uk t396 = gm_l40;
                    uint8_t t397 = (gm_eq9m6mvtmgde(((uint8_t *)&t395), ((uint8_t *)&t396)));
                    uint8_t t398 = gm_l38;
                    uint8_t t399 = (!(t397 == t398));
                    memset(&gm_l114, 0, sizeof gm_l114);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l114 + 0), ((uint8_t)3ULL));
                    GM_ST(uint8_t, ((uint8_t *)&gm_l114 + 8), t399);
                }
                memmove((((uint8_t *)t381) + 8), ((uint8_t *)&gm_l114), 64);
                goto gm_lb35;
            }
gm_lb42:;
            {
                goto gm_lb35;
            }
gm_lb43:;
            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 304, 5);
        }
gm_lb35:;
    }
    {
        {
            {
                void * t400 = gm_l2;
                uint8_t t401 = GM_LD(uint8_t, ((((uint8_t *)t400) + 8) + 0));
                uint8_t t402 = (uint8_t)(t401 == ((uint8_t)2ULL));
                if (!t402) {
                    goto gm_lb45;
                }
                void * t403 = GM_LD(void *, ((((uint8_t *)t400) + 8) + 8));
                gm_l41 = t403;
                {
                    {
                        {
                            void * t404 = F.l0;
                            void * t405 = (void *)(((uint8_t *)t404) + 8);
                            gm_t88rcucg1b7uk t406 = gm_l4;
                            gm_f_kind_jcnt4hm((void *)&gm_l116, t405, GM_CONV(gm_csguankko4lmhd, t406));
                        }
                        uint8_t t407 = GM_LD(uint8_t, (((uint8_t *)&gm_l116) + 0));
                        uint8_t t408 = (uint8_t)(t407 == ((uint8_t)3ULL));
                        if (!t408) {
                            goto gm_lb47;
                        }
                        uint16_t t409 = GM_LD(uint16_t, (((uint8_t *)&gm_l116) + 8));
                        gm_l42 = t409;
                        {
                            void * t410 = gm_l41;
                            uint16_t t411 = gm_l42;
                            double t412 = gm_f_to_float_o1iop8t((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)t410)), t411);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l43 = t412;
                        }
                        double t413 = gm_l43;
                        double t414 = gm_l43;
                        double t415 = (t413 - t414);
                        uint8_t t416 = (!(t415 == ((double)0e0)));
                        if (t416) {
                            void * t417 = F.l0;
                            gm_tl874t2atnlh3 t418 = gm_l5;
                            void * t419 = F.l0;
                            gm_t88rcucg1b7uk t420 = gm_l4;
                            gm_b16_8 t421 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t419, t420);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t422;
                            GM_ST(gm_b16_8, ((uint8_t *)&t422 + 0), t421);
                            gm_b16_8 t423 = gm_f_format_r4smojn((void *)NULL, cx, NULL, t422);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t424 = GM_LD(gm_b16_8, ((uint8_t *)&t423));
                            gm_b0_1 t425 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t417, t418, t424);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t426 = gm_l2;
                            double t427 = gm_l43;
                            gm_t2utdmquh0c0o t428;
                            memset(&t428, 0, sizeof t428);
                            GM_ST(uint8_t, ((uint8_t *)&t428 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t428 + 8), t427);
                            GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t426) + 8), t428);
                        }
                        goto gm_lb46;
                    }
gm_lb47:;
                    void * t429 = F.l0;
                    gm_tl874t2atnlh3 t430 = gm_l5;
                    void * t431 = F.l0;
                    gm_t88rcucg1b7uk t432 = gm_l4;
                    gm_b16_8 t433 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t431, t432);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t434;
                    GM_ST(gm_b16_8, ((uint8_t *)&t434 + 0), t433);
                    gm_b16_8 t435 = gm_f_format_ht23jk8((void *)NULL, cx, NULL, t434);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t436 = GM_LD(gm_b16_8, ((uint8_t *)&t435));
                    gm_b0_1 t437 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t429, t430, t436);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb46:;
                goto gm_lb44;
            }
gm_lb45:;
        }
gm_lb44:;
        {
            {
                void * t438 = gm_l2;
                uint8_t t439 = GM_LD(uint8_t, ((((uint8_t *)t438) + 8) + 0));
                uint8_t t440 = (uint8_t)(t439 == ((uint8_t)60ULL));
                if (!t440) {
                    goto gm_lb49;
                }
                memmove(((uint8_t *)&F.l44), ((((uint8_t *)t438) + 8) + 8), 40);
                gm_l46 = ((uint64_t)0ULL);
                uint64_t t441 = GM_LD(uint64_t, ((((uint8_t *)&F.l44) + 8) + 8));
                gm_l45 = t441;
                {
                    for (;;) {
                        uint64_t t443 = gm_l46;
                        uint64_t t444 = gm_l45;
                        uint8_t t445 = (t443 < t444);
                        if (!t445) {
                            goto gm_lb50;
                        }
                        {
                            {
                                {
                                    uint64_t t446 = gm_l46;
                                    gm_l47 = t446;
                                    {
                                        {
                                            void * t447 = GM_LD(void *, (((uint8_t *)&F.l44) + 8));
                                            uint64_t t448 = GM_LD(uint64_t, ((((uint8_t *)&F.l44) + 8) + 8));
                                            uint64_t t449 = gm_l47;
                                            uint8_t t450 = GM_LD(uint8_t, ((((uint8_t *)t447) + (uintptr_t)t449 * 32) + 0));
                                            uint8_t t451 = (uint8_t)(t450 == ((uint8_t)1ULL));
                                            if (!t451) {
                                                goto gm_lb56;
                                            }
                                            gm_b16_8 t452 = GM_LD(gm_b16_8, ((((uint8_t *)t447) + (uintptr_t)t449 * 32) + 8));
                                            gm_l48 = t452;
                                            void * t453 = GM_LD(void *, (((((uint8_t *)t447) + (uintptr_t)t449 * 32) + 8) + 16));
                                            gm_l49 = t453;
                                            void * t454 = F.l0;
                                            void * t455 = F.l0;
                                            void * t456 = gm_l49;
                                            gm_t88rcucg1b7uk t457 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t456));
                                            void * t458 = F.l1;
                                            gm_b16_8 t459 = GM_LD(gm_b16_8, ((uint8_t *)t458));
                                            gm_t88rcucg1b7uk t460 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t455, t457, t459);
                                            if (gm_unw.kind) {
                                                goto gm_ll442;
                                            }
                                            gm_b16_8 t461 = gm_f_handlers_of_type_5gareb4((void *)NULL, cx, NULL, t454, t460);
                                            if (gm_unw.kind) {
                                                goto gm_ll442;
                                            }
                                            gm_l50 = t461;
                                            {
                                                gm_trqfvmjtt4sij t462;
                                                gm_f_list_go2qg0b((void *)&t462, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_ll442;
                                                }
                                                F.l51 = t462;
                                            }
                                            gm_b16_8 t463 = gm_l50;
                                            gm_l52 = t463;
                                            gm_l53 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t465 = gm_l53;
                                                    uint64_t t466 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                                    uint8_t t467 = (t465 < t466);
                                                    if (!t467) {
                                                        goto gm_lb57;
                                                    }
                                                    {
                                                        void * t468 = GM_LD(void *, ((uint8_t *)&gm_l52));
                                                        uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                                        uint64_t t470 = gm_l53;
                                                        {
                                                            {
                                                                uint32_t t471 = GM_LD(uint32_t, (((uint8_t *)t468) + (uintptr_t)t470 * 4));
                                                                gm_l54 = t471;
                                                                gm_b16_8 t472 = gm_l48;
                                                                gm_l55 = t472;
                                                                gm_l56 = ((uint64_t)0ULL);
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t474 = gm_l56;
                                                                        uint64_t t475 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                        uint8_t t476 = (t474 < t475);
                                                                        if (!t476) {
                                                                            goto gm_lb62;
                                                                        }
                                                                        {
                                                                            void * t477 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                                                            uint64_t t478 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                            uint64_t t479 = gm_l56;
                                                                            {
                                                                                {
                                                                                    uint32_t t480 = GM_LD(uint32_t, (((uint8_t *)t477) + (uintptr_t)t479 * 4));
                                                                                    gm_l57 = t480;
                                                                                    void * t481 = F.l0;
                                                                                    void * t482 = GM_LD(void *, (((uint8_t *)t481) + 656));
                                                                                    uint64_t t483 = GM_LD(uint64_t, ((((uint8_t *)t481) + 656) + 8));
                                                                                    uint32_t t484 = gm_l57;
                                                                                    if ((uintptr_t)t484 >= (uintptr_t)(t483)) gm_trap_index((uintptr_t)t484, t483, gm_src5eu5l4a7gv6s, 358, 28);
                                                                                    uint32_t t485 = GM_LD(uint32_t, (((uint8_t *)t482) + (uintptr_t)t484 * 72));
                                                                                    void * t486 = F.l0;
                                                                                    void * t487 = GM_LD(void *, (((uint8_t *)t486) + 656));
                                                                                    uint64_t t488 = GM_LD(uint64_t, ((((uint8_t *)t486) + 656) + 8));
                                                                                    uint32_t t489 = gm_l54;
                                                                                    if ((uintptr_t)t489 >= (uintptr_t)(t488)) gm_trap_index((uintptr_t)t489, t488, gm_src5eu5l4a7gv6s, 358, 62);
                                                                                    uint32_t t490 = GM_LD(uint32_t, (((uint8_t *)t487) + (uintptr_t)t489 * 72));
                                                                                    uint8_t t491 = ((t485 == t490));
                                                                                    if (t491) {
                                                                                        void * t492 = (void *)((uint8_t *)&F.l51);
                                                                                        uint32_t t493 = gm_l54;
                                                                                        gm_b0_1 t494 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t492, t493);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll473;
                                                                                        }
                                                                                    }
                                                                                    goto gm_lb65;
                                                                                }
gm_lb66:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 357, 21);
                                                                            }
gm_lb65:;
                                                                        }
gm_lb64:;
                                                                        uint64_t t495 = gm_l56;
                                                                        uint64_t t496 = (uint64_t)((uint64_t)t495 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l56 = t496;
                                                                    }
                                                                }
                                                                goto gm_ls497;
gm_ll473:;
                                                                if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                                                if (gm_unw.kind == GM_BREAK) {
                                                                gm_unw.kind = GM_NONE; goto gm_lb62; }
                                                                if (gm_unw.kind == GM_CONTINUE) {
                                                                gm_unw.kind = GM_NONE; goto gm_lb64; }
                                                                }
                                                                goto gm_ll464;
gm_ls497:;
gm_lb62:;
                                                                goto gm_lb60;
                                                            }
gm_lb61:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 356, 17);
                                                        }
gm_lb60:;
                                                    }
gm_lb59:;
                                                    uint64_t t498 = gm_l53;
                                                    uint64_t t499 = (uint64_t)((uint64_t)t498 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l53 = t499;
                                                }
                                            }
                                            goto gm_ls500;
gm_ll464:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb57; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb59; }
                                            }
                                            goto gm_ll442;
gm_ls500:;
gm_lb57:;
                                            {
                                                void * t501 = GM_LD(void *, (((uint8_t *)&F.l44) + 8));
                                                uint64_t t502 = GM_LD(uint64_t, ((((uint8_t *)&F.l44) + 8) + 8));
                                                uint64_t t503 = gm_l47;
                                                uint64_t t504 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                                uint8_t t505 = ((t504 == ((uint64_t)0ULL)));
                                                if (t505) {
                                                    gm_b16_8 t506 = gm_l50;
                                                    gm_l117 = t506;
                                                } else {
                                                    gm_b16_8 t507 = GM_LD(gm_b16_8, ((uint8_t *)&F.l51));
                                                    gm_l117 = t507;
                                                }
                                                gm_b16_8 t508 = gm_l117;
                                                void * t509 = gm_l49;
                                                gm_tpe1hv3fekn05 t510;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t510 + 0), t508);
                                                GM_ST(void *, ((uint8_t *)&t510 + 16), t509);
                                                gm_t4lnf71mruqpt t511;
                                                GM_ST(uint8_t, (uint8_t *)&t511 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t511 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t511 + 4, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t511 + 0), ((uint8_t)1ULL));
                                                GM_ST(gm_tpe1hv3fekn05, ((uint8_t *)&t511 + 8), t510);
                                                GM_ST(gm_t4lnf71mruqpt, (((uint8_t *)t501) + (uintptr_t)t503 * 32), t511);
                                            }
                                            goto gm_lb55;
                                        }
gm_lb56:;
                                    }
gm_lb55:;
                                    goto gm_lb53;
                                }
gm_lb54:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 351, 9);
                            }
gm_lb53:;
                        }
gm_lb52:;
                        uint64_t t512 = gm_l46;
                        uint64_t t513 = (uint64_t)((uint64_t)t512 + (uint64_t)((uint64_t)1ULL));
                        gm_l46 = t513;
                    }
                }
                goto gm_ls514;
gm_ll442:;
                if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb50; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb52; }
                }
                goto gm_lad;
gm_ls514:;
gm_lb50:;
                goto gm_lb48;
            }
gm_lb49:;
        }
gm_lb48:;
    }
    {
        {
            {
                void * t515 = gm_l2;
                uint8_t t516 = GM_LD(uint8_t, ((((uint8_t *)t515) + 8) + 0));
                uint8_t t517 = (uint8_t)(t516 == ((uint8_t)57ULL));
                if (!t517) {
                    goto gm_lb68;
                }
                void * t518 = GM_LD(void *, ((((uint8_t *)t515) + 8) + 8));
                gm_l58 = t518;
                void * t519 = gm_l58;
                void * t520 = GM_LD(void *, (((uint8_t *)t519) + 40));
                uint8_t t521 = GM_LD(uint8_t, ((((uint8_t *)t520) + 8) + 0));
                uint8_t t522 = (uint8_t)(t521 == ((uint8_t)8ULL));
                if (!t522) {
                    goto gm_lb68;
                }
                uint32_t t523 = GM_LD(uint32_t, ((((uint8_t *)t520) + 8) + 8));
                gm_l59 = t523;
                void * t524 = F.l1;
                gm_b16_8 t525 = GM_LD(gm_b16_8, (((uint8_t *)t524) + 120));
                gm_l60 = t525;
                gm_l61 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t527 = gm_l61;
                        uint64_t t528 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                        uint8_t t529 = (t527 < t528);
                        if (!t529) {
                            goto gm_lb69;
                        }
                        {
                            void * t530 = GM_LD(void *, ((uint8_t *)&gm_l60));
                            uint64_t t531 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                            uint64_t t532 = gm_l61;
                            {
                                {
                                    gm_tl874t2atnlh3 t533 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t530) + (uintptr_t)t532 * 12));
                                    gm_l62 = t533;
                                    uint32_t t534 = GM_LD(uint32_t, ((uint8_t *)&gm_l62));
                                    uint32_t t535 = gm_l59;
                                    uint8_t t536 = ((t534 == t535));
                                    if (t536) {
                                        void * t537 = gm_l58;
                                        void * t538 = F.l0;
                                        void * t539 = (void *)(((uint8_t *)t538) + 8);
                                        gm_tlehlk3mrhb8h t540;
                                        memset(&t540, 0, sizeof t540);
                                        GM_ST(uint8_t, ((uint8_t *)&t540 + 0), ((uint8_t)7ULL));
                                        gm_t88rcucg1b7uk t541 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t539, &t540);
                                        if (gm_unw.kind) {
                                            goto gm_ll526;
                                        }
                                        uint32_t t542 = GM_LD(uint32_t, (((uint8_t *)&gm_l62) + 4));
                                        void * t543 = gm_l58;
                                        void * t544 = GM_LD(void *, (((uint8_t *)t543) + 40));
                                        gm_tl874t2atnlh3 t545 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t544) + 72));
                                        gm_t2utdmquh0c0o t546;
                                        memset(&t546, 0, sizeof t546);
                                        GM_ST(uint8_t, ((uint8_t *)&t546 + 0), ((uint8_t)15ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t546 + 8), t542);
                                        void * t547 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t541, &t546, t545);
                                        if (gm_unw.kind) {
                                            goto gm_ll526;
                                        }
                                        GM_ST(void *, (((uint8_t *)t537) + 40), t547);
                                    }
                                    goto gm_lb72;
                                }
gm_lb73:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 367, 9);
                            }
gm_lb72:;
                        }
gm_lb71:;
                        uint64_t t548 = gm_l61;
                        uint64_t t549 = (uint64_t)((uint64_t)t548 + (uint64_t)((uint64_t)1ULL));
                        gm_l61 = t549;
                    }
                }
                goto gm_ls550;
gm_ll526:;
                if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb69; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb71; }
                }
                goto gm_lad;
gm_ls550:;
gm_lb69:;
                goto gm_lb67;
            }
gm_lb68:;
        }
gm_lb67:;
        void * t551 = gm_l2;
        {
            {
                uint8_t t552 = GM_LD(uint8_t, ((((uint8_t *)t551) + 8) + 0));
                uint8_t t553 = (uint8_t)(t552 == ((uint8_t)35ULL));
                if (!t553) {
                    goto gm_lb75;
                }
                uint8_t t554 = GM_LD(uint8_t, (((((uint8_t *)t551) + 8) + 8) + 0));
                uint8_t t555 = (uint8_t)(t554 == ((uint8_t)0ULL));
                if (!t555) {
                    goto gm_lb75;
                }
                uint32_t t556 = GM_LD(uint32_t, (((((uint8_t *)t551) + 8) + 8) + 8));
                gm_l63 = t556;
                gm_b16_8 t557 = GM_LD(gm_b16_8, (((((uint8_t *)t551) + 8) + 8) + 40));
                gm_l64 = t557;
                {
                    void * t558 = gm_l2;
                    void * t559 = F.l0;
                    void * t560 = F.l1;
                    uint32_t t561 = gm_l63;
                    gm_b16_8 t562 = gm_l64;
                    gm_f_forward_call_qat9d2e((void *)&gm_l119, (void *)NULL, cx, NULL, t559, t560, t561, t562);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t563 = (uint8_t)((((uint8_t *)&gm_l119))[64] != 0);
                    if (t563) {
                        memmove(((uint8_t *)&gm_l118), ((uint8_t *)&gm_l119), 64);
                    } else {
                        void * t564 = F.l0;
                        void * t565 = F.l1;
                        uint32_t t566 = gm_l63;
                        uint32_t t567 = gm_f_mono_fn_aj1vgri((void *)NULL, cx, NULL, t564, t565, t566);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t568 = gm_l64;
                        gm_tsth9qu1dv0g3 t569;
                        memset(&t569, 0, sizeof t569);
                        GM_ST(uint8_t, ((uint8_t *)&t569 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t569 + 8), t567);
                        gm_to76jli3bqddq t570;
                        GM_ST(gm_tsth9qu1dv0g3, ((uint8_t *)&t570 + 0), t569);
                        GM_ST(gm_b16_8, ((uint8_t *)&t570 + 40), t568);
                        GM_ST(uint8_t, (uint8_t *)&gm_l118 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l118 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l118 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l118 + 0), ((uint8_t)35ULL));
                        GM_ST(gm_to76jli3bqddq, ((uint8_t *)&gm_l118 + 8), t570);
                    }
                    memmove((((uint8_t *)t558) + 8), ((uint8_t *)&gm_l118), 64);
                }
                goto gm_lb74;
            }
gm_lb75:;
            {
                uint8_t t571 = GM_LD(uint8_t, ((((uint8_t *)t551) + 8) + 0));
                uint8_t t572 = (uint8_t)(t571 == ((uint8_t)35ULL));
                if (!t572) {
                    goto gm_lb76;
                }
                uint8_t t573 = GM_LD(uint8_t, (((((uint8_t *)t551) + 8) + 8) + 0));
                uint8_t t574 = (uint8_t)(t573 == ((uint8_t)1ULL));
                if (!t574) {
                    goto gm_lb76;
                }
                {
                    memmove(((uint8_t *)&gm_l65), (((((uint8_t *)t551) + 8) + 8) + 8), 24);
                }
                uint32_t t575 = GM_LD(uint32_t, ((((((uint8_t *)t551) + 8) + 8) + 8) + 24));
                gm_l66 = t575;
                gm_b16_8 t576 = GM_LD(gm_b16_8, (((((uint8_t *)t551) + 8) + 8) + 40));
                gm_l67 = t576;
                {
                    void * t577 = gm_l2;
                    void * t578 = F.l0;
                    void * t579 = (void *)((uint8_t *)&gm_l65);
                    void * t580 = F.l1;
                    gm_b16_8 t581 = GM_LD(gm_b16_8, ((uint8_t *)t580));
                    gm_tiilmfd16v3fc t582;
                    gm_f_subst_eref_kf9o1q5((void *)&t582, (void *)NULL, cx, NULL, t578, t579, t581);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t583 = gm_l66;
                    gm_t419mo45g7j0a t584;
                    GM_ST(uint32_t, (uint8_t *)&t584 + 28, 0);
                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t584 + 0), t582);
                    GM_ST(uint32_t, ((uint8_t *)&t584 + 24), t583);
                    gm_b16_8 t585 = gm_l67;
                    gm_tsth9qu1dv0g3 t586;
                    GM_ST(uint8_t, (uint8_t *)&t586 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t586 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t586 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t586 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&t586 + 8), t584);
                    gm_to76jli3bqddq t587;
                    GM_ST(gm_tsth9qu1dv0g3, ((uint8_t *)&t587 + 0), t586);
                    GM_ST(gm_b16_8, ((uint8_t *)&t587 + 40), t585);
                    gm_t2utdmquh0c0o t588;
                    GM_ST(uint8_t, (uint8_t *)&t588 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t588 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t588 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t588 + 0), ((uint8_t)35ULL));
                    GM_ST(gm_to76jli3bqddq, ((uint8_t *)&t588 + 8), t587);
                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t577) + 8), t588);
                }
                goto gm_lb74;
            }
gm_lb76:;
            {
                uint8_t t589 = GM_LD(uint8_t, ((((uint8_t *)t551) + 8) + 0));
                uint8_t t590 = (uint8_t)(t589 == ((uint8_t)27ULL));
                if (!t590) {
                    goto gm_lb77;
                }
                uint32_t t591 = GM_LD(uint32_t, ((((uint8_t *)t551) + 8) + 8));
                gm_l68 = t591;
                void * t592 = gm_l2;
                void * t593 = F.l0;
                void * t594 = F.l1;
                uint32_t t595 = gm_l68;
                uint32_t t596 = gm_f_mono_fn_aj1vgri((void *)NULL, cx, NULL, t593, t594, t595);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t2utdmquh0c0o t597;
                memset(&t597, 0, sizeof t597);
                GM_ST(uint8_t, ((uint8_t *)&t597 + 0), ((uint8_t)27ULL));
                GM_ST(uint32_t, ((uint8_t *)&t597 + 8), t596);
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t592) + 8), t597);
                goto gm_lb74;
            }
gm_lb77:;
            {
                uint8_t t598 = GM_LD(uint8_t, ((((uint8_t *)t551) + 8) + 0));
                uint8_t t599 = (uint8_t)(t598 == ((uint8_t)28ULL));
                if (!t599) {
                    goto gm_lb78;
                }
                uint32_t t600 = GM_LD(uint32_t, ((((uint8_t *)t551) + 8) + 8));
                gm_l69 = t600;
                void * t601 = gm_l2;
                void * t602 = F.l0;
                void * t603 = F.l1;
                uint32_t t604 = gm_l69;
                uint32_t t605 = gm_f_mono_fn_aj1vgri((void *)NULL, cx, NULL, t602, t603, t604);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t2utdmquh0c0o t606;
                memset(&t606, 0, sizeof t606);
                GM_ST(uint8_t, ((uint8_t *)&t606 + 0), ((uint8_t)28ULL));
                GM_ST(uint32_t, ((uint8_t *)&t606 + 8), t605);
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t601) + 8), t606);
                goto gm_lb74;
            }
gm_lb78:;
            {
                uint8_t t607 = GM_LD(uint8_t, ((((uint8_t *)t551) + 8) + 0));
                uint8_t t608 = (uint8_t)(t607 == ((uint8_t)29ULL));
                if (!t608) {
                    goto gm_lb79;
                }
                uint32_t t609 = GM_LD(uint32_t, ((((uint8_t *)t551) + 8) + 8));
                gm_l70 = t609;
                void * t610 = gm_l2;
                void * t611 = F.l0;
                void * t612 = F.l1;
                uint32_t t613 = gm_l70;
                uint32_t t614 = gm_f_mono_handler_38b78qh((void *)NULL, cx, NULL, t611, t612, t613);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t2utdmquh0c0o t615;
                memset(&t615, 0, sizeof t615);
                GM_ST(uint8_t, ((uint8_t *)&t615 + 0), ((uint8_t)29ULL));
                GM_ST(uint32_t, ((uint8_t *)&t615 + 8), t614);
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t610) + 8), t615);
                goto gm_lb74;
            }
gm_lb79:;
            {
                uint8_t t616 = GM_LD(uint8_t, ((((uint8_t *)t551) + 8) + 0));
                uint8_t t617 = (uint8_t)(t616 == ((uint8_t)56ULL));
                if (!t617) {
                    goto gm_lb80;
                }
                void * t618 = GM_LD(void *, ((((uint8_t *)t551) + 8) + 8));
                gm_l71 = t618;
                {
                    {
                        {
                            void * t619 = gm_l71;
                            uint8_t t620 = GM_LD(uint8_t, (((uint8_t *)t619) + 0));
                            uint8_t t621 = (uint8_t)(t620 == ((uint8_t)0ULL));
                            if (!t621) {
                                goto gm_lb82;
                            }
                            memmove(((uint8_t *)&gm_l72), (((uint8_t *)t619) + 8), 24);
                            uint32_t t622 = GM_LD(uint32_t, ((((uint8_t *)t619) + 8) + 24));
                            gm_l73 = t622;
                        }
                        {
                            void * t623 = gm_l71;
                            void * t624 = F.l0;
                            void * t625 = (void *)((uint8_t *)&gm_l72);
                            void * t626 = F.l1;
                            gm_b16_8 t627 = GM_LD(gm_b16_8, ((uint8_t *)t626));
                            gm_tiilmfd16v3fc t628;
                            gm_f_subst_eref_kf9o1q5((void *)&t628, (void *)NULL, cx, NULL, t624, t625, t627);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint32_t t629 = gm_l73;
                            gm_t419mo45g7j0a t630;
                            GM_ST(uint32_t, (uint8_t *)&t630 + 28, 0);
                            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t630 + 0), t628);
                            GM_ST(uint32_t, ((uint8_t *)&t630 + 24), t629);
                            gm_th1g69d7vpipg t631;
                            GM_ST(uint8_t, (uint8_t *)&t631 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t631 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t631 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t631 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&t631 + 8), t630);
                            GM_ST(gm_th1g69d7vpipg, ((uint8_t *)t623), t631);
                        }
                        goto gm_lb81;
                    }
gm_lb82:;
                }
gm_lb81:;
                goto gm_lb74;
            }
gm_lb80:;
            {
                goto gm_lb74;
            }
gm_lb83:;
            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 371, 5);
        }
gm_lb74:;
    }
    {
        gm_trqfvmjtt4sij t632;
        gm_f_list_5dhgg4i((void *)&t632, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l74 = t632;
        {
            {
                void * t633 = gm_l2;
                uint8_t t634 = GM_LD(uint8_t, ((((uint8_t *)t633) + 8) + 0));
                uint8_t t635 = (uint8_t)(t634 == ((uint8_t)56ULL));
                if (!t635) {
                    goto gm_lb85;
                }
                void * t636 = GM_LD(void *, ((((uint8_t *)t633) + 8) + 8));
                gm_l75 = t636;
                void * t637 = F.l1;
                uint64_t t638 = GM_LD(uint64_t, (((uint8_t *)t637) + 8));
                uint8_t t639 = (t638 > ((uint64_t)0ULL));
                if (!t639) {
                    goto gm_lb85;
                }
                gm_l77 = ((uint64_t)0ULL);
                void * t640 = gm_l75;
                uint64_t t641 = GM_LD(uint64_t, ((((uint8_t *)t640) + 56) + 8));
                void * t642 = gm_l75;
                uint64_t t643 = GM_LD(uint64_t, ((((uint8_t *)t642) + 72) + 8));
                uint64_t t644 = (t641 < t643 ? t641 : t643);
                gm_l76 = t644;
                {
                    for (;;) {
                        uint64_t t646 = gm_l77;
                        uint64_t t647 = gm_l76;
                        uint8_t t648 = (t646 < t647);
                        if (!t648) {
                            goto gm_lb86;
                        }
                        {
                            {
                                {
                                    uint64_t t649 = gm_l77;
                                    gm_l78 = t649;
                                    void * t650 = F.l0;
                                    void * t651 = (void *)(((uint8_t *)t650) + 8);
                                    void * t652 = gm_l75;
                                    void * t653 = GM_LD(void *, (((uint8_t *)t652) + 72));
                                    uint64_t t654 = GM_LD(uint64_t, ((((uint8_t *)t652) + 72) + 8));
                                    uint64_t t655 = gm_l78;
                                    if ((uintptr_t)t655 >= (uintptr_t)(t654)) gm_trap_index((uintptr_t)t655, t654, gm_src5eu5l4a7gv6s, 385, 32);
                                    gm_t88rcucg1b7uk t656 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t653) + (uintptr_t)t655 * 88));
                                    uint8_t t657 = gm_f_has_param_u9t0efs(t651, GM_CONV(gm_csguankko4lmhd, t656));
                                    if (t657) {
                                        void * t658 = (void *)((uint8_t *)&F.l74);
                                        uint64_t t659 = gm_l78;
                                        gm_b0_1 t660 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t658, t659);
                                        if (gm_unw.kind) {
                                            goto gm_ll645;
                                        }
                                    }
                                    goto gm_lb89;
                                }
gm_lb90:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 384, 9);
                            }
gm_lb89:;
                        }
gm_lb88:;
                        uint64_t t661 = gm_l77;
                        uint64_t t662 = (uint64_t)((uint64_t)t661 + (uint64_t)((uint64_t)1ULL));
                        gm_l77 = t662;
                    }
                }
                goto gm_ls663;
gm_ll645:;
                if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb86; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb88; }
                }
                goto gm_lad;
gm_ls663:;
gm_lb86:;
                goto gm_lb84;
            }
gm_lb85:;
        }
gm_lb84:;
        void * t664 = gm_l2;
        gm_closure t665 = ((gm_closure){(void *)gm_f_fn_o05n5oo, (void *)&F.h, cx});
        gm_f_for_each_child_fm49s73(t664, t665);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t666 = gm_l2;
        {
            {
                uint8_t t667 = GM_LD(uint8_t, ((((uint8_t *)t666) + 8) + 0));
                uint8_t t668 = (uint8_t)(t667 == ((uint8_t)45ULL));
                if (!t668) {
                    goto gm_lb92;
                }
                gm_b16_8 t669 = GM_LD(gm_b16_8, (((((uint8_t *)t666) + 8) + 8) + 8));
                gm_l79 = t669;
                gm_b16_8 t670 = gm_l79;
                gm_l80 = t670;
                gm_l81 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t672 = gm_l81;
                        uint64_t t673 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                        uint8_t t674 = (t672 < t673);
                        if (!t674) {
                            goto gm_lb93;
                        }
                        {
                            void * t675 = GM_LD(void *, ((uint8_t *)&gm_l80));
                            uint64_t t676 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                            uint64_t t677 = gm_l81;
                            {
                                {
                                    memmove(((uint8_t *)&gm_l82), (((uint8_t *)t675) + (uintptr_t)t677 * 24), 24);
                                    void * t678 = F.l0;
                                    void * t679 = F.l1;
                                    void * t680 = GM_LD(void *, ((uint8_t *)&gm_l82));
                                    gm_b0_1 t681 = gm_f_mono_pat_lipeb0h((void *)NULL, cx, NULL, t678, t679, t680);
                                    if (gm_unw.kind) {
                                        goto gm_ll671;
                                    }
                                    goto gm_lb96;
                                }
gm_lb97:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 390, 28);
                            }
gm_lb96:;
                        }
gm_lb95:;
                        uint64_t t682 = gm_l81;
                        uint64_t t683 = (uint64_t)((uint64_t)t682 + (uint64_t)((uint64_t)1ULL));
                        gm_l81 = t683;
                    }
                }
                goto gm_ls684;
gm_ll671:;
                if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb93; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb95; }
                }
                goto gm_lad;
gm_ls684:;
gm_lb93:;
                goto gm_lb91;
            }
gm_lb92:;
            {
                uint8_t t685 = GM_LD(uint8_t, ((((uint8_t *)t666) + 8) + 0));
                uint8_t t686 = (uint8_t)(t685 == ((uint8_t)48ULL));
                if (!t686) {
                    goto gm_lb98;
                }
                memmove(((uint8_t *)&gm_l83), ((((uint8_t *)t666) + 8) + 8), 32);
                void * t687 = F.l0;
                void * t688 = F.l1;
                gm_b16_8 t689 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l83));
                gm_b0_1 t690 = gm_f_mono_cond_pats_armprh7((void *)NULL, cx, NULL, t687, t688, t689);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb91;
            }
gm_lb98:;
            {
                uint8_t t691 = GM_LD(uint8_t, ((((uint8_t *)t666) + 8) + 0));
                uint8_t t692 = (uint8_t)(t691 == ((uint8_t)49ULL));
                if (!t692) {
                    goto gm_lb99;
                }
                memmove(((uint8_t *)&F.l84), ((((uint8_t *)t666) + 8) + 8), 40);
                void * t693 = F.l0;
                void * t694 = F.l1;
                gm_b16_8 t695 = GM_LD(gm_b16_8, (((uint8_t *)&F.l84) + 8));
                gm_b0_1 t696 = gm_f_mono_cond_pats_armprh7((void *)NULL, cx, NULL, t693, t694, t695);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb91;
            }
gm_lb99:;
            {
                goto gm_lb91;
            }
gm_lb100:;
            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 389, 5);
        }
gm_lb91:;
    }
    {
        {
            {
                void * t697 = gm_l2;
                uint8_t t698 = GM_LD(uint8_t, ((((uint8_t *)t697) + 8) + 0));
                uint8_t t699 = (uint8_t)(t698 == ((uint8_t)56ULL));
                if (!t699) {
                    goto gm_lb102;
                }
                void * t700 = GM_LD(void *, ((((uint8_t *)t697) + 8) + 8));
                gm_l85 = t700;
                gm_b16_8 t701 = GM_LD(gm_b16_8, ((uint8_t *)&F.l74));
                gm_l86 = t701;
                gm_l87 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t703 = gm_l87;
                        uint64_t t704 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                        uint8_t t705 = (t703 < t704);
                        if (!t705) {
                            goto gm_lb103;
                        }
                        {
                            void * t706 = GM_LD(void *, ((uint8_t *)&gm_l86));
                            uint64_t t707 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                            uint64_t t708 = gm_l87;
                            {
                                {
                                    uint64_t t709 = GM_LD(uint64_t, (((uint8_t *)t706) + (uintptr_t)t708 * 8));
                                    gm_l88 = t709;
                                    {
                                        {
                                            void * t710 = F.l0;
                                            void * t711 = gm_l85;
                                            void * t712 = GM_LD(void *, (((uint8_t *)t711) + 56));
                                            uint64_t t713 = GM_LD(uint64_t, ((((uint8_t *)t711) + 56) + 8));
                                            uint64_t t714 = gm_l88;
                                            if ((uintptr_t)t714 >= (uintptr_t)(t713)) gm_trap_index((uintptr_t)t714, t713, gm_src5eu5l4a7gv6s, 399, 38);
                                            void * t715 = (void *)(((uint8_t *)t712) + (uintptr_t)t714 * 24);
                                            void * t716 = gm_l85;
                                            void * t717 = GM_LD(void *, (((uint8_t *)t716) + 72));
                                            uint64_t t718 = GM_LD(uint64_t, ((((uint8_t *)t716) + 72) + 8));
                                            uint64_t t719 = gm_l88;
                                            if ((uintptr_t)t719 >= (uintptr_t)(t718)) gm_trap_index((uintptr_t)t719, t718, gm_src5eu5l4a7gv6s, 399, 50);
                                            gm_t88rcucg1b7uk t720 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t717) + (uintptr_t)t719 * 88));
                                            gm_f_check_spec_4vp7jhg((void *)&gm_l120, (void *)NULL, cx, NULL, t710, t715, t720);
                                            if (gm_unw.kind) {
                                                goto gm_ll702;
                                            }
                                            uint8_t t721 = (uint8_t)((((uint8_t *)&gm_l120))[16] != 0);
                                            if (!t721) {
                                                goto gm_lb109;
                                            }
                                            gm_b16_8 t722 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l120));
                                            gm_l89 = t722;
                                            void * t723 = F.l0;
                                            gm_tl874t2atnlh3 t724 = gm_l5;
                                            gm_b16_8 t725 = gm_l89;
                                            gm_tnpifv20irnph t726;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t726 + 0), t725);
                                            gm_b16_8 t727 = gm_f_format_mlqiori((void *)NULL, cx, NULL, t726);
                                            if (gm_unw.kind) {
                                                goto gm_ll702;
                                            }
                                            gm_b16_8 t728 = GM_LD(gm_b16_8, ((uint8_t *)&t727));
                                            gm_b0_1 t729 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t723, t724, t728);
                                            if (gm_unw.kind) {
                                                goto gm_ll702;
                                            }
                                            goto gm_lb108;
                                        }
gm_lb109:;
                                    }
gm_lb108:;
                                    goto gm_lb106;
                                }
gm_lb107:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 398, 9);
                            }
gm_lb106:;
                        }
gm_lb105:;
                        uint64_t t730 = gm_l87;
                        uint64_t t731 = (uint64_t)((uint64_t)t730 + (uint64_t)((uint64_t)1ULL));
                        gm_l87 = t731;
                    }
                }
                goto gm_ls732;
gm_ll702:;
                if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb103; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb105; }
                }
                goto gm_lad;
gm_ls732:;
gm_lb103:;
                goto gm_lb101;
            }
gm_lb102:;
        }
gm_lb101:;
        void * t733 = gm_l2;
        {
            {
                uint8_t t734 = GM_LD(uint8_t, ((((uint8_t *)t733) + 8) + 0));
                uint8_t t735 = (uint8_t)(t734 == ((uint8_t)57ULL));
                if (!t735) {
                    goto gm_lb111;
                }
                gm_l121 = ((uint8_t)1);
                goto gm_lb110;
            }
gm_lb111:;
            {
                gm_l121 = ((uint8_t)0);
                goto gm_lb110;
            }
gm_lb112:;
            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 404, 8);
        }
gm_lb110:;
    }
    {
        uint8_t t736 = gm_l121;
        if (t736) {
            void * t737 = F.l0;
            void * t738 = F.l1;
            void * t739 = gm_l2;
            gm_b0_1 t740 = gm_f_resolve_write_e97fjom((void *)NULL, cx, NULL, t737, t738, t739);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        {
            {
                void * t741 = gm_l2;
                uint8_t t742 = GM_LD(uint8_t, ((((uint8_t *)t741) + 8) + 0));
                uint8_t t743 = (uint8_t)(t742 == ((uint8_t)34ULL));
                if (!t743) {
                    goto gm_lb114;
                }
                uint8_t t744 = GM_LD(uint8_t, (((((uint8_t *)t741) + 8) + 8) + 0));
                uint8_t t745 = (uint8_t)(t744 == ((uint8_t)88ULL));
                if (!t745) {
                    goto gm_lb114;
                }
                uint32_t t746 = GM_LD(uint32_t, (((((uint8_t *)t741) + 8) + 8) + 4));
                gm_l90 = t746;
                gm_b16_8 t747 = GM_LD(gm_b16_8, (((((uint8_t *)t741) + 8) + 8) + 16));
                gm_l91 = t747;
                {
                    void * t748 = F.l0;
                    void * t749 = GM_LD(void *, ((uint8_t *)&gm_l91));
                    uint64_t t750 = GM_LD(uint64_t, (((uint8_t *)&gm_l91) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t750)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t750, gm_src5eu5l4a7gv6s, 410, 33);
                    void * t751 = (void *)(((uint8_t *)t749) + (uintptr_t)((uint64_t)0ULL) * 88);
                    void * t752 = F.l0;
                    void * t753 = GM_LD(void *, (((uint8_t *)t752) + 2848));
                    uint64_t t754 = GM_LD(uint64_t, ((((uint8_t *)t752) + 2848) + 8));
                    uint32_t t755 = gm_l90;
                    if ((uintptr_t)t755 >= (uintptr_t)(t754)) gm_trap_index((uintptr_t)t755, t754, gm_src5eu5l4a7gv6s, 410, 42);
                    void * t756 = gm_l2;
                    gm_tl874t2atnlh3 t757 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t756) + 72));
                    void * t758 = F.l1;
                    gm_tl874t2atnlh3 t759 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t758) + 96));
                    gm_toceffb697p0u t760;
                    GM_ST(uint8_t, (uint8_t *)&t760 + 13, 0);
                    GM_ST(uint16_t, (uint8_t *)&t760 + 14, 0);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t760), t759);
                    ((uint8_t *)&t760)[12] = 1;
                    gm_b0_1 t761 = gm_f_check_static_assert_s4f7i6i((void *)NULL, cx, NULL, t748, t751, &(*(gm_th2lqbo77pvsc *)(((uint8_t *)t753) + (uintptr_t)t755 * 24)), t757, t760);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t762 = gm_l2;
                    void * t763 = F.l0;
                    void * t764 = gm_l2;
                    gm_tl874t2atnlh3 t765 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t764) + 72));
                    void * t766 = gm_f_unit_ohk62mc((void *)NULL, cx, NULL, t763, t765);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memmove(((uint8_t *)t762), ((uint8_t *)t766), 88);
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb114:;
        }
gm_lb113:;
        {
            {
                void * t767 = gm_l2;
                uint8_t t768 = GM_LD(uint8_t, ((((uint8_t *)t767) + 8) + 0));
                uint8_t t769 = (uint8_t)(t768 == ((uint8_t)34ULL));
                if (!t769) {
                    goto gm_lb116;
                }
                uint8_t t770 = GM_LD(uint8_t, (((((uint8_t *)t767) + 8) + 8) + 0));
                uint8_t t771 = (uint8_t)(t770 == ((uint8_t)89ULL));
                if (!t771) {
                    goto gm_lb116;
                }
                uint32_t t772 = GM_LD(uint32_t, (((((uint8_t *)t767) + 8) + 8) + 4));
                gm_l92 = t772;
                gm_b16_8 t773 = GM_LD(gm_b16_8, (((((uint8_t *)t767) + 8) + 8) + 16));
                gm_l93 = t773;
                void * t774 = F.l0;
                void * t775 = GM_LD(void *, ((uint8_t *)&gm_l93));
                uint64_t t776 = GM_LD(uint64_t, (((uint8_t *)&gm_l93) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t776)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t776, gm_src5eu5l4a7gv6s, 415, 79);
                void * t777 = (void *)(((uint8_t *)t775) + (uintptr_t)((uint64_t)0ULL) * 88);
                uint8_t t778 = gm_f_names_params_oiufeim(t774, t777);
                uint8_t t779 = (uint8_t)!t778;
                if (!t779) {
                    goto gm_lb116;
                }
                void * t780 = F.l0;
                void * t781 = GM_LD(void *, (((uint8_t *)t780) + 3016));
                uint64_t t782 = GM_LD(uint64_t, ((((uint8_t *)t780) + 3016) + 8));
                uint32_t t783 = gm_l92;
                if ((uintptr_t)t783 >= (uintptr_t)(t782)) gm_trap_index((uintptr_t)t783, t782, gm_src5eu5l4a7gv6s, 416, 16);
                memmove(((uint8_t *)&gm_l94), (((uint8_t *)t781) + (uintptr_t)t783 * 24), 24);
                {
                    {
                        {
                            void * t784 = F.l0;
                            void * t785 = (void *)(((uint8_t *)t784) + 8);
                            void * t786 = F.l0;
                            gm_t88rcucg1b7uk t787 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l94) + 16));
                            void * t788 = F.l1;
                            gm_b16_8 t789 = GM_LD(gm_b16_8, ((uint8_t *)t788));
                            gm_t88rcucg1b7uk t790 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t786, t787, t789);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_f_kind_jcnt4hm((void *)&gm_l122, t785, GM_CONV(gm_csguankko4lmhd, t790));
                        }
                        uint8_t t791 = GM_LD(uint8_t, (((uint8_t *)&gm_l122) + 0));
                        uint8_t t792 = (uint8_t)(t791 == ((uint8_t)17ULL));
                        if (!t792) {
                            goto gm_lb118;
                        }
                        uint32_t t793 = GM_LD(uint32_t, (((uint8_t *)&gm_l122) + 8));
                        gm_l95 = t793;
                        {
                            void * t794 = gm_l2;
                            void * t795 = F.l0;
                            void * t796 = GM_LD(void *, ((uint8_t *)&gm_l94));
                            uint64_t t797 = GM_LD(uint64_t, (((uint8_t *)&gm_l94) + 8));
                            uint32_t t798 = gm_l95;
                            void * t799 = GM_LD(void *, ((uint8_t *)&gm_l93));
                            uint64_t t800 = GM_LD(uint64_t, (((uint8_t *)&gm_l93) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t800)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t800, gm_src5eu5l4a7gv6s, 418, 64);
                            void * t801 = (void *)(((uint8_t *)t799) + (uintptr_t)((uint64_t)0ULL) * 88);
                            void * t802 = gm_f_default_for_instance_hujhr3b((void *)NULL, cx, NULL, t795, t796, t797, t798, t801);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memmove(((uint8_t *)t794), ((uint8_t *)t802), 88);
                        }
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb118:;
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb117:;
            }
gm_lb116:;
        }
gm_lb115:;
    }
    {
        void * t803 = gm_l2;
        {
            {
                uint8_t t804 = GM_LD(uint8_t, ((((uint8_t *)t803) + 8) + 0));
                uint8_t t805 = (uint8_t)(t804 == ((uint8_t)59ULL));
                if (!t805) {
                    goto gm_lb120;
                }
                gm_l123 = ((uint8_t)1);
                goto gm_lb119;
            }
gm_lb120:;
            {
                gm_l123 = ((uint8_t)0);
                goto gm_lb119;
            }
gm_lb121:;
            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 421, 8);
        }
gm_lb119:;
        uint8_t t806 = gm_l123;
        if (t806) {
            void * t807 = gm_l2;
            void * t808 = F.l0;
            void * t809 = F.l1;
            void * t810 = GM_LD(void *, (((uint8_t *)t809) + 112));
            void * t811 = gm_l2;
            void * t812 = gm_f_soa_expand_3sslcgg((void *)NULL, cx, NULL, t808, t810, t811);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memmove(((uint8_t *)t807), ((uint8_t *)t812), 88);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        {
            {
                void * t813 = gm_l2;
                uint8_t t814 = GM_LD(uint8_t, ((((uint8_t *)t813) + 8) + 0));
                uint8_t t815 = (uint8_t)(t814 == ((uint8_t)34ULL));
                if (!t815) {
                    goto gm_lb123;
                }
                uint8_t t816 = GM_LD(uint8_t, (((((uint8_t *)t813) + 8) + 8) + 0));
                uint8_t t817 = (uint8_t)(t816 == ((uint8_t)8ULL));
                if (!t817) {
                    goto gm_lb123;
                }
                gm_b16_8 t818 = GM_LD(gm_b16_8, (((((uint8_t *)t813) + 8) + 8) + 16));
                gm_l96 = t818;
                void * t819 = F.l1;
                uint64_t t820 = GM_LD(uint64_t, (((uint8_t *)t819) + 8));
                uint8_t t821 = (t820 > ((uint64_t)0ULL));
                if (!t821) {
                    goto gm_lb123;
                }
                void * t822 = F.l0;
                void * t823 = (void *)(((uint8_t *)t822) + 8);
                gm_t88rcucg1b7uk t824 = gm_l4;
                uint8_t t825 = gm_f_has_param_u9t0efs(t823, GM_CONV(gm_csguankko4lmhd, t824));
                uint8_t t826 = (uint8_t)!t825;
                if (!t826) {
                    goto gm_lb123;
                }
                void * t827 = GM_LD(void *, ((uint8_t *)&gm_l96));
                uint64_t t828 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t828)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t828, gm_src5eu5l4a7gv6s, 427, 16);
                gm_t88rcucg1b7uk t829 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t827) + (uintptr_t)((uint64_t)0ULL) * 88));
                gm_l97 = t829;
                void * t830 = F.l0;
                void * t831 = (void *)(((uint8_t *)t830) + 8);
                gm_t88rcucg1b7uk t832 = gm_l97;
                uint8_t t833 = gm_f_has_param_u9t0efs(t831, GM_CONV(gm_csguankko4lmhd, t832));
                uint8_t t834 = (uint8_t)!t833;
                if (t834) {
                    {
                        void * t835 = F.l0;
                        gm_t88rcucg1b7uk t836 = gm_l97;
                        gm_f_layout_a5ovnrm((void *)&gm_l124, (void *)NULL, cx, NULL, t835, t836);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t837 = GM_LD(uint64_t, ((uint8_t *)&gm_l124));
                    gm_l98 = t837;
                    {
                        void * t838 = F.l0;
                        gm_t88rcucg1b7uk t839 = gm_l4;
                        gm_f_layout_a5ovnrm((void *)&gm_l125, (void *)NULL, cx, NULL, t838, t839);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t840 = GM_LD(uint64_t, ((uint8_t *)&gm_l125));
                    gm_l99 = t840;
                    uint64_t t841 = gm_l98;
                    uint64_t t842 = gm_l99;
                    uint8_t t843 = (!(t841 == t842));
                    if (t843) {
                        void * t844 = F.l0;
                        gm_tl874t2atnlh3 t845 = gm_l5;
                        void * t846 = F.l0;
                        gm_t88rcucg1b7uk t847 = gm_l97;
                        gm_b16_8 t848 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t846, t847);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t849 = gm_l98;
                        void * t850 = F.l0;
                        gm_t88rcucg1b7uk t851 = gm_l4;
                        gm_b16_8 t852 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t850, t851);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t853 = gm_l99;
                        gm_thddbqb6snabm t854;
                        GM_ST(gm_b16_8, ((uint8_t *)&t854 + 0), t848);
                        GM_ST(uint64_t, ((uint8_t *)&t854 + 16), t849);
                        GM_ST(gm_b16_8, ((uint8_t *)&t854 + 24), t852);
                        GM_ST(uint64_t, ((uint8_t *)&t854 + 40), t853);
                        gm_b16_8 t855 = gm_f_format_le00do2((void *)NULL, cx, NULL, &t854);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t856 = GM_LD(gm_b16_8, ((uint8_t *)&t855));
                        gm_b0_1 t857 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t844, t845, t856);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                }
                goto gm_lb122;
            }
gm_lb123:;
        }
gm_lb122:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_mono_expr_p8qb7fe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_mono_expr_p8qb7fe F;
    void * gm_l2; /* e */
    uint8_t gm_l3; /* had_param */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_tl874t2atnlh3 gm_l5; /* span */
    uint32_t gm_l6; /* p */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tl874t2atnlh3 gm_l9; /* x */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_tplpbqf3duvn3 gm_l12; /* b */
    void * gm_l13; /* v */
    uint32_t gm_l14; /* id */
    gm_b16_8 gm_l15; /* args */
    gm_t428ue2u3hf5g gm_l16; /* k */
    gm_t88rcucg1b7uk gm_l17; /* kt */
    gm_b16_8 gm_l18; /* bytes */
    void * gm_l19; /* v */
    uint32_t gm_l20; /* f */
    gm_b16_8 gm_l21; /* bytes */
    gm_t88rcucg1b7uk gm_l23; /* of */
    uint8_t gm_l24; /* align */
    gm_t88rcucg1b7uk gm_l25; /* ot */
    gm_tbccvikg6b96e gm_l26; /* l */
    gm_t88rcucg1b7uk gm_l27; /* of */
    uint64_t gm_l28; /* field */
    gm_t88rcucg1b7uk gm_l29; /* ot */
    gm_t88rcucg1b7uk gm_l30; /* of */
    uint8_t gm_l31; /* max */
    gm_t88rcucg1b7uk gm_l32; /* ot */
    gm_t88rcucg1b7uk gm_l34; /* of */
    gm_t88rcucg1b7uk gm_l35; /* ot */
    gm_t88rcucg1b7uk gm_l36; /* a */
    gm_t88rcucg1b7uk gm_l37; /* b */
    uint8_t gm_l38; /* negated */
    gm_t88rcucg1b7uk gm_l39; /* sa */
    gm_t88rcucg1b7uk gm_l40; /* sb */
    void * gm_l41; /* r */
    uint16_t gm_l42; /* bits */
    double gm_l43; /* x */
    uint64_t gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    uint64_t gm_l47; /* i */
    gm_b16_8 gm_l48; /* old */
    void * gm_l49; /* value */
    gm_b16_8 gm_l50; /* all */
    gm_b16_8 gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint32_t gm_l54; /* d */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    uint32_t gm_l57; /* o */
    void * gm_l58; /* w */
    uint32_t gm_l59; /* p */
    gm_b16_8 gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    gm_tl874t2atnlh3 gm_l62; /* x */
    uint32_t gm_l63; /* c */
    gm_b16_8 gm_l64; /* args */
    gm_tiilmfd16v3fc gm_l65; /* eref */
    uint32_t gm_l66; /* op */
    gm_b16_8 gm_l67; /* args */
    uint32_t gm_l68; /* c */
    uint32_t gm_l69; /* c */
    uint32_t gm_l70; /* h */
    void * gm_l71; /* w */
    gm_tiilmfd16v3fc gm_l72; /* eref */
    uint32_t gm_l73; /* op */
    void * gm_l75; /* w */
    uint64_t gm_l76; /* <tmp> */
    uint64_t gm_l77; /* <tmp> */
    uint64_t gm_l78; /* k */
    gm_b16_8 gm_l79; /* arms */
    gm_b16_8 gm_l80; /* <tmp> */
    uint64_t gm_l81; /* <tmp> */
    gm_tbbqefuhv2r8h gm_l82; /* a */
    gm_trl2khmuphncd gm_l83; /* x */
    void * gm_l85; /* w */
    gm_b16_8 gm_l86; /* <tmp> */
    uint64_t gm_l87; /* <tmp> */
    uint64_t gm_l88; /* k */
    gm_b16_8 gm_l89; /* msg */
    uint32_t gm_l90; /* id */
    gm_b16_8 gm_l91; /* args */
    uint32_t gm_l92; /* id */
    gm_b16_8 gm_l93; /* args */
    gm_thmtnsd6bt9t0 gm_l94; /* rec */
    uint32_t gm_l95; /* inst */
    gm_b16_8 gm_l96; /* args */
    gm_t88rcucg1b7uk gm_l97; /* src */
    uint64_t gm_l98; /* a */
    uint64_t gm_l99; /* b */
    GM_STACK_CHECK(&F, 8084u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l100;
    gm_tlehlk3mrhb8h gm_l101;
    void * gm_l102;
    gm_tlehlk3mrhb8h gm_l103;
    gm_tlehlk3mrhb8h gm_l104;
    void * gm_l105;
    uint8_t gm_l106;
    gm_tlehlk3mrhb8h gm_l107;
    uint64_t gm_l108;
    gm_tbccvikg6b96e gm_l109;
    gm_b16_8 gm_l110;
    gm_t2utdmquh0c0o gm_l111;
    gm_tttf9il9dihkp gm_l112;
    gm_t2utdmquh0c0o gm_l113;
    gm_t2utdmquh0c0o gm_l114;
    uint8_t gm_l115;
    gm_tlehlk3mrhb8h gm_l116;
    gm_b16_8 gm_l117;
    gm_t2utdmquh0c0o gm_l118;
    gm_ti1avd5ndt85c gm_l119;
    gm_th2lqbo77pvsc gm_l120;
    uint8_t gm_l121;
    gm_tlehlk3mrhb8h gm_l122;
    uint8_t gm_l123;
    gm_tbccvikg6b96e gm_l124;
    gm_tbccvikg6b96e gm_l125;
    {
        void * t125 = F.l0;
        void * t126 = (void *)(((uint8_t *)t125) + 8);
        void * t127 = gm_l2;
        gm_t88rcucg1b7uk t128 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t127));
        uint8_t t129 = gm_f_has_param_u9t0efs(t126, GM_CONV(gm_csguankko4lmhd, t128));
        gm_l3 = t129;
        void * t130 = gm_l2;
        void * t131 = F.l0;
        void * t132 = F.l1;
        void * t133 = gm_l2;
        gm_t88rcucg1b7uk t134 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t133));
        gm_t88rcucg1b7uk t135 = gm_f_mono_ty_atcu0jn_sso7d0d((void *)NULL, cx, NULL, t131, t132, t134);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)t130), t135);
        void * t136 = gm_l2;
        gm_t88rcucg1b7uk t137 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t136));
        gm_l4 = t137;
        void * t138 = F.l1;
        gm_tl874t2atnlh3 t139 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t138) + 96));
        gm_l5 = t139;
        {
            {
                void * t140 = gm_l2;
                uint8_t t141 = GM_LD(uint8_t, ((((uint8_t *)t140) + 8) + 0));
                uint8_t t142 = (uint8_t)(t141 == ((uint8_t)8ULL));
                if (!t142) {
                    goto gm_lb2;
                }
                uint32_t t143 = GM_LD(uint32_t, ((((uint8_t *)t140) + 8) + 8));
                gm_l6 = t143;
                void * t144 = F.l1;
                gm_b16_8 t145 = GM_LD(gm_b16_8, (((uint8_t *)t144) + 120));
                gm_l7 = t145;
                gm_l8 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t147 = gm_l8;
                        uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint8_t t149 = (t147 < t148);
                        if (!t149) {
                            goto gm_lb3;
                        }
                        {
                            void * t150 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint64_t t152 = gm_l8;
                            {
                                {
                                    gm_tl874t2atnlh3 t153 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t150) + (uintptr_t)t152 * 12));
                                    gm_l9 = t153;
                                    uint32_t t154 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                    uint32_t t155 = gm_l6;
                                    uint8_t t156 = (!(t154 == t155));
                                    if (t156) {
                                        goto gm_lb5;
                                    }
                                    void * t157 = gm_l2;
                                    uint32_t t158 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 8));
                                    gm_t2utdmquh0c0o t159;
                                    memset(&t159, 0, sizeof t159);
                                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)15ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t159 + 8), t158);
                                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t157) + 8), t159);
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 262, 9);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint64_t t160 = gm_l8;
                        uint64_t t161 = (uint64_t)((uint64_t)t160 + (uint64_t)((uint64_t)1ULL));
                        gm_l8 = t161;
                    }
                }
gm_lb3:;
                void * t162 = F.l1;
                gm_b16_8 t163 = GM_LD(gm_b16_8, ((uint8_t *)t162));
                gm_l10 = t163;
                gm_l11 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t165 = gm_l11;
                        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint8_t t167 = (t165 < t166);
                        if (!t167) {
                            goto gm_lb8;
                        }
                        {
                            void * t168 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t170 = gm_l11;
                            {
                                {
                                    gm_tplpbqf3duvn3 t171 = GM_LD(gm_tplpbqf3duvn3, (((uint8_t *)t168) + (uintptr_t)t170 * 8));
                                    gm_l12 = t171;
                                    uint32_t t172 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                                    uint32_t t173 = gm_l6;
                                    uint8_t t174 = (!(t172 == t173));
                                    if (t174) {
                                        goto gm_lb10;
                                    }
                                    void * t175 = F.l0;
                                    void * t176 = (void *)(((uint8_t *)t175) + 8);
                                    gm_t88rcucg1b7uk t177 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 4));
                                    gm_f_kind_jcnt4hm((void *)&gm_l101, t176, GM_CONV(gm_csguankko4lmhd, t177));
                                    {
                                        {
                                            uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&gm_l101) + 0));
                                            uint8_t t179 = (uint8_t)(t178 == ((uint8_t)19ULL));
                                            if (!t179) {
                                                goto gm_lb14;
                                            }
                                            gm_l100 = ((uint8_t)1);
                                            goto gm_lb13;
                                        }
gm_lb14:;
                                        {
                                            uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)&gm_l101) + 0));
                                            uint8_t t181 = (uint8_t)(t180 == ((uint8_t)22ULL));
                                            if (!t181) {
                                                goto gm_lb15;
                                            }
                                            gm_l100 = ((uint8_t)1);
                                            goto gm_lb13;
                                        }
gm_lb15:;
                                        {
                                            gm_l100 = ((uint8_t)0);
                                            goto gm_lb13;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 271, 16);
                                    }
gm_lb13:;
                                    uint8_t t182 = gm_l100;
                                    if (t182) {
                                        {
                                            {
                                                void * t183 = F.l0;
                                                gm_t88rcucg1b7uk t184 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 4));
                                                void * t185 = gm_l2;
                                                gm_tl874t2atnlh3 t186 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t185) + 72));
                                                void * t187 = gm_f_len_value_expr_cr94882_sso7d0d((void *)NULL, cx, NULL, t183, t184, t186);
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                gm_l102 = t187;
                                                uint8_t t188 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l102)) != 0);
                                                if (!t188) {
                                                    goto gm_lb18;
                                                }
                                                void * t189 = GM_LD(void *, ((uint8_t *)&gm_l102));
                                                gm_l13 = t189;
                                                void * t190 = gm_l2;
                                                void * t191 = gm_l13;
                                                memmove((((uint8_t *)t190) + 8), (((uint8_t *)t191) + 8), 64);
                                                goto gm_lb17;
                                            }
gm_lb18:;
                                        }
gm_lb17:;
                                        F.ret = GM_ZERO(gm_b0_1);
                                        goto gm_fret;
                                    }
                                    {
                                        {
                                            {
                                                void * t192 = F.l0;
                                                void * t193 = (void *)(((uint8_t *)t192) + 8);
                                                gm_t88rcucg1b7uk t194 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 4));
                                                gm_f_kind_jcnt4hm((void *)&gm_l103, t193, GM_CONV(gm_csguankko4lmhd, t194));
                                            }
                                            uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)&gm_l103) + 0));
                                            uint8_t t196 = (uint8_t)(t195 == ((uint8_t)23ULL));
                                            if (!t196) {
                                                goto gm_lb20;
                                            }
                                            uint32_t t197 = GM_LD(uint32_t, (((uint8_t *)&gm_l103) + 8));
                                            gm_l14 = t197;
                                            gm_b16_8 t198 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l103) + 8) + 8));
                                            gm_l15 = t198;
                                            {
                                                void * t199 = gm_l2;
                                                void * t200 = F.l0;
                                                uint32_t t201 = gm_l14;
                                                gm_b16_8 t202 = gm_l15;
                                                gm_tl874t2atnlh3 t203 = gm_l5;
                                                void * t204 = gm_f_computed_expr_k563gpl_sso7d0d((void *)NULL, cx, NULL, t200, t201, t202, t203);
                                                if (gm_unw.kind) {
                                                    goto gm_ll164;
                                                }
                                                memmove((((uint8_t *)t199) + 8), (((uint8_t *)t204) + 8), 64);
                                            }
                                            F.ret = GM_ZERO(gm_b0_1);
                                            goto gm_fret;
                                        }
gm_lb20:;
                                    }
gm_lb19:;
                                    {
                                        {
                                            {
                                                void * t205 = F.l0;
                                                void * t206 = (void *)(((uint8_t *)t205) + 8);
                                                gm_t88rcucg1b7uk t207 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l12) + 4));
                                                gm_f_kind_jcnt4hm((void *)&gm_l104, t206, GM_CONV(gm_csguankko4lmhd, t207));
                                            }
                                            uint8_t t208 = GM_LD(uint8_t, (((uint8_t *)&gm_l104) + 0));
                                            uint8_t t209 = (uint8_t)(t208 == ((uint8_t)21ULL));
                                            if (!t209) {
                                                goto gm_lb22;
                                            }
                                            {
                                                memmove(((uint8_t *)&gm_l16), (((uint8_t *)&gm_l104) + 8), 32);
                                            }
                                            {
                                                {
                                                    uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
                                                    uint8_t t211 = (uint8_t)(t210 == ((uint8_t)0ULL));
                                                    if (!t211) {
                                                        goto gm_lb24;
                                                    }
                                                    gm_t88rcucg1b7uk t212 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l16) + 8));
                                                    gm_l17 = t212;
                                                    gm_b16_8 t213 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l16) + 8) + 8));
                                                    gm_l18 = t213;
                                                    {
                                                        {
                                                            void * t214 = F.l0;
                                                            gm_t88rcucg1b7uk t215 = gm_l17;
                                                            gm_b16_8 t216 = gm_l18;
                                                            void * t217 = gm_l2;
                                                            gm_tl874t2atnlh3 t218 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t217) + 72));
                                                            void * t219 = gm_f_key_expr_c16s87l_sso7d0d((void *)NULL, cx, NULL, t214, t215, t216, t218);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll164;
                                                            }
                                                            gm_l105 = t219;
                                                            uint8_t t220 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l105)) != 0);
                                                            if (!t220) {
                                                                goto gm_lb26;
                                                            }
                                                            void * t221 = GM_LD(void *, ((uint8_t *)&gm_l105));
                                                            gm_l19 = t221;
                                                            void * t222 = gm_l2;
                                                            void * t223 = gm_l19;
                                                            memmove((((uint8_t *)t222) + 8), (((uint8_t *)t223) + 8), 64);
                                                            goto gm_lb25;
                                                        }
gm_lb26:;
                                                        void * t224 = F.l0;
                                                        void * t225 = gm_l2;
                                                        gm_tl874t2atnlh3 t226 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t225) + 72));
                                                        gm_b16_8 t227;
                                                        GM_ST(void *, (uint8_t *)&t227, (void *)(gm_sd2s2op6i577j));
                                                        GM_ST(uintptr_t, (uint8_t *)&t227 + 8, (uintptr_t)(35));
                                                        gm_b0_1 t228 = gm_f_unsupported_t7lgvp9_sso7d0d((void *)NULL, cx, NULL, t224, t226, t227);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll164;
                                                        }
                                                    }
gm_lb25:;
                                                    goto gm_lb23;
                                                }
gm_lb24:;
                                                {
                                                    uint8_t t229 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
                                                    uint8_t t230 = (uint8_t)(t229 == ((uint8_t)1ULL));
                                                    if (!t230) {
                                                        goto gm_lb27;
                                                    }
                                                    uint32_t t231 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 8));
                                                    gm_l20 = t231;
                                                    void * t232 = gm_l2;
                                                    uint32_t t233 = gm_l20;
                                                    gm_t2utdmquh0c0o t234;
                                                    memset(&t234, 0, sizeof t234);
                                                    GM_ST(uint8_t, ((uint8_t *)&t234 + 0), ((uint8_t)27ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t234 + 8), t233);
                                                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t232) + 8), t234);
                                                    goto gm_lb23;
                                                }
gm_lb27:;
                                                {
                                                    uint8_t t235 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
                                                    uint8_t t236 = (uint8_t)(t235 == ((uint8_t)2ULL));
                                                    if (!t236) {
                                                        goto gm_lb28;
                                                    }
                                                    void * t237 = gm_l2;
                                                    gm_t2utdmquh0c0o t238;
                                                    memset(&t238, 0, sizeof t238);
                                                    GM_ST(uint8_t, ((uint8_t *)&t238 + 0), ((uint8_t)6ULL));
                                                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t237) + 8), t238);
                                                    goto gm_lb23;
                                                }
gm_lb28:;
                                                {
                                                    uint8_t t239 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
                                                    uint8_t t240 = (uint8_t)(t239 == ((uint8_t)3ULL));
                                                    if (!t240) {
                                                        goto gm_lb29;
                                                    }
                                                    gm_b16_8 t241 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
                                                    gm_l21 = t241;
                                                    void * t242 = gm_l2;
                                                    gm_b16_8 t243 = gm_l21;
                                                    gm_t2utdmquh0c0o t244;
                                                    memset(&t244, 0, sizeof t244);
                                                    GM_ST(uint8_t, ((uint8_t *)&t244 + 0), ((uint8_t)4ULL));
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t244 + 8), t243);
                                                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t242) + 8), t244);
                                                    goto gm_lb23;
                                                }
gm_lb29:;
                                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 280, 13);
                                            }
gm_lb23:;
                                            F.ret = GM_ZERO(gm_b0_1);
                                            goto gm_fret;
                                        }
gm_lb22:;
                                        goto gm_lb8;
                                    }
gm_lb21:;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 267, 9);
                            }
gm_lb11:;
                        }
gm_lb10:;
                        uint64_t t245 = gm_l11;
                        uint64_t t246 = (uint64_t)((uint64_t)t245 + (uint64_t)((uint64_t)1ULL));
                        gm_l11 = t246;
                    }
                }
                goto gm_ls247;
gm_ll164:;
                if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb8; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb10; }
                }
                goto gm_lad;
gm_ls247:;
gm_lb8:;
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                {
                    void * t248 = gm_l2;
                    uint8_t t249 = GM_LD(uint8_t, ((((uint8_t *)t248) + 8) + 0));
                    uint8_t t250 = (uint8_t)(t249 == ((uint8_t)0ULL));
                    if (!t250) {
                        goto gm_lb31;
                    }
                    memmove(((uint8_t *)&F.l22), ((((uint8_t *)t248) + 8) + 8), 48);
                }
                uint8_t t251 = gm_l3;
                if (!t251) {
                    goto gm_lb31;
                }
                {
                    void * t252 = F.l0;
                    void * t253 = (void *)(((uint8_t *)t252) + 8);
                    gm_t88rcucg1b7uk t254 = gm_l4;
                    gm_f_kind_jcnt4hm((void *)&gm_l107, t253, GM_CONV(gm_csguankko4lmhd, t254));
                }
                {
                    {
                        uint8_t t255 = GM_LD(uint8_t, (((uint8_t *)&gm_l107) + 0));
                        uint8_t t256 = (uint8_t)(t255 == ((uint8_t)3ULL));
                        if (!t256) {
                            goto gm_lb33;
                        }
                        gm_l106 = ((uint8_t)1);
                        goto gm_lb32;
                    }
gm_lb33:;
                    {
                        gm_l106 = ((uint8_t)0);
                        goto gm_lb32;
                    }
gm_lb34:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 298, 12);
                }
gm_lb32:;
                uint8_t t257 = gm_l106;
                if (t257) {
                    void * t258 = gm_l2;
                    gm_t5sshbe29di0m t259;
                    gm_f_from_int_ofjuoqh_sso7d0d((void *)&t259, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t2utdmquh0c0o t260;
                    gm_f_untyped_float_m6lbr0g_sso7d0d((void *)&t260, (void *)NULL, cx, NULL, &t259);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t258) + 8), t260);
                } else {
                    void * t261 = F.l0;
                    gm_t88rcucg1b7uk t262 = gm_l4;
                    uint8_t t263 = gm_f_int_fits_imbqv0c_sso7d0d((void *)NULL, cx, NULL, t261, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)), t262);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t264 = (uint8_t)!t263;
                    if (t264) {
                        void * t265 = F.l0;
                        gm_tl874t2atnlh3 t266 = gm_l5;
                        gm_b16_8 t267 = gm_f_show_int_ub6npub_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t268 = F.l0;
                        gm_t88rcucg1b7uk t269 = gm_l4;
                        gm_b16_8 t270 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t268, t269);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t271;
                        GM_ST(gm_b16_8, ((uint8_t *)&t271 + 0), t267);
                        GM_ST(gm_b16_8, ((uint8_t *)&t271 + 16), t270);
                        gm_b16_8 t272 = gm_f_format_afagrs5_sso7d0d((void *)NULL, cx, NULL, &t271);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t273 = GM_LD(gm_b16_8, ((uint8_t *)&t272));
                        gm_b0_1 t274 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t265, t266, t273);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                }
                goto gm_lb30;
            }
gm_lb31:;
        }
gm_lb30:;
        void * t275 = gm_l2;
        {
            {
                uint8_t t276 = GM_LD(uint8_t, ((((uint8_t *)t275) + 8) + 0));
                uint8_t t277 = (uint8_t)(t276 == ((uint8_t)9ULL));
                if (!t277) {
                    goto gm_lb36;
                }
                gm_t88rcucg1b7uk t278 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t275) + 8) + 8));
                gm_l23 = t278;
                uint8_t t279 = GM_LD(uint8_t, (((((uint8_t *)t275) + 8) + 8) + 4));
                gm_l24 = t279;
                void * t280 = F.l0;
                gm_t88rcucg1b7uk t281 = gm_l23;
                void * t282 = F.l1;
                gm_b16_8 t283 = GM_LD(gm_b16_8, ((uint8_t *)t282));
                gm_t88rcucg1b7uk t284 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t280, t281, t283);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l25 = t284;
                void * t285 = F.l0;
                void * t286 = (void *)(((uint8_t *)t285) + 8);
                gm_t88rcucg1b7uk t287 = gm_l25;
                uint8_t t288 = gm_f_has_param_u9t0efs(t286, GM_CONV(gm_csguankko4lmhd, t287));
                if (t288) {
                    void * t289 = gm_l2;
                    gm_t88rcucg1b7uk t290 = gm_l25;
                    uint8_t t291 = gm_l24;
                    gm_tkn42u7na3t81 t292;
                    GM_ST(uint8_t, (uint8_t *)&t292 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t292 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t292 + 0), t290);
                    GM_ST(uint8_t, ((uint8_t *)&t292 + 4), t291);
                    gm_t2utdmquh0c0o t293;
                    memset(&t293, 0, sizeof t293);
                    GM_ST(uint8_t, ((uint8_t *)&t293 + 0), ((uint8_t)9ULL));
                    GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t293 + 8), t292);
                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t289) + 8), t293);
                } else {
                    {
                        void * t294 = F.l0;
                        gm_t88rcucg1b7uk t295 = gm_l25;
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l26, (void *)NULL, cx, NULL, t294, t295);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t296 = gm_l2;
                        uint8_t t297 = gm_l24;
                        if (t297) {
                            uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                            gm_l108 = t298;
                        } else {
                            uint64_t t299 = GM_LD(uint64_t, ((uint8_t *)&gm_l26));
                            gm_l108 = t299;
                        }
                        uint64_t t300 = gm_l108;
                        gm_tbil905j7kv47 t301;
                        gm_f_from_u64_ud13q5v_sso7d0d((void *)&t301, (void *)NULL, cx, NULL, t300);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t2utdmquh0c0o t302;
                        GM_ST(uint8_t, (uint8_t *)&t302 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t302 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t302 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t302 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t302 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t302 + 8), t301);
                        GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t296) + 8), t302);
                    }
                }
                goto gm_lb35;
            }
gm_lb36:;
            {
                uint8_t t303 = GM_LD(uint8_t, ((((uint8_t *)t275) + 8) + 0));
                uint8_t t304 = (uint8_t)(t303 == ((uint8_t)10ULL));
                if (!t304) {
                    goto gm_lb37;
                }
                gm_t88rcucg1b7uk t305 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t275) + 8) + 8));
                gm_l27 = t305;
                uint64_t t306 = GM_LD(uint64_t, (((((uint8_t *)t275) + 8) + 8) + 8));
                gm_l28 = t306;
                void * t307 = F.l0;
                gm_t88rcucg1b7uk t308 = gm_l27;
                void * t309 = F.l1;
                gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)t309));
                gm_t88rcucg1b7uk t311 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t307, t308, t310);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l29 = t311;
                void * t312 = F.l0;
                void * t313 = (void *)(((uint8_t *)t312) + 8);
                gm_t88rcucg1b7uk t314 = gm_l29;
                uint8_t t315 = gm_f_has_param_u9t0efs(t313, GM_CONV(gm_csguankko4lmhd, t314));
                if (t315) {
                    void * t316 = gm_l2;
                    gm_t88rcucg1b7uk t317 = gm_l29;
                    uint64_t t318 = gm_l28;
                    gm_tfbnciphf3261 t319;
                    GM_ST(uint32_t, (uint8_t *)&t319 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t319 + 0), t317);
                    GM_ST(uint64_t, ((uint8_t *)&t319 + 8), t318);
                    gm_t2utdmquh0c0o t320;
                    memset(&t320, 0, sizeof t320);
                    GM_ST(uint8_t, ((uint8_t *)&t320 + 0), ((uint8_t)10ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t320 + 8), t319);
                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t316) + 8), t320);
                } else {
                    void * t321 = gm_l2;
                    void * t322 = F.l0;
                    gm_t88rcucg1b7uk t323 = gm_l29;
                    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l109, (void *)NULL, cx, NULL, t322, t323);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t324 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l109) + 16));
                    gm_l110 = t324;
                    void * t325 = GM_LD(void *, ((uint8_t *)&gm_l110));
                    uint64_t t326 = GM_LD(uint64_t, (((uint8_t *)&gm_l110) + 8));
                    uint64_t t327 = gm_l28;
                    if ((uintptr_t)t327 >= (uintptr_t)(t326)) gm_trap_index((uintptr_t)t327, t326, gm_src5eu5l4a7gv6s, 319, 47);
                    uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)t325) + (uintptr_t)t327 * 8));
                    gm_tbil905j7kv47 t329;
                    gm_f_from_u64_ud13q5v_sso7d0d((void *)&t329, (void *)NULL, cx, NULL, t328);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t2utdmquh0c0o t330;
                    GM_ST(uint8_t, (uint8_t *)&t330 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t330 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t330 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t330 + 56, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t330 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t330 + 8), t329);
                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t321) + 8), t330);
                }
                goto gm_lb35;
            }
gm_lb37:;
            {
                uint8_t t331 = GM_LD(uint8_t, ((((uint8_t *)t275) + 8) + 0));
                uint8_t t332 = (uint8_t)(t331 == ((uint8_t)11ULL));
                if (!t332) {
                    goto gm_lb38;
                }
                gm_t88rcucg1b7uk t333 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t275) + 8) + 8));
                gm_l30 = t333;
                uint8_t t334 = GM_LD(uint8_t, (((((uint8_t *)t275) + 8) + 8) + 4));
                gm_l31 = t334;
                void * t335 = F.l0;
                gm_t88rcucg1b7uk t336 = gm_l30;
                void * t337 = F.l1;
                gm_b16_8 t338 = GM_LD(gm_b16_8, ((uint8_t *)t337));
                gm_t88rcucg1b7uk t339 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t335, t336, t338);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l32 = t339;
                void * t340 = gm_l2;
                {
                    {
                        {
                            void * t341 = F.l0;
                            gm_t88rcucg1b7uk t342 = gm_l32;
                            uint8_t t343 = gm_l31;
                            gm_f_int_limit_nncqn56_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t341, t342, t343);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t344 = (uint8_t)((((uint8_t *)&gm_l112))[48] != 0);
                        if (!t344) {
                            goto gm_lb40;
                        }
                        {
                            memmove(((uint8_t *)&F.l33), ((uint8_t *)&gm_l112), 48);
                        }
                        {
                            gm_tbil905j7kv47 t345 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l33));
                            GM_ST(uint8_t, (uint8_t *)&gm_l111 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l111 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l111 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l111 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&gm_l111 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&gm_l111 + 8), t345);
                        }
                        goto gm_lb39;
                    }
gm_lb40:;
                    gm_t88rcucg1b7uk t346 = gm_l32;
                    uint8_t t347 = gm_l31;
                    gm_tkn42u7na3t81 t348;
                    GM_ST(uint8_t, (uint8_t *)&t348 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t348 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t348 + 0), t346);
                    GM_ST(uint8_t, ((uint8_t *)&t348 + 4), t347);
                    memset(&gm_l111, 0, sizeof gm_l111);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l111 + 0), ((uint8_t)11ULL));
                    GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&gm_l111 + 8), t348);
                }
gm_lb39:;
                memmove((((uint8_t *)t340) + 8), ((uint8_t *)&gm_l111), 64);
                goto gm_lb35;
            }
gm_lb38:;
            {
                uint8_t t349 = GM_LD(uint8_t, ((((uint8_t *)t275) + 8) + 0));
                uint8_t t350 = (uint8_t)(t349 == ((uint8_t)12ULL));
                if (!t350) {
                    goto gm_lb41;
                }
                gm_t88rcucg1b7uk t351 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t275) + 8) + 8));
                gm_l34 = t351;
                void * t352 = F.l0;
                gm_t88rcucg1b7uk t353 = gm_l34;
                void * t354 = F.l1;
                gm_b16_8 t355 = GM_LD(gm_b16_8, ((uint8_t *)t354));
                gm_t88rcucg1b7uk t356 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t352, t353, t355);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l35 = t356;
                void * t357 = gm_l2;
                void * t358 = F.l0;
                void * t359 = (void *)(((uint8_t *)t358) + 8);
                gm_t88rcucg1b7uk t360 = gm_l35;
                uint8_t t361 = gm_f_has_param_u9t0efs(t359, GM_CONV(gm_csguankko4lmhd, t360));
                if (t361) {
                    gm_t88rcucg1b7uk t362 = gm_l35;
                    memset(&gm_l113, 0, sizeof gm_l113);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l113 + 0), ((uint8_t)12ULL));
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l113 + 8), t362);
                } else {
                    void * t363 = F.l0;
                    gm_t88rcucg1b7uk t364 = gm_l35;
                    gm_b16_8 t365 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t363, t364);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&gm_l113, 0, sizeof gm_l113);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l113 + 0), ((uint8_t)4ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l113 + 8), t365);
                }
                memmove((((uint8_t *)t357) + 8), ((uint8_t *)&gm_l113), 64);
                goto gm_lb35;
            }
gm_lb41:;
            {
                uint8_t t366 = GM_LD(uint8_t, ((((uint8_t *)t275) + 8) + 0));
                uint8_t t367 = (uint8_t)(t366 == ((uint8_t)13ULL));
                if (!t367) {
                    goto gm_lb42;
                }
                gm_t88rcucg1b7uk t368 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t275) + 8) + 8));
                gm_l36 = t368;
                gm_t88rcucg1b7uk t369 = GM_LD(gm_t88rcucg1b7uk, (((((uint8_t *)t275) + 8) + 8) + 4));
                gm_l37 = t369;
                uint8_t t370 = GM_LD(uint8_t, (((((uint8_t *)t275) + 8) + 8) + 8));
                gm_l38 = t370;
                void * t371 = F.l0;
                gm_t88rcucg1b7uk t372 = gm_l36;
                void * t373 = F.l1;
                gm_b16_8 t374 = GM_LD(gm_b16_8, ((uint8_t *)t373));
                gm_t88rcucg1b7uk t375 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t371, t372, t374);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l39 = t375;
                void * t376 = F.l0;
                gm_t88rcucg1b7uk t377 = gm_l37;
                void * t378 = F.l1;
                gm_b16_8 t379 = GM_LD(gm_b16_8, ((uint8_t *)t378));
                gm_t88rcucg1b7uk t380 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t376, t377, t379);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l40 = t380;
                void * t381 = gm_l2;
                void * t382 = F.l0;
                void * t383 = (void *)(((uint8_t *)t382) + 8);
                gm_t88rcucg1b7uk t384 = gm_l39;
                uint8_t t385 = gm_f_has_param_u9t0efs(t383, GM_CONV(gm_csguankko4lmhd, t384));
                if (t385) {
                    gm_l115 = ((uint8_t)1);
                } else {
                    void * t386 = F.l0;
                    void * t387 = (void *)(((uint8_t *)t386) + 8);
                    gm_t88rcucg1b7uk t388 = gm_l40;
                    uint8_t t389 = gm_f_has_param_u9t0efs(t387, GM_CONV(gm_csguankko4lmhd, t388));
                    gm_l115 = t389;
                }
                uint8_t t390 = gm_l115;
                if (t390) {
                    gm_t88rcucg1b7uk t391 = gm_l39;
                    gm_t88rcucg1b7uk t392 = gm_l40;
                    uint8_t t393 = gm_l38;
                    gm_t3rcjibl8kkg4 t394;
                    GM_ST(uint8_t, (uint8_t *)&t394 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t394 + 10, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t394 + 0), t391);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t394 + 4), t392);
                    GM_ST(uint8_t, ((uint8_t *)&t394 + 8), t393);
                    memset(&gm_l114, 0, sizeof gm_l114);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l114 + 0), ((uint8_t)13ULL));
                    GM_ST(gm_t3rcjibl8kkg4, ((uint8_t *)&gm_l114 + 8), t394);
                } else {
                    gm_t88rcucg1b7uk t395 = gm_l39;
                    gm_t88rcucg1b7uk t396 = gm_l40;
                    uint8_t t397 = (gm_eq9m6mvtmgde(((uint8_t *)&t395), ((uint8_t *)&t396)));
                    uint8_t t398 = gm_l38;
                    uint8_t t399 = (!(t397 == t398));
                    memset(&gm_l114, 0, sizeof gm_l114);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l114 + 0), ((uint8_t)3ULL));
                    GM_ST(uint8_t, ((uint8_t *)&gm_l114 + 8), t399);
                }
                memmove((((uint8_t *)t381) + 8), ((uint8_t *)&gm_l114), 64);
                goto gm_lb35;
            }
gm_lb42:;
            {
                goto gm_lb35;
            }
gm_lb43:;
            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 304, 5);
        }
gm_lb35:;
    }
    {
        {
            {
                void * t400 = gm_l2;
                uint8_t t401 = GM_LD(uint8_t, ((((uint8_t *)t400) + 8) + 0));
                uint8_t t402 = (uint8_t)(t401 == ((uint8_t)2ULL));
                if (!t402) {
                    goto gm_lb45;
                }
                void * t403 = GM_LD(void *, ((((uint8_t *)t400) + 8) + 8));
                gm_l41 = t403;
                {
                    {
                        {
                            void * t404 = F.l0;
                            void * t405 = (void *)(((uint8_t *)t404) + 8);
                            gm_t88rcucg1b7uk t406 = gm_l4;
                            gm_f_kind_jcnt4hm((void *)&gm_l116, t405, GM_CONV(gm_csguankko4lmhd, t406));
                        }
                        uint8_t t407 = GM_LD(uint8_t, (((uint8_t *)&gm_l116) + 0));
                        uint8_t t408 = (uint8_t)(t407 == ((uint8_t)3ULL));
                        if (!t408) {
                            goto gm_lb47;
                        }
                        uint16_t t409 = GM_LD(uint16_t, (((uint8_t *)&gm_l116) + 8));
                        gm_l42 = t409;
                        {
                            void * t410 = gm_l41;
                            uint16_t t411 = gm_l42;
                            double t412 = gm_f_to_float_o1iop8t_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)t410)), t411);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l43 = t412;
                        }
                        double t413 = gm_l43;
                        double t414 = gm_l43;
                        double t415 = (t413 - t414);
                        uint8_t t416 = (!(t415 == ((double)0e0)));
                        if (t416) {
                            void * t417 = F.l0;
                            gm_tl874t2atnlh3 t418 = gm_l5;
                            void * t419 = F.l0;
                            gm_t88rcucg1b7uk t420 = gm_l4;
                            gm_b16_8 t421 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t419, t420);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t422;
                            GM_ST(gm_b16_8, ((uint8_t *)&t422 + 0), t421);
                            gm_b16_8 t423 = gm_f_format_r4smojn_sso7d0d((void *)NULL, cx, NULL, t422);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t424 = GM_LD(gm_b16_8, ((uint8_t *)&t423));
                            gm_b0_1 t425 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t417, t418, t424);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t426 = gm_l2;
                            double t427 = gm_l43;
                            gm_t2utdmquh0c0o t428;
                            memset(&t428, 0, sizeof t428);
                            GM_ST(uint8_t, ((uint8_t *)&t428 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t428 + 8), t427);
                            GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t426) + 8), t428);
                        }
                        goto gm_lb46;
                    }
gm_lb47:;
                    void * t429 = F.l0;
                    gm_tl874t2atnlh3 t430 = gm_l5;
                    void * t431 = F.l0;
                    gm_t88rcucg1b7uk t432 = gm_l4;
                    gm_b16_8 t433 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t431, t432);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t434;
                    GM_ST(gm_b16_8, ((uint8_t *)&t434 + 0), t433);
                    gm_b16_8 t435 = gm_f_format_ht23jk8_sso7d0d((void *)NULL, cx, NULL, t434);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t436 = GM_LD(gm_b16_8, ((uint8_t *)&t435));
                    gm_b0_1 t437 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t429, t430, t436);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb46:;
                goto gm_lb44;
            }
gm_lb45:;
        }
gm_lb44:;
        {
            {
                void * t438 = gm_l2;
                uint8_t t439 = GM_LD(uint8_t, ((((uint8_t *)t438) + 8) + 0));
                uint8_t t440 = (uint8_t)(t439 == ((uint8_t)60ULL));
                if (!t440) {
                    goto gm_lb49;
                }
                memmove(((uint8_t *)&F.l44), ((((uint8_t *)t438) + 8) + 8), 40);
                gm_l46 = ((uint64_t)0ULL);
                uint64_t t441 = GM_LD(uint64_t, ((((uint8_t *)&F.l44) + 8) + 8));
                gm_l45 = t441;
                {
                    for (;;) {
                        uint64_t t443 = gm_l46;
                        uint64_t t444 = gm_l45;
                        uint8_t t445 = (t443 < t444);
                        if (!t445) {
                            goto gm_lb50;
                        }
                        {
                            {
                                {
                                    uint64_t t446 = gm_l46;
                                    gm_l47 = t446;
                                    {
                                        {
                                            void * t447 = GM_LD(void *, (((uint8_t *)&F.l44) + 8));
                                            uint64_t t448 = GM_LD(uint64_t, ((((uint8_t *)&F.l44) + 8) + 8));
                                            uint64_t t449 = gm_l47;
                                            uint8_t t450 = GM_LD(uint8_t, ((((uint8_t *)t447) + (uintptr_t)t449 * 32) + 0));
                                            uint8_t t451 = (uint8_t)(t450 == ((uint8_t)1ULL));
                                            if (!t451) {
                                                goto gm_lb56;
                                            }
                                            gm_b16_8 t452 = GM_LD(gm_b16_8, ((((uint8_t *)t447) + (uintptr_t)t449 * 32) + 8));
                                            gm_l48 = t452;
                                            void * t453 = GM_LD(void *, (((((uint8_t *)t447) + (uintptr_t)t449 * 32) + 8) + 16));
                                            gm_l49 = t453;
                                            void * t454 = F.l0;
                                            void * t455 = F.l0;
                                            void * t456 = gm_l49;
                                            gm_t88rcucg1b7uk t457 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t456));
                                            void * t458 = F.l1;
                                            gm_b16_8 t459 = GM_LD(gm_b16_8, ((uint8_t *)t458));
                                            gm_t88rcucg1b7uk t460 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t455, t457, t459);
                                            if (gm_unw.kind) {
                                                goto gm_ll442;
                                            }
                                            gm_b16_8 t461 = gm_f_handlers_of_type_5gareb4_sso7d0d((void *)NULL, cx, NULL, t454, t460);
                                            if (gm_unw.kind) {
                                                goto gm_ll442;
                                            }
                                            gm_l50 = t461;
                                            {
                                                gm_trqfvmjtt4sij t462;
                                                gm_f_list_go2qg0b_sso7d0d((void *)&t462, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_ll442;
                                                }
                                                F.l51 = t462;
                                            }
                                            gm_b16_8 t463 = gm_l50;
                                            gm_l52 = t463;
                                            gm_l53 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t465 = gm_l53;
                                                    uint64_t t466 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                                    uint8_t t467 = (t465 < t466);
                                                    if (!t467) {
                                                        goto gm_lb57;
                                                    }
                                                    {
                                                        void * t468 = GM_LD(void *, ((uint8_t *)&gm_l52));
                                                        uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                                        uint64_t t470 = gm_l53;
                                                        {
                                                            {
                                                                uint32_t t471 = GM_LD(uint32_t, (((uint8_t *)t468) + (uintptr_t)t470 * 4));
                                                                gm_l54 = t471;
                                                                gm_b16_8 t472 = gm_l48;
                                                                gm_l55 = t472;
                                                                gm_l56 = ((uint64_t)0ULL);
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t474 = gm_l56;
                                                                        uint64_t t475 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                        uint8_t t476 = (t474 < t475);
                                                                        if (!t476) {
                                                                            goto gm_lb62;
                                                                        }
                                                                        {
                                                                            void * t477 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                                                            uint64_t t478 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                            uint64_t t479 = gm_l56;
                                                                            {
                                                                                {
                                                                                    uint32_t t480 = GM_LD(uint32_t, (((uint8_t *)t477) + (uintptr_t)t479 * 4));
                                                                                    gm_l57 = t480;
                                                                                    void * t481 = F.l0;
                                                                                    void * t482 = GM_LD(void *, (((uint8_t *)t481) + 656));
                                                                                    uint64_t t483 = GM_LD(uint64_t, ((((uint8_t *)t481) + 656) + 8));
                                                                                    uint32_t t484 = gm_l57;
                                                                                    if ((uintptr_t)t484 >= (uintptr_t)(t483)) gm_trap_index((uintptr_t)t484, t483, gm_src5eu5l4a7gv6s, 358, 28);
                                                                                    uint32_t t485 = GM_LD(uint32_t, (((uint8_t *)t482) + (uintptr_t)t484 * 72));
                                                                                    void * t486 = F.l0;
                                                                                    void * t487 = GM_LD(void *, (((uint8_t *)t486) + 656));
                                                                                    uint64_t t488 = GM_LD(uint64_t, ((((uint8_t *)t486) + 656) + 8));
                                                                                    uint32_t t489 = gm_l54;
                                                                                    if ((uintptr_t)t489 >= (uintptr_t)(t488)) gm_trap_index((uintptr_t)t489, t488, gm_src5eu5l4a7gv6s, 358, 62);
                                                                                    uint32_t t490 = GM_LD(uint32_t, (((uint8_t *)t487) + (uintptr_t)t489 * 72));
                                                                                    uint8_t t491 = ((t485 == t490));
                                                                                    if (t491) {
                                                                                        void * t492 = (void *)((uint8_t *)&F.l51);
                                                                                        uint32_t t493 = gm_l54;
                                                                                        gm_b0_1 t494 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t492, t493);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll473;
                                                                                        }
                                                                                    }
                                                                                    goto gm_lb65;
                                                                                }
gm_lb66:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 357, 21);
                                                                            }
gm_lb65:;
                                                                        }
gm_lb64:;
                                                                        uint64_t t495 = gm_l56;
                                                                        uint64_t t496 = (uint64_t)((uint64_t)t495 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l56 = t496;
                                                                    }
                                                                }
                                                                goto gm_ls497;
gm_ll473:;
                                                                if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                                                if (gm_unw.kind == GM_BREAK) {
                                                                gm_unw.kind = GM_NONE; goto gm_lb62; }
                                                                if (gm_unw.kind == GM_CONTINUE) {
                                                                gm_unw.kind = GM_NONE; goto gm_lb64; }
                                                                }
                                                                goto gm_ll464;
gm_ls497:;
gm_lb62:;
                                                                goto gm_lb60;
                                                            }
gm_lb61:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 356, 17);
                                                        }
gm_lb60:;
                                                    }
gm_lb59:;
                                                    uint64_t t498 = gm_l53;
                                                    uint64_t t499 = (uint64_t)((uint64_t)t498 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l53 = t499;
                                                }
                                            }
                                            goto gm_ls500;
gm_ll464:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb57; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb59; }
                                            }
                                            goto gm_ll442;
gm_ls500:;
gm_lb57:;
                                            {
                                                void * t501 = GM_LD(void *, (((uint8_t *)&F.l44) + 8));
                                                uint64_t t502 = GM_LD(uint64_t, ((((uint8_t *)&F.l44) + 8) + 8));
                                                uint64_t t503 = gm_l47;
                                                uint64_t t504 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                                uint8_t t505 = ((t504 == ((uint64_t)0ULL)));
                                                if (t505) {
                                                    gm_b16_8 t506 = gm_l50;
                                                    gm_l117 = t506;
                                                } else {
                                                    gm_b16_8 t507 = GM_LD(gm_b16_8, ((uint8_t *)&F.l51));
                                                    gm_l117 = t507;
                                                }
                                                gm_b16_8 t508 = gm_l117;
                                                void * t509 = gm_l49;
                                                gm_tpe1hv3fekn05 t510;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t510 + 0), t508);
                                                GM_ST(void *, ((uint8_t *)&t510 + 16), t509);
                                                gm_t4lnf71mruqpt t511;
                                                GM_ST(uint8_t, (uint8_t *)&t511 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t511 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t511 + 4, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t511 + 0), ((uint8_t)1ULL));
                                                GM_ST(gm_tpe1hv3fekn05, ((uint8_t *)&t511 + 8), t510);
                                                GM_ST(gm_t4lnf71mruqpt, (((uint8_t *)t501) + (uintptr_t)t503 * 32), t511);
                                            }
                                            goto gm_lb55;
                                        }
gm_lb56:;
                                    }
gm_lb55:;
                                    goto gm_lb53;
                                }
gm_lb54:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 351, 9);
                            }
gm_lb53:;
                        }
gm_lb52:;
                        uint64_t t512 = gm_l46;
                        uint64_t t513 = (uint64_t)((uint64_t)t512 + (uint64_t)((uint64_t)1ULL));
                        gm_l46 = t513;
                    }
                }
                goto gm_ls514;
gm_ll442:;
                if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb50; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb52; }
                }
                goto gm_lad;
gm_ls514:;
gm_lb50:;
                goto gm_lb48;
            }
gm_lb49:;
        }
gm_lb48:;
    }
    {
        {
            {
                void * t515 = gm_l2;
                uint8_t t516 = GM_LD(uint8_t, ((((uint8_t *)t515) + 8) + 0));
                uint8_t t517 = (uint8_t)(t516 == ((uint8_t)57ULL));
                if (!t517) {
                    goto gm_lb68;
                }
                void * t518 = GM_LD(void *, ((((uint8_t *)t515) + 8) + 8));
                gm_l58 = t518;
                void * t519 = gm_l58;
                void * t520 = GM_LD(void *, (((uint8_t *)t519) + 40));
                uint8_t t521 = GM_LD(uint8_t, ((((uint8_t *)t520) + 8) + 0));
                uint8_t t522 = (uint8_t)(t521 == ((uint8_t)8ULL));
                if (!t522) {
                    goto gm_lb68;
                }
                uint32_t t523 = GM_LD(uint32_t, ((((uint8_t *)t520) + 8) + 8));
                gm_l59 = t523;
                void * t524 = F.l1;
                gm_b16_8 t525 = GM_LD(gm_b16_8, (((uint8_t *)t524) + 120));
                gm_l60 = t525;
                gm_l61 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t527 = gm_l61;
                        uint64_t t528 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                        uint8_t t529 = (t527 < t528);
                        if (!t529) {
                            goto gm_lb69;
                        }
                        {
                            void * t530 = GM_LD(void *, ((uint8_t *)&gm_l60));
                            uint64_t t531 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                            uint64_t t532 = gm_l61;
                            {
                                {
                                    gm_tl874t2atnlh3 t533 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t530) + (uintptr_t)t532 * 12));
                                    gm_l62 = t533;
                                    uint32_t t534 = GM_LD(uint32_t, ((uint8_t *)&gm_l62));
                                    uint32_t t535 = gm_l59;
                                    uint8_t t536 = ((t534 == t535));
                                    if (t536) {
                                        void * t537 = gm_l58;
                                        void * t538 = F.l0;
                                        void * t539 = (void *)(((uint8_t *)t538) + 8);
                                        gm_tlehlk3mrhb8h t540;
                                        memset(&t540, 0, sizeof t540);
                                        GM_ST(uint8_t, ((uint8_t *)&t540 + 0), ((uint8_t)7ULL));
                                        gm_t88rcucg1b7uk t541 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t539, &t540);
                                        if (gm_unw.kind) {
                                            goto gm_ll526;
                                        }
                                        uint32_t t542 = GM_LD(uint32_t, (((uint8_t *)&gm_l62) + 4));
                                        void * t543 = gm_l58;
                                        void * t544 = GM_LD(void *, (((uint8_t *)t543) + 40));
                                        gm_tl874t2atnlh3 t545 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t544) + 72));
                                        gm_t2utdmquh0c0o t546;
                                        memset(&t546, 0, sizeof t546);
                                        GM_ST(uint8_t, ((uint8_t *)&t546 + 0), ((uint8_t)15ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t546 + 8), t542);
                                        void * t547 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t541, &t546, t545);
                                        if (gm_unw.kind) {
                                            goto gm_ll526;
                                        }
                                        GM_ST(void *, (((uint8_t *)t537) + 40), t547);
                                    }
                                    goto gm_lb72;
                                }
gm_lb73:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 367, 9);
                            }
gm_lb72:;
                        }
gm_lb71:;
                        uint64_t t548 = gm_l61;
                        uint64_t t549 = (uint64_t)((uint64_t)t548 + (uint64_t)((uint64_t)1ULL));
                        gm_l61 = t549;
                    }
                }
                goto gm_ls550;
gm_ll526:;
                if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb69; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb71; }
                }
                goto gm_lad;
gm_ls550:;
gm_lb69:;
                goto gm_lb67;
            }
gm_lb68:;
        }
gm_lb67:;
        void * t551 = gm_l2;
        {
            {
                uint8_t t552 = GM_LD(uint8_t, ((((uint8_t *)t551) + 8) + 0));
                uint8_t t553 = (uint8_t)(t552 == ((uint8_t)35ULL));
                if (!t553) {
                    goto gm_lb75;
                }
                uint8_t t554 = GM_LD(uint8_t, (((((uint8_t *)t551) + 8) + 8) + 0));
                uint8_t t555 = (uint8_t)(t554 == ((uint8_t)0ULL));
                if (!t555) {
                    goto gm_lb75;
                }
                uint32_t t556 = GM_LD(uint32_t, (((((uint8_t *)t551) + 8) + 8) + 8));
                gm_l63 = t556;
                gm_b16_8 t557 = GM_LD(gm_b16_8, (((((uint8_t *)t551) + 8) + 8) + 40));
                gm_l64 = t557;
                {
                    void * t558 = gm_l2;
                    void * t559 = F.l0;
                    void * t560 = F.l1;
                    uint32_t t561 = gm_l63;
                    gm_b16_8 t562 = gm_l64;
                    gm_f_forward_call_qat9d2e_sso7d0d((void *)&gm_l119, (void *)NULL, cx, NULL, t559, t560, t561, t562);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t563 = (uint8_t)((((uint8_t *)&gm_l119))[64] != 0);
                    if (t563) {
                        memmove(((uint8_t *)&gm_l118), ((uint8_t *)&gm_l119), 64);
                    } else {
                        void * t564 = F.l0;
                        void * t565 = F.l1;
                        uint32_t t566 = gm_l63;
                        uint32_t t567 = gm_f_mono_fn_aj1vgri_sso7d0d((void *)NULL, cx, NULL, t564, t565, t566);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t568 = gm_l64;
                        gm_tsth9qu1dv0g3 t569;
                        memset(&t569, 0, sizeof t569);
                        GM_ST(uint8_t, ((uint8_t *)&t569 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t569 + 8), t567);
                        gm_to76jli3bqddq t570;
                        GM_ST(gm_tsth9qu1dv0g3, ((uint8_t *)&t570 + 0), t569);
                        GM_ST(gm_b16_8, ((uint8_t *)&t570 + 40), t568);
                        GM_ST(uint8_t, (uint8_t *)&gm_l118 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l118 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l118 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l118 + 0), ((uint8_t)35ULL));
                        GM_ST(gm_to76jli3bqddq, ((uint8_t *)&gm_l118 + 8), t570);
                    }
                    memmove((((uint8_t *)t558) + 8), ((uint8_t *)&gm_l118), 64);
                }
                goto gm_lb74;
            }
gm_lb75:;
            {
                uint8_t t571 = GM_LD(uint8_t, ((((uint8_t *)t551) + 8) + 0));
                uint8_t t572 = (uint8_t)(t571 == ((uint8_t)35ULL));
                if (!t572) {
                    goto gm_lb76;
                }
                uint8_t t573 = GM_LD(uint8_t, (((((uint8_t *)t551) + 8) + 8) + 0));
                uint8_t t574 = (uint8_t)(t573 == ((uint8_t)1ULL));
                if (!t574) {
                    goto gm_lb76;
                }
                {
                    memmove(((uint8_t *)&gm_l65), (((((uint8_t *)t551) + 8) + 8) + 8), 24);
                }
                uint32_t t575 = GM_LD(uint32_t, ((((((uint8_t *)t551) + 8) + 8) + 8) + 24));
                gm_l66 = t575;
                gm_b16_8 t576 = GM_LD(gm_b16_8, (((((uint8_t *)t551) + 8) + 8) + 40));
                gm_l67 = t576;
                {
                    void * t577 = gm_l2;
                    void * t578 = F.l0;
                    void * t579 = (void *)((uint8_t *)&gm_l65);
                    void * t580 = F.l1;
                    gm_b16_8 t581 = GM_LD(gm_b16_8, ((uint8_t *)t580));
                    gm_tiilmfd16v3fc t582;
                    gm_f_subst_eref_kf9o1q5_sso7d0d((void *)&t582, (void *)NULL, cx, NULL, t578, t579, t581);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t583 = gm_l66;
                    gm_t419mo45g7j0a t584;
                    GM_ST(uint32_t, (uint8_t *)&t584 + 28, 0);
                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t584 + 0), t582);
                    GM_ST(uint32_t, ((uint8_t *)&t584 + 24), t583);
                    gm_b16_8 t585 = gm_l67;
                    gm_tsth9qu1dv0g3 t586;
                    GM_ST(uint8_t, (uint8_t *)&t586 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t586 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t586 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t586 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&t586 + 8), t584);
                    gm_to76jli3bqddq t587;
                    GM_ST(gm_tsth9qu1dv0g3, ((uint8_t *)&t587 + 0), t586);
                    GM_ST(gm_b16_8, ((uint8_t *)&t587 + 40), t585);
                    gm_t2utdmquh0c0o t588;
                    GM_ST(uint8_t, (uint8_t *)&t588 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t588 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t588 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t588 + 0), ((uint8_t)35ULL));
                    GM_ST(gm_to76jli3bqddq, ((uint8_t *)&t588 + 8), t587);
                    GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t577) + 8), t588);
                }
                goto gm_lb74;
            }
gm_lb76:;
            {
                uint8_t t589 = GM_LD(uint8_t, ((((uint8_t *)t551) + 8) + 0));
                uint8_t t590 = (uint8_t)(t589 == ((uint8_t)27ULL));
                if (!t590) {
                    goto gm_lb77;
                }
                uint32_t t591 = GM_LD(uint32_t, ((((uint8_t *)t551) + 8) + 8));
                gm_l68 = t591;
                void * t592 = gm_l2;
                void * t593 = F.l0;
                void * t594 = F.l1;
                uint32_t t595 = gm_l68;
                uint32_t t596 = gm_f_mono_fn_aj1vgri_sso7d0d((void *)NULL, cx, NULL, t593, t594, t595);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t2utdmquh0c0o t597;
                memset(&t597, 0, sizeof t597);
                GM_ST(uint8_t, ((uint8_t *)&t597 + 0), ((uint8_t)27ULL));
                GM_ST(uint32_t, ((uint8_t *)&t597 + 8), t596);
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t592) + 8), t597);
                goto gm_lb74;
            }
gm_lb77:;
            {
                uint8_t t598 = GM_LD(uint8_t, ((((uint8_t *)t551) + 8) + 0));
                uint8_t t599 = (uint8_t)(t598 == ((uint8_t)28ULL));
                if (!t599) {
                    goto gm_lb78;
                }
                uint32_t t600 = GM_LD(uint32_t, ((((uint8_t *)t551) + 8) + 8));
                gm_l69 = t600;
                void * t601 = gm_l2;
                void * t602 = F.l0;
                void * t603 = F.l1;
                uint32_t t604 = gm_l69;
                uint32_t t605 = gm_f_mono_fn_aj1vgri_sso7d0d((void *)NULL, cx, NULL, t602, t603, t604);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t2utdmquh0c0o t606;
                memset(&t606, 0, sizeof t606);
                GM_ST(uint8_t, ((uint8_t *)&t606 + 0), ((uint8_t)28ULL));
                GM_ST(uint32_t, ((uint8_t *)&t606 + 8), t605);
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t601) + 8), t606);
                goto gm_lb74;
            }
gm_lb78:;
            {
                uint8_t t607 = GM_LD(uint8_t, ((((uint8_t *)t551) + 8) + 0));
                uint8_t t608 = (uint8_t)(t607 == ((uint8_t)29ULL));
                if (!t608) {
                    goto gm_lb79;
                }
                uint32_t t609 = GM_LD(uint32_t, ((((uint8_t *)t551) + 8) + 8));
                gm_l70 = t609;
                void * t610 = gm_l2;
                void * t611 = F.l0;
                void * t612 = F.l1;
                uint32_t t613 = gm_l70;
                uint32_t t614 = gm_f_mono_handler_38b78qh_sso7d0d((void *)NULL, cx, NULL, t611, t612, t613);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t2utdmquh0c0o t615;
                memset(&t615, 0, sizeof t615);
                GM_ST(uint8_t, ((uint8_t *)&t615 + 0), ((uint8_t)29ULL));
                GM_ST(uint32_t, ((uint8_t *)&t615 + 8), t614);
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t610) + 8), t615);
                goto gm_lb74;
            }
gm_lb79:;
            {
                uint8_t t616 = GM_LD(uint8_t, ((((uint8_t *)t551) + 8) + 0));
                uint8_t t617 = (uint8_t)(t616 == ((uint8_t)56ULL));
                if (!t617) {
                    goto gm_lb80;
                }
                void * t618 = GM_LD(void *, ((((uint8_t *)t551) + 8) + 8));
                gm_l71 = t618;
                {
                    {
                        {
                            void * t619 = gm_l71;
                            uint8_t t620 = GM_LD(uint8_t, (((uint8_t *)t619) + 0));
                            uint8_t t621 = (uint8_t)(t620 == ((uint8_t)0ULL));
                            if (!t621) {
                                goto gm_lb82;
                            }
                            memmove(((uint8_t *)&gm_l72), (((uint8_t *)t619) + 8), 24);
                            uint32_t t622 = GM_LD(uint32_t, ((((uint8_t *)t619) + 8) + 24));
                            gm_l73 = t622;
                        }
                        {
                            void * t623 = gm_l71;
                            void * t624 = F.l0;
                            void * t625 = (void *)((uint8_t *)&gm_l72);
                            void * t626 = F.l1;
                            gm_b16_8 t627 = GM_LD(gm_b16_8, ((uint8_t *)t626));
                            gm_tiilmfd16v3fc t628;
                            gm_f_subst_eref_kf9o1q5_sso7d0d((void *)&t628, (void *)NULL, cx, NULL, t624, t625, t627);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint32_t t629 = gm_l73;
                            gm_t419mo45g7j0a t630;
                            GM_ST(uint32_t, (uint8_t *)&t630 + 28, 0);
                            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t630 + 0), t628);
                            GM_ST(uint32_t, ((uint8_t *)&t630 + 24), t629);
                            gm_th1g69d7vpipg t631;
                            GM_ST(uint8_t, (uint8_t *)&t631 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t631 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t631 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t631 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&t631 + 8), t630);
                            GM_ST(gm_th1g69d7vpipg, ((uint8_t *)t623), t631);
                        }
                        goto gm_lb81;
                    }
gm_lb82:;
                }
gm_lb81:;
                goto gm_lb74;
            }
gm_lb80:;
            {
                goto gm_lb74;
            }
gm_lb83:;
            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 371, 5);
        }
gm_lb74:;
    }
    {
        gm_trqfvmjtt4sij t632;
        gm_f_list_5dhgg4i_sso7d0d((void *)&t632, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l74 = t632;
        {
            {
                void * t633 = gm_l2;
                uint8_t t634 = GM_LD(uint8_t, ((((uint8_t *)t633) + 8) + 0));
                uint8_t t635 = (uint8_t)(t634 == ((uint8_t)56ULL));
                if (!t635) {
                    goto gm_lb85;
                }
                void * t636 = GM_LD(void *, ((((uint8_t *)t633) + 8) + 8));
                gm_l75 = t636;
                void * t637 = F.l1;
                uint64_t t638 = GM_LD(uint64_t, (((uint8_t *)t637) + 8));
                uint8_t t639 = (t638 > ((uint64_t)0ULL));
                if (!t639) {
                    goto gm_lb85;
                }
                gm_l77 = ((uint64_t)0ULL);
                void * t640 = gm_l75;
                uint64_t t641 = GM_LD(uint64_t, ((((uint8_t *)t640) + 56) + 8));
                void * t642 = gm_l75;
                uint64_t t643 = GM_LD(uint64_t, ((((uint8_t *)t642) + 72) + 8));
                uint64_t t644 = (t641 < t643 ? t641 : t643);
                gm_l76 = t644;
                {
                    for (;;) {
                        uint64_t t646 = gm_l77;
                        uint64_t t647 = gm_l76;
                        uint8_t t648 = (t646 < t647);
                        if (!t648) {
                            goto gm_lb86;
                        }
                        {
                            {
                                {
                                    uint64_t t649 = gm_l77;
                                    gm_l78 = t649;
                                    void * t650 = F.l0;
                                    void * t651 = (void *)(((uint8_t *)t650) + 8);
                                    void * t652 = gm_l75;
                                    void * t653 = GM_LD(void *, (((uint8_t *)t652) + 72));
                                    uint64_t t654 = GM_LD(uint64_t, ((((uint8_t *)t652) + 72) + 8));
                                    uint64_t t655 = gm_l78;
                                    if ((uintptr_t)t655 >= (uintptr_t)(t654)) gm_trap_index((uintptr_t)t655, t654, gm_src5eu5l4a7gv6s, 385, 32);
                                    gm_t88rcucg1b7uk t656 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t653) + (uintptr_t)t655 * 88));
                                    uint8_t t657 = gm_f_has_param_u9t0efs(t651, GM_CONV(gm_csguankko4lmhd, t656));
                                    if (t657) {
                                        void * t658 = (void *)((uint8_t *)&F.l74);
                                        uint64_t t659 = gm_l78;
                                        gm_b0_1 t660 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t658, t659);
                                        if (gm_unw.kind) {
                                            goto gm_ll645;
                                        }
                                    }
                                    goto gm_lb89;
                                }
gm_lb90:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 384, 9);
                            }
gm_lb89:;
                        }
gm_lb88:;
                        uint64_t t661 = gm_l77;
                        uint64_t t662 = (uint64_t)((uint64_t)t661 + (uint64_t)((uint64_t)1ULL));
                        gm_l77 = t662;
                    }
                }
                goto gm_ls663;
gm_ll645:;
                if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb86; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb88; }
                }
                goto gm_lad;
gm_ls663:;
gm_lb86:;
                goto gm_lb84;
            }
gm_lb85:;
        }
gm_lb84:;
        void * t664 = gm_l2;
        gm_closure t665 = ((gm_closure){(void *)gm_f_fn_o05n5oo, (void *)&F.h, cx});
        gm_f_for_each_child_fm49s73(t664, t665);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t666 = gm_l2;
        {
            {
                uint8_t t667 = GM_LD(uint8_t, ((((uint8_t *)t666) + 8) + 0));
                uint8_t t668 = (uint8_t)(t667 == ((uint8_t)45ULL));
                if (!t668) {
                    goto gm_lb92;
                }
                gm_b16_8 t669 = GM_LD(gm_b16_8, (((((uint8_t *)t666) + 8) + 8) + 8));
                gm_l79 = t669;
                gm_b16_8 t670 = gm_l79;
                gm_l80 = t670;
                gm_l81 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t672 = gm_l81;
                        uint64_t t673 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                        uint8_t t674 = (t672 < t673);
                        if (!t674) {
                            goto gm_lb93;
                        }
                        {
                            void * t675 = GM_LD(void *, ((uint8_t *)&gm_l80));
                            uint64_t t676 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                            uint64_t t677 = gm_l81;
                            {
                                {
                                    memmove(((uint8_t *)&gm_l82), (((uint8_t *)t675) + (uintptr_t)t677 * 24), 24);
                                    void * t678 = F.l0;
                                    void * t679 = F.l1;
                                    void * t680 = GM_LD(void *, ((uint8_t *)&gm_l82));
                                    gm_b0_1 t681 = gm_f_mono_pat_lipeb0h_sso7d0d((void *)NULL, cx, NULL, t678, t679, t680);
                                    if (gm_unw.kind) {
                                        goto gm_ll671;
                                    }
                                    goto gm_lb96;
                                }
gm_lb97:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 390, 28);
                            }
gm_lb96:;
                        }
gm_lb95:;
                        uint64_t t682 = gm_l81;
                        uint64_t t683 = (uint64_t)((uint64_t)t682 + (uint64_t)((uint64_t)1ULL));
                        gm_l81 = t683;
                    }
                }
                goto gm_ls684;
gm_ll671:;
                if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb93; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb95; }
                }
                goto gm_lad;
gm_ls684:;
gm_lb93:;
                goto gm_lb91;
            }
gm_lb92:;
            {
                uint8_t t685 = GM_LD(uint8_t, ((((uint8_t *)t666) + 8) + 0));
                uint8_t t686 = (uint8_t)(t685 == ((uint8_t)48ULL));
                if (!t686) {
                    goto gm_lb98;
                }
                memmove(((uint8_t *)&gm_l83), ((((uint8_t *)t666) + 8) + 8), 32);
                void * t687 = F.l0;
                void * t688 = F.l1;
                gm_b16_8 t689 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l83));
                gm_b0_1 t690 = gm_f_mono_cond_pats_armprh7_sso7d0d((void *)NULL, cx, NULL, t687, t688, t689);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb91;
            }
gm_lb98:;
            {
                uint8_t t691 = GM_LD(uint8_t, ((((uint8_t *)t666) + 8) + 0));
                uint8_t t692 = (uint8_t)(t691 == ((uint8_t)49ULL));
                if (!t692) {
                    goto gm_lb99;
                }
                memmove(((uint8_t *)&F.l84), ((((uint8_t *)t666) + 8) + 8), 40);
                void * t693 = F.l0;
                void * t694 = F.l1;
                gm_b16_8 t695 = GM_LD(gm_b16_8, (((uint8_t *)&F.l84) + 8));
                gm_b0_1 t696 = gm_f_mono_cond_pats_armprh7_sso7d0d((void *)NULL, cx, NULL, t693, t694, t695);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb91;
            }
gm_lb99:;
            {
                goto gm_lb91;
            }
gm_lb100:;
            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 389, 5);
        }
gm_lb91:;
    }
    {
        {
            {
                void * t697 = gm_l2;
                uint8_t t698 = GM_LD(uint8_t, ((((uint8_t *)t697) + 8) + 0));
                uint8_t t699 = (uint8_t)(t698 == ((uint8_t)56ULL));
                if (!t699) {
                    goto gm_lb102;
                }
                void * t700 = GM_LD(void *, ((((uint8_t *)t697) + 8) + 8));
                gm_l85 = t700;
                gm_b16_8 t701 = GM_LD(gm_b16_8, ((uint8_t *)&F.l74));
                gm_l86 = t701;
                gm_l87 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t703 = gm_l87;
                        uint64_t t704 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                        uint8_t t705 = (t703 < t704);
                        if (!t705) {
                            goto gm_lb103;
                        }
                        {
                            void * t706 = GM_LD(void *, ((uint8_t *)&gm_l86));
                            uint64_t t707 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                            uint64_t t708 = gm_l87;
                            {
                                {
                                    uint64_t t709 = GM_LD(uint64_t, (((uint8_t *)t706) + (uintptr_t)t708 * 8));
                                    gm_l88 = t709;
                                    {
                                        {
                                            void * t710 = F.l0;
                                            void * t711 = gm_l85;
                                            void * t712 = GM_LD(void *, (((uint8_t *)t711) + 56));
                                            uint64_t t713 = GM_LD(uint64_t, ((((uint8_t *)t711) + 56) + 8));
                                            uint64_t t714 = gm_l88;
                                            if ((uintptr_t)t714 >= (uintptr_t)(t713)) gm_trap_index((uintptr_t)t714, t713, gm_src5eu5l4a7gv6s, 399, 38);
                                            void * t715 = (void *)(((uint8_t *)t712) + (uintptr_t)t714 * 24);
                                            void * t716 = gm_l85;
                                            void * t717 = GM_LD(void *, (((uint8_t *)t716) + 72));
                                            uint64_t t718 = GM_LD(uint64_t, ((((uint8_t *)t716) + 72) + 8));
                                            uint64_t t719 = gm_l88;
                                            if ((uintptr_t)t719 >= (uintptr_t)(t718)) gm_trap_index((uintptr_t)t719, t718, gm_src5eu5l4a7gv6s, 399, 50);
                                            gm_t88rcucg1b7uk t720 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t717) + (uintptr_t)t719 * 88));
                                            gm_f_check_spec_4vp7jhg_sso7d0d((void *)&gm_l120, (void *)NULL, cx, NULL, t710, t715, t720);
                                            if (gm_unw.kind) {
                                                goto gm_ll702;
                                            }
                                            uint8_t t721 = (uint8_t)((((uint8_t *)&gm_l120))[16] != 0);
                                            if (!t721) {
                                                goto gm_lb109;
                                            }
                                            gm_b16_8 t722 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l120));
                                            gm_l89 = t722;
                                            void * t723 = F.l0;
                                            gm_tl874t2atnlh3 t724 = gm_l5;
                                            gm_b16_8 t725 = gm_l89;
                                            gm_tnpifv20irnph t726;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t726 + 0), t725);
                                            gm_b16_8 t727 = gm_f_format_mlqiori_sso7d0d((void *)NULL, cx, NULL, t726);
                                            if (gm_unw.kind) {
                                                goto gm_ll702;
                                            }
                                            gm_b16_8 t728 = GM_LD(gm_b16_8, ((uint8_t *)&t727));
                                            gm_b0_1 t729 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t723, t724, t728);
                                            if (gm_unw.kind) {
                                                goto gm_ll702;
                                            }
                                            goto gm_lb108;
                                        }
gm_lb109:;
                                    }
gm_lb108:;
                                    goto gm_lb106;
                                }
gm_lb107:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 398, 9);
                            }
gm_lb106:;
                        }
gm_lb105:;
                        uint64_t t730 = gm_l87;
                        uint64_t t731 = (uint64_t)((uint64_t)t730 + (uint64_t)((uint64_t)1ULL));
                        gm_l87 = t731;
                    }
                }
                goto gm_ls732;
gm_ll702:;
                if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb103; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb105; }
                }
                goto gm_lad;
gm_ls732:;
gm_lb103:;
                goto gm_lb101;
            }
gm_lb102:;
        }
gm_lb101:;
        void * t733 = gm_l2;
        {
            {
                uint8_t t734 = GM_LD(uint8_t, ((((uint8_t *)t733) + 8) + 0));
                uint8_t t735 = (uint8_t)(t734 == ((uint8_t)57ULL));
                if (!t735) {
                    goto gm_lb111;
                }
                gm_l121 = ((uint8_t)1);
                goto gm_lb110;
            }
gm_lb111:;
            {
                gm_l121 = ((uint8_t)0);
                goto gm_lb110;
            }
gm_lb112:;
            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 404, 8);
        }
gm_lb110:;
    }
    {
        uint8_t t736 = gm_l121;
        if (t736) {
            void * t737 = F.l0;
            void * t738 = F.l1;
            void * t739 = gm_l2;
            gm_b0_1 t740 = gm_f_resolve_write_e97fjom_sso7d0d((void *)NULL, cx, NULL, t737, t738, t739);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        {
            {
                void * t741 = gm_l2;
                uint8_t t742 = GM_LD(uint8_t, ((((uint8_t *)t741) + 8) + 0));
                uint8_t t743 = (uint8_t)(t742 == ((uint8_t)34ULL));
                if (!t743) {
                    goto gm_lb114;
                }
                uint8_t t744 = GM_LD(uint8_t, (((((uint8_t *)t741) + 8) + 8) + 0));
                uint8_t t745 = (uint8_t)(t744 == ((uint8_t)88ULL));
                if (!t745) {
                    goto gm_lb114;
                }
                uint32_t t746 = GM_LD(uint32_t, (((((uint8_t *)t741) + 8) + 8) + 4));
                gm_l90 = t746;
                gm_b16_8 t747 = GM_LD(gm_b16_8, (((((uint8_t *)t741) + 8) + 8) + 16));
                gm_l91 = t747;
                {
                    void * t748 = F.l0;
                    void * t749 = GM_LD(void *, ((uint8_t *)&gm_l91));
                    uint64_t t750 = GM_LD(uint64_t, (((uint8_t *)&gm_l91) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t750)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t750, gm_src5eu5l4a7gv6s, 410, 33);
                    void * t751 = (void *)(((uint8_t *)t749) + (uintptr_t)((uint64_t)0ULL) * 88);
                    void * t752 = F.l0;
                    void * t753 = GM_LD(void *, (((uint8_t *)t752) + 2848));
                    uint64_t t754 = GM_LD(uint64_t, ((((uint8_t *)t752) + 2848) + 8));
                    uint32_t t755 = gm_l90;
                    if ((uintptr_t)t755 >= (uintptr_t)(t754)) gm_trap_index((uintptr_t)t755, t754, gm_src5eu5l4a7gv6s, 410, 42);
                    void * t756 = gm_l2;
                    gm_tl874t2atnlh3 t757 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t756) + 72));
                    void * t758 = F.l1;
                    gm_tl874t2atnlh3 t759 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t758) + 96));
                    gm_toceffb697p0u t760;
                    GM_ST(uint8_t, (uint8_t *)&t760 + 13, 0);
                    GM_ST(uint16_t, (uint8_t *)&t760 + 14, 0);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t760), t759);
                    ((uint8_t *)&t760)[12] = 1;
                    gm_b0_1 t761 = gm_f_check_static_assert_s4f7i6i_sso7d0d((void *)NULL, cx, NULL, t748, t751, &(*(gm_th2lqbo77pvsc *)(((uint8_t *)t753) + (uintptr_t)t755 * 24)), t757, t760);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t762 = gm_l2;
                    void * t763 = F.l0;
                    void * t764 = gm_l2;
                    gm_tl874t2atnlh3 t765 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t764) + 72));
                    void * t766 = gm_f_unit_ohk62mc_sso7d0d((void *)NULL, cx, NULL, t763, t765);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memmove(((uint8_t *)t762), ((uint8_t *)t766), 88);
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb114:;
        }
gm_lb113:;
        {
            {
                void * t767 = gm_l2;
                uint8_t t768 = GM_LD(uint8_t, ((((uint8_t *)t767) + 8) + 0));
                uint8_t t769 = (uint8_t)(t768 == ((uint8_t)34ULL));
                if (!t769) {
                    goto gm_lb116;
                }
                uint8_t t770 = GM_LD(uint8_t, (((((uint8_t *)t767) + 8) + 8) + 0));
                uint8_t t771 = (uint8_t)(t770 == ((uint8_t)89ULL));
                if (!t771) {
                    goto gm_lb116;
                }
                uint32_t t772 = GM_LD(uint32_t, (((((uint8_t *)t767) + 8) + 8) + 4));
                gm_l92 = t772;
                gm_b16_8 t773 = GM_LD(gm_b16_8, (((((uint8_t *)t767) + 8) + 8) + 16));
                gm_l93 = t773;
                void * t774 = F.l0;
                void * t775 = GM_LD(void *, ((uint8_t *)&gm_l93));
                uint64_t t776 = GM_LD(uint64_t, (((uint8_t *)&gm_l93) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t776)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t776, gm_src5eu5l4a7gv6s, 415, 79);
                void * t777 = (void *)(((uint8_t *)t775) + (uintptr_t)((uint64_t)0ULL) * 88);
                uint8_t t778 = gm_f_names_params_oiufeim(t774, t777);
                uint8_t t779 = (uint8_t)!t778;
                if (!t779) {
                    goto gm_lb116;
                }
                void * t780 = F.l0;
                void * t781 = GM_LD(void *, (((uint8_t *)t780) + 3016));
                uint64_t t782 = GM_LD(uint64_t, ((((uint8_t *)t780) + 3016) + 8));
                uint32_t t783 = gm_l92;
                if ((uintptr_t)t783 >= (uintptr_t)(t782)) gm_trap_index((uintptr_t)t783, t782, gm_src5eu5l4a7gv6s, 416, 16);
                memmove(((uint8_t *)&gm_l94), (((uint8_t *)t781) + (uintptr_t)t783 * 24), 24);
                {
                    {
                        {
                            void * t784 = F.l0;
                            void * t785 = (void *)(((uint8_t *)t784) + 8);
                            void * t786 = F.l0;
                            gm_t88rcucg1b7uk t787 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l94) + 16));
                            void * t788 = F.l1;
                            gm_b16_8 t789 = GM_LD(gm_b16_8, ((uint8_t *)t788));
                            gm_t88rcucg1b7uk t790 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t786, t787, t789);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_f_kind_jcnt4hm((void *)&gm_l122, t785, GM_CONV(gm_csguankko4lmhd, t790));
                        }
                        uint8_t t791 = GM_LD(uint8_t, (((uint8_t *)&gm_l122) + 0));
                        uint8_t t792 = (uint8_t)(t791 == ((uint8_t)17ULL));
                        if (!t792) {
                            goto gm_lb118;
                        }
                        uint32_t t793 = GM_LD(uint32_t, (((uint8_t *)&gm_l122) + 8));
                        gm_l95 = t793;
                        {
                            void * t794 = gm_l2;
                            void * t795 = F.l0;
                            void * t796 = GM_LD(void *, ((uint8_t *)&gm_l94));
                            uint64_t t797 = GM_LD(uint64_t, (((uint8_t *)&gm_l94) + 8));
                            uint32_t t798 = gm_l95;
                            void * t799 = GM_LD(void *, ((uint8_t *)&gm_l93));
                            uint64_t t800 = GM_LD(uint64_t, (((uint8_t *)&gm_l93) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t800)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t800, gm_src5eu5l4a7gv6s, 418, 64);
                            void * t801 = (void *)(((uint8_t *)t799) + (uintptr_t)((uint64_t)0ULL) * 88);
                            void * t802 = gm_f_default_for_instance_hujhr3b_sso7d0d((void *)NULL, cx, NULL, t795, t796, t797, t798, t801);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memmove(((uint8_t *)t794), ((uint8_t *)t802), 88);
                        }
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb118:;
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb117:;
            }
gm_lb116:;
        }
gm_lb115:;
    }
    {
        void * t803 = gm_l2;
        {
            {
                uint8_t t804 = GM_LD(uint8_t, ((((uint8_t *)t803) + 8) + 0));
                uint8_t t805 = (uint8_t)(t804 == ((uint8_t)59ULL));
                if (!t805) {
                    goto gm_lb120;
                }
                gm_l123 = ((uint8_t)1);
                goto gm_lb119;
            }
gm_lb120:;
            {
                gm_l123 = ((uint8_t)0);
                goto gm_lb119;
            }
gm_lb121:;
            gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 421, 8);
        }
gm_lb119:;
        uint8_t t806 = gm_l123;
        if (t806) {
            void * t807 = gm_l2;
            void * t808 = F.l0;
            void * t809 = F.l1;
            void * t810 = GM_LD(void *, (((uint8_t *)t809) + 112));
            void * t811 = gm_l2;
            void * t812 = gm_f_soa_expand_3sslcgg_sso7d0d((void *)NULL, cx, NULL, t808, t810, t811);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memmove(((uint8_t *)t807), ((uint8_t *)t812), 88);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        {
            {
                void * t813 = gm_l2;
                uint8_t t814 = GM_LD(uint8_t, ((((uint8_t *)t813) + 8) + 0));
                uint8_t t815 = (uint8_t)(t814 == ((uint8_t)34ULL));
                if (!t815) {
                    goto gm_lb123;
                }
                uint8_t t816 = GM_LD(uint8_t, (((((uint8_t *)t813) + 8) + 8) + 0));
                uint8_t t817 = (uint8_t)(t816 == ((uint8_t)8ULL));
                if (!t817) {
                    goto gm_lb123;
                }
                gm_b16_8 t818 = GM_LD(gm_b16_8, (((((uint8_t *)t813) + 8) + 8) + 16));
                gm_l96 = t818;
                void * t819 = F.l1;
                uint64_t t820 = GM_LD(uint64_t, (((uint8_t *)t819) + 8));
                uint8_t t821 = (t820 > ((uint64_t)0ULL));
                if (!t821) {
                    goto gm_lb123;
                }
                void * t822 = F.l0;
                void * t823 = (void *)(((uint8_t *)t822) + 8);
                gm_t88rcucg1b7uk t824 = gm_l4;
                uint8_t t825 = gm_f_has_param_u9t0efs(t823, GM_CONV(gm_csguankko4lmhd, t824));
                uint8_t t826 = (uint8_t)!t825;
                if (!t826) {
                    goto gm_lb123;
                }
                void * t827 = GM_LD(void *, ((uint8_t *)&gm_l96));
                uint64_t t828 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t828)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t828, gm_src5eu5l4a7gv6s, 427, 16);
                gm_t88rcucg1b7uk t829 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t827) + (uintptr_t)((uint64_t)0ULL) * 88));
                gm_l97 = t829;
                void * t830 = F.l0;
                void * t831 = (void *)(((uint8_t *)t830) + 8);
                gm_t88rcucg1b7uk t832 = gm_l97;
                uint8_t t833 = gm_f_has_param_u9t0efs(t831, GM_CONV(gm_csguankko4lmhd, t832));
                uint8_t t834 = (uint8_t)!t833;
                if (t834) {
                    {
                        void * t835 = F.l0;
                        gm_t88rcucg1b7uk t836 = gm_l97;
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l124, (void *)NULL, cx, NULL, t835, t836);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t837 = GM_LD(uint64_t, ((uint8_t *)&gm_l124));
                    gm_l98 = t837;
                    {
                        void * t838 = F.l0;
                        gm_t88rcucg1b7uk t839 = gm_l4;
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l125, (void *)NULL, cx, NULL, t838, t839);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t840 = GM_LD(uint64_t, ((uint8_t *)&gm_l125));
                    gm_l99 = t840;
                    uint64_t t841 = gm_l98;
                    uint64_t t842 = gm_l99;
                    uint8_t t843 = (!(t841 == t842));
                    if (t843) {
                        void * t844 = F.l0;
                        gm_tl874t2atnlh3 t845 = gm_l5;
                        void * t846 = F.l0;
                        gm_t88rcucg1b7uk t847 = gm_l97;
                        gm_b16_8 t848 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t846, t847);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t849 = gm_l98;
                        void * t850 = F.l0;
                        gm_t88rcucg1b7uk t851 = gm_l4;
                        gm_b16_8 t852 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t850, t851);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t853 = gm_l99;
                        gm_thddbqb6snabm t854;
                        GM_ST(gm_b16_8, ((uint8_t *)&t854 + 0), t848);
                        GM_ST(uint64_t, ((uint8_t *)&t854 + 16), t849);
                        GM_ST(gm_b16_8, ((uint8_t *)&t854 + 24), t852);
                        GM_ST(uint64_t, ((uint8_t *)&t854 + 40), t853);
                        gm_b16_8 t855 = gm_f_format_le00do2_sso7d0d((void *)NULL, cx, NULL, &t854);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t856 = GM_LD(gm_b16_8, ((uint8_t *)&t855));
                        gm_b0_1 t857 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t844, t845, t856);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                }
                goto gm_lb122;
            }
gm_lb123:;
        }
gm_lb122:;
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
__attribute__((aligned(4))) uint32_t gm_f_mono_fn_aj1vgri(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2) {
    struct gm_fr_mono_fn_aj1vgri F;
    void * gm_l0; /* s */
    void * gm_l1; /* mc */
    uint32_t gm_l2; /* id */
    uint32_t gm_l3; /* n */
    gm_tiilmfd16v3fc gm_l4; /* inst */
    uint8_t gm_l5; /* has_param */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t88rcucg1b7uk gm_l8; /* a */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t88rcucg1b7uk gm_l12; /* a */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint32_t gm_l20; /* new_id */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    gm_t9805qtonbsag gm_l26; /* parent */
    uint32_t gm_l27; /* p */
    void * gm_l28; /* body */
    void * gm_l29; /* b */
    void * gm_l30; /* copy */
    uint8_t gm_l31; /* was */
    void * gm_l32; /* outer_locals */
    void * gm_l33; /* nd */
    GM_STACK_CHECK(&F, 1546u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l34;
    {
        {
            {
                void * t30 = gm_l1;
                void * t31 = (void *)(((uint8_t *)t30) + 16);
                uint32_t t32 = gm_l2;
                gm_t9805qtonbsag t33 = gm_f_find_pair_ddtpbq9(t31, t32);
                gm_l34 = t33;
                uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l34))[4] != 0);
                if (!t34) {
                    goto gm_lb2;
                }
                uint32_t t35 = GM_LD(uint32_t, ((uint8_t *)&gm_l34));
                gm_l3 = t35;
                uint32_t t36 = gm_l3;
                F.ret = t36;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                {
                    void * t37 = gm_l0;
                    void * t38 = GM_LD(void *, (((uint8_t *)t37) + 456));
                    uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 456) + 8));
                    uint32_t t40 = gm_l2;
                    if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_src5eu5l4a7gv6s, 472, 16);
                    uint8_t t41 = (uint8_t)((((((uint8_t *)t38) + (uintptr_t)t40 * 200) + 96))[24] != 0);
                    if (!t41) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&gm_l4), ((((uint8_t *)t38) + (uintptr_t)t40 * 200) + 96), 24);
                }
                gm_l5 = ((uint8_t)0);
                gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
                gm_l6 = t42;
                gm_l7 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t43 = gm_l7;
                        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t45 = (t43 < t44);
                        if (!t45) {
                            goto gm_lb5;
                        }
                        {
                            void * t46 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t48 = gm_l7;
                            {
                                {
                                    gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t46) + (uintptr_t)t48 * 4));
                                    gm_l8 = t49;
                                    void * t50 = gm_l0;
                                    void * t51 = (void *)(((uint8_t *)t50) + 8);
                                    gm_t88rcucg1b7uk t52 = gm_l8;
                                    uint8_t t53 = gm_f_has_param_u9t0efs(t51, GM_CONV(gm_csguankko4lmhd, t52));
                                    if (t53) {
                                        gm_l5 = ((uint8_t)1);
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 474, 9);
                            }
gm_lb8:;
                        }
gm_lb7:;
                        uint64_t t54 = gm_l7;
                        uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t55;
                    }
                }
gm_lb5:;
                uint8_t t56 = gm_l5;
                uint8_t t57 = (uint8_t)!t56;
                if (t57) {
                    uint32_t t58 = gm_l2;
                    F.ret = t58;
                    goto gm_fret;
                }
                {
                    gm_trqfvmjtt4sij t59;
                    gm_f_list_nof7vfj((void *)&t59, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l9 = t59;
                }
                gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
                gm_l10 = t60;
                gm_l11 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t61 = gm_l11;
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint8_t t63 = (t61 < t62);
                        if (!t63) {
                            goto gm_lb10;
                        }
                        {
                            void * t64 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t66 = gm_l11;
                            {
                                {
                                    gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t64) + (uintptr_t)t66 * 4));
                                    gm_l12 = t67;
                                    void * t68 = (void *)((uint8_t *)&F.l9);
                                    void * t69 = gm_l0;
                                    gm_t88rcucg1b7uk t70 = gm_l12;
                                    void * t71 = gm_l1;
                                    gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)t71));
                                    gm_t88rcucg1b7uk t73 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t69, t70, t72);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t74 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t68, t73);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb13;
                                }
gm_lb14:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 479, 9);
                            }
gm_lb13:;
                        }
gm_lb12:;
                        uint64_t t75 = gm_l11;
                        uint64_t t76 = (uint64_t)((uint64_t)t75 + (uint64_t)((uint64_t)1ULL));
                        gm_l11 = t76;
                    }
                }
gm_lb10:;
                void * t77 = gm_l0;
                uint32_t t78 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                void * t81 = gm_l1;
                gm_tl874t2atnlh3 t82 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t81) + 96));
                uint32_t t83 = gm_f_instantiate_35r5pb2((void *)NULL, cx, NULL, t77, t78, t80, t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t83;
                goto gm_fret;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t84 = gm_l0;
        void * t85 = GM_LD(void *, (((uint8_t *)t84) + 496));
        uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t84) + 496) + 8));
        uint32_t t87 = gm_l2;
        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_src5eu5l4a7gv6s, 482, 12);
        uint8_t t88 = GM_LD(uint8_t, ((((uint8_t *)t85) + (uintptr_t)t87 * 64) + 56));
        uint8_t t89 = (uint8_t)!t88;
        if (t89) {
            uint32_t t90 = gm_l2;
            F.ret = t90;
            goto gm_fret;
        }
        void * t91 = gm_l0;
        void * t92 = GM_LD(void *, (((uint8_t *)t91) + 456));
        uint64_t t93 = GM_LD(uint64_t, ((((uint8_t *)t91) + 456) + 8));
        uint32_t t94 = gm_l2;
        if ((uintptr_t)t94 >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)t94, t93, gm_src5eu5l4a7gv6s, 484, 12);
        memmove(((uint8_t *)&F.l13), (((uint8_t *)t92) + (uintptr_t)t94 * 200), 200);
        gm_trqfvmjtt4sij t95;
        gm_f_list_af74s0q((void *)&t95, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t95;
        gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 40));
        gm_l15 = t96;
        gm_l16 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t97 = gm_l16;
                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t99 = (t97 < t98);
                if (!t99) {
                    goto gm_lb15;
                }
                {
                    void * t100 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint64_t t102 = gm_l16;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l17), (((uint8_t *)t100) + (uintptr_t)t102 * 56), 56);
                            }
                            {
                                memmove(((uint8_t *)&F.l18), ((uint8_t *)&F.l17), 56);
                            }
                            void * t103 = gm_l0;
                            gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l17) + 16));
                            void * t105 = gm_l1;
                            gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)t105));
                            gm_t88rcucg1b7uk t107 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t103, t104, t106);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)&F.l18) + 16), t107);
                            {
                                void * t108 = (void *)((uint8_t *)&F.l14);
                                gm_b0_1 t109 = gm_f_push_o8u01sh((void *)NULL, cx, NULL, t108, &(*(gm_t5v0c8ia6a5mo *)((uint8_t *)&F.l18)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb18;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 486, 5);
                    }
gm_lb18:;
                }
gm_lb17:;
                uint64_t t110 = gm_l16;
                uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
                gm_l16 = t111;
            }
        }
gm_lb15:;
        void * t112 = gm_l0;
        void * t113 = GM_LD(void *, (((uint8_t *)t112) + 496));
        uint64_t t114 = GM_LD(uint64_t, ((((uint8_t *)t112) + 496) + 8));
        uint32_t t115 = gm_l2;
        if ((uintptr_t)t115 >= (uintptr_t)(t114)) gm_trap_index((uintptr_t)t115, t114, gm_src5eu5l4a7gv6s, 491, 12);
        memmove(((uint8_t *)&F.l19), (((uint8_t *)t113) + (uintptr_t)t115 * 64), 64);
        void * t116 = gm_l0;
        gm_t9qkh0rsooc8d t117 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l19));
        gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_tl874t2atnlh3 t119 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l13) + 16));
        uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 32));
        gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        void * t122 = gm_l0;
        gm_t88rcucg1b7uk t123 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l13) + 56));
        void * t124 = gm_l1;
        gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)t124));
        gm_t88rcucg1b7uk t126 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t122, t123, t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t127 = gm_l0;
        void * t128 = (void *)(((uint8_t *)&F.l13) + 64);
        void * t129 = gm_l1;
        gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)t129));
        gm_tnpifv20irnph t131 = gm_f_subst_effects_jnlbu5m((void *)NULL, cx, NULL, t127, t128, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t132 = gm_f_new_nested_fn_r5u4ioo((void *)NULL, cx, NULL, t116, t117, t118, t119, t120, t121, t126, t131);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l20 = t132;
    }
    {
        void * t133 = gm_l1;
        void * t134 = (void *)(((uint8_t *)t133) + 16);
        uint32_t t135 = gm_l2;
        uint32_t t136 = gm_l20;
        gm_tcc1rq4n1avb2 t137;
        GM_ST(uint32_t, ((uint8_t *)&t137 + 0), t135);
        GM_ST(uint32_t, ((uint8_t *)&t137 + 4), t136);
        gm_b0_1 t138 = gm_f_push_1ncolkq((void *)NULL, cx, NULL, t134, t137);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t139 = gm_l0;
        void * t140 = (void *)(((uint8_t *)t139) + 3632);
        uint32_t t141 = gm_l20;
        uint32_t t142 = gm_l20;
        gm_b0_1 t143 = gm_f_put_33kejrs((void *)NULL, cx, NULL, t140, t141, t142);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t144;
        gm_f_list_p9s2t99((void *)&t144, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l21 = t144;
        gm_b16_8 t145 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 24));
        gm_l22 = t145;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t146 = gm_l23;
                uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                uint8_t t148 = (t146 < t147);
                if (!t148) {
                    goto gm_lb20;
                }
                {
                    void * t149 = GM_LD(void *, ((uint8_t *)&gm_l22));
                    uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint64_t t151 = gm_l23;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l24), (((uint8_t *)t149) + (uintptr_t)t151 * 40), 40);
                            }
                            {
                                memmove(((uint8_t *)&F.l25), ((uint8_t *)&F.l24), 40);
                            }
                            void * t152 = gm_l0;
                            void * t153 = gm_l1;
                            gm_t88rcucg1b7uk t154 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l24) + 16));
                            gm_t88rcucg1b7uk t155 = gm_f_mono_ty_atcu0jn((void *)NULL, cx, NULL, t152, t153, t154);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)&F.l25) + 16), t155);
                            {
                                void * t156 = (void *)((uint8_t *)&F.l21);
                                gm_b0_1 t157 = gm_f_push_am7bo0v((void *)NULL, cx, NULL, t156, &(*(gm_tmb01slovb6mb *)((uint8_t *)&F.l25)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 496, 5);
                    }
gm_lb23:;
                }
gm_lb22:;
                uint64_t t158 = gm_l23;
                uint64_t t159 = (uint64_t)((uint64_t)t158 + (uint64_t)((uint64_t)1ULL));
                gm_l23 = t159;
            }
        }
gm_lb20:;
        gm_t9805qtonbsag t160;
        memset(&t160, 0, sizeof t160);
        gm_l26 = t160;
        {
            {
                uint8_t t161 = (uint8_t)(((((uint8_t *)&F.l19) + 48))[4] != 0);
                if (!t161) {
                    goto gm_lb26;
                }
                uint32_t t162 = GM_LD(uint32_t, (((uint8_t *)&F.l19) + 48));
                gm_l27 = t162;
                void * t163 = gm_l0;
                void * t164 = gm_l1;
                uint32_t t165 = gm_l27;
                uint32_t t166 = gm_f_mono_fn_aj1vgri((void *)NULL, cx, NULL, t163, t164, t165);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t167;
                GM_ST(uint8_t, (uint8_t *)&t167 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t167 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t167), t166);
                ((uint8_t *)&t167)[4] = 1;
                gm_l26 = t167;
                goto gm_lb25;
            }
gm_lb26:;
        }
gm_lb25:;
        gm_l28 = ((void *)0);
        {
            {
                uint8_t t168 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l19) + 40)) != 0);
                if (!t168) {
                    goto gm_lb28;
                }
                void * t169 = GM_LD(void *, (((uint8_t *)&F.l19) + 40));
                gm_l29 = t169;
                void * t170 = gm_l29;
                void * t171 = gm_f_clone_expr_af0u1qc((void *)NULL, cx, NULL, t170);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l30 = t171;
                void * t172 = gm_l1;
                uint8_t t173 = GM_LD(uint8_t, (((uint8_t *)t172) + 108));
                gm_l31 = t173;
                void * t174 = gm_l1;
                void * t175 = GM_LD(void *, (((uint8_t *)t174) + 112));
                gm_l32 = t175;
                void * t176 = gm_l1;
                GM_ST(uint8_t, (((uint8_t *)t176) + 108), ((uint8_t)1));
                void * t177 = gm_l1;
                void * t178 = (void *)((uint8_t *)&F.l21);
                GM_ST(void *, (((uint8_t *)t177) + 112), t178);
                void * t179 = gm_l0;
                void * t180 = gm_l1;
                void * t181 = gm_l30;
                gm_b0_1 t182 = gm_f_mono_expr_p8qb7fe((void *)NULL, cx, NULL, t179, t180, t181);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t183 = gm_l1;
                uint8_t t184 = gm_l31;
                GM_ST(uint8_t, (((uint8_t *)t183) + 108), t184);
                void * t185 = gm_l1;
                void * t186 = gm_l32;
                GM_ST(void *, (((uint8_t *)t185) + 112), t186);
                void * t187 = gm_l30;
                gm_l28 = t187;
                goto gm_lb27;
            }
gm_lb28:;
        }
gm_lb27:;
    }
    {
        void * t188 = gm_l0;
        void * t189 = GM_LD(void *, (((uint8_t *)t188) + 496));
        uint64_t t190 = GM_LD(uint64_t, ((((uint8_t *)t188) + 496) + 8));
        uint32_t t191 = gm_l20;
        if ((uintptr_t)t191 >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)t191, t190, gm_src5eu5l4a7gv6s, 516, 12);
        void * t192 = (void *)(((uint8_t *)t189) + (uintptr_t)t191 * 64);
        gm_l33 = t192;
        void * t193 = gm_l33;
        gm_b16_8 t194 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 8));
        GM_ST(gm_b16_8, (((uint8_t *)t193) + 8), t194);
        void * t195 = gm_l33;
        gm_b16_8 t196 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
        GM_ST(gm_b16_8, (((uint8_t *)t195) + 24), t196);
        void * t197 = gm_l33;
        void * t198 = gm_l28;
        GM_ST(void *, (((uint8_t *)t197) + 40), t198);
        void * t199 = gm_l33;
        gm_t9805qtonbsag t200 = gm_l26;
        GM_ST(gm_t9805qtonbsag, (((uint8_t *)t199) + 48), t200);
        void * t201 = gm_l33;
        GM_ST(uint8_t, (((uint8_t *)t201) + 56), ((uint8_t)1));
        uint32_t t202 = gm_l20;
        F.ret = t202;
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
__attribute__((aligned(4))) uint32_t gm_f_mono_fn_aj1vgri_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2) {
    struct gm_fr_mono_fn_aj1vgri F;
    void * gm_l0; /* s */
    void * gm_l1; /* mc */
    uint32_t gm_l2; /* id */
    uint32_t gm_l3; /* n */
    gm_tiilmfd16v3fc gm_l4; /* inst */
    uint8_t gm_l5; /* has_param */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t88rcucg1b7uk gm_l8; /* a */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t88rcucg1b7uk gm_l12; /* a */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint32_t gm_l20; /* new_id */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    gm_t9805qtonbsag gm_l26; /* parent */
    uint32_t gm_l27; /* p */
    void * gm_l28; /* body */
    void * gm_l29; /* b */
    void * gm_l30; /* copy */
    uint8_t gm_l31; /* was */
    void * gm_l32; /* outer_locals */
    void * gm_l33; /* nd */
    GM_STACK_CHECK(&F, 1546u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l34;
    {
        {
            {
                void * t30 = gm_l1;
                void * t31 = (void *)(((uint8_t *)t30) + 16);
                uint32_t t32 = gm_l2;
                gm_t9805qtonbsag t33 = gm_f_find_pair_ddtpbq9(t31, t32);
                gm_l34 = t33;
                uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l34))[4] != 0);
                if (!t34) {
                    goto gm_lb2;
                }
                uint32_t t35 = GM_LD(uint32_t, ((uint8_t *)&gm_l34));
                gm_l3 = t35;
                uint32_t t36 = gm_l3;
                F.ret = t36;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                {
                    void * t37 = gm_l0;
                    void * t38 = GM_LD(void *, (((uint8_t *)t37) + 456));
                    uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 456) + 8));
                    uint32_t t40 = gm_l2;
                    if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_src5eu5l4a7gv6s, 472, 16);
                    uint8_t t41 = (uint8_t)((((((uint8_t *)t38) + (uintptr_t)t40 * 200) + 96))[24] != 0);
                    if (!t41) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&gm_l4), ((((uint8_t *)t38) + (uintptr_t)t40 * 200) + 96), 24);
                }
                gm_l5 = ((uint8_t)0);
                gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
                gm_l6 = t42;
                gm_l7 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t43 = gm_l7;
                        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t45 = (t43 < t44);
                        if (!t45) {
                            goto gm_lb5;
                        }
                        {
                            void * t46 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t48 = gm_l7;
                            {
                                {
                                    gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t46) + (uintptr_t)t48 * 4));
                                    gm_l8 = t49;
                                    void * t50 = gm_l0;
                                    void * t51 = (void *)(((uint8_t *)t50) + 8);
                                    gm_t88rcucg1b7uk t52 = gm_l8;
                                    uint8_t t53 = gm_f_has_param_u9t0efs(t51, GM_CONV(gm_csguankko4lmhd, t52));
                                    if (t53) {
                                        gm_l5 = ((uint8_t)1);
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 474, 9);
                            }
gm_lb8:;
                        }
gm_lb7:;
                        uint64_t t54 = gm_l7;
                        uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t55;
                    }
                }
gm_lb5:;
                uint8_t t56 = gm_l5;
                uint8_t t57 = (uint8_t)!t56;
                if (t57) {
                    uint32_t t58 = gm_l2;
                    F.ret = t58;
                    goto gm_fret;
                }
                {
                    gm_trqfvmjtt4sij t59;
                    gm_f_list_nof7vfj_sso7d0d((void *)&t59, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l9 = t59;
                }
                gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
                gm_l10 = t60;
                gm_l11 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t61 = gm_l11;
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint8_t t63 = (t61 < t62);
                        if (!t63) {
                            goto gm_lb10;
                        }
                        {
                            void * t64 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t66 = gm_l11;
                            {
                                {
                                    gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t64) + (uintptr_t)t66 * 4));
                                    gm_l12 = t67;
                                    void * t68 = (void *)((uint8_t *)&F.l9);
                                    void * t69 = gm_l0;
                                    gm_t88rcucg1b7uk t70 = gm_l12;
                                    void * t71 = gm_l1;
                                    gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)t71));
                                    gm_t88rcucg1b7uk t73 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t69, t70, t72);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t74 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t68, t73);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb13;
                                }
gm_lb14:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 479, 9);
                            }
gm_lb13:;
                        }
gm_lb12:;
                        uint64_t t75 = gm_l11;
                        uint64_t t76 = (uint64_t)((uint64_t)t75 + (uint64_t)((uint64_t)1ULL));
                        gm_l11 = t76;
                    }
                }
gm_lb10:;
                void * t77 = gm_l0;
                uint32_t t78 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                void * t81 = gm_l1;
                gm_tl874t2atnlh3 t82 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t81) + 96));
                uint32_t t83 = gm_f_instantiate_35r5pb2_sso7d0d((void *)NULL, cx, NULL, t77, t78, t80, t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t83;
                goto gm_fret;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t84 = gm_l0;
        void * t85 = GM_LD(void *, (((uint8_t *)t84) + 496));
        uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t84) + 496) + 8));
        uint32_t t87 = gm_l2;
        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_src5eu5l4a7gv6s, 482, 12);
        uint8_t t88 = GM_LD(uint8_t, ((((uint8_t *)t85) + (uintptr_t)t87 * 64) + 56));
        uint8_t t89 = (uint8_t)!t88;
        if (t89) {
            uint32_t t90 = gm_l2;
            F.ret = t90;
            goto gm_fret;
        }
        void * t91 = gm_l0;
        void * t92 = GM_LD(void *, (((uint8_t *)t91) + 456));
        uint64_t t93 = GM_LD(uint64_t, ((((uint8_t *)t91) + 456) + 8));
        uint32_t t94 = gm_l2;
        if ((uintptr_t)t94 >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)t94, t93, gm_src5eu5l4a7gv6s, 484, 12);
        memmove(((uint8_t *)&F.l13), (((uint8_t *)t92) + (uintptr_t)t94 * 200), 200);
        gm_trqfvmjtt4sij t95;
        gm_f_list_af74s0q_sso7d0d((void *)&t95, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t95;
        gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 40));
        gm_l15 = t96;
        gm_l16 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t97 = gm_l16;
                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t99 = (t97 < t98);
                if (!t99) {
                    goto gm_lb15;
                }
                {
                    void * t100 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint64_t t102 = gm_l16;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l17), (((uint8_t *)t100) + (uintptr_t)t102 * 56), 56);
                            }
                            {
                                memmove(((uint8_t *)&F.l18), ((uint8_t *)&F.l17), 56);
                            }
                            void * t103 = gm_l0;
                            gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l17) + 16));
                            void * t105 = gm_l1;
                            gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)t105));
                            gm_t88rcucg1b7uk t107 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t103, t104, t106);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)&F.l18) + 16), t107);
                            {
                                void * t108 = (void *)((uint8_t *)&F.l14);
                                gm_b0_1 t109 = gm_f_push_o8u01sh_sso7d0d((void *)NULL, cx, NULL, t108, &(*(gm_t5v0c8ia6a5mo *)((uint8_t *)&F.l18)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb18;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 486, 5);
                    }
gm_lb18:;
                }
gm_lb17:;
                uint64_t t110 = gm_l16;
                uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
                gm_l16 = t111;
            }
        }
gm_lb15:;
        void * t112 = gm_l0;
        void * t113 = GM_LD(void *, (((uint8_t *)t112) + 496));
        uint64_t t114 = GM_LD(uint64_t, ((((uint8_t *)t112) + 496) + 8));
        uint32_t t115 = gm_l2;
        if ((uintptr_t)t115 >= (uintptr_t)(t114)) gm_trap_index((uintptr_t)t115, t114, gm_src5eu5l4a7gv6s, 491, 12);
        memmove(((uint8_t *)&F.l19), (((uint8_t *)t113) + (uintptr_t)t115 * 64), 64);
        void * t116 = gm_l0;
        gm_t9qkh0rsooc8d t117 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l19));
        gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_tl874t2atnlh3 t119 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l13) + 16));
        uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 32));
        gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        void * t122 = gm_l0;
        gm_t88rcucg1b7uk t123 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l13) + 56));
        void * t124 = gm_l1;
        gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)t124));
        gm_t88rcucg1b7uk t126 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t122, t123, t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t127 = gm_l0;
        void * t128 = (void *)(((uint8_t *)&F.l13) + 64);
        void * t129 = gm_l1;
        gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)t129));
        gm_tnpifv20irnph t131 = gm_f_subst_effects_jnlbu5m_sso7d0d((void *)NULL, cx, NULL, t127, t128, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t132 = gm_f_new_nested_fn_r5u4ioo_sso7d0d((void *)NULL, cx, NULL, t116, t117, t118, t119, t120, t121, t126, t131);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l20 = t132;
    }
    {
        void * t133 = gm_l1;
        void * t134 = (void *)(((uint8_t *)t133) + 16);
        uint32_t t135 = gm_l2;
        uint32_t t136 = gm_l20;
        gm_tcc1rq4n1avb2 t137;
        GM_ST(uint32_t, ((uint8_t *)&t137 + 0), t135);
        GM_ST(uint32_t, ((uint8_t *)&t137 + 4), t136);
        gm_b0_1 t138 = gm_f_push_1ncolkq_sso7d0d((void *)NULL, cx, NULL, t134, t137);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t139 = gm_l0;
        void * t140 = (void *)(((uint8_t *)t139) + 3632);
        uint32_t t141 = gm_l20;
        uint32_t t142 = gm_l20;
        gm_b0_1 t143 = gm_f_put_33kejrs_sso7d0d((void *)NULL, cx, NULL, t140, t141, t142);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t144;
        gm_f_list_p9s2t99_sso7d0d((void *)&t144, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l21 = t144;
        gm_b16_8 t145 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 24));
        gm_l22 = t145;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t146 = gm_l23;
                uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                uint8_t t148 = (t146 < t147);
                if (!t148) {
                    goto gm_lb20;
                }
                {
                    void * t149 = GM_LD(void *, ((uint8_t *)&gm_l22));
                    uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint64_t t151 = gm_l23;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l24), (((uint8_t *)t149) + (uintptr_t)t151 * 40), 40);
                            }
                            {
                                memmove(((uint8_t *)&F.l25), ((uint8_t *)&F.l24), 40);
                            }
                            void * t152 = gm_l0;
                            void * t153 = gm_l1;
                            gm_t88rcucg1b7uk t154 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l24) + 16));
                            gm_t88rcucg1b7uk t155 = gm_f_mono_ty_atcu0jn_sso7d0d((void *)NULL, cx, NULL, t152, t153, t154);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)&F.l25) + 16), t155);
                            {
                                void * t156 = (void *)((uint8_t *)&F.l21);
                                gm_b0_1 t157 = gm_f_push_am7bo0v_sso7d0d((void *)NULL, cx, NULL, t156, &(*(gm_tmb01slovb6mb *)((uint8_t *)&F.l25)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                        gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 496, 5);
                    }
gm_lb23:;
                }
gm_lb22:;
                uint64_t t158 = gm_l23;
                uint64_t t159 = (uint64_t)((uint64_t)t158 + (uint64_t)((uint64_t)1ULL));
                gm_l23 = t159;
            }
        }
gm_lb20:;
        gm_t9805qtonbsag t160;
        memset(&t160, 0, sizeof t160);
        gm_l26 = t160;
        {
            {
                uint8_t t161 = (uint8_t)(((((uint8_t *)&F.l19) + 48))[4] != 0);
                if (!t161) {
                    goto gm_lb26;
                }
                uint32_t t162 = GM_LD(uint32_t, (((uint8_t *)&F.l19) + 48));
                gm_l27 = t162;
                void * t163 = gm_l0;
                void * t164 = gm_l1;
                uint32_t t165 = gm_l27;
                uint32_t t166 = gm_f_mono_fn_aj1vgri_sso7d0d((void *)NULL, cx, NULL, t163, t164, t165);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9805qtonbsag t167;
                GM_ST(uint8_t, (uint8_t *)&t167 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t167 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t167), t166);
                ((uint8_t *)&t167)[4] = 1;
                gm_l26 = t167;
                goto gm_lb25;
            }
gm_lb26:;
        }
gm_lb25:;
        gm_l28 = ((void *)0);
        {
            {
                uint8_t t168 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l19) + 40)) != 0);
                if (!t168) {
                    goto gm_lb28;
                }
                void * t169 = GM_LD(void *, (((uint8_t *)&F.l19) + 40));
                gm_l29 = t169;
                void * t170 = gm_l29;
                void * t171 = gm_f_clone_expr_af0u1qc_sso7d0d((void *)NULL, cx, NULL, t170);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l30 = t171;
                void * t172 = gm_l1;
                uint8_t t173 = GM_LD(uint8_t, (((uint8_t *)t172) + 108));
                gm_l31 = t173;
                void * t174 = gm_l1;
                void * t175 = GM_LD(void *, (((uint8_t *)t174) + 112));
                gm_l32 = t175;
                void * t176 = gm_l1;
                GM_ST(uint8_t, (((uint8_t *)t176) + 108), ((uint8_t)1));
                void * t177 = gm_l1;
                void * t178 = (void *)((uint8_t *)&F.l21);
                GM_ST(void *, (((uint8_t *)t177) + 112), t178);
                void * t179 = gm_l0;
                void * t180 = gm_l1;
                void * t181 = gm_l30;
                gm_b0_1 t182 = gm_f_mono_expr_p8qb7fe_sso7d0d((void *)NULL, cx, NULL, t179, t180, t181);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t183 = gm_l1;
                uint8_t t184 = gm_l31;
                GM_ST(uint8_t, (((uint8_t *)t183) + 108), t184);
                void * t185 = gm_l1;
                void * t186 = gm_l32;
                GM_ST(void *, (((uint8_t *)t185) + 112), t186);
                void * t187 = gm_l30;
                gm_l28 = t187;
                goto gm_lb27;
            }
gm_lb28:;
        }
gm_lb27:;
    }
    {
        void * t188 = gm_l0;
        void * t189 = GM_LD(void *, (((uint8_t *)t188) + 496));
        uint64_t t190 = GM_LD(uint64_t, ((((uint8_t *)t188) + 496) + 8));
        uint32_t t191 = gm_l20;
        if ((uintptr_t)t191 >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)t191, t190, gm_src5eu5l4a7gv6s, 516, 12);
        void * t192 = (void *)(((uint8_t *)t189) + (uintptr_t)t191 * 64);
        gm_l33 = t192;
        void * t193 = gm_l33;
        gm_b16_8 t194 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 8));
        GM_ST(gm_b16_8, (((uint8_t *)t193) + 8), t194);
        void * t195 = gm_l33;
        gm_b16_8 t196 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
        GM_ST(gm_b16_8, (((uint8_t *)t195) + 24), t196);
        void * t197 = gm_l33;
        void * t198 = gm_l28;
        GM_ST(void *, (((uint8_t *)t197) + 40), t198);
        void * t199 = gm_l33;
        gm_t9805qtonbsag t200 = gm_l26;
        GM_ST(gm_t9805qtonbsag, (((uint8_t *)t199) + 48), t200);
        void * t201 = gm_l33;
        GM_ST(uint8_t, (((uint8_t *)t201) + 56), ((uint8_t)1));
        uint32_t t202 = gm_l20;
        F.ret = t202;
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
inline __attribute__((aligned(4))) uint32_t gm_f_mono_handler_38b78qh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2) {
    struct gm_fr_mono_handler_38b78qh F;
    void * gm_l0; /* s */
    void * gm_l1; /* mc */
    uint32_t gm_l2; /* h */
    uint32_t gm_l3; /* n */
    uint32_t gm_l5; /* new_h */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* c */
    GM_STACK_CHECK(&F, 522u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l10;
    {
        {
            void * t9 = gm_l1;
            void * t10 = (void *)(((uint8_t *)t9) + 56);
            uint32_t t11 = gm_l2;
            gm_t9805qtonbsag t12 = gm_f_find_pair_ddtpbq9(t10, t11);
            gm_l10 = t12;
            uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
            gm_l3 = t14;
            uint32_t t15 = gm_l3;
            F.ret = t15;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t16 = gm_l0;
        void * t17 = GM_LD(void *, (((uint8_t *)t16) + 616));
        uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 616) + 8));
        uint32_t t19 = gm_l2;
        if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_src5eu5l4a7gv6s, 528, 12);
        memmove(((uint8_t *)&F.l4), (((uint8_t *)t17) + (uintptr_t)t19 * 40), 40);
    }
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t20) + 616) + 8));
    if (!((uint64_t)(t21) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src5eu5l4a7gv6s, 529, 14);
    uint32_t t22 = (uint32_t)t21;
    gm_l5 = t22;
    {
        void * t23 = gm_l0;
        void * t24 = (void *)(((uint8_t *)t23) + 616);
        void * t25 = gm_l0;
        void * t26 = (void *)((uint8_t *)&F.l4);
        void * t27 = gm_l1;
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)t27));
        gm_tiilmfd16v3fc t29;
        gm_f_subst_eref_kf9o1q5((void *)&t29, (void *)NULL, cx, NULL, t25, t26, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t30 = gm_f_empty_slice_d914i5u();
        gm_t1cs2fjnrqap1 t31;
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t31 + 0), t29);
        GM_ST(gm_b16_8, ((uint8_t *)&t31 + 24), t30);
        gm_b0_1 t32 = gm_f_push_bu0mlkm((void *)NULL, cx, NULL, t24, &t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t33 = gm_l1;
    void * t34 = (void *)(((uint8_t *)t33) + 56);
    uint32_t t35 = gm_l2;
    uint32_t t36 = gm_l5;
    gm_tcc1rq4n1avb2 t37;
    GM_ST(uint32_t, ((uint8_t *)&t37 + 0), t35);
    GM_ST(uint32_t, ((uint8_t *)&t37 + 4), t36);
    gm_b0_1 t38 = gm_f_push_1ncolkq((void *)NULL, cx, NULL, t34, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_trqfvmjtt4sij t39;
        gm_f_list_go2qg0b((void *)&t39, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t39;
    }
    gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 24));
    gm_l7 = t40;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t41 = gm_l8;
            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t43 = (t41 < t42);
            if (!t43) {
                goto gm_lb3;
            }
            {
                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t46 = gm_l8;
                {
                    {
                        uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)t44) + (uintptr_t)t46 * 4));
                        gm_l9 = t47;
                        void * t48 = (void *)((uint8_t *)&F.l6);
                        void * t49 = gm_l0;
                        void * t50 = gm_l1;
                        uint32_t t51 = gm_l9;
                        uint32_t t52 = gm_f_mono_fn_aj1vgri((void *)NULL, cx, NULL, t49, t50, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t53 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t48, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 533, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t54 = gm_l8;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t55;
        }
    }
gm_lb3:;
    void * t56 = gm_l0;
    void * t57 = GM_LD(void *, (((uint8_t *)t56) + 616));
    uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 616) + 8));
    uint32_t t59 = gm_l5;
    if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_src5eu5l4a7gv6s, 534, 5);
    gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    GM_ST(gm_b16_8, ((((uint8_t *)t57) + (uintptr_t)t59 * 40) + 24), t60);
    uint32_t t61 = gm_l5;
    F.ret = t61;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_mono_handler_38b78qh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2) {
    struct gm_fr_mono_handler_38b78qh F;
    void * gm_l0; /* s */
    void * gm_l1; /* mc */
    uint32_t gm_l2; /* h */
    uint32_t gm_l3; /* n */
    uint32_t gm_l5; /* new_h */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* c */
    GM_STACK_CHECK(&F, 522u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l10;
    {
        {
            void * t9 = gm_l1;
            void * t10 = (void *)(((uint8_t *)t9) + 56);
            uint32_t t11 = gm_l2;
            gm_t9805qtonbsag t12 = gm_f_find_pair_ddtpbq9(t10, t11);
            gm_l10 = t12;
            uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
            gm_l3 = t14;
            uint32_t t15 = gm_l3;
            F.ret = t15;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t16 = gm_l0;
        void * t17 = GM_LD(void *, (((uint8_t *)t16) + 616));
        uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 616) + 8));
        uint32_t t19 = gm_l2;
        if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_src5eu5l4a7gv6s, 528, 12);
        memmove(((uint8_t *)&F.l4), (((uint8_t *)t17) + (uintptr_t)t19 * 40), 40);
    }
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t20) + 616) + 8));
    if (!((uint64_t)(t21) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src5eu5l4a7gv6s, 529, 14);
    uint32_t t22 = (uint32_t)t21;
    gm_l5 = t22;
    {
        void * t23 = gm_l0;
        void * t24 = (void *)(((uint8_t *)t23) + 616);
        void * t25 = gm_l0;
        void * t26 = (void *)((uint8_t *)&F.l4);
        void * t27 = gm_l1;
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)t27));
        gm_tiilmfd16v3fc t29;
        gm_f_subst_eref_kf9o1q5_sso7d0d((void *)&t29, (void *)NULL, cx, NULL, t25, t26, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t30 = gm_f_empty_slice_d914i5u();
        gm_t1cs2fjnrqap1 t31;
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t31 + 0), t29);
        GM_ST(gm_b16_8, ((uint8_t *)&t31 + 24), t30);
        gm_b0_1 t32 = gm_f_push_bu0mlkm_sso7d0d((void *)NULL, cx, NULL, t24, &t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t33 = gm_l1;
    void * t34 = (void *)(((uint8_t *)t33) + 56);
    uint32_t t35 = gm_l2;
    uint32_t t36 = gm_l5;
    gm_tcc1rq4n1avb2 t37;
    GM_ST(uint32_t, ((uint8_t *)&t37 + 0), t35);
    GM_ST(uint32_t, ((uint8_t *)&t37 + 4), t36);
    gm_b0_1 t38 = gm_f_push_1ncolkq_sso7d0d((void *)NULL, cx, NULL, t34, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_trqfvmjtt4sij t39;
        gm_f_list_go2qg0b_sso7d0d((void *)&t39, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t39;
    }
    gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 24));
    gm_l7 = t40;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t41 = gm_l8;
            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t43 = (t41 < t42);
            if (!t43) {
                goto gm_lb3;
            }
            {
                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t46 = gm_l8;
                {
                    {
                        uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)t44) + (uintptr_t)t46 * 4));
                        gm_l9 = t47;
                        void * t48 = (void *)((uint8_t *)&F.l6);
                        void * t49 = gm_l0;
                        void * t50 = gm_l1;
                        uint32_t t51 = gm_l9;
                        uint32_t t52 = gm_f_mono_fn_aj1vgri_sso7d0d((void *)NULL, cx, NULL, t49, t50, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t53 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t48, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 533, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t54 = gm_l8;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t55;
        }
    }
gm_lb3:;
    void * t56 = gm_l0;
    void * t57 = GM_LD(void *, (((uint8_t *)t56) + 616));
    uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 616) + 8));
    uint32_t t59 = gm_l5;
    if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_src5eu5l4a7gv6s, 534, 5);
    gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    GM_ST(gm_b16_8, ((((uint8_t *)t57) + (uintptr_t)t59 * 40) + 24), t60);
    uint32_t t61 = gm_l5;
    F.ret = t61;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_mono_pat_lipeb0h(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_mono_pat_lipeb0h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_mono_ty_atcu0jn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_mono_ty_atcu0jn F;
    void * gm_l0; /* s */
    void * gm_l1; /* mc */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* h */
    GM_STACK_CHECK(&F, 254u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l4;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = (void *)(((uint8_t *)t4) + 8);
                gm_t88rcucg1b7uk t6 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l4, t5, GM_CONV(gm_csguankko4lmhd, t6));
            }
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)26ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
            gm_l3 = t9;
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                void * t12 = gm_l0;
                void * t13 = gm_l1;
                uint32_t t14 = gm_l3;
                uint32_t t15 = gm_f_mono_handler_38b78qh((void *)NULL, cx, NULL, t12, t13, t14);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tlehlk3mrhb8h t16;
                memset(&t16, 0, sizeof t16);
                GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)26ULL));
                GM_ST(uint32_t, ((uint8_t *)&t16 + 8), t15);
                gm_t88rcucg1b7uk t17 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t11, &t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t17;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t18 = gm_l0;
    gm_t88rcucg1b7uk t19 = gm_l2;
    void * t20 = gm_l1;
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)t20));
    gm_t88rcucg1b7uk t22 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t18, t19, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t22;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_mono_ty_atcu0jn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_mono_ty_atcu0jn F;
    void * gm_l0; /* s */
    void * gm_l1; /* mc */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* h */
    GM_STACK_CHECK(&F, 254u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l4;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = (void *)(((uint8_t *)t4) + 8);
                gm_t88rcucg1b7uk t6 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l4, t5, GM_CONV(gm_csguankko4lmhd, t6));
            }
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)26ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
            gm_l3 = t9;
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                void * t12 = gm_l0;
                void * t13 = gm_l1;
                uint32_t t14 = gm_l3;
                uint32_t t15 = gm_f_mono_handler_38b78qh_sso7d0d((void *)NULL, cx, NULL, t12, t13, t14);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tlehlk3mrhb8h t16;
                memset(&t16, 0, sizeof t16);
                GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)26ULL));
                GM_ST(uint32_t, ((uint8_t *)&t16 + 8), t15);
                gm_t88rcucg1b7uk t17 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t11, &t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t17;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t18 = gm_l0;
    gm_t88rcucg1b7uk t19 = gm_l2;
    void * t20 = gm_l1;
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)t20));
    gm_t88rcucg1b7uk t22 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t18, t19, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t22;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_monomorphize_21k6pku(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_monomorphize_21k6pku_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_produce_instance_kcqgj3e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_produce_instance_kcqgj3e F;
    void * gm_l0; /* s */
    void * gm_l3; /* body */
    gm_b16_8 gm_l4; /* tps */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint32_t gm_l9; /* g */
    uint32_t gm_l10; /* outer */
    gm_toceffb697p0u gm_l11; /* old_soa */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    void * gm_l18; /* copy */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    GM_STACK_CHECK(&F, 1322u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tn68el8d14vku gm_l22;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 496));
        uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 496) + 8));
        uint32_t t22 = GM_LD(uint32_t, ((uint8_t *)a1));
        if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_src5eu5l4a7gv6s, 68, 12);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t20) + (uintptr_t)t22 * 64), 64);
    }
    uint8_t t23 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 40)) != 0);
    if (t23) {
        void * t24 = GM_LD(void *, (((uint8_t *)&F.l2) + 40));
        gm_l3 = t24;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t25 = gm_l0;
    uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)a1));
    gm_b16_8 t27 = gm_f_template_params_6stj17b((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t27;
    {
        {
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t29 = (t28 > ((uint64_t)0ULL));
            if (!t29) {
                goto gm_lb2;
            }
            void * t30 = gm_l0;
            gm_b16_8 t31 = gm_l4;
            uint8_t t32 = gm_f_share_instance_1q66m8k((void *)NULL, cx, NULL, t30, &(*(gm_t0ut88vjdgrt1 *)((uint8_t *)a1)), t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t32) {
                goto gm_lb2;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t33;
        gm_f_list_oalq03d((void *)&t33, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t33;
    }
    void * t34 = gm_l0;
    void * t35 = GM_LD(void *, (((uint8_t *)t34) + 456));
    uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 456) + 8));
    uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)a1));
    if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_src5eu5l4a7gv6s, 73, 27);
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((((uint8_t *)t35) + (uintptr_t)t37 * 200) + 80));
    gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
    gm_l6 = t39;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t40 = gm_l7;
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb3;
            }
            {
                uint64_t t43 = gm_l7;
                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t46 = gm_l7;
                uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)t44) + (uintptr_t)t46 * 4));
                gm_tn68el8d14vku t48;
                GM_ST(uint32_t, (uint8_t *)&t48 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t48 + 0), t43);
                GM_ST(uint32_t, ((uint8_t *)&t48 + 8), t47);
                gm_l22 = t48;
                {
                    {
                        uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                        gm_l8 = t49;
                        uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 8));
                        gm_l9 = t50;
                        void * t51 = (void *)((uint8_t *)&F.l5);
                        uint32_t t52 = gm_l9;
                        void * t53 = GM_LD(void *, (((uint8_t *)a1) + 8));
                        uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
                        uint64_t t55 = gm_l8;
                        if ((uintptr_t)t55 >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)t55, t54, gm_src5eu5l4a7gv6s, 73, 92);
                        gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t53) + (uintptr_t)t55 * 4));
                        gm_tplpbqf3duvn3 t57;
                        GM_ST(uint32_t, ((uint8_t *)&t57 + 0), t52);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t57 + 4), t56);
                        gm_b0_1 t58 = gm_f_push_h69n5fi((void *)NULL, cx, NULL, t51, t57);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 73, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t59 = gm_l7;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t60;
        }
    }
gm_lb3:;
    void * t61 = gm_l0;
    uint32_t t62 = GM_LD(uint32_t, (((uint8_t *)t61) + 1528));
    gm_l10 = t62;
    void * t63 = gm_l0;
    uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)a1) + 36));
    GM_ST(uint32_t, (((uint8_t *)t63) + 1528), t64);
    void * t65 = gm_l0;
    gm_toceffb697p0u t66 = GM_LD(gm_toceffb697p0u, (((uint8_t *)t65) + 3248));
    gm_l11 = t66;
    void * t67 = gm_l0;
    gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 24));
    gm_toceffb697p0u t69;
    GM_ST(uint8_t, (uint8_t *)&t69 + 13, 0);
    GM_ST(uint16_t, (uint8_t *)&t69 + 14, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t69), t68);
    ((uint8_t *)&t69)[12] = 1;
    GM_ST(gm_toceffb697p0u, (((uint8_t *)t67) + 3248), t69);
    void * t70 = gm_l0;
    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
    gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 24));
    gm_toceffb697p0u t74;
    GM_ST(uint8_t, (uint8_t *)&t74 + 13, 0);
    GM_ST(uint16_t, (uint8_t *)&t74 + 14, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t74), t73);
    ((uint8_t *)&t74)[12] = 1;
    gm_b0_1 t75 = gm_f_check_len_exprs_m8s6m0h((void *)NULL, cx, NULL, t70, t72, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_trqfvmjtt4sij t76;
        gm_f_list_p9s2t99((void *)&t76, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t76;
    }
    {
        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
        gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 24));
        void * t80 = (void *)((uint8_t *)&F.l12);
        gm_tblkd491pk4cr t81;
        gm_f_mono_cx_msi2ev2((void *)&t81, (void *)NULL, cx, NULL, t78, t79, t80, ((void *)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l13 = t81;
    }
    void * t82 = (void *)(((uint8_t *)&F.l13) + 16);
    uint32_t t83 = GM_LD(uint32_t, ((uint8_t *)a1));
    uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)a1) + 4));
    gm_tcc1rq4n1avb2 t85;
    GM_ST(uint32_t, ((uint8_t *)&t85 + 0), t83);
    GM_ST(uint32_t, ((uint8_t *)&t85 + 4), t84);
    gm_b0_1 t86 = gm_f_push_1ncolkq((void *)NULL, cx, NULL, t82, t85);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 24));
    gm_l14 = t87;
    gm_l15 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t88 = gm_l15;
            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t90 = (t88 < t89);
            if (!t90) {
                goto gm_lb8;
            }
            {
                void * t91 = GM_LD(void *, ((uint8_t *)&gm_l14));
                uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint64_t t93 = gm_l15;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l16), (((uint8_t *)t91) + (uintptr_t)t93 * 40), 40);
                        }
                        {
                            memmove(((uint8_t *)&F.l17), ((uint8_t *)&F.l16), 40);
                        }
                        void * t94 = gm_l0;
                        void * t95 = (void *)((uint8_t *)&F.l13);
                        gm_t88rcucg1b7uk t96 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l16) + 16));
                        gm_t88rcucg1b7uk t97 = gm_f_mono_ty_atcu0jn((void *)NULL, cx, NULL, t94, t95, t96);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)&F.l17) + 16), t97);
                        {
                            void * t98 = (void *)((uint8_t *)&F.l12);
                            gm_b0_1 t99 = gm_f_push_am7bo0v((void *)NULL, cx, NULL, t98, &(*(gm_tmb01slovb6mb *)((uint8_t *)&F.l17)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 82, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t100 = gm_l15;
            uint64_t t101 = (uint64_t)((uint64_t)t100 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t101;
        }
    }
gm_lb8:;
    void * t102 = gm_l3;
    void * t103 = gm_f_clone_expr_af0u1qc((void *)NULL, cx, NULL, t102);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l18 = t103;
    void * t104 = gm_l0;
    void * t105 = (void *)((uint8_t *)&F.l13);
    void * t106 = gm_l18;
    gm_b0_1 t107 = gm_f_mono_expr_p8qb7fe((void *)NULL, cx, NULL, t104, t105, t106);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t108 = gm_l0;
    gm_toceffb697p0u t109 = gm_l11;
    GM_ST(gm_toceffb697p0u, (((uint8_t *)t108) + 3248), t109);
    void * t110 = gm_l0;
    uint32_t t111 = gm_l10;
    GM_ST(uint32_t, (((uint8_t *)t110) + 1528), t111);
    {
        void * t112 = gm_l0;
        uint32_t t113 = GM_LD(uint32_t, (((uint8_t *)a1) + 4));
        gm_t9qkh0rsooc8d t114 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
        gm_b16_8 t115 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 8));
        gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        void * t117 = gm_l18;
        gm_t9805qtonbsag t118 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&F.l2) + 48));
        uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 56));
        gm_tdgfduqjheqdm t120;
        GM_ST(uint8_t, (uint8_t *)&t120 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t120 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t120 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t120 + 57, 0);
        GM_ST(uint16_t, (uint8_t *)&t120 + 58, 0);
        GM_ST(uint32_t, (uint8_t *)&t120 + 60, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t120 + 0), t114);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 8), t115);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 24), t116);
        GM_ST(void *, ((uint8_t *)&t120 + 40), t117);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t120 + 48), t118);
        GM_ST(uint8_t, ((uint8_t *)&t120 + 56), t119);
        gm_b0_1 t121 = gm_f_set_inst_def_tcpabg0((void *)NULL, cx, NULL, t112, t113, &t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
    gm_l19 = t122;
    gm_l20 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t123 = gm_l20;
            uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
            uint8_t t125 = (t123 < t124);
            if (!t125) {
                goto gm_lb13;
            }
            {
                void * t126 = GM_LD(void *, ((uint8_t *)&gm_l19));
                uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                uint64_t t128 = gm_l20;
                {
                    {
                        memmove(((uint8_t *)&F.l21), (((uint8_t *)t126) + (uintptr_t)t128 * 40), 40);
                        void * t129 = gm_l0;
                        gm_t88rcucg1b7uk t130 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l21) + 16));
                        gm_tl874t2atnlh3 t131 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 24));
                        uint8_t t132 = gm_f_type_size_ok_tr1llg4((void *)NULL, cx, NULL, t129, t130, t131);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t133 = (uint8_t)!t132;
                        if (t133) {
                            goto gm_lb13;
                        }
                        goto gm_lb16;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 93, 5);
                }
gm_lb16:;
            }
gm_lb15:;
            uint64_t t134 = gm_l20;
            uint64_t t135 = (uint64_t)((uint64_t)t134 + (uint64_t)((uint64_t)1ULL));
            gm_l20 = t135;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_produce_instance_kcqgj3e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_produce_instance_kcqgj3e F;
    void * gm_l0; /* s */
    void * gm_l3; /* body */
    gm_b16_8 gm_l4; /* tps */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint32_t gm_l9; /* g */
    uint32_t gm_l10; /* outer */
    gm_toceffb697p0u gm_l11; /* old_soa */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    void * gm_l18; /* copy */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    GM_STACK_CHECK(&F, 1322u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tn68el8d14vku gm_l22;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 496));
        uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 496) + 8));
        uint32_t t22 = GM_LD(uint32_t, ((uint8_t *)a1));
        if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_src5eu5l4a7gv6s, 68, 12);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t20) + (uintptr_t)t22 * 64), 64);
    }
    uint8_t t23 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 40)) != 0);
    if (t23) {
        void * t24 = GM_LD(void *, (((uint8_t *)&F.l2) + 40));
        gm_l3 = t24;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t25 = gm_l0;
    uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)a1));
    gm_b16_8 t27 = gm_f_template_params_6stj17b_sso7d0d((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t27;
    {
        {
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t29 = (t28 > ((uint64_t)0ULL));
            if (!t29) {
                goto gm_lb2;
            }
            void * t30 = gm_l0;
            gm_b16_8 t31 = gm_l4;
            uint8_t t32 = gm_f_share_instance_1q66m8k_sso7d0d((void *)NULL, cx, NULL, t30, &(*(gm_t0ut88vjdgrt1 *)((uint8_t *)a1)), t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t32) {
                goto gm_lb2;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t33;
        gm_f_list_oalq03d_sso7d0d((void *)&t33, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t33;
    }
    void * t34 = gm_l0;
    void * t35 = GM_LD(void *, (((uint8_t *)t34) + 456));
    uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 456) + 8));
    uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)a1));
    if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_src5eu5l4a7gv6s, 73, 27);
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((((uint8_t *)t35) + (uintptr_t)t37 * 200) + 80));
    gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
    gm_l6 = t39;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t40 = gm_l7;
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t42 = (t40 < t41);
            if (!t42) {
                goto gm_lb3;
            }
            {
                uint64_t t43 = gm_l7;
                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t46 = gm_l7;
                uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)t44) + (uintptr_t)t46 * 4));
                gm_tn68el8d14vku t48;
                GM_ST(uint32_t, (uint8_t *)&t48 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t48 + 0), t43);
                GM_ST(uint32_t, ((uint8_t *)&t48 + 8), t47);
                gm_l22 = t48;
                {
                    {
                        uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                        gm_l8 = t49;
                        uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&gm_l22) + 8));
                        gm_l9 = t50;
                        void * t51 = (void *)((uint8_t *)&F.l5);
                        uint32_t t52 = gm_l9;
                        void * t53 = GM_LD(void *, (((uint8_t *)a1) + 8));
                        uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
                        uint64_t t55 = gm_l8;
                        if ((uintptr_t)t55 >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)t55, t54, gm_src5eu5l4a7gv6s, 73, 92);
                        gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t53) + (uintptr_t)t55 * 4));
                        gm_tplpbqf3duvn3 t57;
                        GM_ST(uint32_t, ((uint8_t *)&t57 + 0), t52);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t57 + 4), t56);
                        gm_b0_1 t58 = gm_f_push_h69n5fi_sso7d0d((void *)NULL, cx, NULL, t51, t57);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 73, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t59 = gm_l7;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t60;
        }
    }
gm_lb3:;
    void * t61 = gm_l0;
    uint32_t t62 = GM_LD(uint32_t, (((uint8_t *)t61) + 1528));
    gm_l10 = t62;
    void * t63 = gm_l0;
    uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)a1) + 36));
    GM_ST(uint32_t, (((uint8_t *)t63) + 1528), t64);
    void * t65 = gm_l0;
    gm_toceffb697p0u t66 = GM_LD(gm_toceffb697p0u, (((uint8_t *)t65) + 3248));
    gm_l11 = t66;
    void * t67 = gm_l0;
    gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 24));
    gm_toceffb697p0u t69;
    GM_ST(uint8_t, (uint8_t *)&t69 + 13, 0);
    GM_ST(uint16_t, (uint8_t *)&t69 + 14, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t69), t68);
    ((uint8_t *)&t69)[12] = 1;
    GM_ST(gm_toceffb697p0u, (((uint8_t *)t67) + 3248), t69);
    void * t70 = gm_l0;
    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
    gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 24));
    gm_toceffb697p0u t74;
    GM_ST(uint8_t, (uint8_t *)&t74 + 13, 0);
    GM_ST(uint16_t, (uint8_t *)&t74 + 14, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t74), t73);
    ((uint8_t *)&t74)[12] = 1;
    gm_b0_1 t75 = gm_f_check_len_exprs_m8s6m0h_sso7d0d((void *)NULL, cx, NULL, t70, t72, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_trqfvmjtt4sij t76;
        gm_f_list_p9s2t99_sso7d0d((void *)&t76, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t76;
    }
    {
        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
        gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 24));
        void * t80 = (void *)((uint8_t *)&F.l12);
        gm_tblkd491pk4cr t81;
        gm_f_mono_cx_msi2ev2_sso7d0d((void *)&t81, (void *)NULL, cx, NULL, t78, t79, t80, ((void *)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l13 = t81;
    }
    void * t82 = (void *)(((uint8_t *)&F.l13) + 16);
    uint32_t t83 = GM_LD(uint32_t, ((uint8_t *)a1));
    uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)a1) + 4));
    gm_tcc1rq4n1avb2 t85;
    GM_ST(uint32_t, ((uint8_t *)&t85 + 0), t83);
    GM_ST(uint32_t, ((uint8_t *)&t85 + 4), t84);
    gm_b0_1 t86 = gm_f_push_1ncolkq_sso7d0d((void *)NULL, cx, NULL, t82, t85);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 24));
    gm_l14 = t87;
    gm_l15 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t88 = gm_l15;
            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t90 = (t88 < t89);
            if (!t90) {
                goto gm_lb8;
            }
            {
                void * t91 = GM_LD(void *, ((uint8_t *)&gm_l14));
                uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint64_t t93 = gm_l15;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l16), (((uint8_t *)t91) + (uintptr_t)t93 * 40), 40);
                        }
                        {
                            memmove(((uint8_t *)&F.l17), ((uint8_t *)&F.l16), 40);
                        }
                        void * t94 = gm_l0;
                        void * t95 = (void *)((uint8_t *)&F.l13);
                        gm_t88rcucg1b7uk t96 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l16) + 16));
                        gm_t88rcucg1b7uk t97 = gm_f_mono_ty_atcu0jn_sso7d0d((void *)NULL, cx, NULL, t94, t95, t96);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)&F.l17) + 16), t97);
                        {
                            void * t98 = (void *)((uint8_t *)&F.l12);
                            gm_b0_1 t99 = gm_f_push_am7bo0v_sso7d0d((void *)NULL, cx, NULL, t98, &(*(gm_tmb01slovb6mb *)((uint8_t *)&F.l17)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 82, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t100 = gm_l15;
            uint64_t t101 = (uint64_t)((uint64_t)t100 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t101;
        }
    }
gm_lb8:;
    void * t102 = gm_l3;
    void * t103 = gm_f_clone_expr_af0u1qc_sso7d0d((void *)NULL, cx, NULL, t102);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l18 = t103;
    void * t104 = gm_l0;
    void * t105 = (void *)((uint8_t *)&F.l13);
    void * t106 = gm_l18;
    gm_b0_1 t107 = gm_f_mono_expr_p8qb7fe_sso7d0d((void *)NULL, cx, NULL, t104, t105, t106);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t108 = gm_l0;
    gm_toceffb697p0u t109 = gm_l11;
    GM_ST(gm_toceffb697p0u, (((uint8_t *)t108) + 3248), t109);
    void * t110 = gm_l0;
    uint32_t t111 = gm_l10;
    GM_ST(uint32_t, (((uint8_t *)t110) + 1528), t111);
    {
        void * t112 = gm_l0;
        uint32_t t113 = GM_LD(uint32_t, (((uint8_t *)a1) + 4));
        gm_t9qkh0rsooc8d t114 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
        gm_b16_8 t115 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 8));
        gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        void * t117 = gm_l18;
        gm_t9805qtonbsag t118 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&F.l2) + 48));
        uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 56));
        gm_tdgfduqjheqdm t120;
        GM_ST(uint8_t, (uint8_t *)&t120 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t120 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t120 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t120 + 57, 0);
        GM_ST(uint16_t, (uint8_t *)&t120 + 58, 0);
        GM_ST(uint32_t, (uint8_t *)&t120 + 60, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t120 + 0), t114);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 8), t115);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 24), t116);
        GM_ST(void *, ((uint8_t *)&t120 + 40), t117);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t120 + 48), t118);
        GM_ST(uint8_t, ((uint8_t *)&t120 + 56), t119);
        gm_b0_1 t121 = gm_f_set_inst_def_tcpabg0_sso7d0d((void *)NULL, cx, NULL, t112, t113, &t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
    gm_l19 = t122;
    gm_l20 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t123 = gm_l20;
            uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
            uint8_t t125 = (t123 < t124);
            if (!t125) {
                goto gm_lb13;
            }
            {
                void * t126 = GM_LD(void *, ((uint8_t *)&gm_l19));
                uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                uint64_t t128 = gm_l20;
                {
                    {
                        memmove(((uint8_t *)&F.l21), (((uint8_t *)t126) + (uintptr_t)t128 * 40), 40);
                        void * t129 = gm_l0;
                        gm_t88rcucg1b7uk t130 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l21) + 16));
                        gm_tl874t2atnlh3 t131 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 24));
                        uint8_t t132 = gm_f_type_size_ok_tr1llg4_sso7d0d((void *)NULL, cx, NULL, t129, t130, t131);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t133 = (uint8_t)!t132;
                        if (t133) {
                            goto gm_lb13;
                        }
                        goto gm_lb16;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 93, 5);
                }
gm_lb16:;
            }
gm_lb15:;
            uint64_t t134 = gm_l20;
            uint64_t t135 = (uint64_t)((uint64_t)t134 + (uint64_t)((uint64_t)1ULL));
            gm_l20 = t135;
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
inline __attribute__((aligned(4))) void gm_f_subst_eref_kf9o1q5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_subst_eref_kf9o1q5 F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    gm_b16_8 gm_l2; /* map */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 311u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_toa2vhe3l4hfr gm_l9;
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_vmvl81b((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t10;
    }
    void * t11 = gm_l1;
    gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t11) + 8));
    gm_l4 = t12;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l5;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t18 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t16) + (uintptr_t)t18 * 40), 40);
                        }
                        {
                            void * t19 = (void *)((uint8_t *)&F.l3);
                            {
                                {
                                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
                                    if (!t21) {
                                        goto gm_lb7;
                                    }
                                    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 8));
                                    gm_l7 = t22;
                                    void * t23 = gm_l0;
                                    gm_t88rcucg1b7uk t24 = gm_l7;
                                    gm_b16_8 t25 = gm_l2;
                                    gm_t88rcucg1b7uk t26 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t23, t24, t25);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    memset(&gm_l9, 0, sizeof gm_l9);
                                    GM_ST(uint8_t, ((uint8_t *)&gm_l9 + 0), ((uint8_t)0ULL));
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l9 + 8), t26);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l8), ((uint8_t *)&F.l6), 40);
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l9), ((uint8_t *)&F.l8), 40);
                                    }
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 460, 19);
                            }
gm_lb6:;
                            gm_b0_1 t27 = gm_f_push_s5vr2a2((void *)NULL, cx, NULL, t19, &(*(gm_toa2vhe3l4hfr *)((uint8_t *)&gm_l9)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 459, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l5;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t29;
        }
    }
gm_lb1:;
    {
        void * t30 = gm_l1;
        uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)t30));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 0), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 8), t33);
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
inline __attribute__((aligned(4))) void gm_f_subst_eref_kf9o1q5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_subst_eref_kf9o1q5 F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    gm_b16_8 gm_l2; /* map */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 311u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_toa2vhe3l4hfr gm_l9;
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_vmvl81b_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t10;
    }
    void * t11 = gm_l1;
    gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t11) + 8));
    gm_l4 = t12;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l5;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t18 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t16) + (uintptr_t)t18 * 40), 40);
                        }
                        {
                            void * t19 = (void *)((uint8_t *)&F.l3);
                            {
                                {
                                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
                                    if (!t21) {
                                        goto gm_lb7;
                                    }
                                    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 8));
                                    gm_l7 = t22;
                                    void * t23 = gm_l0;
                                    gm_t88rcucg1b7uk t24 = gm_l7;
                                    gm_b16_8 t25 = gm_l2;
                                    gm_t88rcucg1b7uk t26 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t23, t24, t25);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    memset(&gm_l9, 0, sizeof gm_l9);
                                    GM_ST(uint8_t, ((uint8_t *)&gm_l9 + 0), ((uint8_t)0ULL));
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l9 + 8), t26);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l8), ((uint8_t *)&F.l6), 40);
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l9), ((uint8_t *)&F.l8), 40);
                                    }
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 460, 19);
                            }
gm_lb6:;
                            gm_b0_1 t27 = gm_f_push_s5vr2a2_sso7d0d((void *)NULL, cx, NULL, t19, &(*(gm_toa2vhe3l4hfr *)((uint8_t *)&gm_l9)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src5eu5l4a7gv6s, 459, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l5;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t29;
        }
    }
gm_lb1:;
    {
        void * t30 = gm_l1;
        uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)t30));
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 0), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tiilmfd16v3fc *)gm_out) + 8), t33);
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
