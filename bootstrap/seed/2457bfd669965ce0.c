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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k0aq559hoc3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kq7lhmpit04_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint8_t f2; uint8_t pe[3]; } gm_tilqfqdpj446h;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_t9805qtonbsag f0; void * f1; } gm_t12ib7gg43lh0;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_b16_8 f1; } gm_thervm8j23qet;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tilqfqdpj446h) == 12 && _Alignof(gm_tilqfqdpj446h) == 4 && offsetof(gm_tilqfqdpj446h, f0) == 0 && offsetof(gm_tilqfqdpj446h, f1) == 4 && offsetof(gm_tilqfqdpj446h, f2) == 8, "layout of `(dst: u32, f: u32, second: bool)`");
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_tmn7n0n9raou5 f0; gm_tmn7n0n9raou5 f1; } gm_tk7lbmqcjggge;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[12]; unsigned __int128 f1; } gm_tl5jbgvjjt15g;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; gm_t9805qtonbsag f3; } gm_tp4rm55bg84ue;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; } gm_tpfol4ocdvoij;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_trt0mvq732stt;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t12ib7gg43lh0) == 16 && _Alignof(gm_t12ib7gg43lh0) == 8 && offsetof(gm_t12ib7gg43lh0, f0) == 0 && offsetof(gm_t12ib7gg43lh0, f1) == 8, "layout of `(dst: ?u32, expr: ^Expr)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tfbnciphf3261 v1; gm_tl5jbgvjjt15g v2; gm_t88rcucg1b7uk v3; gm_t88rcucg1b7uk v4; } f1; } gm_t7b7esi3n9r90;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_te9hrk0u35rev v0; gm_te9hrk0u35rev v1; uint32_t v2; } f1; } gm_t7pnmbsgd9mnq;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thervm8j23qet) == 24 && _Alignof(gm_thervm8j23qet) == 8 && offsetof(gm_thervm8j23qet, f0) == 0 && offsetof(gm_thervm8j23qet, f1) == 8, "layout of `(is_err: bool, body: []Inst)`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tk7lbmqcjggge) == 16 && _Alignof(gm_tk7lbmqcjggge) == 4 && offsetof(gm_tk7lbmqcjggge, f0) == 0 && offsetof(gm_tk7lbmqcjggge, f1) == 8, "layout of `(Coercion, Coercion)`");
_Static_assert(sizeof(gm_tl5jbgvjjt15g) == 32 && _Alignof(gm_tl5jbgvjjt15g) == 16 && offsetof(gm_tl5jbgvjjt15g, f0) == 0 && offsetof(gm_tl5jbgvjjt15g, f1) == 16, "layout of `(ty: Ty, bits: u128)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tp4rm55bg84ue) == 20 && _Alignof(gm_tp4rm55bg84ue) == 4 && offsetof(gm_tp4rm55bg84ue, f0) == 0 && offsetof(gm_tp4rm55bg84ue, f1) == 4 && offsetof(gm_tp4rm55bg84ue, f2) == 8 && offsetof(gm_tp4rm55bg84ue, f3) == 12, "layout of `LoopLabels`");
_Static_assert(sizeof(gm_tpfol4ocdvoij) == 32 && _Alignof(gm_tpfol4ocdvoij) == 8 && offsetof(gm_tpfol4ocdvoij, f0) == 0 && offsetof(gm_tpfol4ocdvoij, f1) == 16 && offsetof(gm_tpfol4ocdvoij, f2) == 28, "layout of `(name: string, span: Span, ty: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; } f1; } gm_tqgtd5gtgj65s;
typedef struct { gm_t9805qtonbsag f0; gm_t15hmfia7l7vj f1; uint8_t p2[4]; gm_b16_8 f2; } gm_tqkqc96a8t66p;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_trt0mvq732stt) == 32 && _Alignof(gm_trt0mvq732stt) == 8 && offsetof(gm_trt0mvq732stt, f0) == 0 && offsetof(gm_trt0mvq732stt, f1) == 8 && offsetof(gm_trt0mvq732stt, f2) == 24, "layout of `(dst: u32, bytes: string, c: bool)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; uint64_t v2; gm_tpfol4ocdvoij v3; uint32_t v4; } f1; } gm_tu78tssgij60g;
typedef struct { uint32_t f0; gm_ts6oqppjh0ba3 f1; uint8_t p2[10]; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; } gm_t1ctgp8j1v2as;
typedef struct { gm_t7b7esi3n9r90 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_t1s3s9ds8udn4;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { uint32_t f0; gm_tmn7n0n9raou5 f1; uint8_t p2[4]; gm_t7b7esi3n9r90 f2; } gm_t5hdm76ui2uro;
_Static_assert(sizeof(gm_t7b7esi3n9r90) == 48 && _Alignof(gm_t7b7esi3n9r90) == 16 && offsetof(gm_t7b7esi3n9r90, f0) == 0 && offsetof(gm_t7b7esi3n9r90, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_t7pnmbsgd9mnq) == 16 && _Alignof(gm_t7pnmbsgd9mnq) == 4 && offsetof(gm_t7pnmbsgd9mnq, f0) == 0 && offsetof(gm_t7pnmbsgd9mnq, f1) == 4, "layout of `Exit`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; uint32_t f2; uint8_t p3[12]; gm_t7b7esi3n9r90 f3; } gm_t8rrrcunvsibs;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t419mo45g7j0a v0; gm_t7b7esi3n9r90 v1; } f1; } gm_t9i04n6j2d1gi;
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[11]; gm_t7b7esi3n9r90 f2; } gm_tbto4k5jg9fve;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; uint32_t f2; uint8_t pe[12]; } gm_tcpisgbff1dqv;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; uint8_t pe[8]; } gm_tejc6vv5sqno9;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; } gm_tf4lk4crue8vt;
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t pe[15]; } gm_tf8kfhcnval78;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; uint8_t f4; uint8_t p5[7]; uint64_t f5; } gm_tgroihbjsmdvm;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { gm_tu78tssgij60g f0; gm_b16_8 f1; } gm_tlg23kb3oj23s;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_t7b7esi3n9r90 v1; gm_t419mo45g7j0a v2; } f1; } gm_tllthq21h2f0k;
typedef struct { gm_b16_8 f0; gm_t7b7esi3n9r90 f1; } gm_tmvmieab1acso;
_Static_assert(sizeof(gm_tqgtd5gtgj65s) == 40 && _Alignof(gm_tqgtd5gtgj65s) == 8 && offsetof(gm_tqgtd5gtgj65s, f0) == 0 && offsetof(gm_tqgtd5gtgj65s, f1) == 8, "layout of `Unsup!()`");
_Static_assert(sizeof(gm_tqkqc96a8t66p) == 40 && _Alignof(gm_tqkqc96a8t66p) == 8 && offsetof(gm_tqkqc96a8t66p, f0) == 0 && offsetof(gm_tqkqc96a8t66p, f1) == 8 && offsetof(gm_tqkqc96a8t66p, f2) == 24, "layout of `(dst: ?u32, op: Builtin, args: []Value)`");
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[11]; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; } gm_tr6ll1dg9imrl;
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; } gm_tthvfhsvm2g0s;
_Static_assert(sizeof(gm_tu78tssgij60g) == 40 && _Alignof(gm_tu78tssgij60g) == 8 && offsetof(gm_tu78tssgij60g, f0) == 0 && offsetof(gm_tu78tssgij60g, f1) == 8, "layout of `Base`");
typedef struct { gm_t9805qtonbsag f0; uint8_t p1[8]; gm_tllthq21h2f0k f1; gm_b16_8 f2; } gm_t116nudii5c54;
_Static_assert(sizeof(gm_t1ctgp8j1v2as) == 112 && _Alignof(gm_t1ctgp8j1v2as) == 16 && offsetof(gm_t1ctgp8j1v2as, f0) == 0 && offsetof(gm_t1ctgp8j1v2as, f1) == 4 && offsetof(gm_t1ctgp8j1v2as, f2) == 16 && offsetof(gm_t1ctgp8j1v2as, f3) == 64, "layout of `(dst: u32, op: BinOp, a: Value, b: Value)`");
_Static_assert(sizeof(gm_t1s3s9ds8udn4) == 80 && _Alignof(gm_t1s3s9ds8udn4) == 16 && offsetof(gm_t1s3s9ds8udn4, f0) == 0 && offsetof(gm_t1s3s9ds8udn4, f1) == 48 && offsetof(gm_t1s3s9ds8udn4, f2) == 64, "layout of `(cond: Value, then: []Inst, else_: []Inst)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t3349g713hmcr;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; uint32_t f2; uint8_t pe[4]; } gm_t4j77n1ssj077;
_Static_assert(sizeof(gm_t5hdm76ui2uro) == 64 && _Alignof(gm_t5hdm76ui2uro) == 16 && offsetof(gm_t5hdm76ui2uro, f0) == 0 && offsetof(gm_t5hdm76ui2uro, f1) == 4 && offsetof(gm_t5hdm76ui2uro, f2) == 16, "layout of `(dst: u32, kind: Coercion, v: Value)`");
typedef struct { gm_tlg23kb3oj23s f0; uint8_t p1[8]; gm_t7b7esi3n9r90 f1; } gm_t6fp3q71vjrmk;
typedef struct { gm_t7b7esi3n9r90 f0; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t6j9ipvj0d6k5;
typedef struct { gm_t7pnmbsgd9mnq f0; gm_tf8kfhcnval78 f1; } gm_t7dcjsiqi95h3;
_Static_assert(sizeof(gm_t8rrrcunvsibs) == 128 && _Alignof(gm_t8rrrcunvsibs) == 16 && offsetof(gm_t8rrrcunvsibs, f0) == 0 && offsetof(gm_t8rrrcunvsibs, f1) == 16 && offsetof(gm_t8rrrcunvsibs, f2) == 64 && offsetof(gm_t8rrrcunvsibs, f3) == 80, "layout of `(dst: u32, whole: Value, index: u32, v: Value)`");
_Static_assert(sizeof(gm_t9i04n6j2d1gi) == 64 && _Alignof(gm_t9i04n6j2d1gi) == 16 && offsetof(gm_t9i04n6j2d1gi, f0) == 0 && offsetof(gm_t9i04n6j2d1gi, f1) == 16, "layout of `Sink`");
_Static_assert(sizeof(gm_tbto4k5jg9fve) == 64 && _Alignof(gm_tbto4k5jg9fve) == 16 && offsetof(gm_tbto4k5jg9fve, f0) == 0 && offsetof(gm_tbto4k5jg9fve, f1) == 4 && offsetof(gm_tbto4k5jg9fve, f2) == 16, "layout of `(dst: u32, op: UnOp, a: Value)`");
_Static_assert(sizeof(gm_tcpisgbff1dqv) == 80 && _Alignof(gm_tcpisgbff1dqv) == 16 && offsetof(gm_tcpisgbff1dqv, f0) == 0 && offsetof(gm_tcpisgbff1dqv, f1) == 16 && offsetof(gm_tcpisgbff1dqv, f2) == 64, "layout of `(dst: u32, v: Value, index: u32)`");
_Static_assert(sizeof(gm_tejc6vv5sqno9) == 64 && _Alignof(gm_tejc6vv5sqno9) == 16 && offsetof(gm_tejc6vv5sqno9, f0) == 0 && offsetof(gm_tejc6vv5sqno9, f1) == 48 && offsetof(gm_tejc6vv5sqno9, f2) == 52, "layout of `(cond: Value, negated: bool, label: u32)`");
_Static_assert(sizeof(gm_tf4lk4crue8vt) == 64 && _Alignof(gm_tf4lk4crue8vt) == 16 && offsetof(gm_tf4lk4crue8vt, f0) == 0 && offsetof(gm_tf4lk4crue8vt, f1) == 16, "layout of `(dst: u32, v: Value)`");
_Static_assert(sizeof(gm_tf8kfhcnval78) == 64 && _Alignof(gm_tf8kfhcnval78) == 16 && offsetof(gm_tf8kfhcnval78, f0) == 0 && offsetof(gm_tf8kfhcnval78, f1) == 48, "layout of `?Value`");
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[11]; gm_tf8kfhcnval78 f2; } gm_tg85uffmq8b38;
_Static_assert(sizeof(gm_tgroihbjsmdvm) == 176 && _Alignof(gm_tgroihbjsmdvm) == 16 && offsetof(gm_tgroihbjsmdvm, f0) == 0 && offsetof(gm_tgroihbjsmdvm, f1) == 16 && offsetof(gm_tgroihbjsmdvm, f2) == 64 && offsetof(gm_tgroihbjsmdvm, f3) == 112 && offsetof(gm_tgroihbjsmdvm, f4) == 160 && offsetof(gm_tgroihbjsmdvm, f5) == 168, "layout of `(dst: u32, ptr: Value, lo: Value, hi: Value, inclusive: bool, size: u64)`");
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; gm_tf8kfhcnval78 f2; uint8_t f3; uint8_t pe[15]; } gm_thvv7nb91atip;
typedef struct { gm_t9i04n6j2d1gi f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_tf8kfhcnval78 f4; } gm_tihh2qes0hpd4;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tf4lk4crue8vt v1; gm_tmvmieab1acso v2; } f1; } gm_tkgci6o4gktbf;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tlg23kb3oj23s) == 56 && _Alignof(gm_tlg23kb3oj23s) == 8 && offsetof(gm_tlg23kb3oj23s, f0) == 0 && offsetof(gm_tlg23kb3oj23s, f1) == 40, "layout of `Place`");
_Static_assert(sizeof(gm_tllthq21h2f0k) == 64 && _Alignof(gm_tllthq21h2f0k) == 16 && offsetof(gm_tllthq21h2f0k, f0) == 0 && offsetof(gm_tllthq21h2f0k, f1) == 16, "layout of `Callee`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; } gm_tlpcrb3vu6o2d;
_Static_assert(sizeof(gm_tmvmieab1acso) == 64 && _Alignof(gm_tmvmieab1acso) == 16 && offsetof(gm_tmvmieab1acso, f0) == 0 && offsetof(gm_tmvmieab1acso, f1) == 16, "layout of `(decls: []u32, v: Value)`");
_Static_assert(sizeof(gm_tr6ll1dg9imrl) == 112 && _Alignof(gm_tr6ll1dg9imrl) == 16 && offsetof(gm_tr6ll1dg9imrl, f0) == 0 && offsetof(gm_tr6ll1dg9imrl, f1) == 4 && offsetof(gm_tr6ll1dg9imrl, f2) == 16 && offsetof(gm_tr6ll1dg9imrl, f3) == 64, "layout of `(dst: u32, negated: bool, a: Value, b: Value)`");
_Static_assert(sizeof(gm_tthvfhsvm2g0s) == 96 && _Alignof(gm_tthvfhsvm2g0s) == 16 && offsetof(gm_tthvfhsvm2g0s, f0) == 0 && offsetof(gm_tthvfhsvm2g0s, f1) == 48, "layout of `(index: Value, len: Value)`");
typedef struct { uint32_t f0; uint32_t f1; gm_b16_8 f2; uint8_t p3[8]; gm_tf8kfhcnval78 f3; gm_b16_8 f4; } gm_tvdggnhat0k99;
typedef struct { uint32_t f0; uint32_t f1; uint8_t p2[8]; gm_tf8kfhcnval78 f2; } gm_tvv8lnu6a3ppj;
_Static_assert(sizeof(gm_t116nudii5c54) == 96 && _Alignof(gm_t116nudii5c54) == 16 && offsetof(gm_t116nudii5c54, f0) == 0 && offsetof(gm_t116nudii5c54, f1) == 16 && offsetof(gm_t116nudii5c54, f2) == 80, "layout of `(dst: ?u32, callee: Callee, args: []Value)`");
_Static_assert(sizeof(gm_t3349g713hmcr) == 72 && _Alignof(gm_t3349g713hmcr) == 8 && offsetof(gm_t3349g713hmcr, f0) == 0 && offsetof(gm_t3349g713hmcr, f1) == 8 && offsetof(gm_t3349g713hmcr, f2) == 64, "layout of `(dst: u32, place: Place, result: bool)`");
_Static_assert(sizeof(gm_t4j77n1ssj077) == 72 && _Alignof(gm_t4j77n1ssj077) == 8 && offsetof(gm_t4j77n1ssj077, f0) == 0 && offsetof(gm_t4j77n1ssj077, f1) == 8 && offsetof(gm_t4j77n1ssj077, f2) == 64, "layout of `(dst: u32, place: Place, variant: u32)`");
_Static_assert(sizeof(gm_t6fp3q71vjrmk) == 112 && _Alignof(gm_t6fp3q71vjrmk) == 16 && offsetof(gm_t6fp3q71vjrmk, f0) == 0 && offsetof(gm_t6fp3q71vjrmk, f1) == 64, "layout of `(place: Place, v: Value)`");
_Static_assert(sizeof(gm_t6j9ipvj0d6k5) == 112 && _Alignof(gm_t6j9ipvj0d6k5) == 16 && offsetof(gm_t6j9ipvj0d6k5, f0) == 0 && offsetof(gm_t6j9ipvj0d6k5, f1) == 48 && offsetof(gm_t6j9ipvj0d6k5, f2) == 104, "layout of `(present: Value, place: Place, result: bool)`");
_Static_assert(sizeof(gm_t7dcjsiqi95h3) == 80 && _Alignof(gm_t7dcjsiqi95h3) == 16 && offsetof(gm_t7dcjsiqi95h3, f0) == 0 && offsetof(gm_t7dcjsiqi95h3, f1) == 16, "layout of `(kind: Exit, v: ?Value)`");
_Static_assert(sizeof(gm_tg85uffmq8b38) == 80 && _Alignof(gm_tg85uffmq8b38) == 16 && offsetof(gm_tg85uffmq8b38, f0) == 0 && offsetof(gm_tg85uffmq8b38, f1) == 4 && offsetof(gm_tg85uffmq8b38, f2) == 16, "layout of `(dst: u32, kind: Wrap, v: ?Value)`");
_Static_assert(sizeof(gm_thvv7nb91atip) == 176 && _Alignof(gm_thvv7nb91atip) == 16 && offsetof(gm_thvv7nb91atip, f0) == 0 && offsetof(gm_thvv7nb91atip, f1) == 48 && offsetof(gm_thvv7nb91atip, f2) == 96 && offsetof(gm_thvv7nb91atip, f3) == 160, "layout of `(lo: Value, hi: Value, len: ?Value, inclusive: bool)`");
_Static_assert(sizeof(gm_tihh2qes0hpd4) == 176 && _Alignof(gm_tihh2qes0hpd4) == 16 && offsetof(gm_tihh2qes0hpd4, f0) == 0 && offsetof(gm_tihh2qes0hpd4, f1) == 64 && offsetof(gm_tihh2qes0hpd4, f2) == 80 && offsetof(gm_tihh2qes0hpd4, f3) == 96 && offsetof(gm_tihh2qes0hpd4, f4) == 112, "layout of `(sink: Sink, pieces: []const string, specs: []const FmtSpec, args: []Value, table: ?Value)`");
_Static_assert(sizeof(gm_tkgci6o4gktbf) == 80 && _Alignof(gm_tkgci6o4gktbf) == 16 && offsetof(gm_tkgci6o4gktbf, f0) == 0 && offsetof(gm_tkgci6o4gktbf, f1) == 16, "layout of `Handler`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tthvfhsvm2g0s v0; gm_thvv7nb91atip v1; gm_t6j9ipvj0d6k5 v2; } f1; } gm_tkj0hg83g38nr;
_Static_assert(sizeof(gm_tlpcrb3vu6o2d) == 64 && _Alignof(gm_tlpcrb3vu6o2d) == 8 && offsetof(gm_tlpcrb3vu6o2d, f0) == 0 && offsetof(gm_tlpcrb3vu6o2d, f1) == 8, "layout of `(dst: u32, place: Place)`");
_Static_assert(sizeof(gm_tvdggnhat0k99) == 112 && _Alignof(gm_tvdggnhat0k99) == 16 && offsetof(gm_tvdggnhat0k99, f0) == 0 && offsetof(gm_tvdggnhat0k99, f1) == 4 && offsetof(gm_tvdggnhat0k99, f2) == 8 && offsetof(gm_tvdggnhat0k99, f3) == 32 && offsetof(gm_tvdggnhat0k99, f4) == 96, "layout of `(label: u32, tir_label: u32, install: []Inst, on: ?Value, body: []Inst)`");
_Static_assert(sizeof(gm_tvv8lnu6a3ppj) == 80 && _Alignof(gm_tvv8lnu6a3ppj) == 16 && offsetof(gm_tvv8lnu6a3ppj, f0) == 0 && offsetof(gm_tvv8lnu6a3ppj, f1) == 4 && offsetof(gm_tvv8lnu6a3ppj, f2) == 16, "layout of `(dst: u32, variant: u32, payload: ?Value)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tf4lk4crue8vt v0; gm_tlpcrb3vu6o2d v1; gm_tlpcrb3vu6o2d v2; gm_t1ctgp8j1v2as v3; gm_tbto4k5jg9fve v4; gm_tr6ll1dg9imrl v5; gm_t5hdm76ui2uro v6; gm_tqkqc96a8t66p v7; gm_t116nudii5c54 v8; gm_tiilmfd16v3fc v9; gm_trt0mvq732stt v10; gm_tf4lk4crue8vt v11; gm_tgroihbjsmdvm v12; gm_tihh2qes0hpd4 v13; gm_tvv8lnu6a3ppj v14; gm_tg85uffmq8b38 v15; gm_tilqfqdpj446h v16; gm_tcc1rq4n1avb2 v17; gm_tcc1rq4n1avb2 v18; gm_ttggq7ng4kp3p v19; gm_tr6ll1dg9imrl v20; gm_tcpisgbff1dqv v21; gm_t8rrrcunvsibs v22; gm_t3349g713hmcr v23; gm_t4j77n1ssj077 v24; gm_t6fp3q71vjrmk v25; gm_tkj0hg83g38nr v26; gm_tiilmfd16v3fc v27; gm_tiilmfd16v3fc v28; gm_t1s3s9ds8udn4 v29; uint32_t v30; gm_tejc6vv5sqno9 v31; gm_tf8kfhcnval78 v32; gm_thervm8j23qet v33; gm_t7b7esi3n9r90 v34; gm_tf8kfhcnval78 v35; gm_b16_8 v36; gm_tvdggnhat0k99 v37; gm_tkgci6o4gktbf v38; gm_t7dcjsiqi95h3 v39; gm_tthvfhsvm2g0s v40; gm_t7b7esi3n9r90 v41; uint32_t v42; gm_t12ib7gg43lh0 v43; } f1; } gm_t9i5p4vfocfbn;
_Static_assert(sizeof(gm_tkj0hg83g38nr) == 192 && _Alignof(gm_tkj0hg83g38nr) == 16 && offsetof(gm_tkj0hg83g38nr, f0) == 0 && offsetof(gm_tkj0hg83g38nr, f1) == 16, "layout of `Check`");
_Static_assert(sizeof(gm_t9i5p4vfocfbn) == 208 && _Alignof(gm_t9i5p4vfocfbn) == 16 && offsetof(gm_t9i5p4vfocfbn, f0) == 0 && offsetof(gm_t9i5p4vfocfbn, f1) == 16, "layout of `Op`");
typedef struct { gm_t9i5p4vfocfbn f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tubqsdh4i3i0g;
_Static_assert(sizeof(gm_tubqsdh4i3i0g) == 224 && _Alignof(gm_tubqsdh4i3i0g) == 16 && offsetof(gm_tubqsdh4i3i0g, f0) == 0 && offsetof(gm_tubqsdh4i3i0g, f1) == 208, "layout of `Inst`");
struct gm_fr_clear_4s443ju {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_collect_dsts_cdp608q {
    gm_frame h;
    void * l1; /* out */
    gm_b0_1 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_slice_1ivdmti {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_3q3q4ro {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n44tb4r {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qsq36pn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_66o3ugm {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_6fpg3f1 {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_9n9d55l {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_7hs67uj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_bhdmq1t {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_cbp0cv5 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_ml1ljrv {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_q7ujvr3 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_finish_live_divt13u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_09gn609 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_18pune9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_1nkep3g {
    gm_frame h;
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_fn_4rlkbgi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_b1hf3tu_16 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_19 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_ea3ema2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_fik7mkp {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* v */
    gm_b0_1 ret;
};
struct gm_fr_fn_ha6egqe {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_lgmju6m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_trj0tjt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_9c0uitb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_otleu61 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fresh_5kokjmg {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_get_1ji4too {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_gsr5sn1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_ho247d9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_hpok7kp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_has_rung_target_rimsbdq {
    gm_frame h;
    void * l0; /* c */
    uint8_t l2; /* found */
    uint8_t ret;
};
struct gm_fr_hash_map_70470jk {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_s7cd6p5 {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_tl7apid {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_holds_blobs_7f8u5e5 {
    gm_frame h;
    gm_tubqsdh4i3i0g l4; /* x */
    uint8_t ret;
};
struct gm_fr_inst_weight_nmfd762 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_is_blob_hvlonsk {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_borrowed_qi4apdt {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_never_in5ftma {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_td9pjmr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_nkn0rq8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_ghvav22 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_lc_build_gbecnjb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_lc_dest_1pd62sn {
    gm_frame h;
    gm_tllthq21h2f0k l4; /* callee */
    gm_tf8kfhcnval78 l8; /* v */
    gm_t7b7esi3n9r90 l9; /* x */
    gm_tlg23kb3oj23s l10; /* p */
    gm_t7b7esi3n9r90 l11; /* x */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_lc_flush_f5g6lq4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_hoisted_39nhpob {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_line_eoh8jkt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_list_68nlptp {
    gm_frame h;
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_lc_nested_8uelcp1 {
    gm_frame h;
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_lc_outline_j6r95ua {
    gm_frame h;
    void * l0; /* c */
    gm_b16_8 l1; /* insts */
    uint64_t l2; /* a */
    uint64_t l3; /* b */
    gm_tqgtd5gtgj65s l5; /* r */
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_lc_range_t3h0ho4 {
    gm_frame h;
    gm_trqfvmjtt4sij l8; /* outer */
    gm_tqgtd5gtgj65s l9; /* r */
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_lc_return_built_3bk3pas {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_runs_g2k9g6b {
    gm_frame h;
    void * l0; /* c */
    gm_tubqsdh4i3i0g l7; /* x */
    uint32_t l9; /* g */
    uint64_t l16; /* k */
    gm_trqfvmjtt4sij l30; /* outer */
    gm_tqgtd5gtgj65s l35; /* r */
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_lc_segment_vaehsn2 {
    gm_frame h;
    gm_ti1pf1a08scv7 l9; /* hoist */
    gm_tqgtd5gtgj65s l17; /* r */
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_lc_segments_5bea1jk {
    gm_frame h;
    gm_ti1pf1a08scv7 l4; /* last */
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_line_l6u87p9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_35fm5u5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_uu8i6ue {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_liveness_jhkdavn {
    gm_frame h;
    void * l1; /* last */
    gm_trqfvmjtt4sij l3; /* defined */
    uint64_t l6; /* k */
    gm_b16_8 ret;
};
struct gm_fr_list_polnktd {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_weight_ocafiov {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_push_f4bcfrt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_po09vud {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_sokl06f {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_v6g5pup {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reads_outer_temp_jo82l52 {
    gm_frame h;
    gm_ti1pf1a08scv7 l1; /* written */
    uint8_t l2; /* outer */
    uint8_t ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_7p6gbd2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_size_dmhtkib {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_size_of_k0fluj2 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_truncate_eoppkeo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_visit_temp_uses_tpphtaq {
    gm_frame h;
    gm_closure l1; /* f */
    gm_b0_1 ret;
};
struct gm_fr_write_cdouvhd {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqcmo75g2ssd(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint8_t gm_f_by_ref_fi0o860(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_by_ref_fi0o860_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_clear_4s443ju(void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_collect_dsts_cdp608q(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_collect_dsts_cdp608q_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_dst_of_c0rv8d0(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1ivdmti(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3q3q4ro(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n44tb4r(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qsq36pn(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_66o3ugm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_6fpg3f1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_6fpg3f1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9n9d55l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_bhdmq1t(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_cbp0cv5(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_ml1ljrv(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_q7ujvr3(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_finish_live_divt13u(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_09gn609(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_18pune9(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_fn_1nkep3g(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_4rlkbgi(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_at83prq(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_16(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_19(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_5(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ea3ema2(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_fik7mkp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ha6egqe(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_lgmju6m(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_mt2hm3j(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_trj0tjt(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_for_each_place_ufnhgjt(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_for_each_value_j9v56m8(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c0uitb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c0uitb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_otleu61(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_otleu61_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_5kokjmg(void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_1ji4too(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_get_gnmase9(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_gsr5sn1(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ho247d9(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ho247d9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_hpok7kp(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) uint8_t gm_f_has_rung_target_rimsbdq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_rung_target_rimsbdq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_hash_map_70470jk(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_70470jk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_s7cd6p5(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_s7cd6p5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_tl7apid(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_tl7apid_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) uint8_t gm_f_holds_blobs_7f8u5e5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_holds_blobs_7f8u5e5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_indent_line_b3mckqa(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_indent_line_b3mckqa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_inst_weight_nmfd762(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_blob_hvlonsk(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_blob_hvlonsk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_borrowed_qi4apdt(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_never_in5ftma(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_jump_pvnkvme(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tf5srh4mp4b3i a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_jump_pvnkvme_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tf5srh4mp4b3i a2);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_lc_build_gbecnjb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_lc_build_gbecnjb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_compute_f5qgrj7(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_compute_f5qgrj7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_lc_dest_1pd62sn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_lc_dest_1pd62sn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_flush_except_bgn1o22(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_flush_except_bgn1o22_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_flush_f5g6lq4(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_flush_f5g6lq4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_hoisted_39nhpob(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_hoisted_39nhpob_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_lc_inst_elpbeun(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_lc_inst_elpbeun_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_line_eoh8jkt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_line_eoh8jkt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) void gm_f_lc_list_68nlptp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_lc_list_68nlptp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_lc_nested_8uelcp1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_lc_nested_8uelcp1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_lc_outline_j6r95ua(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_lc_outline_j6r95ua_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_lc_range_t3h0ho4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3, void * a4);
__attribute__((aligned(4))) void gm_f_lc_range_t3h0ho4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3, void * a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_return_built_3bk3pas(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_return_built_3bk3pas_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_lc_runs_g2k9g6b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_lc_runs_g2k9g6b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_lc_segment_vaehsn2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3, void * a4, gm_b16_8 a5, uint8_t a6, uint32_t a7);
__attribute__((aligned(4))) void gm_f_lc_segment_vaehsn2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3, void * a4, gm_b16_8 a5, uint8_t a6, uint32_t a7);
__attribute__((aligned(4))) void gm_f_lc_segments_5bea1jk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_lc_segments_5bea1jk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint64_t gm_f_lc_views_end_l5oa7ei(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) uint64_t gm_f_lc_views_end_l5oa7ei_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_line_directive_fjg94gc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) void gm_f_line_directive_fjg94gc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_35fm5u5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_35fm5u5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9ar5ccv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9ar5ccv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_slpvrc7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_slpvrc7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_list_liveness_jhkdavn(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_list_liveness_jhkdavn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_list_polnktd(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_polnktd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint32_t gm_f_list_weight_ocafiov(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_local_lv_m2jtf0n(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_local_lv_m2jtf0n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_tk96ut9(void *env, gm_node *cx, gm_node *inst, uint64_t a0, int64_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_tk96ut9_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, int64_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) uint8_t gm_f_no_defers_hci755r(void * a0);
__attribute__((aligned(4))) void gm_f_outline_code_odk2g51(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_outline_code_odk2g51_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_param_index_rp1nn6k(void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f4bcfrt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f4bcfrt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_po09vud(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_po09vud_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_sokl06f(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_v6g5pup(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_reads_outer_temp_jo82l52(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_reads_outer_temp_jo82l52_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7p6gbd2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7p6gbd2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_res_is_err_11p8qlp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_res_is_err_11p8qlp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_start_exit_m57dnn5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_start_exit_m57dnn5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_truncate_eoppkeo(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_views_begin_aaff8bh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_views_begin_aaff8bh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_views_end_8lpbel2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_views_end_8lpbel2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_insts_h27okpu(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_insts_h27okpu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_visit_temp_uses_tpphtaq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_visit_temp_uses_tpphtaq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cdouvhd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cdouvhd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
extern const gm_k0aq559hoc3_t gm_k0aq559hoc3[1] __attribute__((aligned(8)));
extern const gm_kq7lhmpit04_t gm_kq7lhmpit04[1] __attribute__((aligned(8)));
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s4c7f91rnr4b5[7];
extern const uint8_t gm_s5ie9tn1qnf6v[9];
extern const uint8_t gm_s6jl7m58qn5mg[20];
extern const uint8_t gm_s90aivk1p6or5[16];
extern const uint8_t gm_sb8kl54a499bf[7];
extern const uint8_t gm_scaaj480d4i26[9];
extern const uint8_t gm_sh40na9qbga3l[2];
extern const uint8_t gm_sicgmpca63jln[2];
extern const uint8_t gm_sk04qg20jmac0[4];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srca7ftmqbpnt8o[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcmok80ho8hh01[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssmeaumlrdi7h[7];
extern const uint8_t gm_svg1jvtfj7fgp[6];
extern const gm_tmpl gm_tpl6fas3mugop2g;
extern const gm_tmpl gm_tple6jpca094i2j;
extern const gm_tmpl gm_tplett0du8rhujl;
extern const gm_tmpl gm_tplfuin6hfnfo1c;
extern const gm_tmpl gm_tplhkjcpttbsqt0;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b) {
    return (a[0] != 0) == (b[0] != 0);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqcmo75g2ssd(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)4) return gm_eq467d5cm1d5(a + 4, b + 4);
    return true;
}
inline __attribute__((aligned(4))) void gm_f_clear_4s443ju(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_4s443ju F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t7 = (uintptr_t)((uint64_t)0ULL);
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 155, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_collect_dsts_cdp608q(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_collect_dsts_cdp608q F;
    gm_b16_8 gm_l0; /* body */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = ((gm_closure){(void *)gm_f_fn_09gn609, (void *)&F.h, cx});
    gm_b0_1 t4 = gm_f_visit_insts_h27okpu((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_collect_dsts_cdp608q_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_collect_dsts_cdp608q F;
    gm_b16_8 gm_l0; /* body */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = ((gm_closure){(void *)gm_f_fn_09gn609, (void *)&F.h, cx});
    gm_b0_1 t4 = gm_f_visit_insts_h27okpu_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1ivdmti(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_1ivdmti F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3q3q4ro(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3q3q4ro F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n44tb4r(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_n44tb4r F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qsq36pn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qsq36pn F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_66o3ugm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_entry_66o3ugm F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 533u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_ml1ljrv(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_hpok7kp((void *)NULL, cx, NULL, t28);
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
    uint32_t t63 = gm_l1;
    uint64_t t64 = gm_l2;
    gm_tb31k5l794t7p t65;
    GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint64_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_6fpg3f1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_entry_6fpg3f1 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_b16_8 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 557u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_q7ujvr3(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 24);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 8);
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
        gm_b0_1 t29 = gm_f_grow_ho247d9((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 24);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        uint32_t t63 = gm_l1;
        gm_b16_8 t64 = gm_l2;
        gm_tiilmfd16v3fc t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_6fpg3f1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_entry_6fpg3f1 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_b16_8 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 557u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_q7ujvr3(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 24);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 8);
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
        gm_b0_1 t29 = gm_f_grow_ho247d9_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 24);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        uint32_t t63 = gm_l1;
        gm_b16_8 t64 = gm_l2;
        gm_tiilmfd16v3fc t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9n9d55l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_entry_9n9d55l F;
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_cbp0cv5(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_gsr5sn1((void *)NULL, cx, NULL, t28);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_bhdmq1t(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_bhdmq1t F;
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
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_ml1ljrv(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_cbp0cv5(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_cbp0cv5 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_ml1ljrv(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_ml1ljrv F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_q7ujvr3(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_q7ujvr3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_09gn609(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_09gn609 F;
    void * gm_l0; /* i */
    uint32_t gm_l1; /* d */
    GM_STACK_CHECK(&F, 61u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9805qtonbsag gm_l2;
    {
        {
            void * t4 = gm_l0;
            void * t5 = (void *)((uint8_t *)t4);
            gm_t9805qtonbsag t6 = gm_f_dst_of_c0rv8d0(t5);
            gm_l2 = t6;
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_l1 = t8;
            void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_collect_dsts_cdp608q *)((&F.h)->up))->l1));
            uint32_t t10 = gm_l1;
            gm_b0_1 t11 = gm_f_put_v6g5pup((void *)NULL, cx, NULL, t9, t10, ((uint8_t)1));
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_16(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_16 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_19(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_19 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_5(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_5 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ea3ema2(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_ea3ema2 F;
    void * gm_l0; /* x */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)t2);
    gm_closure t4 = ((gm_closure){(void *)gm_f_fn_fik7mkp, (void *)&F.h, cx});
    gm_f_for_each_value_j9v56m8(t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    void * t6 = (void *)((uint8_t *)t5);
    gm_closure t7 = ((gm_closure){(void *)gm_f_fn_4rlkbgi, (void *)&F.h, cx});
    gm_f_for_each_place_ufnhgjt(t6, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ha6egqe(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_ha6egqe F;
    uint32_t gm_l0; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_runs_g2k9g6b *)((&F.h)->up))->l0));
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 136));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 136) + 8));
    uint32_t t5 = gm_l0;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srca7ftmqbpnt8o, 226, 16);
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t3) + (uintptr_t)t5 * 4));
    uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_lc_runs_g2k9g6b *)((&F.h)->up))->l9));
    uint8_t t8 = ((t6 == t7));
    if (t8) {
        void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_runs_g2k9g6b *)((&F.h)->up))->l0));
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 152));
        uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 152) + 8));
        uint32_t t12 = gm_l0;
        if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srca7ftmqbpnt8o, 226, 36);
        uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_lc_runs_g2k9g6b *)((&F.h)->up))->l16));
        GM_ST(uint64_t, (((uint8_t *)t10) + (uintptr_t)t12 * 8), t13);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_lgmju6m(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_lgmju6m F;
    uint32_t gm_l0; /* t */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_list_liveness_jhkdavn *)((&F.h)->up))->l1));
    uint32_t t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_list_liveness_jhkdavn *)((&F.h)->up))->l6));
    gm_b0_1 t5 = gm_f_put_sokl06f((void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_trj0tjt(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_trj0tjt F;
    void * gm_l0; /* i */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)t2);
    gm_closure t4 = ((gm_closure){(void *)gm_f_fn_mt2hm3j, (void *)&F.h, cx});
    gm_f_for_each_value_j9v56m8(t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    void * t6 = (void *)((uint8_t *)t5);
    gm_closure t7 = ((gm_closure){(void *)gm_f_fn_at83prq, (void *)&F.h, cx});
    gm_f_for_each_place_ufnhgjt(t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c0uitb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9c0uitb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s90aivk1p6or5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfuin6hfnfo1c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9c0uitb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9c0uitb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s90aivk1p6or5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfuin6hfnfo1c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_otleu61(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_otleu61 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4c7f91rnr4b5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6fas3mugop2g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_otleu61_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_otleu61 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4c7f91rnr4b5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6fas3mugop2g), t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_5kokjmg(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fresh_5kokjmg F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK_SHALLOW(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 176));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcmok80ho8hh01, 540, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 176), t7);
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)t9) + 320));
    uint32_t r11; bool o12 = __builtin_add_overflow(t10, ((uint32_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srcmok80ho8hh01, 541, 5);
    uint32_t t13 = r11;
    GM_ST(uint32_t, (((uint8_t *)t8) + 320), t13);
    void * t14 = gm_l0;
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t14) + 176));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_1ji4too(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_1ji4too F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 181u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_bhdmq1t(t2, t3);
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
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 16) + 8));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_gsr5sn1(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_gsr5sn1 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_16));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ho247d9(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ho247d9 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_5));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ho247d9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ho247d9 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_5));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_hpok7kp(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_hpok7kp F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_19));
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_rung_target_rimsbdq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_has_rung_target_rimsbdq F;
    gm_b16_8 gm_l1; /* insts */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    void * t2 = F.l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 192));
    uint8_t t4 = (uint8_t)!t3;
    if (t4) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    F.l2 = ((uint8_t)0);
    gm_b16_8 t5 = gm_l1;
    gm_closure t6 = ((gm_closure){(void *)gm_f_fn_18pune9, (void *)&F.h, cx});
    gm_b0_1 t7 = gm_f_visit_insts_h27okpu((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t8 = F.l2;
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_rung_target_rimsbdq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_has_rung_target_rimsbdq F;
    gm_b16_8 gm_l1; /* insts */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    void * t2 = F.l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 192));
    uint8_t t4 = (uint8_t)!t3;
    if (t4) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    F.l2 = ((uint8_t)0);
    gm_b16_8 t5 = gm_l1;
    gm_closure t6 = ((gm_closure){(void *)gm_f_fn_18pune9, (void *)&F.h, cx});
    gm_b0_1 t7 = gm_f_visit_insts_h27okpu_sso7d0d((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t8 = F.l2;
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
inline __attribute__((aligned(4))) void gm_f_hash_map_70470jk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_70470jk F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_n44tb4r();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_s7cd6p5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_s7cd6p5 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_1ivdmti();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_tl7apid_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_tl7apid F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_qsq36pn();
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_borrowed_qi4apdt(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_borrowed_qi4apdt F;
    void * gm_l0; /* fg */
    uint32_t gm_l1; /* l */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    {
        {
            void * t4 = gm_l0;
            uint32_t t5 = gm_l1;
            gm_tf5srh4mp4b3i t6 = gm_f_param_index_rp1nn6k(t4, t5);
            gm_l3 = t6;
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
            gm_l2 = t8;
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, (((uint8_t *)t9) + 272));
            uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 272) + 8));
            uint64_t t12 = gm_l2;
            if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srcmok80ho8hh01, 633, 40);
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t10) + (uintptr_t)t12 * 1));
            F.ret = t13;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_never_in5ftma(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_never_in5ftma F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_tlehlk3mrhb8h t6;
    gm_f_kind_jcnt4hm((void *)&t6, t4, GM_CONV(gm_csguankko4lmhd, t5));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)5ULL)));
    gm_tlehlk3mrhb8h t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)5ULL));
    F.ret = t8;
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
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_ghvav22 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_flush_f5g6lq4(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lc_flush_f5g6lq4 F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9805qtonbsag t3;
    memset(&t3, 0, sizeof t3);
    gm_b0_1 t4 = gm_f_lc_flush_except_bgn1o22((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_flush_f5g6lq4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lc_flush_f5g6lq4 F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9805qtonbsag t3;
    memset(&t3, 0, sizeof t3);
    gm_b0_1 t4 = gm_f_lc_flush_except_bgn1o22_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_line_l6u87p9 F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* s */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b0_1 t3 = gm_f_indent_line_b3mckqa((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t4 = gm_l0;
    void * t5 = (void *)(((uint8_t *)t4) + 128);
    gm_b16_8 t6 = gm_l1;
    gm_b0_1 t7 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 128);
    gm_b0_1 t10 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t9, ((uint8_t)10ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_line_l6u87p9 F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* s */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b0_1 t3 = gm_f_indent_line_b3mckqa_sso7d0d((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t4 = gm_l0;
    void * t5 = (void *)(((uint8_t *)t4) + 128);
    gm_b16_8 t6 = gm_l1;
    gm_b0_1 t7 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 128);
    gm_b0_1 t10 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t9, ((uint8_t)10ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_35fm5u5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_35fm5u5 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssmeaumlrdi7h));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b0_1 t4 = gm_f_linef_9ar5ccv((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplett0du8rhujl), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_35fm5u5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_35fm5u5 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssmeaumlrdi7h));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b0_1 t4 = gm_f_linef_9ar5ccv_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplett0du8rhujl), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_uu8i6ue F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5ie9tn1qnf6v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b0_1 t4 = gm_f_linef_slpvrc7((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tple6jpca094i2j), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_uu8i6ue F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5ie9tn1qnf6v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b0_1 t4 = gm_f_linef_slpvrc7_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tple6jpca094i2j), t3);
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
inline __attribute__((aligned(4))) void gm_f_list_polnktd(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_polnktd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3q3q4ro();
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
inline __attribute__((aligned(4))) void gm_f_list_polnktd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_polnktd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3q3q4ro();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f4bcfrt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1) {
    struct gm_fr_push_f4bcfrt F;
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
        gm_b16_8 t9 = gm_f_empty_slice_3q3q4ro();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7p6gbd2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f4bcfrt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1) {
    struct gm_fr_push_f4bcfrt F;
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
        gm_b16_8 t9 = gm_f_empty_slice_3q3q4ro();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7p6gbd2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_po09vud(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_put_po09vud F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_b16_8 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_f_entry_6fpg3f1((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t7 = gm_l2;
        GM_ST(gm_b16_8, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_po09vud_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_put_po09vud F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    gm_b16_8 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_f_entry_6fpg3f1_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t7 = gm_l2;
        GM_ST(gm_b16_8, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_sokl06f(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_put_sokl06f F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint64_t t4 = gm_l2;
    gm_f_entry_66o3ugm((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint64_t t7 = gm_l2;
        GM_ST(uint64_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_v6g5pup(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_put_v6g5pup F;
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
    gm_f_entry_9n9d55l((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) uint8_t gm_f_reads_outer_temp_jo82l52(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_reads_outer_temp_jo82l52 F;
    gm_b16_8 gm_l0; /* body */
    GM_STACK_CHECK(&F, 147u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_ti1pf1a08scv7 t2;
    gm_f_hash_map_70470jk((void *)&t2, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    gm_b16_8 t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t5 = gm_f_collect_dsts_cdp608q((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = ((uint8_t)0);
    gm_b16_8 t6 = gm_l0;
    gm_closure t7 = ((gm_closure){(void *)gm_f_fn_trj0tjt, (void *)&F.h, cx});
    gm_b0_1 t8 = gm_f_visit_insts_h27okpu((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t9 = F.l2;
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
inline __attribute__((aligned(4))) uint8_t gm_f_reads_outer_temp_jo82l52_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_reads_outer_temp_jo82l52 F;
    gm_b16_8 gm_l0; /* body */
    GM_STACK_CHECK(&F, 147u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_ti1pf1a08scv7 t2;
    gm_f_hash_map_70470jk_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    gm_b16_8 t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t5 = gm_f_collect_dsts_cdp608q_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = ((uint8_t)0);
    gm_b16_8 t6 = gm_l0;
    gm_closure t7 = ((gm_closure){(void *)gm_f_fn_trj0tjt, (void *)&F.h, cx});
    gm_b0_1 t8 = gm_f_visit_insts_h27okpu_sso7d0d((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t9 = F.l2;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7p6gbd2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7p6gbd2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7p6gbd2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7p6gbd2 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_dmhtkib F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_size_of_k0fluj2((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_dmhtkib F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_size_of_k0fluj2_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_k0fluj2 F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_k0fluj2 F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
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
inline __attribute__((aligned(4))) void gm_f_truncate_eoppkeo(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_eoppkeo F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_visit_temp_uses_tpphtaq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1) {
    struct gm_fr_visit_temp_uses_tpphtaq F;
    gm_b16_8 gm_l0; /* insts */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = ((gm_closure){(void *)gm_f_fn_ea3ema2, (void *)&F.h, cx});
    gm_b0_1 t4 = gm_f_visit_insts_h27okpu((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_visit_temp_uses_tpphtaq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1) {
    struct gm_fr_visit_temp_uses_tpphtaq F;
    gm_b16_8 gm_l0; /* insts */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = ((gm_closure){(void *)gm_f_fn_ea3ema2, (void *)&F.h, cx});
    gm_b0_1 t4 = gm_f_visit_insts_h27okpu_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cdouvhd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_cdouvhd F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sk04qg20jmac0));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplhkjcpttbsqt0), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cdouvhd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_cdouvhd F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sk04qg20jmac0));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplhkjcpttbsqt0), t4);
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
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint32_t, v));
}
__attribute__((aligned(4))) void gm_f_finish_live_divt13u(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_finish_live_divt13u F;
    gm_b16_8 gm_l0; /* live */
    uint64_t gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* k */
    void * gm_l4; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 389u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = ((uint64_t)1ULL);
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l1 = t12;
    {
        {
            uint64_t t13 = gm_l2;
            uint64_t t14 = gm_l1;
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb6;
            }
            uint64_t t16 = (uint64_t)((uint64_t)t14 - (uint64_t)((uint64_t)1ULL));
            uint8_t t17 = (((uint64_t)1ULL) <= t13);
            if (!t17) {
                goto gm_lb6;
            }
            uint64_t t18 = (uint64_t)((uint64_t)t16 - (uint64_t)((uint64_t)1ULL));
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb6;
            }
            for (;;) {
                uint64_t t21 = gm_l2;
                uint64_t t22 = gm_l1;
                uint8_t t23 = (t21 < t22);
                if (!t23) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t24 = gm_l2;
                            gm_l3 = t24;
                            void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t27 = gm_l3;
                            void * t28 = (void *)(((uint8_t *)t25) + (uintptr_t)t27 * 8);
                            gm_l4 = t28;
                            void * t29 = gm_l4;
                            void * t30 = gm_l4;
                            int64_t t31 = GM_LD(int64_t, ((uint8_t *)t30));
                            void * t32 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t34 = gm_l3;
                            uint64_t t35 = (uint64_t)((uint64_t)t34 - (uint64_t)((uint64_t)1ULL));
                            int64_t t36 = GM_LD(int64_t, (((uint8_t *)t32) + (uintptr_t)t35 * 8));
                            int64_t r37; bool o38 = __builtin_add_overflow(t31, t36, &r37);
                            if (o38) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 174, 28);
                            int64_t t39 = r37;
                            GM_ST(int64_t, ((uint8_t *)t29), t39);
                            goto gm_lb8;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 174, 5);
                    }
gm_lb8:;
                }
gm_lb7:;
                uint64_t t40 = gm_l2;
                uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
                gm_l2 = t41;
            }
        }
gm_lb6:;
        for (;;) {
            uint64_t t42 = gm_l2;
            uint64_t t43 = gm_l1;
            uint8_t t44 = (t42 < t43);
            if (!t44) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t45 = gm_l2;
                        gm_l3 = t45;
                        void * t46 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t48 = gm_l3;
                        void * t49 = (void *)(((uint8_t *)t46) + (uintptr_t)t48 * 8);
                        gm_l4 = t49;
                        void * t50 = gm_l4;
                        void * t51 = gm_l4;
                        int64_t t52 = GM_LD(int64_t, ((uint8_t *)t51));
                        void * t53 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t55 = gm_l3;
                        uint64_t x58 = t55;
                        uint64_t r56 = (uint64_t)(x58 - ((uint64_t)1ULL)); bool o57 = r56 > x58;
                        if (o57) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 174, 44);
                        uint64_t t59 = r56;
                        if ((uintptr_t)t59 >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)t59, t54, gm_srca7ftmqbpnt8o, 174, 39);
                        int64_t t60 = GM_LD(int64_t, (((uint8_t *)t53) + (uintptr_t)t59 * 8));
                        int64_t r61; bool o62 = __builtin_add_overflow(t52, t60, &r61);
                        if (o62) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 174, 28);
                        int64_t t63 = r61;
                        GM_ST(int64_t, ((uint8_t *)t50), t63);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 174, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t64 = gm_l2;
            uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t65;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_18pune9(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_18pune9 F;
    void * gm_l0; /* i */
    uint32_t gm_l1; /* l */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tp4rm55bg84ue gm_l4; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            void * t11 = gm_l0;
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t11) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)27ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)t11) + 16));
            gm_l1 = t14;
            void * t15 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_has_rung_target_rimsbdq *)((&F.h)->up))->l0));
            void * t16 = GM_LD(void *, (((uint8_t *)t15) + 8));
            gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 72));
            gm_l2 = t17;
            gm_l3 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t18 = gm_l3;
                    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint8_t t20 = (t18 < t19);
                    if (!t20) {
                        goto gm_lb3;
                    }
                    {
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t23 = gm_l3;
                        {
                            {
                                memmove(((uint8_t *)&gm_l4), (((uint8_t *)t21) + (uintptr_t)t23 * 20), 20);
                                {
                                    {
                                        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
                                        uint32_t t25 = gm_l1;
                                        uint8_t t26 = ((t24 == t25));
                                        if (!t26) {
                                            goto gm_lb9;
                                        }
                                        uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
                                        uint32_t t28 = gm_l1;
                                        uint8_t t29 = (!(t27 == t28));
                                        if (!t29) {
                                            goto gm_lb9;
                                        }
                                        GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_has_rung_target_rimsbdq *)((&F.h)->up))->l2), ((uint8_t)1));
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 320, 13);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t30 = gm_l3;
                    uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
                    gm_l3 = t31;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_fn_1nkep3g(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_1nkep3g F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tqgtd5gtgj65s gm_l0;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_j6r95ua *)((&F.h)->up))->l0));
        gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_lc_outline_j6r95ua *)((&F.h)->up))->l1));
        uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_lc_outline_j6r95ua *)((&F.h)->up))->l2));
        uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_lc_outline_j6r95ua *)((&F.h)->up))->l3));
        gm_f_lc_range_t3h0ho4((void *)&gm_l0, (void *)NULL, cx, NULL, t2, t3, t4, t5, ((void *)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l0))[0] != 0);
    if (t6) {
    } else {
        gm_t08olq97rscn3 t7 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l0) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t7);
        goto gm_fdone;
    }
    void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_j6r95ua *)((&F.h)->up))->l0));
    gm_b0_1 t9 = gm_f_lc_flush_f5g6lq4((void *)NULL, cx, NULL, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_4rlkbgi(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_4rlkbgi F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* t */
    GM_STACK_CHECK(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)t4) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)4ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)t4) + 8));
            gm_l1 = t7;
            gm_closure t8 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_visit_temp_uses_tpphtaq *)(((&F.h)->up)->up))->l1));
            uint32_t t9 = gm_l1;
            gm_closure t10 = t8;
            gm_node *ccx11 = t10.cx;
            gm_node cn12; { gm_node *f = gm_find(cx, 587034433); if (f) { cn12 = *f; cn12.next = ccx11; ccx11 = &cn12; } }
            void * t13 = t10.code;
            gm_b0_1 t14;
            if (GM_PTR_TAGGED(t13)) {
                ((void (*)(uint32_t))GM_PTR_UNTAG(t13))(t9);
            } else {
                t14 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t13)(t10.env, ccx11, NULL, t9);
            }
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ea3ema2(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_fik7mkp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_fn_fik7mkp F;
    uint32_t gm_l1; /* t */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&F.l0) + 16));
            gm_l1 = t6;
            gm_closure t7 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_visit_temp_uses_tpphtaq *)(((&F.h)->up)->up))->l1));
            uint32_t t8 = gm_l1;
            gm_closure t9 = t7;
            gm_node *ccx10 = t9.cx;
            gm_node cn11; { gm_node *f = gm_find(cx, 587034433); if (f) { cn11 = *f; cn11.next = ccx10; ccx10 = &cn11; } }
            void * t12 = t9.code;
            gm_b0_1 t13;
            if (GM_PTR_TAGGED(t12)) {
                ((void (*)(uint32_t))GM_PTR_UNTAG(t12))(t8);
            } else {
                t13 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t12)(t9.env, ccx10, NULL, t8);
            }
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ha6egqe(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_lgmju6m(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
extern __attribute__((aligned(4))) uint8_t gm_f_has_rung_target_rimsbdq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) uint8_t gm_f_has_rung_target_rimsbdq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_holds_blobs_7f8u5e5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_holds_blobs_7f8u5e5 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l5; /* d */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l6;
    gm_b16_8 t9 = gm_l1;
    gm_l2 = t9;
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
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t13) + (uintptr_t)t15 * 224), 224);
                        {
                            {
                                void * t16 = (void *)((uint8_t *)&F.l4);
                                gm_t9805qtonbsag t17 = gm_f_dst_of_c0rv8d0(t16);
                                gm_l6 = t17;
                                uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
                                if (!t18) {
                                    goto gm_lb7;
                                }
                                uint32_t t19 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                                gm_l5 = t19;
                                void * t20 = gm_l0;
                                uint32_t t21 = gm_l5;
                                uint8_t t22 = gm_f_is_blob_hvlonsk((void *)NULL, cx, NULL, t20, t21);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 276, 5);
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
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_holds_blobs_7f8u5e5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_holds_blobs_7f8u5e5 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l5; /* d */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l6;
    gm_b16_8 t9 = gm_l1;
    gm_l2 = t9;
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
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t13) + (uintptr_t)t15 * 224), 224);
                        {
                            {
                                void * t16 = (void *)((uint8_t *)&F.l4);
                                gm_t9805qtonbsag t17 = gm_f_dst_of_c0rv8d0(t16);
                                gm_l6 = t17;
                                uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
                                if (!t18) {
                                    goto gm_lb7;
                                }
                                uint32_t t19 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
                                gm_l5 = t19;
                                void * t20 = gm_l0;
                                uint32_t t21 = gm_l5;
                                uint8_t t22 = gm_f_is_blob_hvlonsk_sso7d0d((void *)NULL, cx, NULL, t20, t21);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 276, 5);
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
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint32_t gm_f_inst_weight_nmfd762(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_inst_weight_nmfd762 F;
    void * gm_l0; /* i */
    uint32_t gm_l1; /* cap */
    uint32_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* b */
    gm_b16_8 gm_l4; /* b */
    gm_b16_8 gm_l5; /* b */
    gm_b16_8 gm_l6; /* b */
    gm_b16_8 gm_l7; /* x */
    gm_b16_8 gm_l8; /* y */
    gm_b16_8 gm_l9; /* x */
    gm_b16_8 gm_l10; /* y */
    GM_STACK_CHECK(&F, 481u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint32_t)1ULL);
    void * t14 = gm_l0;
    {
        {
            {
                {
                    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t14) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)27ULL));
                    if (!t16) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t17 = GM_LD(gm_b16_8, ((((uint8_t *)t14) + 16) + 8));
                    gm_l3 = t17;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t14) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)28ULL));
                    if (!t19) {
                        goto gm_lb5;
                    }
                    gm_b16_8 t20 = GM_LD(gm_b16_8, ((((uint8_t *)t14) + 16) + 8));
                    gm_l3 = t20;
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t14) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)36ULL));
                    if (!t22) {
                        goto gm_lb6;
                    }
                    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 16));
                    gm_l3 = t23;
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t14) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)33ULL));
                    if (!t25) {
                        goto gm_lb7;
                    }
                    gm_b16_8 t26 = GM_LD(gm_b16_8, ((((uint8_t *)t14) + 16) + 8));
                    gm_l3 = t26;
                    goto gm_lb3;
                }
gm_lb7:;
                goto gm_lb2;
            }
gm_lb3:;
            uint32_t t27 = gm_l2;
            gm_b16_8 t28 = gm_l3;
            gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
            uint32_t t30 = gm_l1;
            uint32_t t31 = gm_f_list_weight_ocafiov(t29, t30);
            uint32_t r32; bool o33 = __builtin_add_overflow(t27, t31, &r32);
            if (o33) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 100, 75);
            uint32_t t34 = r32;
            gm_l2 = t34;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t14) + 0));
                    uint8_t t36 = (uint8_t)(t35 == ((uint8_t)29ULL));
                    if (!t36) {
                        goto gm_lb10;
                    }
                    gm_b16_8 t37 = GM_LD(gm_b16_8, ((((uint8_t *)t14) + 16) + 48));
                    gm_l7 = t37;
                    gm_b16_8 t38 = GM_LD(gm_b16_8, ((((uint8_t *)t14) + 16) + 64));
                    gm_l8 = t38;
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t14) + 0));
                    uint8_t t40 = (uint8_t)(t39 == ((uint8_t)37ULL));
                    if (!t40) {
                        goto gm_lb11;
                    }
                    gm_b16_8 t41 = GM_LD(gm_b16_8, ((((uint8_t *)t14) + 16) + 8));
                    gm_l7 = t41;
                    gm_b16_8 t42 = GM_LD(gm_b16_8, ((((uint8_t *)t14) + 16) + 96));
                    gm_l8 = t42;
                    goto gm_lb9;
                }
gm_lb11:;
                goto gm_lb8;
            }
gm_lb9:;
            uint32_t t43 = gm_l2;
            gm_b16_8 t44 = gm_l7;
            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
            uint32_t t46 = gm_l1;
            uint32_t t47 = gm_f_list_weight_ocafiov(t45, t46);
            uint32_t r48; bool o49 = __builtin_add_overflow(t43, t47, &r48);
            if (o49) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 102, 13);
            uint32_t t50 = r48;
            gm_l2 = t50;
            uint32_t t51 = gm_l2;
            uint32_t t52 = gm_l1;
            uint8_t t53 = (t51 < t52);
            if (t53) {
                uint32_t t54 = gm_l2;
                gm_b16_8 t55 = gm_l8;
                gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                uint32_t t57 = gm_l1;
                uint32_t t58 = gm_l2;
                uint32_t t59 = gm_l1;
                uint32_t t60 = (t58 < t59 ? t58 : t59);
                uint32_t x63 = t57;
                uint32_t r61 = (uint32_t)(x63 - t60); bool o62 = r61 > x63;
                if (o62) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 103, 46);
                uint32_t t64 = r61;
                uint32_t t65 = gm_f_list_weight_ocafiov(t56, t64);
                uint32_t r66; bool o67 = __builtin_add_overflow(t54, t65, &r66);
                if (o67) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 103, 26);
                uint32_t t68 = r66;
                gm_l2 = t68;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            goto gm_lb1;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 99, 5);
    }
gm_lb1:;
    uint32_t t69 = gm_l2;
    uint32_t t70 = gm_l1;
    uint32_t t71 = (t69 < t70 ? t69 : t70);
    F.ret = t71;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_blob_hvlonsk(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_is_blob_hvlonsk F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* t */
    uint8_t gm_l2; /* k */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 176));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 176) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srca7ftmqbpnt8o, 266, 10);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    gm_l2 = t6;
    uint8_t t7 = gm_l2;
    uint8_t t8 = ((t7 == ((uint8_t)0ULL)));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = (void *)(((uint8_t *)t11) + 8);
        void * t13 = gm_l0;
        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
        void * t15 = GM_LD(void *, (((uint8_t *)t14) + 24));
        uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 24) + 8));
        uint32_t t17 = gm_l1;
        if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srca7ftmqbpnt8o, 268, 33);
        gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t15) + (uintptr_t)t17 * 4));
        uint8_t t19 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t12, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t19) {
            gm_l3 = ((uint8_t)2ULL);
        } else {
            gm_l3 = ((uint8_t)1ULL);
        }
        uint8_t t20 = gm_l3;
        gm_l2 = t20;
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 176));
        uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 176) + 8));
        uint32_t t24 = gm_l1;
        if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srca7ftmqbpnt8o, 269, 9);
        uint8_t t25 = gm_l2;
        GM_ST(uint8_t, (((uint8_t *)t22) + (uintptr_t)t24 * 1), t25);
    }
    uint8_t t26 = gm_l2;
    uint8_t t27 = ((t26 == ((uint8_t)2ULL)));
    F.ret = t27;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_blob_hvlonsk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_is_blob_hvlonsk F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* t */
    uint8_t gm_l2; /* k */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 176));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 176) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srca7ftmqbpnt8o, 266, 10);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    gm_l2 = t6;
    uint8_t t7 = gm_l2;
    uint8_t t8 = ((t7 == ((uint8_t)0ULL)));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = (void *)(((uint8_t *)t11) + 8);
        void * t13 = gm_l0;
        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
        void * t15 = GM_LD(void *, (((uint8_t *)t14) + 24));
        uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 24) + 8));
        uint32_t t17 = gm_l1;
        if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srca7ftmqbpnt8o, 268, 33);
        gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t15) + (uintptr_t)t17 * 4));
        uint8_t t19 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t12, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t19) {
            gm_l3 = ((uint8_t)2ULL);
        } else {
            gm_l3 = ((uint8_t)1ULL);
        }
        uint8_t t20 = gm_l3;
        gm_l2 = t20;
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 176));
        uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 176) + 8));
        uint32_t t24 = gm_l1;
        if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srca7ftmqbpnt8o, 269, 9);
        uint8_t t25 = gm_l2;
        GM_ST(uint8_t, (((uint8_t *)t22) + (uintptr_t)t24 * 1), t25);
    }
    uint8_t t26 = gm_l2;
    uint8_t t27 = ((t26 == ((uint8_t)2ULL)));
    F.ret = t27;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lc_build_gbecnjb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1) {
    struct gm_fr_lc_build_gbecnjb F;
    void * gm_l0; /* c */
    gm_closure gm_l1; /* make */
    void * gm_l2; /* fg */
    gm_b16_8 gm_l3; /* r */
    GM_STACK_CHECK(&F, 272u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    gm_l2 = t9;
    {
        void * t10 = gm_l2;
        void * t11 = gm_l0;
        memmove((((uint8_t *)t10) + 96), (((uint8_t *)t11) + 112), 24);
    }
    gm_closure t12 = gm_l1;
    gm_closure t13 = t12;
    gm_node *ccx14 = t13.cx;
    gm_node cn15; { gm_node *f = gm_find(cx, 587034433); if (f) { cn15 = *f; cn15.next = ccx14; ccx14 = &cn15; } }
    gm_node cn16; { gm_node *f = gm_find(cx, 2126215853); if (f) { cn16 = *f; cn16.next = ccx14; ccx14 = &cn16; } }
    void * t17 = t13.code;
    gm_b16_8 t18;
    if (GM_PTR_TAGGED(t17)) {
        t18 = ((gm_b16_8 (*)(void))GM_PTR_UNTAG(t17))();
    } else {
        t18 = ((gm_b16_8 (*)(void *, gm_node *, gm_node *))t17)(t13.env, ccx14, NULL);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t18;
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    {
        {
            uint8_t t21 = (uint8_t)(((((uint8_t *)t20) + 112))[16] != 0);
            if (t21) {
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
        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 397, 20);
    }
gm_lb1:;
    uint8_t t22 = gm_l5;
    if (t22) {
        void * t23 = gm_l2;
        {
            {
                uint8_t t24 = (uint8_t)(((((uint8_t *)t23) + 96))[16] != 0);
                if (t24) {
                    goto gm_lb5;
                }
                gm_l6 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l6 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 397, 49);
        }
gm_lb4:;
        uint8_t t25 = gm_l6;
        gm_l4 = t25;
    } else {
        gm_l4 = ((uint8_t)0);
    }
    uint8_t t26 = gm_l4;
    GM_ST(uint8_t, (((uint8_t *)t19) + 104), t26);
    {
        void * t27 = gm_l2;
        gm_th2lqbo77pvsc t28;
        memset(&t28, 0, sizeof t28);
        GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t27) + 96), t28);
    }
    gm_b16_8 t29 = gm_l3;
    F.ret = t29;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lc_build_gbecnjb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1) {
    struct gm_fr_lc_build_gbecnjb F;
    void * gm_l0; /* c */
    gm_closure gm_l1; /* make */
    void * gm_l2; /* fg */
    gm_b16_8 gm_l3; /* r */
    GM_STACK_CHECK(&F, 272u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    gm_l2 = t9;
    {
        void * t10 = gm_l2;
        void * t11 = gm_l0;
        memmove((((uint8_t *)t10) + 96), (((uint8_t *)t11) + 112), 24);
    }
    gm_closure t12 = gm_l1;
    gm_closure t13 = t12;
    gm_node *ccx14 = t13.cx;
    gm_node cn15; { gm_node *f = gm_find(cx, 587034433); if (f) { cn15 = *f; cn15.next = ccx14; ccx14 = &cn15; } }
    gm_node cn16; { gm_node *f = gm_find(cx, 2126215853); if (f) { cn16 = *f; cn16.next = ccx14; ccx14 = &cn16; } }
    void * t17 = t13.code;
    gm_b16_8 t18;
    if (GM_PTR_TAGGED(t17)) {
        t18 = ((gm_b16_8 (*)(void))GM_PTR_UNTAG(t17))();
    } else {
        t18 = ((gm_b16_8 (*)(void *, gm_node *, gm_node *))t17)(t13.env, ccx14, NULL);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t18;
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    {
        {
            uint8_t t21 = (uint8_t)(((((uint8_t *)t20) + 112))[16] != 0);
            if (t21) {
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
        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 397, 20);
    }
gm_lb1:;
    uint8_t t22 = gm_l5;
    if (t22) {
        void * t23 = gm_l2;
        {
            {
                uint8_t t24 = (uint8_t)(((((uint8_t *)t23) + 96))[16] != 0);
                if (t24) {
                    goto gm_lb5;
                }
                gm_l6 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l6 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 397, 49);
        }
gm_lb4:;
        uint8_t t25 = gm_l6;
        gm_l4 = t25;
    } else {
        gm_l4 = ((uint8_t)0);
    }
    uint8_t t26 = gm_l4;
    GM_ST(uint8_t, (((uint8_t *)t19) + 104), t26);
    {
        void * t27 = gm_l2;
        gm_th2lqbo77pvsc t28;
        memset(&t28, 0, sizeof t28);
        GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t27) + 96), t28);
    }
    gm_b16_8 t29 = gm_l3;
    F.ret = t29;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_lc_dest_1pd62sn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_lc_dest_1pd62sn F;
    void * gm_l0; /* c */
    void * gm_l1; /* a */
    void * gm_l2; /* b */
    uint32_t gm_l3; /* d */
    gm_tmn7n0n9raou5 gm_l5; /* kind */
    gm_t88rcucg1b7uk gm_l6; /* t */
    void * gm_l7; /* fg */
    uint32_t gm_l12; /* l */
    void * gm_l13; /* loc */
    GM_STACK_CHECK(&F, 1052u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_th2lqbo77pvsc gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    {
        void * t20 = gm_l1;
        void * t21 = (void *)((uint8_t *)t20);
        gm_t9805qtonbsag t22 = gm_f_dst_of_c0rv8d0(t21);
        gm_l14 = t22;
        uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l14))[4] != 0);
        if (t23) {
            uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)&gm_l14));
            gm_l3 = t24;
        } else {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
        void * t25 = gm_l1;
        {
            {
                uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t25) + 0));
                uint8_t t27 = (uint8_t)(t26 == ((uint8_t)8ULL));
                if (!t27) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l4), ((((uint8_t *)t25) + 16) + 16), 64);
                {
                    {
                        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
                        if (!t29) {
                            goto gm_lb4;
                        }
                        gm_l15 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 351, 35);
                }
gm_lb3:;
                uint8_t t30 = gm_l15;
                if (t30) {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
                goto gm_lb1;
            }
gm_lb2:;
            {
                {
                    {
                        uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)t25) + 0));
                        uint8_t t32 = (uint8_t)(t31 == ((uint8_t)9ULL));
                        if (!t32) {
                            goto gm_lb8;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    {
                        uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t25) + 0));
                        uint8_t t34 = (uint8_t)(t33 == ((uint8_t)15ULL));
                        if (!t34) {
                            goto gm_lb9;
                        }
                        goto gm_lb7;
                    }
gm_lb9:;
                    {
                        uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t25) + 0));
                        uint8_t t36 = (uint8_t)(t35 == ((uint8_t)14ULL));
                        if (!t36) {
                            goto gm_lb10;
                        }
                        goto gm_lb7;
                    }
gm_lb10:;
                    goto gm_lb6;
                }
gm_lb7:;
                void * t37 = gm_l0;
                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 376));
                uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 376) + 8));
                uint32_t t40 = gm_l3;
                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_srca7ftmqbpnt8o, 352, 56);
                uint32_t t41 = GM_LD(uint32_t, (((uint8_t *)t38) + (uintptr_t)t40 * 4));
                uint8_t t42 = (!(t41 == ((uint32_t)1ULL)));
                if (t42) {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
                goto gm_lb1;
            }
gm_lb6:;
            {
                uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)t25) + 0));
                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)6ULL));
                if (!t44) {
                    goto gm_lb11;
                }
                gm_tmn7n0n9raou5 t45 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t25) + 16) + 4));
                gm_l5 = t45;
                void * t46 = gm_l0;
                void * t47 = GM_LD(void *, (((uint8_t *)t46) + 376));
                uint64_t t48 = GM_LD(uint64_t, ((((uint8_t *)t46) + 376) + 8));
                uint32_t t49 = gm_l3;
                if ((uintptr_t)t49 >= (uintptr_t)(t48)) gm_trap_index((uintptr_t)t49, t48, gm_srca7ftmqbpnt8o, 353, 35);
                uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)t47) + (uintptr_t)t49 * 4));
                uint8_t t51 = (!(t50 == ((uint32_t)1ULL)));
                if (t51) {
                    gm_l16 = ((uint8_t)1);
                } else {
                    gm_tmn7n0n9raou5 t52 = gm_l5;
                    gm_tmn7n0n9raou5 t53;
                    GM_ST(uint8_t, (uint8_t *)&t53 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t53 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t53 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)2ULL));
                    gm_tmn7n0n9raou5 t54;
                    GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)3ULL));
                    gm_tk7lbmqcjggge t55;
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t55 + 0), t53);
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t55 + 8), t54);
                    uint8_t t56 = 0;
                    if (gm_eqcmo75g2ssd(((uint8_t *)&t55) + 0, ((uint8_t *)&t52))) t56 = 1;
                    if (gm_eqcmo75g2ssd(((uint8_t *)&t55) + 8, ((uint8_t *)&t52))) t56 = 1;
                    uint8_t t57 = (uint8_t)(!t56);
                    gm_l16 = t57;
                }
                uint8_t t58 = gm_l16;
                if (t58) {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
                goto gm_lb1;
            }
gm_lb11:;
            {
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
            }
gm_lb12:;
            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 350, 5);
        }
gm_lb1:;
    }
    {
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 8));
        void * t61 = GM_LD(void *, (((uint8_t *)t60) + 24));
        uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t60) + 24) + 8));
        uint32_t t63 = gm_l3;
        if ((uintptr_t)t63 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t63, t62, gm_srca7ftmqbpnt8o, 356, 10);
        gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t61) + (uintptr_t)t63 * 4));
        gm_l6 = t64;
        void * t65 = gm_l0;
        void * t66 = GM_LD(void *, ((uint8_t *)t65));
        gm_l7 = t66;
        void * t67 = gm_l7;
        void * t68 = GM_LD(void *, ((uint8_t *)t67));
        void * t69 = (void *)(((uint8_t *)t68) + 8);
        gm_t88rcucg1b7uk t70 = gm_l6;
        uint8_t t71 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t69, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t72 = (uint8_t)!t71;
        if (t72) {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
        void * t73 = gm_l2;
        {
            {
                uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t73) + 0));
                uint8_t t75 = (uint8_t)(t74 == ((uint8_t)32ULL));
                if (!t75) {
                    goto gm_lb14;
                }
                {
                    memmove(((uint8_t *)&F.l8), (((uint8_t *)t73) + 16), 64);
                }
                uint8_t t76 = (uint8_t)((((uint8_t *)&F.l8))[48] != 0);
                if (t76) {
                    memmove(((uint8_t *)&F.l9), ((uint8_t *)&F.l8), 48);
                } else {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
                {
                    uint32_t t77 = gm_l3;
                    gm_t7b7esi3n9r90 t78 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l9));
                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&t78) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)0ULL));
                    if (t80) {
                        uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)&t78) + 16));
                        t80 = (uint8_t)(t81 == t77);
                    }
                    uint8_t t82 = (uint8_t)(!t80);
                    gm_t7b7esi3n9r90 t83;
                    memset(&t83, 0, sizeof t83);
                    GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t83 + 16), t77);
                    if (t82) {
                        gm_l20 = ((uint8_t)1);
                    } else {
                        void * t84 = gm_l7;
                        void * t85 = GM_LD(void *, ((uint8_t *)t84));
                        void * t86 = (void *)(((uint8_t *)t85) + 8);
                        void * t87 = gm_l7;
                        void * t88 = GM_LD(void *, (((uint8_t *)t87) + 120));
                        gm_t88rcucg1b7uk t89 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t88) + 64));
                        uint8_t t90 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t86, t89);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t91 = (uint8_t)!t90;
                        gm_l20 = t91;
                    }
                }
                uint8_t t92 = gm_l20;
                if (t92) {
                    gm_l19 = ((uint8_t)1);
                } else {
                    void * t93 = gm_l7;
                    void * t94 = GM_LD(void *, (((uint8_t *)t93) + 120));
                    gm_t88rcucg1b7uk t95 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t94) + 64));
                    gm_t88rcucg1b7uk t96 = gm_l6;
                    uint8_t t97 = (!gm_eq9m6mvtmgde(((uint8_t *)&t95), ((uint8_t *)&t96)));
                    gm_l19 = t97;
                }
                uint8_t t98 = gm_l19;
                if (t98) {
                    gm_l18 = ((uint8_t)1);
                } else {
                    void * t99 = gm_l7;
                    uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)t99) + 242));
                    gm_l18 = t100;
                }
                uint8_t t101 = gm_l18;
                if (t101) {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
                void * t102 = gm_l7;
                uint8_t t103 = gm_f_no_defers_hci755r(t102);
                uint8_t t104 = (uint8_t)!t103;
                if (t104) {
                    gm_b16_8 t105;
                    GM_ST(void *, (uint8_t *)&t105, (void *)(gm_svg1jvtfj7fgp));
                    GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(5));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t105);
                    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                    goto gm_fdone;
                }
                {
                    void * t106 = gm_l7;
                    void * t107 = GM_LD(void *, ((uint8_t *)t106));
                    void * t108 = (void *)(((uint8_t *)t107) + 8);
                    gm_t88rcucg1b7uk t109 = gm_l6;
                    gm_b16_8 t110 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t108, t109);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t111;
                    GM_ST(gm_b16_8, ((uint8_t *)&t111 + 0), t110);
                    gm_b16_8 t112 = gm_f_format_9c0uitb((void *)NULL, cx, NULL, t111);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
                    GM_ST(uint8_t, (uint8_t *)&gm_l17 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l17 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l17 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l17), t113);
                    ((uint8_t *)&gm_l17)[16] = 1;
                }
                goto gm_lb13;
            }
gm_lb14:;
            {
                uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)t73) + 0));
                uint8_t t115 = (uint8_t)(t114 == ((uint8_t)25ULL));
                if (!t115) {
                    goto gm_lb15;
                }
                {
                    memmove(((uint8_t *)&F.l10), (((uint8_t *)t73) + 16), 56);
                }
                {
                    memmove(((uint8_t *)&F.l11), ((((uint8_t *)t73) + 16) + 64), 48);
                }
                {
                    uint32_t t116 = gm_l3;
                    gm_t7b7esi3n9r90 t117 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l11));
                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&t117) + 0));
                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)0ULL));
                    if (t119) {
                        uint32_t t120 = GM_LD(uint32_t, (((uint8_t *)&t117) + 16));
                        t119 = (uint8_t)(t120 == t116);
                    }
                    uint8_t t121 = (uint8_t)(!t119);
                    gm_t7b7esi3n9r90 t122;
                    memset(&t122, 0, sizeof t122);
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t122 + 16), t116);
                    if (t121) {
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
                }
                {
                    {
                        uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t124 = (uint8_t)(t123 == ((uint8_t)0ULL));
                        if (!t124) {
                            goto gm_lb17;
                        }
                        uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 8));
                        gm_l12 = t125;
                        uint64_t t126 = GM_LD(uint64_t, ((((uint8_t *)&F.l10) + 40) + 8));
                        uint8_t t127 = (!(t126 == ((uint64_t)0ULL)));
                        if (t127) {
                            gm_l23 = ((uint8_t)1);
                        } else {
                            void * t128 = gm_l7;
                            uint32_t t129 = gm_l12;
                            uint8_t t130 = gm_f_is_borrowed_qi4apdt(t128, t129);
                            gm_l23 = t130;
                        }
                        uint8_t t131 = gm_l23;
                        if (t131) {
                            gm_l22 = ((uint8_t)1);
                        } else {
                            void * t132 = gm_l0;
                            void * t133 = GM_LD(void *, (((uint8_t *)t132) + 8));
                            void * t134 = GM_LD(void *, (((uint8_t *)t133) + 8));
                            uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)t133) + 8) + 8));
                            uint32_t t136 = gm_l12;
                            if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srca7ftmqbpnt8o, 369, 60);
                            gm_t88rcucg1b7uk t137 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t134) + (uintptr_t)t136 * 32));
                            gm_t88rcucg1b7uk t138 = gm_l6;
                            uint8_t t139 = (!gm_eq9m6mvtmgde(((uint8_t *)&t137), ((uint8_t *)&t138)));
                            gm_l22 = t139;
                        }
                        uint8_t t140 = gm_l22;
                        if (t140) {
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                        void * t141 = gm_l0;
                        void * t142 = GM_LD(void *, (((uint8_t *)t141) + 8));
                        void * t143 = GM_LD(void *, (((uint8_t *)t142) + 8));
                        uint64_t t144 = GM_LD(uint64_t, ((((uint8_t *)t142) + 8) + 8));
                        uint32_t t145 = gm_l12;
                        if ((uintptr_t)t145 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t145, t144, gm_srca7ftmqbpnt8o, 370, 21);
                        void * t146 = (void *)(((uint8_t *)t143) + (uintptr_t)t145 * 32);
                        gm_l13 = t146;
                        void * t147 = gm_l13;
                        uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)t147) + 25));
                        if (t148) {
                            gm_l25 = ((uint8_t)1);
                        } else {
                            void * t149 = gm_l13;
                            uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)t149) + 26));
                            gm_l25 = t150;
                        }
                        uint8_t t151 = gm_l25;
                        if (t151) {
                            gm_l24 = ((uint8_t)1);
                        } else {
                            void * t152 = gm_l7;
                            void * t153 = GM_LD(void *, ((uint8_t *)t152));
                            uint8_t t154 = GM_LD(uint8_t, ((((uint8_t *)t153) + 1240) + 2));
                            if (t154) {
                                uint32_t t155 = gm_l12;
                                uint64_t t156 = (uint64_t)t155;
                                void * t157 = gm_l7;
                                uint64_t t158 = GM_LD(uint64_t, ((((uint8_t *)t157) + 304) + 8));
                                uint8_t t159 = (t156 < t158);
                                gm_l27 = t159;
                            } else {
                                gm_l27 = ((uint8_t)0);
                            }
                            uint8_t t160 = gm_l27;
                            if (t160) {
                                void * t161 = gm_l7;
                                void * t162 = GM_LD(void *, (((uint8_t *)t161) + 304));
                                uint64_t t163 = GM_LD(uint64_t, ((((uint8_t *)t161) + 304) + 8));
                                uint32_t t164 = gm_l12;
                                if ((uintptr_t)t164 >= (uintptr_t)(t163)) gm_trap_index((uintptr_t)t164, t163, gm_srca7ftmqbpnt8o, 371, 101);
                                uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)t162) + (uintptr_t)t164 * 1));
                                gm_l26 = t165;
                            } else {
                                gm_l26 = ((uint8_t)0);
                            }
                            uint8_t t166 = gm_l26;
                            gm_l24 = t166;
                        }
                        uint8_t t167 = gm_l24;
                        if (t167) {
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                        void * t168 = gm_l7;
                        uint32_t t169 = gm_l12;
                        gm_b16_8 t170 = gm_f_local_lv_m2jtf0n((void *)NULL, cx, NULL, t168, t169);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l21 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l21 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l21 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l21), t170);
                        ((uint8_t *)&gm_l21)[16] = 1;
                        goto gm_lb16;
                    }
gm_lb17:;
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                    gm_l21 = GM_ZERO(gm_th2lqbo77pvsc);
                }
gm_lb16:;
                {
                    memmove(((uint8_t *)&gm_l17), ((uint8_t *)&gm_l21), 24);
                }
                goto gm_lb13;
            }
gm_lb15:;
            {
                memset(&gm_l17, 0, sizeof gm_l17);
                goto gm_lb13;
            }
gm_lb18:;
            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 359, 5);
        }
gm_lb13:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l17), 24);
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
__attribute__((aligned(4))) void gm_f_lc_dest_1pd62sn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_lc_dest_1pd62sn F;
    void * gm_l0; /* c */
    void * gm_l1; /* a */
    void * gm_l2; /* b */
    uint32_t gm_l3; /* d */
    gm_tmn7n0n9raou5 gm_l5; /* kind */
    gm_t88rcucg1b7uk gm_l6; /* t */
    void * gm_l7; /* fg */
    uint32_t gm_l12; /* l */
    void * gm_l13; /* loc */
    GM_STACK_CHECK(&F, 1052u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_th2lqbo77pvsc gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    {
        void * t20 = gm_l1;
        void * t21 = (void *)((uint8_t *)t20);
        gm_t9805qtonbsag t22 = gm_f_dst_of_c0rv8d0(t21);
        gm_l14 = t22;
        uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l14))[4] != 0);
        if (t23) {
            uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)&gm_l14));
            gm_l3 = t24;
        } else {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
        void * t25 = gm_l1;
        {
            {
                uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t25) + 0));
                uint8_t t27 = (uint8_t)(t26 == ((uint8_t)8ULL));
                if (!t27) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l4), ((((uint8_t *)t25) + 16) + 16), 64);
                {
                    {
                        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
                        if (!t29) {
                            goto gm_lb4;
                        }
                        gm_l15 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 351, 35);
                }
gm_lb3:;
                uint8_t t30 = gm_l15;
                if (t30) {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
                goto gm_lb1;
            }
gm_lb2:;
            {
                {
                    {
                        uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)t25) + 0));
                        uint8_t t32 = (uint8_t)(t31 == ((uint8_t)9ULL));
                        if (!t32) {
                            goto gm_lb8;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    {
                        uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t25) + 0));
                        uint8_t t34 = (uint8_t)(t33 == ((uint8_t)15ULL));
                        if (!t34) {
                            goto gm_lb9;
                        }
                        goto gm_lb7;
                    }
gm_lb9:;
                    {
                        uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t25) + 0));
                        uint8_t t36 = (uint8_t)(t35 == ((uint8_t)14ULL));
                        if (!t36) {
                            goto gm_lb10;
                        }
                        goto gm_lb7;
                    }
gm_lb10:;
                    goto gm_lb6;
                }
gm_lb7:;
                void * t37 = gm_l0;
                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 376));
                uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 376) + 8));
                uint32_t t40 = gm_l3;
                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_srca7ftmqbpnt8o, 352, 56);
                uint32_t t41 = GM_LD(uint32_t, (((uint8_t *)t38) + (uintptr_t)t40 * 4));
                uint8_t t42 = (!(t41 == ((uint32_t)1ULL)));
                if (t42) {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
                goto gm_lb1;
            }
gm_lb6:;
            {
                uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)t25) + 0));
                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)6ULL));
                if (!t44) {
                    goto gm_lb11;
                }
                gm_tmn7n0n9raou5 t45 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t25) + 16) + 4));
                gm_l5 = t45;
                void * t46 = gm_l0;
                void * t47 = GM_LD(void *, (((uint8_t *)t46) + 376));
                uint64_t t48 = GM_LD(uint64_t, ((((uint8_t *)t46) + 376) + 8));
                uint32_t t49 = gm_l3;
                if ((uintptr_t)t49 >= (uintptr_t)(t48)) gm_trap_index((uintptr_t)t49, t48, gm_srca7ftmqbpnt8o, 353, 35);
                uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)t47) + (uintptr_t)t49 * 4));
                uint8_t t51 = (!(t50 == ((uint32_t)1ULL)));
                if (t51) {
                    gm_l16 = ((uint8_t)1);
                } else {
                    gm_tmn7n0n9raou5 t52 = gm_l5;
                    gm_tmn7n0n9raou5 t53;
                    GM_ST(uint8_t, (uint8_t *)&t53 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t53 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t53 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)2ULL));
                    gm_tmn7n0n9raou5 t54;
                    GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)3ULL));
                    gm_tk7lbmqcjggge t55;
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t55 + 0), t53);
                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t55 + 8), t54);
                    uint8_t t56 = 0;
                    if (gm_eqcmo75g2ssd(((uint8_t *)&t55) + 0, ((uint8_t *)&t52))) t56 = 1;
                    if (gm_eqcmo75g2ssd(((uint8_t *)&t55) + 8, ((uint8_t *)&t52))) t56 = 1;
                    uint8_t t57 = (uint8_t)(!t56);
                    gm_l16 = t57;
                }
                uint8_t t58 = gm_l16;
                if (t58) {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
                goto gm_lb1;
            }
gm_lb11:;
            {
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
            }
gm_lb12:;
            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 350, 5);
        }
gm_lb1:;
    }
    {
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 8));
        void * t61 = GM_LD(void *, (((uint8_t *)t60) + 24));
        uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t60) + 24) + 8));
        uint32_t t63 = gm_l3;
        if ((uintptr_t)t63 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t63, t62, gm_srca7ftmqbpnt8o, 356, 10);
        gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t61) + (uintptr_t)t63 * 4));
        gm_l6 = t64;
        void * t65 = gm_l0;
        void * t66 = GM_LD(void *, ((uint8_t *)t65));
        gm_l7 = t66;
        void * t67 = gm_l7;
        void * t68 = GM_LD(void *, ((uint8_t *)t67));
        void * t69 = (void *)(((uint8_t *)t68) + 8);
        gm_t88rcucg1b7uk t70 = gm_l6;
        uint8_t t71 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t69, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t72 = (uint8_t)!t71;
        if (t72) {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
        void * t73 = gm_l2;
        {
            {
                uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t73) + 0));
                uint8_t t75 = (uint8_t)(t74 == ((uint8_t)32ULL));
                if (!t75) {
                    goto gm_lb14;
                }
                {
                    memmove(((uint8_t *)&F.l8), (((uint8_t *)t73) + 16), 64);
                }
                uint8_t t76 = (uint8_t)((((uint8_t *)&F.l8))[48] != 0);
                if (t76) {
                    memmove(((uint8_t *)&F.l9), ((uint8_t *)&F.l8), 48);
                } else {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
                {
                    uint32_t t77 = gm_l3;
                    gm_t7b7esi3n9r90 t78 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l9));
                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&t78) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)0ULL));
                    if (t80) {
                        uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)&t78) + 16));
                        t80 = (uint8_t)(t81 == t77);
                    }
                    uint8_t t82 = (uint8_t)(!t80);
                    gm_t7b7esi3n9r90 t83;
                    memset(&t83, 0, sizeof t83);
                    GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t83 + 16), t77);
                    if (t82) {
                        gm_l20 = ((uint8_t)1);
                    } else {
                        void * t84 = gm_l7;
                        void * t85 = GM_LD(void *, ((uint8_t *)t84));
                        void * t86 = (void *)(((uint8_t *)t85) + 8);
                        void * t87 = gm_l7;
                        void * t88 = GM_LD(void *, (((uint8_t *)t87) + 120));
                        gm_t88rcucg1b7uk t89 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t88) + 64));
                        uint8_t t90 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t86, t89);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t91 = (uint8_t)!t90;
                        gm_l20 = t91;
                    }
                }
                uint8_t t92 = gm_l20;
                if (t92) {
                    gm_l19 = ((uint8_t)1);
                } else {
                    void * t93 = gm_l7;
                    void * t94 = GM_LD(void *, (((uint8_t *)t93) + 120));
                    gm_t88rcucg1b7uk t95 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t94) + 64));
                    gm_t88rcucg1b7uk t96 = gm_l6;
                    uint8_t t97 = (!gm_eq9m6mvtmgde(((uint8_t *)&t95), ((uint8_t *)&t96)));
                    gm_l19 = t97;
                }
                uint8_t t98 = gm_l19;
                if (t98) {
                    gm_l18 = ((uint8_t)1);
                } else {
                    void * t99 = gm_l7;
                    uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)t99) + 242));
                    gm_l18 = t100;
                }
                uint8_t t101 = gm_l18;
                if (t101) {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
                void * t102 = gm_l7;
                uint8_t t103 = gm_f_no_defers_hci755r(t102);
                uint8_t t104 = (uint8_t)!t103;
                if (t104) {
                    gm_b16_8 t105;
                    GM_ST(void *, (uint8_t *)&t105, (void *)(gm_svg1jvtfj7fgp));
                    GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(5));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t105);
                    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                    goto gm_fdone;
                }
                {
                    void * t106 = gm_l7;
                    void * t107 = GM_LD(void *, ((uint8_t *)t106));
                    void * t108 = (void *)(((uint8_t *)t107) + 8);
                    gm_t88rcucg1b7uk t109 = gm_l6;
                    gm_b16_8 t110 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t108, t109);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t111;
                    GM_ST(gm_b16_8, ((uint8_t *)&t111 + 0), t110);
                    gm_b16_8 t112 = gm_f_format_9c0uitb_sso7d0d((void *)NULL, cx, NULL, t111);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
                    GM_ST(uint8_t, (uint8_t *)&gm_l17 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l17 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l17 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l17), t113);
                    ((uint8_t *)&gm_l17)[16] = 1;
                }
                goto gm_lb13;
            }
gm_lb14:;
            {
                uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)t73) + 0));
                uint8_t t115 = (uint8_t)(t114 == ((uint8_t)25ULL));
                if (!t115) {
                    goto gm_lb15;
                }
                {
                    memmove(((uint8_t *)&F.l10), (((uint8_t *)t73) + 16), 56);
                }
                {
                    memmove(((uint8_t *)&F.l11), ((((uint8_t *)t73) + 16) + 64), 48);
                }
                {
                    uint32_t t116 = gm_l3;
                    gm_t7b7esi3n9r90 t117 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l11));
                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&t117) + 0));
                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)0ULL));
                    if (t119) {
                        uint32_t t120 = GM_LD(uint32_t, (((uint8_t *)&t117) + 16));
                        t119 = (uint8_t)(t120 == t116);
                    }
                    uint8_t t121 = (uint8_t)(!t119);
                    gm_t7b7esi3n9r90 t122;
                    memset(&t122, 0, sizeof t122);
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t122 + 16), t116);
                    if (t121) {
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
                }
                {
                    {
                        uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t124 = (uint8_t)(t123 == ((uint8_t)0ULL));
                        if (!t124) {
                            goto gm_lb17;
                        }
                        uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 8));
                        gm_l12 = t125;
                        uint64_t t126 = GM_LD(uint64_t, ((((uint8_t *)&F.l10) + 40) + 8));
                        uint8_t t127 = (!(t126 == ((uint64_t)0ULL)));
                        if (t127) {
                            gm_l23 = ((uint8_t)1);
                        } else {
                            void * t128 = gm_l7;
                            uint32_t t129 = gm_l12;
                            uint8_t t130 = gm_f_is_borrowed_qi4apdt(t128, t129);
                            gm_l23 = t130;
                        }
                        uint8_t t131 = gm_l23;
                        if (t131) {
                            gm_l22 = ((uint8_t)1);
                        } else {
                            void * t132 = gm_l0;
                            void * t133 = GM_LD(void *, (((uint8_t *)t132) + 8));
                            void * t134 = GM_LD(void *, (((uint8_t *)t133) + 8));
                            uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)t133) + 8) + 8));
                            uint32_t t136 = gm_l12;
                            if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srca7ftmqbpnt8o, 369, 60);
                            gm_t88rcucg1b7uk t137 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t134) + (uintptr_t)t136 * 32));
                            gm_t88rcucg1b7uk t138 = gm_l6;
                            uint8_t t139 = (!gm_eq9m6mvtmgde(((uint8_t *)&t137), ((uint8_t *)&t138)));
                            gm_l22 = t139;
                        }
                        uint8_t t140 = gm_l22;
                        if (t140) {
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                        void * t141 = gm_l0;
                        void * t142 = GM_LD(void *, (((uint8_t *)t141) + 8));
                        void * t143 = GM_LD(void *, (((uint8_t *)t142) + 8));
                        uint64_t t144 = GM_LD(uint64_t, ((((uint8_t *)t142) + 8) + 8));
                        uint32_t t145 = gm_l12;
                        if ((uintptr_t)t145 >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)t145, t144, gm_srca7ftmqbpnt8o, 370, 21);
                        void * t146 = (void *)(((uint8_t *)t143) + (uintptr_t)t145 * 32);
                        gm_l13 = t146;
                        void * t147 = gm_l13;
                        uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)t147) + 25));
                        if (t148) {
                            gm_l25 = ((uint8_t)1);
                        } else {
                            void * t149 = gm_l13;
                            uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)t149) + 26));
                            gm_l25 = t150;
                        }
                        uint8_t t151 = gm_l25;
                        if (t151) {
                            gm_l24 = ((uint8_t)1);
                        } else {
                            void * t152 = gm_l7;
                            void * t153 = GM_LD(void *, ((uint8_t *)t152));
                            uint8_t t154 = GM_LD(uint8_t, ((((uint8_t *)t153) + 1240) + 2));
                            if (t154) {
                                uint32_t t155 = gm_l12;
                                uint64_t t156 = (uint64_t)t155;
                                void * t157 = gm_l7;
                                uint64_t t158 = GM_LD(uint64_t, ((((uint8_t *)t157) + 304) + 8));
                                uint8_t t159 = (t156 < t158);
                                gm_l27 = t159;
                            } else {
                                gm_l27 = ((uint8_t)0);
                            }
                            uint8_t t160 = gm_l27;
                            if (t160) {
                                void * t161 = gm_l7;
                                void * t162 = GM_LD(void *, (((uint8_t *)t161) + 304));
                                uint64_t t163 = GM_LD(uint64_t, ((((uint8_t *)t161) + 304) + 8));
                                uint32_t t164 = gm_l12;
                                if ((uintptr_t)t164 >= (uintptr_t)(t163)) gm_trap_index((uintptr_t)t164, t163, gm_srca7ftmqbpnt8o, 371, 101);
                                uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)t162) + (uintptr_t)t164 * 1));
                                gm_l26 = t165;
                            } else {
                                gm_l26 = ((uint8_t)0);
                            }
                            uint8_t t166 = gm_l26;
                            gm_l24 = t166;
                        }
                        uint8_t t167 = gm_l24;
                        if (t167) {
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                        void * t168 = gm_l7;
                        uint32_t t169 = gm_l12;
                        gm_b16_8 t170 = gm_f_local_lv_m2jtf0n_sso7d0d((void *)NULL, cx, NULL, t168, t169);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l21 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l21 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l21 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l21), t170);
                        ((uint8_t *)&gm_l21)[16] = 1;
                        goto gm_lb16;
                    }
gm_lb17:;
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                    gm_l21 = GM_ZERO(gm_th2lqbo77pvsc);
                }
gm_lb16:;
                {
                    memmove(((uint8_t *)&gm_l17), ((uint8_t *)&gm_l21), 24);
                }
                goto gm_lb13;
            }
gm_lb15:;
            {
                memset(&gm_l17, 0, sizeof gm_l17);
                goto gm_lb13;
            }
gm_lb18:;
            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 359, 5);
        }
gm_lb13:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l17), 24);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_hoisted_39nhpob(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_lc_hoisted_39nhpob F;
    void * gm_l0; /* c */
    void * gm_l1; /* hoist */
    void * gm_l2; /* i */
    uint32_t gm_l3; /* d */
    gm_b16_8 gm_l4; /* v */
    GM_STACK_CHECK(&F, 298u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    void * t2 = gm_l2;
    void * t3 = (void *)((uint8_t *)t2);
    gm_t9805qtonbsag t4 = gm_f_dst_of_c0rv8d0(t3);
    gm_l5 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
    if (t5) {
        uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
        gm_l3 = t6;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t7 = gm_l1;
        uint32_t t8 = gm_l3;
        gm_f_get_gnmase9((void *)&gm_l6, t7, t8);
    }
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
        gm_l4 = t10;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t11 = gm_l0;
    uint32_t t12 = gm_l3;
    gm_b0_1 t13 = gm_f_lc_compute_f5qgrj7((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t14 = gm_l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        gm_b16_8 t16 = gm_l4;
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, (((uint8_t *)t17) + 16));
        uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 16) + 8));
        uint32_t t20 = gm_l3;
        if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srca7ftmqbpnt8o, 82, 31);
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t18) + (uintptr_t)t20 * 16));
        gm_t6j6smj7qoctu t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
        gm_b0_1 t23 = gm_f_linef_uu8i6ue((void *)NULL, cx, NULL, t15, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, (((uint8_t *)t24) + 16));
    uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 16) + 8));
    uint32_t t27 = gm_l3;
    if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_srca7ftmqbpnt8o, 83, 5);
    gm_b16_8 t28 = gm_l4;
    GM_ST(gm_b16_8, (((uint8_t *)t25) + (uintptr_t)t27 * 16), t28);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_hoisted_39nhpob_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_lc_hoisted_39nhpob F;
    void * gm_l0; /* c */
    void * gm_l1; /* hoist */
    void * gm_l2; /* i */
    uint32_t gm_l3; /* d */
    gm_b16_8 gm_l4; /* v */
    GM_STACK_CHECK(&F, 298u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    void * t2 = gm_l2;
    void * t3 = (void *)((uint8_t *)t2);
    gm_t9805qtonbsag t4 = gm_f_dst_of_c0rv8d0(t3);
    gm_l5 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
    if (t5) {
        uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
        gm_l3 = t6;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t7 = gm_l1;
        uint32_t t8 = gm_l3;
        gm_f_get_gnmase9((void *)&gm_l6, t7, t8);
    }
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
        gm_l4 = t10;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t11 = gm_l0;
    uint32_t t12 = gm_l3;
    gm_b0_1 t13 = gm_f_lc_compute_f5qgrj7_sso7d0d((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t14 = gm_l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        gm_b16_8 t16 = gm_l4;
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, (((uint8_t *)t17) + 16));
        uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 16) + 8));
        uint32_t t20 = gm_l3;
        if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srca7ftmqbpnt8o, 82, 31);
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t18) + (uintptr_t)t20 * 16));
        gm_t6j6smj7qoctu t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
        gm_b0_1 t23 = gm_f_linef_uu8i6ue_sso7d0d((void *)NULL, cx, NULL, t15, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, (((uint8_t *)t24) + 16));
    uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 16) + 8));
    uint32_t t27 = gm_l3;
    if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_srca7ftmqbpnt8o, 83, 5);
    gm_b16_8 t28 = gm_l4;
    GM_ST(gm_b16_8, (((uint8_t *)t25) + (uintptr_t)t27 * 16), t28);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_line_eoh8jkt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_lc_line_eoh8jkt F;
    void * gm_l0; /* c */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* d */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 1240) + 3));
    uint8_t t6 = (uint8_t)!t5;
    if (t6) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    gm_tl874t2atnlh3 t10 = gm_l1;
    gm_f_line_directive_fjg94gc((void *)&gm_l3, (void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t11) {
        gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        gm_l2 = t12;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t13 = gm_l2;
    void * t14 = gm_l0;
    gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 360));
    uint8_t t16 = (gm_eq0iqiubfm7e(((uint8_t *)&t13), ((uint8_t *)&t15)));
    if (t16) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    void * t19 = (void *)(((uint8_t *)t18) + 128);
    gm_b16_8 t20 = gm_l2;
    gm_tnpifv20irnph t21;
    GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
    gm_b0_1 t22 = gm_f_write_cdouvhd((void *)NULL, cx, NULL, t19, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t23 = gm_l0;
    gm_b16_8 t24 = gm_l2;
    GM_ST(gm_b16_8, (((uint8_t *)t23) + 360), t24);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_line_eoh8jkt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_lc_line_eoh8jkt F;
    void * gm_l0; /* c */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* d */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 1240) + 3));
    uint8_t t6 = (uint8_t)!t5;
    if (t6) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    gm_tl874t2atnlh3 t10 = gm_l1;
    gm_f_line_directive_fjg94gc_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t11) {
        gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        gm_l2 = t12;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t13 = gm_l2;
    void * t14 = gm_l0;
    gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 360));
    uint8_t t16 = (gm_eq0iqiubfm7e(((uint8_t *)&t13), ((uint8_t *)&t15)));
    if (t16) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    void * t19 = (void *)(((uint8_t *)t18) + 128);
    gm_b16_8 t20 = gm_l2;
    gm_tnpifv20irnph t21;
    GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
    gm_b0_1 t22 = gm_f_write_cdouvhd_sso7d0d((void *)NULL, cx, NULL, t19, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t23 = gm_l0;
    gm_b16_8 t24 = gm_l2;
    GM_ST(gm_b16_8, (((uint8_t *)t23) + 360), t24);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_lc_list_68nlptp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_list_68nlptp F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* mark */
    GM_STACK_CHECK(&F, 422u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqgtd5gtgj65s gm_l3;
    gm_tqgtd5gtgj65s gm_l4;
    gm_tqgtd5gtgj65s gm_l5;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 64) + 8));
    gm_l2 = t5;
    {
        {
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t7 = (t6 > ((uint64_t)1ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = gm_l1;
            uint32_t r9; bool o10 = __builtin_add_overflow(((uint32_t)256ULL), ((uint32_t)1ULL), &r9);
            if (o10) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 5, 45);
            uint32_t t11 = r9;
            uint32_t t12 = gm_f_list_weight_ocafiov(t8, t11);
            uint8_t t13 = (t12 > ((uint32_t)256ULL));
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = gm_l0;
            gm_b16_8 t15 = gm_l1;
            gm_f_lc_segments_5bea1jk((void *)&gm_l3, (void *)NULL, cx, NULL, t14, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
            if (t16) {
            } else {
                gm_t08olq97rscn3 t17 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l3) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t17);
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t19 = (t18 > ((uint64_t)1ULL));
        if (t19) {
            void * t20 = gm_l0;
            gm_b16_8 t21 = gm_l1;
            uint64_t t22 = gm_l2;
            gm_f_lc_runs_g2k9g6b((void *)&gm_l4, (void *)NULL, cx, NULL, t20, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
            if (t23) {
            } else {
                gm_t08olq97rscn3 t24 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l4) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t24);
                goto gm_fdone;
            }
        } else {
            void * t25 = gm_l0;
            gm_b16_8 t26 = gm_l1;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            gm_f_lc_range_t3h0ho4((void *)&gm_l5, (void *)NULL, cx, NULL, t25, t26, ((uint64_t)0ULL), t27, ((void *)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
            if (t28) {
            } else {
                gm_t08olq97rscn3 t29 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l5) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t29);
                goto gm_fdone;
            }
        }
    }
gm_lb1:;
    void * t30 = gm_l0;
    void * t31 = (void *)(((uint8_t *)t30) + 64);
    uint64_t t32 = gm_l2;
    gm_f_truncate_eoppkeo(t31, t32);
    memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_lc_list_68nlptp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_list_68nlptp F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* mark */
    GM_STACK_CHECK(&F, 422u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqgtd5gtgj65s gm_l3;
    gm_tqgtd5gtgj65s gm_l4;
    gm_tqgtd5gtgj65s gm_l5;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 64) + 8));
    gm_l2 = t5;
    {
        {
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t7 = (t6 > ((uint64_t)1ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = gm_l1;
            uint32_t r9; bool o10 = __builtin_add_overflow(((uint32_t)256ULL), ((uint32_t)1ULL), &r9);
            if (o10) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 5, 45);
            uint32_t t11 = r9;
            uint32_t t12 = gm_f_list_weight_ocafiov(t8, t11);
            uint8_t t13 = (t12 > ((uint32_t)256ULL));
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = gm_l0;
            gm_b16_8 t15 = gm_l1;
            gm_f_lc_segments_5bea1jk_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t14, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
            if (t16) {
            } else {
                gm_t08olq97rscn3 t17 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l3) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t17);
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t19 = (t18 > ((uint64_t)1ULL));
        if (t19) {
            void * t20 = gm_l0;
            gm_b16_8 t21 = gm_l1;
            uint64_t t22 = gm_l2;
            gm_f_lc_runs_g2k9g6b_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t20, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
            if (t23) {
            } else {
                gm_t08olq97rscn3 t24 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l4) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t24);
                goto gm_fdone;
            }
        } else {
            void * t25 = gm_l0;
            gm_b16_8 t26 = gm_l1;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            gm_f_lc_range_t3h0ho4_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t25, t26, ((uint64_t)0ULL), t27, ((void *)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
            if (t28) {
            } else {
                gm_t08olq97rscn3 t29 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l5) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t29);
                goto gm_fdone;
            }
        }
    }
gm_lb1:;
    void * t30 = gm_l0;
    void * t31 = (void *)(((uint8_t *)t30) + 64);
    uint64_t t32 = gm_l2;
    gm_f_truncate_eoppkeo(t31, t32);
    memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_lc_nested_8uelcp1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_nested_8uelcp1 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    void * gm_l2; /* <tmp> */
    void * gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 249u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqgtd5gtgj65s gm_l4;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 168);
    gm_l2 = t4;
    void * t5 = gm_l2;
    void * t6 = gm_l2;
    uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)t6));
    uint64_t r8; bool o9 = __builtin_add_overflow(t7, ((uint64_t)1ULL), &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 404, 5);
    uint64_t t10 = r8;
    GM_ST(uint64_t, ((uint8_t *)t5), t10);
    {
        void * t11 = gm_l0;
        gm_b16_8 t12 = gm_l1;
        gm_f_lc_list_68nlptp((void *)&gm_l4, (void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t13) {
    } else {
        gm_t08olq97rscn3 t14 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l4) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    void * t17 = (void *)(((uint8_t *)t16) + 168);
    gm_l3 = t17;
    void * t18 = gm_l3;
    void * t19 = gm_l3;
    uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)t19));
    uint64_t x23 = t20;
    uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
    if (o22) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 406, 5);
    uint64_t t24 = r21;
    GM_ST(uint64_t, ((uint8_t *)t18), t24);
    {
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_lc_nested_8uelcp1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_nested_8uelcp1 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    void * gm_l2; /* <tmp> */
    void * gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 249u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqgtd5gtgj65s gm_l4;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 168);
    gm_l2 = t4;
    void * t5 = gm_l2;
    void * t6 = gm_l2;
    uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)t6));
    uint64_t r8; bool o9 = __builtin_add_overflow(t7, ((uint64_t)1ULL), &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 404, 5);
    uint64_t t10 = r8;
    GM_ST(uint64_t, ((uint8_t *)t5), t10);
    {
        void * t11 = gm_l0;
        gm_b16_8 t12 = gm_l1;
        gm_f_lc_list_68nlptp_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t13) {
    } else {
        gm_t08olq97rscn3 t14 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l4) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    void * t17 = (void *)(((uint8_t *)t16) + 168);
    gm_l3 = t17;
    void * t18 = gm_l3;
    void * t19 = gm_l3;
    uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)t19));
    uint64_t x23 = t20;
    uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
    if (o22) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 406, 5);
    uint64_t t24 = r21;
    GM_ST(uint64_t, ((uint8_t *)t18), t24);
    {
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_lc_outline_j6r95ua(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3) {
    struct gm_fr_lc_outline_j6r95ua F;
    uint64_t gm_l4; /* saved */
    GM_STACK_CHECK(&F, 193u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    void * t2 = F.l0;
    gm_b0_1 t3 = gm_f_lc_flush_f5g6lq4((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t4 = F.l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 352));
    gm_l4 = t5;
    void * t6 = F.l0;
    void * t7 = F.l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 200) + 8));
    GM_ST(uint64_t, (((uint8_t *)t6) + 352), t8);
    void * t9 = F.l0;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(0));
    GM_ST(gm_b16_8, (((uint8_t *)t9) + 360), t10);
    {
        void * t11 = F.l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_closure t13 = ((gm_closure){(void *)gm_f_fn_1nkep3g, (void *)&F.h, cx});
        gm_f_outline_code_odk2g51((void *)&F.l5, (void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t14 = F.l0;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(0));
    GM_ST(gm_b16_8, (((uint8_t *)t14) + 360), t15);
    void * t16 = F.l0;
    uint64_t t17 = gm_l4;
    GM_ST(uint64_t, (((uint8_t *)t16) + 352), t17);
    uint8_t t18 = (uint8_t)!((((uint8_t *)&F.l5))[0] != 0);
    if (t18) {
    } else {
        gm_t08olq97rscn3 t19 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l5) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t19);
        goto gm_fdone;
    }
    {
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_lc_outline_j6r95ua_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3) {
    struct gm_fr_lc_outline_j6r95ua F;
    uint64_t gm_l4; /* saved */
    GM_STACK_CHECK(&F, 193u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    void * t2 = F.l0;
    gm_b0_1 t3 = gm_f_lc_flush_f5g6lq4_sso7d0d((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t4 = F.l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 352));
    gm_l4 = t5;
    void * t6 = F.l0;
    void * t7 = F.l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 200) + 8));
    GM_ST(uint64_t, (((uint8_t *)t6) + 352), t8);
    void * t9 = F.l0;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(0));
    GM_ST(gm_b16_8, (((uint8_t *)t9) + 360), t10);
    {
        void * t11 = F.l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_closure t13 = ((gm_closure){(void *)gm_f_fn_1nkep3g, (void *)&F.h, cx});
        gm_f_outline_code_odk2g51_sso7d0d((void *)&F.l5, (void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t14 = F.l0;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(0));
    GM_ST(gm_b16_8, (((uint8_t *)t14) + 360), t15);
    void * t16 = F.l0;
    uint64_t t17 = gm_l4;
    GM_ST(uint64_t, (((uint8_t *)t16) + 352), t17);
    uint8_t t18 = (uint8_t)!((((uint8_t *)&F.l5))[0] != 0);
    if (t18) {
    } else {
        gm_t08olq97rscn3 t19 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l5) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t19);
        goto gm_fdone;
    }
    {
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_lc_range_t3h0ho4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3, void * a4) {
    struct gm_fr_lc_range_t3h0ho4 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* a */
    uint64_t gm_l3; /* b */
    void * gm_l4; /* hoist */
    uint64_t gm_l5; /* i */
    uint64_t gm_l6; /* until */
    uint64_t gm_l7; /* e */
    gm_b16_8 gm_l10; /* dest */
    void * gm_l11; /* h */
    void * gm_l12; /* h */
    GM_STACK_CHECK(&F, 1361u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_th2lqbo77pvsc gm_l13;
    uint8_t gm_l14;
    gm_tqgtd5gtgj65s gm_l15;
    gm_tqgtd5gtgj65s gm_l16;
    uint8_t gm_l17;
    gm_tqgtd5gtgj65s gm_l18;
    uint64_t t17 = gm_l2;
    gm_l5 = t17;
    uint64_t t18 = gm_l2;
    gm_l6 = t18;
    {
        for (;;) {
            uint64_t t19 = gm_l5;
            uint64_t t20 = gm_l3;
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                uint64_t t22 = gm_l5;
                uint64_t t23 = gm_l6;
                uint8_t t24 = (t22 >= t23);
                if (t24) {
                    void * t25 = gm_l0;
                    gm_b16_8 t26 = gm_l1;
                    uint64_t t27 = gm_l5;
                    uint64_t t28 = gm_l3;
                    uint64_t t29 = gm_f_lc_views_end_l5oa7ei((void *)NULL, cx, NULL, t25, t26, t27, t28);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t29;
                    uint64_t t30 = gm_l7;
                    uint64_t t31 = gm_l5;
                    uint8_t t32 = (t30 > t31);
                    if (t32) {
                        {
                            void * t33 = gm_l0;
                            void * t34 = GM_LD(void *, ((uint8_t *)t33));
                            gm_f_views_begin_aaff8bh((void *)&F.l8, (void *)NULL, cx, NULL, t34);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t35 = gm_l0;
                            gm_b16_8 t36 = gm_l1;
                            uint64_t t37 = gm_l5;
                            uint64_t t38 = gm_l7;
                            void * t39 = gm_l4;
                            gm_f_lc_range_t3h0ho4((void *)&F.l9, (void *)NULL, cx, NULL, t35, t36, t37, t38, t39);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t40 = gm_l0;
                            void * t41 = GM_LD(void *, ((uint8_t *)t40));
                            gm_b0_1 t42 = gm_f_views_end_8lpbel2((void *)NULL, cx, NULL, t41, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t43 = (uint8_t)!((((uint8_t *)&F.l9))[0] != 0);
                        if (t43) {
                        } else {
                            gm_t08olq97rscn3 t44 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l9) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t44);
                            goto gm_fdone;
                        }
                        uint64_t t45 = gm_l7;
                        gm_l5 = t45;
                        uint64_t t46 = gm_l7;
                        uint64_t r47; bool o48 = __builtin_add_overflow(t46, ((uint64_t)1ULL), &r47);
                        if (o48) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 31, 25);
                        uint64_t t49 = r47;
                        gm_l6 = t49;
                        goto gm_lb3;
                    }
                    uint64_t t50 = gm_l5;
                    uint64_t r51; bool o52 = __builtin_add_overflow(t50, ((uint64_t)1ULL), &r51);
                    if (o52) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 34, 21);
                    uint64_t t53 = r51;
                    gm_l6 = t53;
                }
                void * t54 = gm_l0;
                void * t55 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t57 = gm_l5;
                if ((uintptr_t)t57 >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)t57, t56, gm_srca7ftmqbpnt8o, 36, 19);
                gm_tl874t2atnlh3 t58 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t55) + (uintptr_t)t57 * 224) + 208));
                gm_b0_1 t59 = gm_f_lc_line_eoh8jkt((void *)NULL, cx, NULL, t54, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t60 = gm_l5;
                uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)1ULL), &r61);
                if (o62) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 38, 12);
                uint64_t t63 = r61;
                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t65 = (t63 < t64);
                if (t65) {
                    {
                        {
                            void * t66 = gm_l0;
                            void * t67 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t69 = gm_l5;
                            if ((uintptr_t)t69 >= (uintptr_t)(t68)) gm_trap_index((uintptr_t)t69, t68, gm_srca7ftmqbpnt8o, 39, 35);
                            void * t70 = (void *)(((uint8_t *)t67) + (uintptr_t)t69 * 224);
                            void * t71 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t73 = gm_l5;
                            uint64_t r74; bool o75 = __builtin_add_overflow(t73, ((uint64_t)1ULL), &r74);
                            if (o75) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 39, 52);
                            uint64_t t76 = r74;
                            if ((uintptr_t)t76 >= (uintptr_t)(t72)) gm_trap_index((uintptr_t)t76, t72, gm_srca7ftmqbpnt8o, 39, 46);
                            void * t77 = (void *)(((uint8_t *)t71) + (uintptr_t)t76 * 224);
                            gm_f_lc_dest_1pd62sn((void *)&gm_l13, (void *)NULL, cx, NULL, t66, t70, t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t78 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                            if (!t78) {
                                goto gm_lb5;
                            }
                            gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                            gm_l10 = t79;
                            void * t80 = gm_l0;
                            gm_b0_1 t81 = gm_f_lc_flush_f5g6lq4((void *)NULL, cx, NULL, t80);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t82 = gm_l0;
                            GM_ST(uint8_t, (((uint8_t *)t82) + 104), ((uint8_t)0));
                            void * t83 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t85 = gm_l5;
                            if ((uintptr_t)t85 >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)t85, t84, gm_srca7ftmqbpnt8o, 42, 20);
                            {
                                {
                                    uint8_t t86 = GM_LD(uint8_t, ((((uint8_t *)t83) + (uintptr_t)t85 * 224) + 0));
                                    uint8_t t87 = (uint8_t)(t86 == ((uint8_t)8ULL));
                                    if (!t87) {
                                        goto gm_lb7;
                                    }
                                    gm_l14 = ((uint8_t)1);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_l14 = ((uint8_t)0);
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 42, 20);
                            }
gm_lb6:;
                            uint8_t t88 = gm_l14;
                            if (t88) {
                                {
                                    void * t89 = gm_l0;
                                    void * t90 = GM_LD(void *, ((uint8_t *)t89));
                                    gm_b16_8 t91 = gm_l10;
                                    gm_th2lqbo77pvsc t92;
                                    GM_ST(uint8_t, (uint8_t *)&t92 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t92 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t92 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t92), t91);
                                    ((uint8_t *)&t92)[16] = 1;
                                    GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t90) + 72), t92);
                                }
                                {
                                    void * t93 = gm_l0;
                                    void * t94 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t96 = gm_l5;
                                    if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_srca7ftmqbpnt8o, 44, 36);
                                    void * t97 = (void *)(((uint8_t *)t94) + (uintptr_t)t96 * 224);
                                    gm_f_lc_inst_elpbeun((void *)&gm_l15, (void *)NULL, cx, NULL, t93, t97);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t98 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                                if (t98) {
                                } else {
                                    gm_t08olq97rscn3 t99 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l15) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t99);
                                    goto gm_fdone;
                                }
                                {
                                    void * t100 = gm_l0;
                                    void * t101 = GM_LD(void *, ((uint8_t *)t100));
                                    gm_th2lqbo77pvsc t102;
                                    memset(&t102, 0, sizeof t102);
                                    GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t101) + 72), t102);
                                }
                            } else {
                                {
                                    void * t103 = gm_l0;
                                    gm_b16_8 t104 = gm_l10;
                                    gm_th2lqbo77pvsc t105;
                                    GM_ST(uint8_t, (uint8_t *)&t105 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t105 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t105 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t105), t104);
                                    ((uint8_t *)&t105)[16] = 1;
                                    GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t103) + 112), t105);
                                }
                                {
                                    void * t106 = gm_l0;
                                    void * t107 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t109 = gm_l5;
                                    if ((uintptr_t)t109 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t109, t108, gm_srca7ftmqbpnt8o, 48, 36);
                                    void * t110 = (void *)(((uint8_t *)t107) + (uintptr_t)t109 * 224);
                                    gm_f_lc_inst_elpbeun((void *)&gm_l16, (void *)NULL, cx, NULL, t106, t110);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t111 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                                if (t111) {
                                } else {
                                    gm_t08olq97rscn3 t112 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l16) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t112);
                                    goto gm_fdone;
                                }
                                {
                                    void * t113 = gm_l0;
                                    gm_th2lqbo77pvsc t114;
                                    memset(&t114, 0, sizeof t114);
                                    GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t113) + 112), t114);
                                }
                            }
                            void * t115 = gm_l0;
                            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t115) + 104));
                            uint8_t t117 = (uint8_t)!t116;
                            if (t117) {
                                uint64_t t118 = gm_l5;
                                uint64_t r119; bool o120 = __builtin_add_overflow(t118, ((uint64_t)1ULL), &r119);
                                if (o120) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 53, 21);
                                uint64_t t121 = r119;
                                gm_l5 = t121;
                                goto gm_lb3;
                            }
                            void * t122 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t124 = gm_l5;
                            uint64_t r125; bool o126 = __builtin_add_overflow(t124, ((uint64_t)1ULL), &r125);
                            if (o126) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 56, 26);
                            uint64_t t127 = r125;
                            if ((uintptr_t)t127 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t127, t123, gm_srca7ftmqbpnt8o, 56, 20);
                            {
                                {
                                    uint8_t t128 = GM_LD(uint8_t, ((((uint8_t *)t122) + (uintptr_t)t127 * 224) + 0));
                                    uint8_t t129 = (uint8_t)(t128 == ((uint8_t)32ULL));
                                    if (!t129) {
                                        goto gm_lb10;
                                    }
                                    gm_l17 = ((uint8_t)1);
                                    goto gm_lb9;
                                }
gm_lb10:;
                                {
                                    gm_l17 = ((uint8_t)0);
                                    goto gm_lb9;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 56, 20);
                            }
gm_lb9:;
                            uint8_t t130 = gm_l17;
                            if (t130) {
                                void * t131 = gm_l0;
                                gm_b16_8 t132 = gm_l10;
                                gm_b0_1 t133 = gm_f_lc_return_built_3bk3pas((void *)NULL, cx, NULL, t131, t132);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    uint8_t t134 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
                                    if (!t134) {
                                        goto gm_lb13;
                                    }
                                    void * t135 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    gm_l11 = t135;
                                    void * t136 = gm_l0;
                                    void * t137 = gm_l11;
                                    void * t138 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t140 = gm_l5;
                                    uint64_t r141; bool o142 = __builtin_add_overflow(t140, ((uint64_t)1ULL), &r141);
                                    if (o142) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 57, 56);
                                    uint64_t t143 = r141;
                                    if ((uintptr_t)t143 >= (uintptr_t)(t139)) gm_trap_index((uintptr_t)t143, t139, gm_srca7ftmqbpnt8o, 57, 50);
                                    void * t144 = (void *)(((uint8_t *)t138) + (uintptr_t)t143 * 224);
                                    gm_b0_1 t145 = gm_f_lc_hoisted_39nhpob((void *)NULL, cx, NULL, t136, t137, t144);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                            }
gm_lb12:;
                            uint64_t t146 = gm_l5;
                            uint64_t r147; bool o148 = __builtin_add_overflow(t146, ((uint64_t)2ULL), &r147);
                            if (o148) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 58, 17);
                            uint64_t t149 = r147;
                            gm_l5 = t149;
                            goto gm_lb3;
                        }
gm_lb5:;
                    }
gm_lb4:;
                }
                void * t150 = gm_l0;
                void * t151 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t153 = gm_l5;
                if ((uintptr_t)t153 >= (uintptr_t)(t152)) gm_trap_index((uintptr_t)t153, t152, gm_srca7ftmqbpnt8o, 62, 24);
                void * t154 = (void *)(((uint8_t *)t151) + (uintptr_t)t153 * 224);
                gm_f_lc_inst_elpbeun((void *)&gm_l18, (void *)NULL, cx, NULL, t150, t154);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t155 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                if (t155) {
                } else {
                    gm_t08olq97rscn3 t156 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l18) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t156);
                    goto gm_fdone;
                }
                {
                    {
                        uint8_t t157 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
                        if (!t157) {
                            goto gm_lb15;
                        }
                        void * t158 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        gm_l12 = t158;
                        void * t159 = gm_l0;
                        void * t160 = gm_l12;
                        void * t161 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t163 = gm_l5;
                        if ((uintptr_t)t163 >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)t163, t162, gm_srca7ftmqbpnt8o, 63, 42);
                        void * t164 = (void *)(((uint8_t *)t161) + (uintptr_t)t163 * 224);
                        gm_b0_1 t165 = gm_f_lc_hoisted_39nhpob((void *)NULL, cx, NULL, t159, t160, t164);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t166 = gm_l5;
                uint64_t r167; bool o168 = __builtin_add_overflow(t166, ((uint64_t)1ULL), &r167);
                if (o168) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 64, 9);
                uint64_t t169 = r167;
                gm_l5 = t169;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_lc_range_t3h0ho4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3, void * a4) {
    struct gm_fr_lc_range_t3h0ho4 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* a */
    uint64_t gm_l3; /* b */
    void * gm_l4; /* hoist */
    uint64_t gm_l5; /* i */
    uint64_t gm_l6; /* until */
    uint64_t gm_l7; /* e */
    gm_b16_8 gm_l10; /* dest */
    void * gm_l11; /* h */
    void * gm_l12; /* h */
    GM_STACK_CHECK(&F, 1361u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_th2lqbo77pvsc gm_l13;
    uint8_t gm_l14;
    gm_tqgtd5gtgj65s gm_l15;
    gm_tqgtd5gtgj65s gm_l16;
    uint8_t gm_l17;
    gm_tqgtd5gtgj65s gm_l18;
    uint64_t t17 = gm_l2;
    gm_l5 = t17;
    uint64_t t18 = gm_l2;
    gm_l6 = t18;
    {
        for (;;) {
            uint64_t t19 = gm_l5;
            uint64_t t20 = gm_l3;
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                uint64_t t22 = gm_l5;
                uint64_t t23 = gm_l6;
                uint8_t t24 = (t22 >= t23);
                if (t24) {
                    void * t25 = gm_l0;
                    gm_b16_8 t26 = gm_l1;
                    uint64_t t27 = gm_l5;
                    uint64_t t28 = gm_l3;
                    uint64_t t29 = gm_f_lc_views_end_l5oa7ei_sso7d0d((void *)NULL, cx, NULL, t25, t26, t27, t28);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t29;
                    uint64_t t30 = gm_l7;
                    uint64_t t31 = gm_l5;
                    uint8_t t32 = (t30 > t31);
                    if (t32) {
                        {
                            void * t33 = gm_l0;
                            void * t34 = GM_LD(void *, ((uint8_t *)t33));
                            gm_f_views_begin_aaff8bh_sso7d0d((void *)&F.l8, (void *)NULL, cx, NULL, t34);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t35 = gm_l0;
                            gm_b16_8 t36 = gm_l1;
                            uint64_t t37 = gm_l5;
                            uint64_t t38 = gm_l7;
                            void * t39 = gm_l4;
                            gm_f_lc_range_t3h0ho4_sso7d0d((void *)&F.l9, (void *)NULL, cx, NULL, t35, t36, t37, t38, t39);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t40 = gm_l0;
                            void * t41 = GM_LD(void *, ((uint8_t *)t40));
                            gm_b0_1 t42 = gm_f_views_end_8lpbel2_sso7d0d((void *)NULL, cx, NULL, t41, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t43 = (uint8_t)!((((uint8_t *)&F.l9))[0] != 0);
                        if (t43) {
                        } else {
                            gm_t08olq97rscn3 t44 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l9) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t44);
                            goto gm_fdone;
                        }
                        uint64_t t45 = gm_l7;
                        gm_l5 = t45;
                        uint64_t t46 = gm_l7;
                        uint64_t r47; bool o48 = __builtin_add_overflow(t46, ((uint64_t)1ULL), &r47);
                        if (o48) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 31, 25);
                        uint64_t t49 = r47;
                        gm_l6 = t49;
                        goto gm_lb3;
                    }
                    uint64_t t50 = gm_l5;
                    uint64_t r51; bool o52 = __builtin_add_overflow(t50, ((uint64_t)1ULL), &r51);
                    if (o52) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 34, 21);
                    uint64_t t53 = r51;
                    gm_l6 = t53;
                }
                void * t54 = gm_l0;
                void * t55 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t57 = gm_l5;
                if ((uintptr_t)t57 >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)t57, t56, gm_srca7ftmqbpnt8o, 36, 19);
                gm_tl874t2atnlh3 t58 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t55) + (uintptr_t)t57 * 224) + 208));
                gm_b0_1 t59 = gm_f_lc_line_eoh8jkt_sso7d0d((void *)NULL, cx, NULL, t54, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t60 = gm_l5;
                uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)1ULL), &r61);
                if (o62) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 38, 12);
                uint64_t t63 = r61;
                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t65 = (t63 < t64);
                if (t65) {
                    {
                        {
                            void * t66 = gm_l0;
                            void * t67 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t69 = gm_l5;
                            if ((uintptr_t)t69 >= (uintptr_t)(t68)) gm_trap_index((uintptr_t)t69, t68, gm_srca7ftmqbpnt8o, 39, 35);
                            void * t70 = (void *)(((uint8_t *)t67) + (uintptr_t)t69 * 224);
                            void * t71 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t73 = gm_l5;
                            uint64_t r74; bool o75 = __builtin_add_overflow(t73, ((uint64_t)1ULL), &r74);
                            if (o75) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 39, 52);
                            uint64_t t76 = r74;
                            if ((uintptr_t)t76 >= (uintptr_t)(t72)) gm_trap_index((uintptr_t)t76, t72, gm_srca7ftmqbpnt8o, 39, 46);
                            void * t77 = (void *)(((uint8_t *)t71) + (uintptr_t)t76 * 224);
                            gm_f_lc_dest_1pd62sn_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t66, t70, t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t78 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                            if (!t78) {
                                goto gm_lb5;
                            }
                            gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                            gm_l10 = t79;
                            void * t80 = gm_l0;
                            gm_b0_1 t81 = gm_f_lc_flush_f5g6lq4_sso7d0d((void *)NULL, cx, NULL, t80);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t82 = gm_l0;
                            GM_ST(uint8_t, (((uint8_t *)t82) + 104), ((uint8_t)0));
                            void * t83 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t85 = gm_l5;
                            if ((uintptr_t)t85 >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)t85, t84, gm_srca7ftmqbpnt8o, 42, 20);
                            {
                                {
                                    uint8_t t86 = GM_LD(uint8_t, ((((uint8_t *)t83) + (uintptr_t)t85 * 224) + 0));
                                    uint8_t t87 = (uint8_t)(t86 == ((uint8_t)8ULL));
                                    if (!t87) {
                                        goto gm_lb7;
                                    }
                                    gm_l14 = ((uint8_t)1);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_l14 = ((uint8_t)0);
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 42, 20);
                            }
gm_lb6:;
                            uint8_t t88 = gm_l14;
                            if (t88) {
                                {
                                    void * t89 = gm_l0;
                                    void * t90 = GM_LD(void *, ((uint8_t *)t89));
                                    gm_b16_8 t91 = gm_l10;
                                    gm_th2lqbo77pvsc t92;
                                    GM_ST(uint8_t, (uint8_t *)&t92 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t92 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t92 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t92), t91);
                                    ((uint8_t *)&t92)[16] = 1;
                                    GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t90) + 72), t92);
                                }
                                {
                                    void * t93 = gm_l0;
                                    void * t94 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t96 = gm_l5;
                                    if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_srca7ftmqbpnt8o, 44, 36);
                                    void * t97 = (void *)(((uint8_t *)t94) + (uintptr_t)t96 * 224);
                                    gm_f_lc_inst_elpbeun_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t93, t97);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t98 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                                if (t98) {
                                } else {
                                    gm_t08olq97rscn3 t99 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l15) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t99);
                                    goto gm_fdone;
                                }
                                {
                                    void * t100 = gm_l0;
                                    void * t101 = GM_LD(void *, ((uint8_t *)t100));
                                    gm_th2lqbo77pvsc t102;
                                    memset(&t102, 0, sizeof t102);
                                    GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t101) + 72), t102);
                                }
                            } else {
                                {
                                    void * t103 = gm_l0;
                                    gm_b16_8 t104 = gm_l10;
                                    gm_th2lqbo77pvsc t105;
                                    GM_ST(uint8_t, (uint8_t *)&t105 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t105 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t105 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t105), t104);
                                    ((uint8_t *)&t105)[16] = 1;
                                    GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t103) + 112), t105);
                                }
                                {
                                    void * t106 = gm_l0;
                                    void * t107 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t109 = gm_l5;
                                    if ((uintptr_t)t109 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t109, t108, gm_srca7ftmqbpnt8o, 48, 36);
                                    void * t110 = (void *)(((uint8_t *)t107) + (uintptr_t)t109 * 224);
                                    gm_f_lc_inst_elpbeun_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t106, t110);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t111 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                                if (t111) {
                                } else {
                                    gm_t08olq97rscn3 t112 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l16) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t112);
                                    goto gm_fdone;
                                }
                                {
                                    void * t113 = gm_l0;
                                    gm_th2lqbo77pvsc t114;
                                    memset(&t114, 0, sizeof t114);
                                    GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t113) + 112), t114);
                                }
                            }
                            void * t115 = gm_l0;
                            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t115) + 104));
                            uint8_t t117 = (uint8_t)!t116;
                            if (t117) {
                                uint64_t t118 = gm_l5;
                                uint64_t r119; bool o120 = __builtin_add_overflow(t118, ((uint64_t)1ULL), &r119);
                                if (o120) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 53, 21);
                                uint64_t t121 = r119;
                                gm_l5 = t121;
                                goto gm_lb3;
                            }
                            void * t122 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t124 = gm_l5;
                            uint64_t r125; bool o126 = __builtin_add_overflow(t124, ((uint64_t)1ULL), &r125);
                            if (o126) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 56, 26);
                            uint64_t t127 = r125;
                            if ((uintptr_t)t127 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t127, t123, gm_srca7ftmqbpnt8o, 56, 20);
                            {
                                {
                                    uint8_t t128 = GM_LD(uint8_t, ((((uint8_t *)t122) + (uintptr_t)t127 * 224) + 0));
                                    uint8_t t129 = (uint8_t)(t128 == ((uint8_t)32ULL));
                                    if (!t129) {
                                        goto gm_lb10;
                                    }
                                    gm_l17 = ((uint8_t)1);
                                    goto gm_lb9;
                                }
gm_lb10:;
                                {
                                    gm_l17 = ((uint8_t)0);
                                    goto gm_lb9;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 56, 20);
                            }
gm_lb9:;
                            uint8_t t130 = gm_l17;
                            if (t130) {
                                void * t131 = gm_l0;
                                gm_b16_8 t132 = gm_l10;
                                gm_b0_1 t133 = gm_f_lc_return_built_3bk3pas_sso7d0d((void *)NULL, cx, NULL, t131, t132);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    uint8_t t134 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
                                    if (!t134) {
                                        goto gm_lb13;
                                    }
                                    void * t135 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    gm_l11 = t135;
                                    void * t136 = gm_l0;
                                    void * t137 = gm_l11;
                                    void * t138 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t140 = gm_l5;
                                    uint64_t r141; bool o142 = __builtin_add_overflow(t140, ((uint64_t)1ULL), &r141);
                                    if (o142) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 57, 56);
                                    uint64_t t143 = r141;
                                    if ((uintptr_t)t143 >= (uintptr_t)(t139)) gm_trap_index((uintptr_t)t143, t139, gm_srca7ftmqbpnt8o, 57, 50);
                                    void * t144 = (void *)(((uint8_t *)t138) + (uintptr_t)t143 * 224);
                                    gm_b0_1 t145 = gm_f_lc_hoisted_39nhpob_sso7d0d((void *)NULL, cx, NULL, t136, t137, t144);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                            }
gm_lb12:;
                            uint64_t t146 = gm_l5;
                            uint64_t r147; bool o148 = __builtin_add_overflow(t146, ((uint64_t)2ULL), &r147);
                            if (o148) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 58, 17);
                            uint64_t t149 = r147;
                            gm_l5 = t149;
                            goto gm_lb3;
                        }
gm_lb5:;
                    }
gm_lb4:;
                }
                void * t150 = gm_l0;
                void * t151 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t153 = gm_l5;
                if ((uintptr_t)t153 >= (uintptr_t)(t152)) gm_trap_index((uintptr_t)t153, t152, gm_srca7ftmqbpnt8o, 62, 24);
                void * t154 = (void *)(((uint8_t *)t151) + (uintptr_t)t153 * 224);
                gm_f_lc_inst_elpbeun_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t150, t154);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t155 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                if (t155) {
                } else {
                    gm_t08olq97rscn3 t156 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l18) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t156);
                    goto gm_fdone;
                }
                {
                    {
                        uint8_t t157 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
                        if (!t157) {
                            goto gm_lb15;
                        }
                        void * t158 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        gm_l12 = t158;
                        void * t159 = gm_l0;
                        void * t160 = gm_l12;
                        void * t161 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t163 = gm_l5;
                        if ((uintptr_t)t163 >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)t163, t162, gm_srca7ftmqbpnt8o, 63, 42);
                        void * t164 = (void *)(((uint8_t *)t161) + (uintptr_t)t163 * 224);
                        gm_b0_1 t165 = gm_f_lc_hoisted_39nhpob_sso7d0d((void *)NULL, cx, NULL, t159, t160, t164);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t166 = gm_l5;
                uint64_t r167; bool o168 = __builtin_add_overflow(t166, ((uint64_t)1ULL), &r167);
                if (o168) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 64, 9);
                uint64_t t169 = r167;
                gm_l5 = t169;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_return_built_3bk3pas(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_return_built_3bk3pas F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* dest */
    void * gm_l2; /* fg */
    gm_b16_8 gm_l3; /* is_err */
    GM_STACK_CHECK(&F, 374u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    gm_l2 = t6;
    gm_b16_8 t7 = gm_l1;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_svg1jvtfj7fgp));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(5));
    uint8_t t9 = (!gm_eq0iqiubfm7e(((uint8_t *)&t7), ((uint8_t *)&t8)));
    if (t9) {
        void * t10 = gm_l2;
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_scaaj480d4i26));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(8));
        gm_tf5srh4mp4b3i t12;
        memset(&t12, 0, sizeof t12);
        gm_b0_1 t13 = gm_f_jump_pvnkvme((void *)NULL, cx, NULL, t10, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sicgmpca63jln));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(1));
    gm_l3 = t14;
    void * t15 = gm_l2;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    void * t17 = (void *)(((uint8_t *)t16) + 8);
    void * t18 = gm_l2;
    void * t19 = GM_LD(void *, (((uint8_t *)t18) + 120));
    gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t19) + 64));
    gm_f_kind_ghvav22((void *)&gm_l5, t17, GM_CONV(gm_csguankko4lmhd, t20));
    {
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)14ULL));
            if (!t22) {
                goto gm_lb2;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 387, 8);
    }
gm_lb1:;
    uint8_t t23 = gm_l4;
    if (t23) {
        void * t24 = gm_l2;
        void * t25 = gm_l2;
        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 120));
        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t26) + 64));
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s6jl7m58qn5mg));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(19));
        gm_b16_8 t29 = gm_f_res_is_err_11p8qlp((void *)NULL, cx, NULL, t24, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t29;
    }
    void * t30 = gm_l2;
    gm_b16_8 t31;
    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_sb8kl54a499bf));
    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(6));
    gm_b16_8 t32;
    GM_ST(void *, (uint8_t *)&t32, (void *)(gm_sicgmpca63jln));
    GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(1));
    gm_b16_8 t33 = gm_l3;
    gm_t9qkh0rsooc8d t34;
    GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
    gm_b0_1 t35 = gm_f_start_exit_m57dnn5((void *)NULL, cx, NULL, t30, t34, t31, t32, t33);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_return_built_3bk3pas_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_return_built_3bk3pas F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* dest */
    void * gm_l2; /* fg */
    gm_b16_8 gm_l3; /* is_err */
    GM_STACK_CHECK(&F, 374u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    gm_l2 = t6;
    gm_b16_8 t7 = gm_l1;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_svg1jvtfj7fgp));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(5));
    uint8_t t9 = (!gm_eq0iqiubfm7e(((uint8_t *)&t7), ((uint8_t *)&t8)));
    if (t9) {
        void * t10 = gm_l2;
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_scaaj480d4i26));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(8));
        gm_tf5srh4mp4b3i t12;
        memset(&t12, 0, sizeof t12);
        gm_b0_1 t13 = gm_f_jump_pvnkvme_sso7d0d((void *)NULL, cx, NULL, t10, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sicgmpca63jln));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(1));
    gm_l3 = t14;
    void * t15 = gm_l2;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    void * t17 = (void *)(((uint8_t *)t16) + 8);
    void * t18 = gm_l2;
    void * t19 = GM_LD(void *, (((uint8_t *)t18) + 120));
    gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t19) + 64));
    gm_f_kind_ghvav22((void *)&gm_l5, t17, GM_CONV(gm_csguankko4lmhd, t20));
    {
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)14ULL));
            if (!t22) {
                goto gm_lb2;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 387, 8);
    }
gm_lb1:;
    uint8_t t23 = gm_l4;
    if (t23) {
        void * t24 = gm_l2;
        void * t25 = gm_l2;
        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 120));
        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t26) + 64));
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s6jl7m58qn5mg));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(19));
        gm_b16_8 t29 = gm_f_res_is_err_11p8qlp_sso7d0d((void *)NULL, cx, NULL, t24, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t29;
    }
    void * t30 = gm_l2;
    gm_b16_8 t31;
    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_sb8kl54a499bf));
    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(6));
    gm_b16_8 t32;
    GM_ST(void *, (uint8_t *)&t32, (void *)(gm_sicgmpca63jln));
    GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(1));
    gm_b16_8 t33 = gm_l3;
    gm_t9qkh0rsooc8d t34;
    GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
    gm_b0_1 t35 = gm_f_start_exit_m57dnn5_sso7d0d((void *)NULL, cx, NULL, t30, t34, t31, t32, t33);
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
__attribute__((aligned(4))) void gm_f_lc_runs_g2k9g6b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_lc_runs_g2k9g6b F;
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* mark */
    uint64_t gm_l3; /* n */
    int32_t gm_l4; /* blobs */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l8; /* d */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    uint32_t gm_l13; /* d */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_b16_8 gm_l17; /* live */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* k */
    uint32_t gm_l21; /* d */
    uint64_t gm_l22; /* u */
    void * gm_l23; /* <tmp> */
    void * gm_l24; /* <tmp> */
    uint64_t gm_l25; /* start */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* k */
    uint64_t gm_l29; /* end */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint32_t gm_l33; /* t */
    void * gm_l34; /* fg */
    GM_STACK_CHECK(&F, 2096u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l36;
    gm_t9805qtonbsag gm_l37;
    gm_t9805qtonbsag gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    gm_th2lqbo77pvsc gm_l41;
    uint8_t gm_l42;
    uint8_t gm_l43;
    gm_tqgtd5gtgj65s gm_l44;
    {
        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l3 = t39;
        gm_l4 = ((int32_t)0LL);
        uint64_t t40 = gm_l3;
        uint8_t t41 = (t40 >= ((uint64_t)3ULL));
        if (t41) {
            gm_b16_8 t42 = gm_l1;
            gm_l5 = t42;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t44 = gm_l6;
                    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t46 = (t44 < t45);
                    if (!t46) {
                        goto gm_lb1;
                    }
                    {
                        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t49 = gm_l6;
                        {
                            {
                                memmove(((uint8_t *)&F.l7), (((uint8_t *)t47) + (uintptr_t)t49 * 224), 224);
                                {
                                    {
                                        void * t50 = (void *)((uint8_t *)&F.l7);
                                        gm_t9805qtonbsag t51 = gm_f_dst_of_c0rv8d0(t50);
                                        gm_l36 = t51;
                                        uint8_t t52 = (uint8_t)((((uint8_t *)&gm_l36))[4] != 0);
                                        if (!t52) {
                                            goto gm_lb7;
                                        }
                                        uint32_t t53 = GM_LD(uint32_t, ((uint8_t *)&gm_l36));
                                        gm_l8 = t53;
                                        void * t54 = F.l0;
                                        uint32_t t55 = gm_l8;
                                        uint8_t t56 = gm_f_is_blob_hvlonsk((void *)NULL, cx, NULL, t54, t55);
                                        if (gm_unw.kind) {
                                            goto gm_ll43;
                                        }
                                        if (!t56) {
                                            goto gm_lb7;
                                        }
                                        int32_t t57 = gm_l4;
                                        int32_t r58; bool o59 = __builtin_add_overflow(t57, ((int32_t)1LL), &r58);
                                        if (o59) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 209, 17);
                                        int32_t t60 = r58;
                                        gm_l4 = t60;
                                        int32_t t61 = gm_l4;
                                        uint8_t t62 = ((t61 == ((int32_t)2LL)));
                                        if (t62) {
                                            goto gm_lb1;
                                        }
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                }
gm_lb6:;
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 207, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t63 = gm_l6;
                    uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t64;
                }
            }
            goto gm_ls65;
gm_ll43:;
            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb1; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb3; }
            }
            goto gm_lad;
gm_ls65:;
gm_lb1:;
        }
        int32_t t66 = gm_l4;
        uint8_t t67 = (t66 < ((int32_t)2LL));
        if (t67) {
            void * t68 = F.l0;
            gm_b16_8 t69 = gm_l1;
            uint64_t t70 = gm_l3;
            gm_f_lc_range_t3h0ho4((void *)&(*(gm_tqgtd5gtgj65s *)gm_out), (void *)NULL, cx, NULL, t68, t69, ((uint64_t)0ULL), t70, ((void *)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
        void * t71 = F.l0;
        void * t72 = F.l0;
        uint32_t t73 = GM_LD(uint32_t, (((uint8_t *)t72) + 168));
        uint32_t r74; bool o75 = __builtin_add_overflow(t73, ((uint32_t)1ULL), &r74);
        if (o75) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 217, 5);
        uint32_t t76 = r74;
        GM_ST(uint32_t, (((uint8_t *)t71) + 168), t76);
        void * t77 = F.l0;
        uint32_t t78 = GM_LD(uint32_t, (((uint8_t *)t77) + 168));
        F.l9 = t78;
    }
    {
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t79 = gm_l3;
        gm_l10 = t79;
        {
            for (;;) {
                uint64_t t81 = gm_l11;
                uint64_t t82 = gm_l10;
                uint8_t t83 = (t81 < t82);
                if (!t83) {
                    goto gm_lb8;
                }
                {
                    {
                        {
                            uint64_t t84 = gm_l11;
                            gm_l12 = t84;
                            void * t85 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t87 = gm_l12;
                            void * t88 = (void *)(((uint8_t *)t85) + (uintptr_t)t87 * 224);
                            gm_t9805qtonbsag t89 = gm_f_dst_of_c0rv8d0(t88);
                            gm_l37 = t89;
                            uint8_t t90 = (uint8_t)((((uint8_t *)&gm_l37))[4] != 0);
                            if (t90) {
                                uint32_t t91 = GM_LD(uint32_t, ((uint8_t *)&gm_l37));
                                gm_l13 = t91;
                            } else {
                                goto gm_lb10;
                            }
                            void * t92 = F.l0;
                            void * t93 = GM_LD(void *, (((uint8_t *)t92) + 136));
                            uint64_t t94 = GM_LD(uint64_t, ((((uint8_t *)t92) + 136) + 8));
                            uint32_t t95 = gm_l13;
                            if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_srca7ftmqbpnt8o, 221, 9);
                            uint32_t t96 = F.l9;
                            GM_ST(uint32_t, (((uint8_t *)t93) + (uintptr_t)t95 * 4), t96);
                            void * t97 = F.l0;
                            void * t98 = GM_LD(void *, (((uint8_t *)t97) + 152));
                            uint64_t t99 = GM_LD(uint64_t, ((((uint8_t *)t97) + 152) + 8));
                            uint32_t t100 = gm_l13;
                            if ((uintptr_t)t100 >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)t100, t99, gm_srca7ftmqbpnt8o, 222, 9);
                            uint64_t t101 = gm_l12;
                            GM_ST(uint64_t, (((uint8_t *)t98) + (uintptr_t)t100 * 8), t101);
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 219, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t102 = gm_l11;
                uint64_t t103 = (uint64_t)((uint64_t)t102 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t103;
            }
        }
gm_lb8:;
        gm_l15 = ((uint64_t)0ULL);
        uint64_t t104 = gm_l3;
        gm_l14 = t104;
        {
            for (;;) {
                uint64_t t106 = gm_l15;
                uint64_t t107 = gm_l14;
                uint8_t t108 = (t106 < t107);
                if (!t108) {
                    goto gm_lb13;
                }
                {
                    {
                        {
                            uint64_t t109 = gm_l15;
                            F.l16 = t109;
                            void * t110 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t112 = F.l16;
                            uint64_t t113 = F.l16;
                            uint64_t r114; bool o115 = __builtin_add_overflow(t113, ((uint64_t)1ULL), &r114);
                            if (o115) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 225, 34);
                            uint64_t t116 = r114;
                            uint64_t t117 = (uintptr_t)t112;
                            uint64_t t118 = (uintptr_t)t116;
                            if (t117 > t118 || t118 > (uintptr_t)t111) gm_trap_slice(t117, t118, t111, gm_srca7ftmqbpnt8o, 225, 25);
                            uint64_t t119 = ((uintptr_t)t116) - (uintptr_t)t112;
                            gm_b16_8 t120;
                            GM_ST(void *, (uint8_t *)&t120, (void *)(((uint8_t *)t110 + (uintptr_t)t112 * 224)));
                            GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(t119));
                            gm_closure t121 = ((gm_closure){(void *)gm_f_fn_ha6egqe, (void *)&F.h, cx});
                            gm_b0_1 t122 = gm_f_visit_temp_uses_tpphtaq((void *)NULL, cx, NULL, t120, t121);
                            if (gm_unw.kind) {
                                goto gm_ll105;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 224, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t123 = gm_l15;
                uint64_t t124 = (uint64_t)((uint64_t)t123 + (uint64_t)((uint64_t)1ULL));
                gm_l15 = t124;
            }
        }
        goto gm_ls125;
gm_ll105:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb13; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb15; }
        }
        goto gm_lad;
gm_ls125:;
gm_lb13:;
    }
    {
        uint64_t t126 = gm_l3;
        uint64_t r127; bool o128 = __builtin_add_overflow(t126, ((uint64_t)1ULL), &r127);
        if (o128) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 229, 23);
        uint64_t t129 = r127;
        gm_b16_8 t130 = gm_f_make_fill_tk96ut9((void *)NULL, cx, NULL, t129, ((int64_t)0LL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kq7lhmpit04)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t130;
        gm_l19 = ((uint64_t)0ULL);
        uint64_t t131 = gm_l3;
        gm_l18 = t131;
        {
            for (;;) {
                uint64_t t133 = gm_l19;
                uint64_t t134 = gm_l18;
                uint8_t t135 = (t133 < t134);
                if (!t135) {
                    goto gm_lb18;
                }
                {
                    {
                        {
                            uint64_t t136 = gm_l19;
                            gm_l20 = t136;
                            void * t137 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t139 = gm_l20;
                            void * t140 = (void *)(((uint8_t *)t137) + (uintptr_t)t139 * 224);
                            gm_t9805qtonbsag t141 = gm_f_dst_of_c0rv8d0(t140);
                            gm_l38 = t141;
                            uint8_t t142 = (uint8_t)((((uint8_t *)&gm_l38))[4] != 0);
                            if (t142) {
                                uint32_t t143 = GM_LD(uint32_t, ((uint8_t *)&gm_l38));
                                gm_l21 = t143;
                            } else {
                                goto gm_lb20;
                            }
                            void * t144 = F.l0;
                            void * t145 = GM_LD(void *, (((uint8_t *)t144) + 152));
                            uint64_t t146 = GM_LD(uint64_t, ((((uint8_t *)t144) + 152) + 8));
                            uint32_t t147 = gm_l21;
                            if ((uintptr_t)t147 >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)t147, t146, gm_srca7ftmqbpnt8o, 232, 14);
                            uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)t145) + (uintptr_t)t147 * 8));
                            gm_l22 = t148;
                            uint64_t t149 = gm_l22;
                            uint64_t t150 = gm_l20;
                            uint8_t t151 = (t149 <= t150);
                            if (t151) {
                                goto gm_lb20;
                            }
                            void * t152 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint64_t t154 = gm_l20;
                            uint64_t r155; bool o156 = __builtin_add_overflow(t154, ((uint64_t)1ULL), &r155);
                            if (o156) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 234, 14);
                            uint64_t t157 = r155;
                            if ((uintptr_t)t157 >= (uintptr_t)(t153)) gm_trap_index((uintptr_t)t157, t153, gm_srca7ftmqbpnt8o, 234, 9);
                            void * t158 = (void *)(((uint8_t *)t152) + (uintptr_t)t157 * 8);
                            gm_l23 = t158;
                            void * t159 = gm_l23;
                            void * t160 = gm_l23;
                            int64_t t161 = GM_LD(int64_t, ((uint8_t *)t160));
                            int64_t r162; bool o163 = __builtin_add_overflow(t161, ((int64_t)1LL), &r162);
                            if (o163) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 234, 9);
                            int64_t t164 = r162;
                            GM_ST(int64_t, ((uint8_t *)t159), t164);
                            uint64_t t165 = gm_l22;
                            uint64_t r166; bool o167 = __builtin_add_overflow(t165, ((uint64_t)1ULL), &r166);
                            if (o167) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 235, 12);
                            uint64_t t168 = r166;
                            uint64_t t169 = gm_l3;
                            uint8_t t170 = (t168 <= t169);
                            if (t170) {
                                void * t171 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                uint64_t t173 = gm_l22;
                                uint64_t r174; bool o175 = __builtin_add_overflow(t173, ((uint64_t)1ULL), &r174);
                                if (o175) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 235, 30);
                                uint64_t t176 = r174;
                                if ((uintptr_t)t176 >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)t176, t172, gm_srca7ftmqbpnt8o, 235, 25);
                                void * t177 = (void *)(((uint8_t *)t171) + (uintptr_t)t176 * 8);
                                gm_l24 = t177;
                                void * t178 = gm_l24;
                                void * t179 = gm_l24;
                                int64_t t180 = GM_LD(int64_t, ((uint8_t *)t179));
                                int64_t r181; bool o182 = __builtin_sub_overflow(t180, ((int64_t)1LL), &r181);
                                if (o182) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 235, 25);
                                int64_t t183 = r181;
                                GM_ST(int64_t, ((uint8_t *)t178), t183);
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 230, 5);
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t184 = gm_l19;
                uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t185;
            }
        }
gm_lb18:;
    }
    {
        gm_b16_8 t186 = gm_l17;
        gm_f_finish_live_divt13u(t186);
        gm_l25 = ((uint64_t)0ULL);
        gm_l27 = ((uint64_t)0ULL);
        uint64_t t187 = gm_l3;
        gm_l26 = t187;
        {
            for (;;) {
                uint64_t t189 = gm_l27;
                uint64_t t190 = gm_l26;
                uint8_t t191 = (t189 < t190);
                if (!t191) {
                    goto gm_lb23;
                }
                {
                    {
                        {
                            uint64_t t192 = gm_l27;
                            gm_l28 = t192;
                            uint64_t t193 = gm_l28;
                            uint64_t r194; bool o195 = __builtin_add_overflow(t193, ((uint64_t)1ULL), &r194);
                            if (o195) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 240, 16);
                            uint64_t t196 = r194;
                            gm_l29 = t196;
                            {
                                {
                                    uint64_t t197 = gm_l29;
                                    uint64_t t198 = gm_l3;
                                    uint8_t t199 = (t197 < t198);
                                    if (!t199) {
                                        goto gm_lb29;
                                    }
                                    void * t200 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                    uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                    uint64_t t202 = gm_l29;
                                    if ((uintptr_t)t202 >= (uintptr_t)(t201)) gm_trap_index((uintptr_t)t202, t201, gm_srca7ftmqbpnt8o, 241, 25);
                                    int64_t t203 = GM_LD(int64_t, (((uint8_t *)t200) + (uintptr_t)t202 * 8));
                                    uint8_t t204 = (!(t203 == ((int64_t)0LL)));
                                    if (t204) {
                                        gm_l39 = ((uint8_t)1);
                                    } else {
                                        void * t205 = F.l0;
                                        void * t206 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                        uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                        uint64_t t208 = gm_l28;
                                        void * t209 = (void *)(((uint8_t *)t206) + (uintptr_t)t208 * 224);
                                        void * t210 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                        uint64_t t211 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                        uint64_t t212 = gm_l29;
                                        void * t213 = (void *)(((uint8_t *)t210) + (uintptr_t)t212 * 224);
                                        gm_f_lc_dest_1pd62sn((void *)&gm_l41, (void *)NULL, cx, NULL, t205, t209, t213);
                                        if (gm_unw.kind) {
                                            goto gm_ll188;
                                        }
                                        {
                                            {
                                                uint8_t t214 = (uint8_t)((((uint8_t *)&gm_l41))[16] != 0);
                                                if (t214) {
                                                    goto gm_lb31;
                                                }
                                                gm_l40 = ((uint8_t)0);
                                                goto gm_lb30;
                                            }
gm_lb31:;
                                            {
                                                gm_l40 = ((uint8_t)1);
                                                goto gm_lb30;
                                            }
gm_lb32:;
                                            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 241, 47);
                                        }
gm_lb30:;
                                        uint8_t t215 = gm_l40;
                                        gm_l39 = t215;
                                    }
                                    uint8_t t216 = gm_l39;
                                    if (!t216) {
                                        goto gm_lb29;
                                    }
                                    goto gm_lb25;
                                }
gm_lb29:;
                            }
gm_lb28:;
                            uint64_t t217 = gm_l25;
                            uint8_t t218 = ((t217 == ((uint64_t)0ULL)));
                            if (t218) {
                                uint64_t t219 = gm_l29;
                                uint64_t t220 = gm_l3;
                                uint8_t t221 = ((t219 == t220));
                                gm_l43 = t221;
                            } else {
                                gm_l43 = ((uint8_t)0);
                            }
                            uint8_t t222 = gm_l43;
                            if (t222) {
                                gm_l42 = ((uint8_t)1);
                            } else {
                                void * t223 = F.l0;
                                void * t224 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t226 = gm_l25;
                                uint64_t t227 = gm_l29;
                                uint64_t t228 = (uintptr_t)t226;
                                uint64_t t229 = (uintptr_t)t227;
                                if (t228 > t229 || t229 > (uintptr_t)t225) gm_trap_slice(t228, t229, t225, gm_srca7ftmqbpnt8o, 242, 59);
                                uint64_t t230 = ((uintptr_t)t227) - (uintptr_t)t226;
                                gm_b16_8 t231;
                                GM_ST(void *, (uint8_t *)&t231, (void *)(((uint8_t *)t224 + (uintptr_t)t226 * 224)));
                                GM_ST(uintptr_t, (uint8_t *)&t231 + 8, (uintptr_t)(t230));
                                uint8_t t232 = gm_f_holds_blobs_7f8u5e5((void *)NULL, cx, NULL, t223, t231);
                                if (gm_unw.kind) {
                                    goto gm_ll188;
                                }
                                uint8_t t233 = (uint8_t)!t232;
                                gm_l42 = t233;
                            }
                            uint8_t t234 = gm_l42;
                            if (t234) {
                                void * t235 = F.l0;
                                gm_b16_8 t236 = gm_l1;
                                uint64_t t237 = gm_l25;
                                uint64_t t238 = gm_l29;
                                gm_f_lc_range_t3h0ho4((void *)&gm_l44, (void *)NULL, cx, NULL, t235, t236, t237, t238, ((void *)0));
                                if (gm_unw.kind) {
                                    goto gm_ll188;
                                }
                                uint8_t t239 = (uint8_t)!((((uint8_t *)&gm_l44))[0] != 0);
                                if (t239) {
                                } else {
                                    gm_t08olq97rscn3 t240 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l44) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t240);
                                    goto gm_fdone;
                                }
                            } else {
                                {
                                    gm_trqfvmjtt4sij t241;
                                    gm_f_list_go2qg0b((void *)&t241, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_ll188;
                                    }
                                    F.l30 = t241;
                                }
                                void * t242 = (void *)((uint8_t *)&F.l30);
                                void * t243 = F.l0;
                                void * t244 = GM_LD(void *, (((uint8_t *)t243) + 64));
                                uint64_t t245 = GM_LD(uint64_t, ((((uint8_t *)t243) + 64) + 8));
                                uint64_t t246 = gm_l2;
                                void * t247 = F.l0;
                                uint64_t t248 = GM_LD(uint64_t, ((((uint8_t *)t247) + 64) + 8));
                                uint64_t t249 = (t246 < t248 ? t246 : t248);
                                uint64_t t250 = (uintptr_t)((uint64_t)0ULL);
                                uint64_t t251 = (uintptr_t)t249;
                                if (t250 > t251 || t251 > (uintptr_t)t245) gm_trap_slice(t250, t251, t245, gm_srca7ftmqbpnt8o, 248, 26);
                                uint64_t t252 = ((uintptr_t)t249) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t253;
                                GM_ST(void *, (uint8_t *)&t253, (void *)(((uint8_t *)t244 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                GM_ST(uintptr_t, (uint8_t *)&t253 + 8, (uintptr_t)(t252));
                                gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&t253));
                                gm_b0_1 t255 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t242, t254);
                                if (gm_unw.kind) {
                                    goto gm_ll188;
                                }
                                void * t256 = F.l0;
                                void * t257 = (void *)(((uint8_t *)t256) + 64);
                                gm_f_clear_4s443ju(t257);
                                gm_b16_8 t258 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                                gm_l31 = t258;
                                gm_l32 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t260 = gm_l32;
                                        uint64_t t261 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint8_t t262 = (t260 < t261);
                                        if (!t262) {
                                            goto gm_lb33;
                                        }
                                        {
                                            void * t263 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                            uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                            uint64_t t265 = gm_l32;
                                            {
                                                {
                                                    uint32_t t266 = GM_LD(uint32_t, (((uint8_t *)t263) + (uintptr_t)t265 * 4));
                                                    gm_l33 = t266;
                                                    void * t267 = F.l0;
                                                    uint32_t t268 = gm_l33;
                                                    gm_b0_1 t269 = gm_f_lc_compute_f5qgrj7((void *)NULL, cx, NULL, t267, t268);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll259;
                                                    }
                                                    goto gm_lb36;
                                                }
gm_lb37:;
                                                gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 250, 13);
                                            }
gm_lb36:;
                                        }
gm_lb35:;
                                        uint64_t t270 = gm_l32;
                                        uint64_t t271 = (uint64_t)((uint64_t)t270 + (uint64_t)((uint64_t)1ULL));
                                        gm_l32 = t271;
                                    }
                                }
                                goto gm_ls272;
gm_ll259:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                if (gm_unw.kind == GM_BREAK) {
                                gm_unw.kind = GM_NONE; goto gm_lb33; }
                                if (gm_unw.kind == GM_CONTINUE) {
                                gm_unw.kind = GM_NONE; goto gm_lb35; }
                                }
                                goto gm_ll188;
gm_ls272:;
gm_lb33:;
                                void * t273 = F.l0;
                                void * t274 = GM_LD(void *, ((uint8_t *)t273));
                                gm_l34 = t274;
                                void * t275 = gm_l34;
                                gm_b16_8 t276;
                                GM_ST(void *, (uint8_t *)&t276, (void *)(gm_sh40na9qbga3l));
                                GM_ST(uintptr_t, (uint8_t *)&t276 + 8, (uintptr_t)(1));
                                gm_b0_1 t277 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t275, t276);
                                if (gm_unw.kind) {
                                    goto gm_ll188;
                                }
                                void * t278 = gm_l34;
                                void * t279 = gm_l34;
                                uint64_t t280 = GM_LD(uint64_t, (((uint8_t *)t279) + 168));
                                uint64_t r281; bool o282 = __builtin_add_overflow(t280, ((uint64_t)1ULL), &r281);
                                if (o282) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 253, 13);
                                uint64_t t283 = r281;
                                GM_ST(uint64_t, (((uint8_t *)t278) + 168), t283);
                                {
                                    void * t284 = F.l0;
                                    gm_b16_8 t285 = gm_l1;
                                    uint64_t t286 = gm_l25;
                                    uint64_t t287 = gm_l29;
                                    gm_f_lc_range_t3h0ho4((void *)&F.l35, (void *)NULL, cx, NULL, t284, t285, t286, t287, ((void *)0));
                                    if (gm_unw.kind) {
                                        goto gm_ll188;
                                    }
                                }
                                void * t288 = F.l0;
                                void * t289 = (void *)(((uint8_t *)t288) + 64);
                                gm_f_clear_4s443ju(t289);
                                void * t290 = gm_l34;
                                void * t291 = gm_l34;
                                uint64_t t292 = GM_LD(uint64_t, (((uint8_t *)t291) + 168));
                                uint64_t x295 = t292;
                                uint64_t r293 = (uint64_t)(x295 - ((uint64_t)1ULL)); bool o294 = r293 > x295;
                                if (o294) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 256, 13);
                                uint64_t t296 = r293;
                                GM_ST(uint64_t, (((uint8_t *)t290) + 168), t296);
                                void * t297 = gm_l34;
                                gm_b16_8 t298;
                                GM_ST(void *, (uint8_t *)&t298, (void *)(gm_s2cuflhqkkuaq));
                                GM_ST(uintptr_t, (uint8_t *)&t298 + 8, (uintptr_t)(1));
                                gm_b0_1 t299 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t297, t298);
                                if (gm_unw.kind) {
                                    goto gm_ll188;
                                }
                                uint8_t t300 = (uint8_t)!((((uint8_t *)&F.l35))[0] != 0);
                                if (t300) {
                                } else {
                                    gm_t08olq97rscn3 t301 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l35) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t301);
                                    goto gm_fdone;
                                }
                            }
                            uint64_t t302 = gm_l29;
                            gm_l25 = t302;
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 239, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t303 = gm_l27;
                uint64_t t304 = (uint64_t)((uint64_t)t303 + (uint64_t)((uint64_t)1ULL));
                gm_l27 = t304;
            }
        }
        goto gm_ls305;
gm_ll188:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb25; }
        }
        goto gm_lad;
gm_ls305:;
gm_lb23:;
    }
    {
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_lc_runs_g2k9g6b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_lc_runs_g2k9g6b F;
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* mark */
    uint64_t gm_l3; /* n */
    int32_t gm_l4; /* blobs */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l8; /* d */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    uint32_t gm_l13; /* d */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_b16_8 gm_l17; /* live */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* k */
    uint32_t gm_l21; /* d */
    uint64_t gm_l22; /* u */
    void * gm_l23; /* <tmp> */
    void * gm_l24; /* <tmp> */
    uint64_t gm_l25; /* start */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* k */
    uint64_t gm_l29; /* end */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint32_t gm_l33; /* t */
    void * gm_l34; /* fg */
    GM_STACK_CHECK(&F, 2096u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l36;
    gm_t9805qtonbsag gm_l37;
    gm_t9805qtonbsag gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    gm_th2lqbo77pvsc gm_l41;
    uint8_t gm_l42;
    uint8_t gm_l43;
    gm_tqgtd5gtgj65s gm_l44;
    {
        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l3 = t39;
        gm_l4 = ((int32_t)0LL);
        uint64_t t40 = gm_l3;
        uint8_t t41 = (t40 >= ((uint64_t)3ULL));
        if (t41) {
            gm_b16_8 t42 = gm_l1;
            gm_l5 = t42;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t44 = gm_l6;
                    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t46 = (t44 < t45);
                    if (!t46) {
                        goto gm_lb1;
                    }
                    {
                        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t49 = gm_l6;
                        {
                            {
                                memmove(((uint8_t *)&F.l7), (((uint8_t *)t47) + (uintptr_t)t49 * 224), 224);
                                {
                                    {
                                        void * t50 = (void *)((uint8_t *)&F.l7);
                                        gm_t9805qtonbsag t51 = gm_f_dst_of_c0rv8d0(t50);
                                        gm_l36 = t51;
                                        uint8_t t52 = (uint8_t)((((uint8_t *)&gm_l36))[4] != 0);
                                        if (!t52) {
                                            goto gm_lb7;
                                        }
                                        uint32_t t53 = GM_LD(uint32_t, ((uint8_t *)&gm_l36));
                                        gm_l8 = t53;
                                        void * t54 = F.l0;
                                        uint32_t t55 = gm_l8;
                                        uint8_t t56 = gm_f_is_blob_hvlonsk_sso7d0d((void *)NULL, cx, NULL, t54, t55);
                                        if (gm_unw.kind) {
                                            goto gm_ll43;
                                        }
                                        if (!t56) {
                                            goto gm_lb7;
                                        }
                                        int32_t t57 = gm_l4;
                                        int32_t r58; bool o59 = __builtin_add_overflow(t57, ((int32_t)1LL), &r58);
                                        if (o59) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 209, 17);
                                        int32_t t60 = r58;
                                        gm_l4 = t60;
                                        int32_t t61 = gm_l4;
                                        uint8_t t62 = ((t61 == ((int32_t)2LL)));
                                        if (t62) {
                                            goto gm_lb1;
                                        }
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                }
gm_lb6:;
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 207, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t63 = gm_l6;
                    uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t64;
                }
            }
            goto gm_ls65;
gm_ll43:;
            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb1; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb3; }
            }
            goto gm_lad;
gm_ls65:;
gm_lb1:;
        }
        int32_t t66 = gm_l4;
        uint8_t t67 = (t66 < ((int32_t)2LL));
        if (t67) {
            void * t68 = F.l0;
            gm_b16_8 t69 = gm_l1;
            uint64_t t70 = gm_l3;
            gm_f_lc_range_t3h0ho4_sso7d0d((void *)&(*(gm_tqgtd5gtgj65s *)gm_out), (void *)NULL, cx, NULL, t68, t69, ((uint64_t)0ULL), t70, ((void *)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
        void * t71 = F.l0;
        void * t72 = F.l0;
        uint32_t t73 = GM_LD(uint32_t, (((uint8_t *)t72) + 168));
        uint32_t r74; bool o75 = __builtin_add_overflow(t73, ((uint32_t)1ULL), &r74);
        if (o75) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 217, 5);
        uint32_t t76 = r74;
        GM_ST(uint32_t, (((uint8_t *)t71) + 168), t76);
        void * t77 = F.l0;
        uint32_t t78 = GM_LD(uint32_t, (((uint8_t *)t77) + 168));
        F.l9 = t78;
    }
    {
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t79 = gm_l3;
        gm_l10 = t79;
        {
            for (;;) {
                uint64_t t81 = gm_l11;
                uint64_t t82 = gm_l10;
                uint8_t t83 = (t81 < t82);
                if (!t83) {
                    goto gm_lb8;
                }
                {
                    {
                        {
                            uint64_t t84 = gm_l11;
                            gm_l12 = t84;
                            void * t85 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t87 = gm_l12;
                            void * t88 = (void *)(((uint8_t *)t85) + (uintptr_t)t87 * 224);
                            gm_t9805qtonbsag t89 = gm_f_dst_of_c0rv8d0(t88);
                            gm_l37 = t89;
                            uint8_t t90 = (uint8_t)((((uint8_t *)&gm_l37))[4] != 0);
                            if (t90) {
                                uint32_t t91 = GM_LD(uint32_t, ((uint8_t *)&gm_l37));
                                gm_l13 = t91;
                            } else {
                                goto gm_lb10;
                            }
                            void * t92 = F.l0;
                            void * t93 = GM_LD(void *, (((uint8_t *)t92) + 136));
                            uint64_t t94 = GM_LD(uint64_t, ((((uint8_t *)t92) + 136) + 8));
                            uint32_t t95 = gm_l13;
                            if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_srca7ftmqbpnt8o, 221, 9);
                            uint32_t t96 = F.l9;
                            GM_ST(uint32_t, (((uint8_t *)t93) + (uintptr_t)t95 * 4), t96);
                            void * t97 = F.l0;
                            void * t98 = GM_LD(void *, (((uint8_t *)t97) + 152));
                            uint64_t t99 = GM_LD(uint64_t, ((((uint8_t *)t97) + 152) + 8));
                            uint32_t t100 = gm_l13;
                            if ((uintptr_t)t100 >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)t100, t99, gm_srca7ftmqbpnt8o, 222, 9);
                            uint64_t t101 = gm_l12;
                            GM_ST(uint64_t, (((uint8_t *)t98) + (uintptr_t)t100 * 8), t101);
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 219, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t102 = gm_l11;
                uint64_t t103 = (uint64_t)((uint64_t)t102 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t103;
            }
        }
gm_lb8:;
        gm_l15 = ((uint64_t)0ULL);
        uint64_t t104 = gm_l3;
        gm_l14 = t104;
        {
            for (;;) {
                uint64_t t106 = gm_l15;
                uint64_t t107 = gm_l14;
                uint8_t t108 = (t106 < t107);
                if (!t108) {
                    goto gm_lb13;
                }
                {
                    {
                        {
                            uint64_t t109 = gm_l15;
                            F.l16 = t109;
                            void * t110 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t112 = F.l16;
                            uint64_t t113 = F.l16;
                            uint64_t r114; bool o115 = __builtin_add_overflow(t113, ((uint64_t)1ULL), &r114);
                            if (o115) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 225, 34);
                            uint64_t t116 = r114;
                            uint64_t t117 = (uintptr_t)t112;
                            uint64_t t118 = (uintptr_t)t116;
                            if (t117 > t118 || t118 > (uintptr_t)t111) gm_trap_slice(t117, t118, t111, gm_srca7ftmqbpnt8o, 225, 25);
                            uint64_t t119 = ((uintptr_t)t116) - (uintptr_t)t112;
                            gm_b16_8 t120;
                            GM_ST(void *, (uint8_t *)&t120, (void *)(((uint8_t *)t110 + (uintptr_t)t112 * 224)));
                            GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(t119));
                            gm_closure t121 = ((gm_closure){(void *)gm_f_fn_ha6egqe, (void *)&F.h, cx});
                            gm_b0_1 t122 = gm_f_visit_temp_uses_tpphtaq_sso7d0d((void *)NULL, cx, NULL, t120, t121);
                            if (gm_unw.kind) {
                                goto gm_ll105;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 224, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t123 = gm_l15;
                uint64_t t124 = (uint64_t)((uint64_t)t123 + (uint64_t)((uint64_t)1ULL));
                gm_l15 = t124;
            }
        }
        goto gm_ls125;
gm_ll105:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb13; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb15; }
        }
        goto gm_lad;
gm_ls125:;
gm_lb13:;
    }
    {
        uint64_t t126 = gm_l3;
        uint64_t r127; bool o128 = __builtin_add_overflow(t126, ((uint64_t)1ULL), &r127);
        if (o128) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 229, 23);
        uint64_t t129 = r127;
        gm_b16_8 t130 = gm_f_make_fill_tk96ut9_sso7d0d((void *)NULL, cx, NULL, t129, ((int64_t)0LL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kq7lhmpit04)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t130;
        gm_l19 = ((uint64_t)0ULL);
        uint64_t t131 = gm_l3;
        gm_l18 = t131;
        {
            for (;;) {
                uint64_t t133 = gm_l19;
                uint64_t t134 = gm_l18;
                uint8_t t135 = (t133 < t134);
                if (!t135) {
                    goto gm_lb18;
                }
                {
                    {
                        {
                            uint64_t t136 = gm_l19;
                            gm_l20 = t136;
                            void * t137 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t139 = gm_l20;
                            void * t140 = (void *)(((uint8_t *)t137) + (uintptr_t)t139 * 224);
                            gm_t9805qtonbsag t141 = gm_f_dst_of_c0rv8d0(t140);
                            gm_l38 = t141;
                            uint8_t t142 = (uint8_t)((((uint8_t *)&gm_l38))[4] != 0);
                            if (t142) {
                                uint32_t t143 = GM_LD(uint32_t, ((uint8_t *)&gm_l38));
                                gm_l21 = t143;
                            } else {
                                goto gm_lb20;
                            }
                            void * t144 = F.l0;
                            void * t145 = GM_LD(void *, (((uint8_t *)t144) + 152));
                            uint64_t t146 = GM_LD(uint64_t, ((((uint8_t *)t144) + 152) + 8));
                            uint32_t t147 = gm_l21;
                            if ((uintptr_t)t147 >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)t147, t146, gm_srca7ftmqbpnt8o, 232, 14);
                            uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)t145) + (uintptr_t)t147 * 8));
                            gm_l22 = t148;
                            uint64_t t149 = gm_l22;
                            uint64_t t150 = gm_l20;
                            uint8_t t151 = (t149 <= t150);
                            if (t151) {
                                goto gm_lb20;
                            }
                            void * t152 = GM_LD(void *, ((uint8_t *)&gm_l17));
                            uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint64_t t154 = gm_l20;
                            uint64_t r155; bool o156 = __builtin_add_overflow(t154, ((uint64_t)1ULL), &r155);
                            if (o156) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 234, 14);
                            uint64_t t157 = r155;
                            if ((uintptr_t)t157 >= (uintptr_t)(t153)) gm_trap_index((uintptr_t)t157, t153, gm_srca7ftmqbpnt8o, 234, 9);
                            void * t158 = (void *)(((uint8_t *)t152) + (uintptr_t)t157 * 8);
                            gm_l23 = t158;
                            void * t159 = gm_l23;
                            void * t160 = gm_l23;
                            int64_t t161 = GM_LD(int64_t, ((uint8_t *)t160));
                            int64_t r162; bool o163 = __builtin_add_overflow(t161, ((int64_t)1LL), &r162);
                            if (o163) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 234, 9);
                            int64_t t164 = r162;
                            GM_ST(int64_t, ((uint8_t *)t159), t164);
                            uint64_t t165 = gm_l22;
                            uint64_t r166; bool o167 = __builtin_add_overflow(t165, ((uint64_t)1ULL), &r166);
                            if (o167) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 235, 12);
                            uint64_t t168 = r166;
                            uint64_t t169 = gm_l3;
                            uint8_t t170 = (t168 <= t169);
                            if (t170) {
                                void * t171 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                uint64_t t173 = gm_l22;
                                uint64_t r174; bool o175 = __builtin_add_overflow(t173, ((uint64_t)1ULL), &r174);
                                if (o175) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 235, 30);
                                uint64_t t176 = r174;
                                if ((uintptr_t)t176 >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)t176, t172, gm_srca7ftmqbpnt8o, 235, 25);
                                void * t177 = (void *)(((uint8_t *)t171) + (uintptr_t)t176 * 8);
                                gm_l24 = t177;
                                void * t178 = gm_l24;
                                void * t179 = gm_l24;
                                int64_t t180 = GM_LD(int64_t, ((uint8_t *)t179));
                                int64_t r181; bool o182 = __builtin_sub_overflow(t180, ((int64_t)1LL), &r181);
                                if (o182) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 235, 25);
                                int64_t t183 = r181;
                                GM_ST(int64_t, ((uint8_t *)t178), t183);
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 230, 5);
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t184 = gm_l19;
                uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t185;
            }
        }
gm_lb18:;
    }
    {
        gm_b16_8 t186 = gm_l17;
        gm_f_finish_live_divt13u(t186);
        gm_l25 = ((uint64_t)0ULL);
        gm_l27 = ((uint64_t)0ULL);
        uint64_t t187 = gm_l3;
        gm_l26 = t187;
        {
            for (;;) {
                uint64_t t189 = gm_l27;
                uint64_t t190 = gm_l26;
                uint8_t t191 = (t189 < t190);
                if (!t191) {
                    goto gm_lb23;
                }
                {
                    {
                        {
                            uint64_t t192 = gm_l27;
                            gm_l28 = t192;
                            uint64_t t193 = gm_l28;
                            uint64_t r194; bool o195 = __builtin_add_overflow(t193, ((uint64_t)1ULL), &r194);
                            if (o195) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 240, 16);
                            uint64_t t196 = r194;
                            gm_l29 = t196;
                            {
                                {
                                    uint64_t t197 = gm_l29;
                                    uint64_t t198 = gm_l3;
                                    uint8_t t199 = (t197 < t198);
                                    if (!t199) {
                                        goto gm_lb29;
                                    }
                                    void * t200 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                    uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                    uint64_t t202 = gm_l29;
                                    if ((uintptr_t)t202 >= (uintptr_t)(t201)) gm_trap_index((uintptr_t)t202, t201, gm_srca7ftmqbpnt8o, 241, 25);
                                    int64_t t203 = GM_LD(int64_t, (((uint8_t *)t200) + (uintptr_t)t202 * 8));
                                    uint8_t t204 = (!(t203 == ((int64_t)0LL)));
                                    if (t204) {
                                        gm_l39 = ((uint8_t)1);
                                    } else {
                                        void * t205 = F.l0;
                                        void * t206 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                        uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                        uint64_t t208 = gm_l28;
                                        void * t209 = (void *)(((uint8_t *)t206) + (uintptr_t)t208 * 224);
                                        void * t210 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                        uint64_t t211 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                        uint64_t t212 = gm_l29;
                                        void * t213 = (void *)(((uint8_t *)t210) + (uintptr_t)t212 * 224);
                                        gm_f_lc_dest_1pd62sn_sso7d0d((void *)&gm_l41, (void *)NULL, cx, NULL, t205, t209, t213);
                                        if (gm_unw.kind) {
                                            goto gm_ll188;
                                        }
                                        {
                                            {
                                                uint8_t t214 = (uint8_t)((((uint8_t *)&gm_l41))[16] != 0);
                                                if (t214) {
                                                    goto gm_lb31;
                                                }
                                                gm_l40 = ((uint8_t)0);
                                                goto gm_lb30;
                                            }
gm_lb31:;
                                            {
                                                gm_l40 = ((uint8_t)1);
                                                goto gm_lb30;
                                            }
gm_lb32:;
                                            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 241, 47);
                                        }
gm_lb30:;
                                        uint8_t t215 = gm_l40;
                                        gm_l39 = t215;
                                    }
                                    uint8_t t216 = gm_l39;
                                    if (!t216) {
                                        goto gm_lb29;
                                    }
                                    goto gm_lb25;
                                }
gm_lb29:;
                            }
gm_lb28:;
                            uint64_t t217 = gm_l25;
                            uint8_t t218 = ((t217 == ((uint64_t)0ULL)));
                            if (t218) {
                                uint64_t t219 = gm_l29;
                                uint64_t t220 = gm_l3;
                                uint8_t t221 = ((t219 == t220));
                                gm_l43 = t221;
                            } else {
                                gm_l43 = ((uint8_t)0);
                            }
                            uint8_t t222 = gm_l43;
                            if (t222) {
                                gm_l42 = ((uint8_t)1);
                            } else {
                                void * t223 = F.l0;
                                void * t224 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t226 = gm_l25;
                                uint64_t t227 = gm_l29;
                                uint64_t t228 = (uintptr_t)t226;
                                uint64_t t229 = (uintptr_t)t227;
                                if (t228 > t229 || t229 > (uintptr_t)t225) gm_trap_slice(t228, t229, t225, gm_srca7ftmqbpnt8o, 242, 59);
                                uint64_t t230 = ((uintptr_t)t227) - (uintptr_t)t226;
                                gm_b16_8 t231;
                                GM_ST(void *, (uint8_t *)&t231, (void *)(((uint8_t *)t224 + (uintptr_t)t226 * 224)));
                                GM_ST(uintptr_t, (uint8_t *)&t231 + 8, (uintptr_t)(t230));
                                uint8_t t232 = gm_f_holds_blobs_7f8u5e5_sso7d0d((void *)NULL, cx, NULL, t223, t231);
                                if (gm_unw.kind) {
                                    goto gm_ll188;
                                }
                                uint8_t t233 = (uint8_t)!t232;
                                gm_l42 = t233;
                            }
                            uint8_t t234 = gm_l42;
                            if (t234) {
                                void * t235 = F.l0;
                                gm_b16_8 t236 = gm_l1;
                                uint64_t t237 = gm_l25;
                                uint64_t t238 = gm_l29;
                                gm_f_lc_range_t3h0ho4_sso7d0d((void *)&gm_l44, (void *)NULL, cx, NULL, t235, t236, t237, t238, ((void *)0));
                                if (gm_unw.kind) {
                                    goto gm_ll188;
                                }
                                uint8_t t239 = (uint8_t)!((((uint8_t *)&gm_l44))[0] != 0);
                                if (t239) {
                                } else {
                                    gm_t08olq97rscn3 t240 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l44) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t240);
                                    goto gm_fdone;
                                }
                            } else {
                                {
                                    gm_trqfvmjtt4sij t241;
                                    gm_f_list_go2qg0b_sso7d0d((void *)&t241, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_ll188;
                                    }
                                    F.l30 = t241;
                                }
                                void * t242 = (void *)((uint8_t *)&F.l30);
                                void * t243 = F.l0;
                                void * t244 = GM_LD(void *, (((uint8_t *)t243) + 64));
                                uint64_t t245 = GM_LD(uint64_t, ((((uint8_t *)t243) + 64) + 8));
                                uint64_t t246 = gm_l2;
                                void * t247 = F.l0;
                                uint64_t t248 = GM_LD(uint64_t, ((((uint8_t *)t247) + 64) + 8));
                                uint64_t t249 = (t246 < t248 ? t246 : t248);
                                uint64_t t250 = (uintptr_t)((uint64_t)0ULL);
                                uint64_t t251 = (uintptr_t)t249;
                                if (t250 > t251 || t251 > (uintptr_t)t245) gm_trap_slice(t250, t251, t245, gm_srca7ftmqbpnt8o, 248, 26);
                                uint64_t t252 = ((uintptr_t)t249) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t253;
                                GM_ST(void *, (uint8_t *)&t253, (void *)(((uint8_t *)t244 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                GM_ST(uintptr_t, (uint8_t *)&t253 + 8, (uintptr_t)(t252));
                                gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&t253));
                                gm_b0_1 t255 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t242, t254);
                                if (gm_unw.kind) {
                                    goto gm_ll188;
                                }
                                void * t256 = F.l0;
                                void * t257 = (void *)(((uint8_t *)t256) + 64);
                                gm_f_clear_4s443ju(t257);
                                gm_b16_8 t258 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                                gm_l31 = t258;
                                gm_l32 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t260 = gm_l32;
                                        uint64_t t261 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint8_t t262 = (t260 < t261);
                                        if (!t262) {
                                            goto gm_lb33;
                                        }
                                        {
                                            void * t263 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                            uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                            uint64_t t265 = gm_l32;
                                            {
                                                {
                                                    uint32_t t266 = GM_LD(uint32_t, (((uint8_t *)t263) + (uintptr_t)t265 * 4));
                                                    gm_l33 = t266;
                                                    void * t267 = F.l0;
                                                    uint32_t t268 = gm_l33;
                                                    gm_b0_1 t269 = gm_f_lc_compute_f5qgrj7_sso7d0d((void *)NULL, cx, NULL, t267, t268);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll259;
                                                    }
                                                    goto gm_lb36;
                                                }
gm_lb37:;
                                                gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 250, 13);
                                            }
gm_lb36:;
                                        }
gm_lb35:;
                                        uint64_t t270 = gm_l32;
                                        uint64_t t271 = (uint64_t)((uint64_t)t270 + (uint64_t)((uint64_t)1ULL));
                                        gm_l32 = t271;
                                    }
                                }
                                goto gm_ls272;
gm_ll259:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                if (gm_unw.kind == GM_BREAK) {
                                gm_unw.kind = GM_NONE; goto gm_lb33; }
                                if (gm_unw.kind == GM_CONTINUE) {
                                gm_unw.kind = GM_NONE; goto gm_lb35; }
                                }
                                goto gm_ll188;
gm_ls272:;
gm_lb33:;
                                void * t273 = F.l0;
                                void * t274 = GM_LD(void *, ((uint8_t *)t273));
                                gm_l34 = t274;
                                void * t275 = gm_l34;
                                gm_b16_8 t276;
                                GM_ST(void *, (uint8_t *)&t276, (void *)(gm_sh40na9qbga3l));
                                GM_ST(uintptr_t, (uint8_t *)&t276 + 8, (uintptr_t)(1));
                                gm_b0_1 t277 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t275, t276);
                                if (gm_unw.kind) {
                                    goto gm_ll188;
                                }
                                void * t278 = gm_l34;
                                void * t279 = gm_l34;
                                uint64_t t280 = GM_LD(uint64_t, (((uint8_t *)t279) + 168));
                                uint64_t r281; bool o282 = __builtin_add_overflow(t280, ((uint64_t)1ULL), &r281);
                                if (o282) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 253, 13);
                                uint64_t t283 = r281;
                                GM_ST(uint64_t, (((uint8_t *)t278) + 168), t283);
                                {
                                    void * t284 = F.l0;
                                    gm_b16_8 t285 = gm_l1;
                                    uint64_t t286 = gm_l25;
                                    uint64_t t287 = gm_l29;
                                    gm_f_lc_range_t3h0ho4_sso7d0d((void *)&F.l35, (void *)NULL, cx, NULL, t284, t285, t286, t287, ((void *)0));
                                    if (gm_unw.kind) {
                                        goto gm_ll188;
                                    }
                                }
                                void * t288 = F.l0;
                                void * t289 = (void *)(((uint8_t *)t288) + 64);
                                gm_f_clear_4s443ju(t289);
                                void * t290 = gm_l34;
                                void * t291 = gm_l34;
                                uint64_t t292 = GM_LD(uint64_t, (((uint8_t *)t291) + 168));
                                uint64_t x295 = t292;
                                uint64_t r293 = (uint64_t)(x295 - ((uint64_t)1ULL)); bool o294 = r293 > x295;
                                if (o294) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 256, 13);
                                uint64_t t296 = r293;
                                GM_ST(uint64_t, (((uint8_t *)t290) + 168), t296);
                                void * t297 = gm_l34;
                                gm_b16_8 t298;
                                GM_ST(void *, (uint8_t *)&t298, (void *)(gm_s2cuflhqkkuaq));
                                GM_ST(uintptr_t, (uint8_t *)&t298 + 8, (uintptr_t)(1));
                                gm_b0_1 t299 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t297, t298);
                                if (gm_unw.kind) {
                                    goto gm_ll188;
                                }
                                uint8_t t300 = (uint8_t)!((((uint8_t *)&F.l35))[0] != 0);
                                if (t300) {
                                } else {
                                    gm_t08olq97rscn3 t301 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l35) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t301);
                                    goto gm_fdone;
                                }
                            }
                            uint64_t t302 = gm_l29;
                            gm_l25 = t302;
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 239, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t303 = gm_l27;
                uint64_t t304 = (uint64_t)((uint64_t)t303 + (uint64_t)((uint64_t)1ULL));
                gm_l27 = t304;
            }
        }
        goto gm_ls305;
gm_ll188:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb25; }
        }
        goto gm_lad;
gm_ls305:;
gm_lb23:;
    }
    {
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_lc_segment_vaehsn2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3, void * a4, gm_b16_8 a5, uint8_t a6, uint32_t a7) {
    struct gm_fr_lc_segment_vaehsn2 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* a */
    uint64_t gm_l3; /* b */
    void * gm_l4; /* last */
    gm_b16_8 gm_l5; /* live */
    uint8_t gm_l6; /* split */
    uint32_t gm_l7; /* w */
    void * gm_l8; /* fg */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* j */
    uint32_t gm_l13; /* d */
    uint64_t gm_l14; /* u */
    gm_t88rcucg1b7uk gm_l15; /* t */
    gm_b16_8 gm_l16; /* v */
    GM_STACK_CHECK(&F, 1747u);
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
    gm_t9805qtonbsag gm_l18;
    gm_tf5srh4mp4b3i gm_l19;
    uint8_t gm_l20;
    {
        void * t14 = gm_l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        gm_l8 = t15;
        {
            {
                uint8_t t16 = gm_l6;
                if (!t16) {
                    goto gm_lb2;
                }
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t19 = gm_l2;
                if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srca7ftmqbpnt8o, 287, 18);
                int64_t t20 = GM_LD(int64_t, (((uint8_t *)t17) + (uintptr_t)t19 * 8));
                uint8_t t21 = ((t20 == ((int64_t)0LL)));
                if (!t21) {
                    goto gm_lb2;
                }
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t24 = gm_l3;
                if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srca7ftmqbpnt8o, 287, 35);
                int64_t t25 = GM_LD(int64_t, (((uint8_t *)t22) + (uintptr_t)t24 * 8));
                uint8_t t26 = ((t25 == ((int64_t)0LL)));
                if (!t26) {
                    goto gm_lb2;
                }
                uint32_t t27 = gm_l7;
                uint8_t t28 = (t27 >= ((uint32_t)60ULL));
                if (!t28) {
                    goto gm_lb2;
                }
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t31 = gm_l2;
                uint64_t t32 = gm_l3;
                uint64_t t33 = (uintptr_t)t31;
                uint64_t t34 = (uintptr_t)t32;
                if (t33 > t34 || t34 > (uintptr_t)t30) gm_trap_slice(t33, t34, t30, gm_srca7ftmqbpnt8o, 287, 94);
                uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                gm_b16_8 t36;
                GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)t31 * 224)));
                GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                uint8_t t37 = gm_f_reads_outer_temp_jo82l52((void *)NULL, cx, NULL, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t38 = (uint8_t)!t37;
                if (!t38) {
                    goto gm_lb2;
                }
                void * t39 = gm_l0;
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t42 = gm_l2;
                uint64_t t43 = gm_l3;
                uint64_t t44 = (uintptr_t)t42;
                uint64_t t45 = (uintptr_t)t43;
                if (t44 > t45 || t45 > (uintptr_t)t41) gm_trap_slice(t44, t45, t41, gm_srca7ftmqbpnt8o, 287, 133);
                uint64_t t46 = ((uintptr_t)t43) - (uintptr_t)t42;
                gm_b16_8 t47;
                GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t40 + (uintptr_t)t42 * 224)));
                GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
                uint8_t t48 = gm_f_has_rung_target_rimsbdq((void *)NULL, cx, NULL, t39, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t49 = (uint8_t)!t48;
                if (!t49) {
                    goto gm_lb2;
                }
                void * t50 = gm_l0;
                gm_b16_8 t51 = gm_l1;
                uint64_t t52 = gm_l2;
                uint64_t t53 = gm_l3;
                gm_f_lc_outline_j6r95ua((void *)&(*(gm_tqgtd5gtgj65s *)gm_out), (void *)NULL, cx, NULL, t50, t51, t52, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
gm_lb2:;
        }
gm_lb1:;
        gm_ti1pf1a08scv7 t54;
        gm_f_hash_map_tl7apid((void *)&t54, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t54;
        uint64_t t55 = gm_l2;
        gm_l11 = t55;
        uint64_t t56 = gm_l3;
        gm_l10 = t56;
        {
            {
                uint64_t t57 = gm_l11;
                uint64_t t58 = gm_l10;
                uint8_t t59 = (t57 < t58);
                if (!t59) {
                    goto gm_lb8;
                }
                uint64_t t60 = (uint64_t)((uint64_t)t58 - (uint64_t)((uint64_t)1ULL));
                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t62 = (t60 < t61);
                if (!t62) {
                    goto gm_lb8;
                }
                for (;;) {
                    uint64_t t63 = gm_l11;
                    uint64_t t64 = gm_l10;
                    uint8_t t65 = (t63 < t64);
                    if (!t65) {
                        goto gm_lb3;
                    }
                    {
                        {
                            {
                                uint64_t t66 = gm_l11;
                                gm_l12 = t66;
                                void * t67 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t69 = gm_l12;
                                void * t70 = (void *)(((uint8_t *)t67) + (uintptr_t)t69 * 224);
                                gm_t9805qtonbsag t71 = gm_f_dst_of_c0rv8d0(t70);
                                gm_l18 = t71;
                                uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                                if (t72) {
                                    uint32_t t73 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                                    gm_l13 = t73;
                                } else {
                                    goto gm_lb9;
                                }
                                void * t74 = gm_l4;
                                uint32_t t75 = gm_l13;
                                gm_tf5srh4mp4b3i t76 = gm_f_get_1ji4too(t74, t75);
                                gm_l19 = t76;
                                uint8_t t77 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                                if (t77) {
                                    uint64_t t78 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                    gm_l14 = t78;
                                } else {
                                    goto gm_lb9;
                                }
                                uint64_t t79 = gm_l14;
                                uint64_t t80 = gm_l3;
                                uint8_t t81 = (t79 < t80);
                                if (t81) {
                                    goto gm_lb9;
                                }
                                void * t82 = gm_l0;
                                void * t83 = GM_LD(void *, (((uint8_t *)t82) + 8));
                                void * t84 = GM_LD(void *, (((uint8_t *)t83) + 24));
                                uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t83) + 24) + 8));
                                uint32_t t86 = gm_l13;
                                if ((uintptr_t)t86 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t86, t85, gm_srca7ftmqbpnt8o, 296, 14);
                                gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t84) + (uintptr_t)t86 * 4));
                                gm_l15 = t87;
                                void * t88 = gm_l8;
                                void * t89 = GM_LD(void *, ((uint8_t *)t88));
                                void * t90 = (void *)(((uint8_t *)t89) + 8);
                                gm_t88rcucg1b7uk t91 = gm_l15;
                                uint64_t t92 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t90, t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t93 = ((t92 == ((uint64_t)0ULL)));
                                if (t93) {
                                    gm_l20 = ((uint8_t)1);
                                } else {
                                    void * t94 = gm_l8;
                                    void * t95 = GM_LD(void *, ((uint8_t *)t94));
                                    void * t96 = (void *)(((uint8_t *)t95) + 8);
                                    gm_t88rcucg1b7uk t97 = gm_l15;
                                    uint8_t t98 = gm_f_is_never_in5ftma(t96, GM_CONV(gm_csguankko4lmhd, t97));
                                    gm_l20 = t98;
                                }
                                uint8_t t99 = gm_l20;
                                if (t99) {
                                    goto gm_lb9;
                                }
                                void * t100 = gm_l8;
                                uint32_t t101 = gm_f_fresh_5kokjmg(t100);
                                gm_t88rcucg1b7uk t102;
                                GM_ST(uint32_t, ((uint8_t *)&t102 + 0), t101);
                                gm_b16_8 t103 = gm_f_format_otleu61((void *)NULL, cx, NULL, t102);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l16 = t103;
                                void * t104 = gm_l8;
                                void * t105 = gm_l8;
                                uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)t105) + 248));
                                void * t107 = gm_l8;
                                void * t108 = GM_LD(void *, ((uint8_t *)t107));
                                void * t109 = (void *)(((uint8_t *)t108) + 8);
                                gm_t88rcucg1b7uk t110 = gm_l15;
                                uint64_t t111 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t109, t110);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t r112; bool o113 = __builtin_add_overflow(t106, t111, &r112);
                                if (o113) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 299, 9);
                                uint64_t t114 = r112;
                                GM_ST(uint64_t, (((uint8_t *)t104) + 248), t114);
                                void * t115 = gm_l8;
                                void * t116 = gm_l8;
                                void * t117 = GM_LD(void *, ((uint8_t *)t116));
                                void * t118 = (void *)(((uint8_t *)t117) + 8);
                                gm_t88rcucg1b7uk t119 = gm_l15;
                                gm_b16_8 t120 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t118, t119);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t121 = gm_l16;
                                gm_t6j6smj7qoctu t122;
                                GM_ST(gm_b16_8, ((uint8_t *)&t122 + 0), t120);
                                GM_ST(gm_b16_8, ((uint8_t *)&t122 + 16), t121);
                                gm_b0_1 t123 = gm_f_linef_35fm5u5((void *)NULL, cx, NULL, t115, &t122);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t124 = (void *)((uint8_t *)&F.l9);
                                uint32_t t125 = gm_l13;
                                gm_b16_8 t126 = gm_l16;
                                gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&t126));
                                gm_b0_1 t128 = gm_f_put_po09vud((void *)NULL, cx, NULL, t124, t125, t127);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb10;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 292, 5);
                        }
gm_lb10:;
                    }
gm_lb9:;
                    uint64_t t129 = gm_l11;
                    uint64_t t130 = (uint64_t)((uint64_t)t129 + (uint64_t)((uint64_t)1ULL));
                    gm_l11 = t130;
                }
            }
gm_lb8:;
            for (;;) {
                uint64_t t131 = gm_l11;
                uint64_t t132 = gm_l10;
                uint8_t t133 = (t131 < t132);
                if (!t133) {
                    goto gm_lb3;
                }
                {
                    {
                        {
                            uint64_t t134 = gm_l11;
                            gm_l12 = t134;
                            void * t135 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t137 = gm_l12;
                            if ((uintptr_t)t137 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t137, t136, gm_srca7ftmqbpnt8o, 293, 26);
                            void * t138 = (void *)(((uint8_t *)t135) + (uintptr_t)t137 * 224);
                            gm_t9805qtonbsag t139 = gm_f_dst_of_c0rv8d0(t138);
                            gm_l18 = t139;
                            uint8_t t140 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                            if (t140) {
                                uint32_t t141 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                                gm_l13 = t141;
                            } else {
                                goto gm_lb5;
                            }
                            void * t142 = gm_l4;
                            uint32_t t143 = gm_l13;
                            gm_tf5srh4mp4b3i t144 = gm_f_get_1ji4too(t142, t143);
                            gm_l19 = t144;
                            uint8_t t145 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                            if (t145) {
                                uint64_t t146 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                gm_l14 = t146;
                            } else {
                                goto gm_lb5;
                            }
                            uint64_t t147 = gm_l14;
                            uint64_t t148 = gm_l3;
                            uint8_t t149 = (t147 < t148);
                            if (t149) {
                                goto gm_lb5;
                            }
                            void * t150 = gm_l0;
                            void * t151 = GM_LD(void *, (((uint8_t *)t150) + 8));
                            void * t152 = GM_LD(void *, (((uint8_t *)t151) + 24));
                            uint64_t t153 = GM_LD(uint64_t, ((((uint8_t *)t151) + 24) + 8));
                            uint32_t t154 = gm_l13;
                            if ((uintptr_t)t154 >= (uintptr_t)(t153)) gm_trap_index((uintptr_t)t154, t153, gm_srca7ftmqbpnt8o, 296, 14);
                            gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t152) + (uintptr_t)t154 * 4));
                            gm_l15 = t155;
                            void * t156 = gm_l8;
                            void * t157 = GM_LD(void *, ((uint8_t *)t156));
                            void * t158 = (void *)(((uint8_t *)t157) + 8);
                            gm_t88rcucg1b7uk t159 = gm_l15;
                            uint64_t t160 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t158, t159);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t161 = ((t160 == ((uint64_t)0ULL)));
                            if (t161) {
                                gm_l20 = ((uint8_t)1);
                            } else {
                                void * t162 = gm_l8;
                                void * t163 = GM_LD(void *, ((uint8_t *)t162));
                                void * t164 = (void *)(((uint8_t *)t163) + 8);
                                gm_t88rcucg1b7uk t165 = gm_l15;
                                uint8_t t166 = gm_f_is_never_in5ftma(t164, GM_CONV(gm_csguankko4lmhd, t165));
                                gm_l20 = t166;
                            }
                            uint8_t t167 = gm_l20;
                            if (t167) {
                                goto gm_lb5;
                            }
                            void * t168 = gm_l8;
                            uint32_t t169 = gm_f_fresh_5kokjmg(t168);
                            gm_t88rcucg1b7uk t170;
                            GM_ST(uint32_t, ((uint8_t *)&t170 + 0), t169);
                            gm_b16_8 t171 = gm_f_format_otleu61((void *)NULL, cx, NULL, t170);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l16 = t171;
                            void * t172 = gm_l8;
                            void * t173 = gm_l8;
                            uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)t173) + 248));
                            void * t175 = gm_l8;
                            void * t176 = GM_LD(void *, ((uint8_t *)t175));
                            void * t177 = (void *)(((uint8_t *)t176) + 8);
                            gm_t88rcucg1b7uk t178 = gm_l15;
                            uint64_t t179 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t177, t178);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t r180; bool o181 = __builtin_add_overflow(t174, t179, &r180);
                            if (o181) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 299, 9);
                            uint64_t t182 = r180;
                            GM_ST(uint64_t, (((uint8_t *)t172) + 248), t182);
                            void * t183 = gm_l8;
                            void * t184 = gm_l8;
                            void * t185 = GM_LD(void *, ((uint8_t *)t184));
                            void * t186 = (void *)(((uint8_t *)t185) + 8);
                            gm_t88rcucg1b7uk t187 = gm_l15;
                            gm_b16_8 t188 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t186, t187);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t189 = gm_l16;
                            gm_t6j6smj7qoctu t190;
                            GM_ST(gm_b16_8, ((uint8_t *)&t190 + 0), t188);
                            GM_ST(gm_b16_8, ((uint8_t *)&t190 + 16), t189);
                            gm_b0_1 t191 = gm_f_linef_35fm5u5((void *)NULL, cx, NULL, t183, &t190);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t192 = (void *)((uint8_t *)&F.l9);
                            uint32_t t193 = gm_l13;
                            gm_b16_8 t194 = gm_l16;
                            gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&t194));
                            gm_b0_1 t196 = gm_f_put_po09vud((void *)NULL, cx, NULL, t192, t193, t195);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 292, 5);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t197 = gm_l11;
                uint64_t t198 = (uint64_t)((uint64_t)t197 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t198;
            }
        }
gm_lb3:;
    }
    {
        void * t199 = gm_l0;
        gm_b0_1 t200 = gm_f_lc_flush_f5g6lq4((void *)NULL, cx, NULL, t199);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t201 = gm_l8;
        gm_b16_8 t202;
        GM_ST(void *, (uint8_t *)&t202, (void *)(gm_sh40na9qbga3l));
        GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(1));
        gm_b0_1 t203 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t201, t202);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t204 = gm_l8;
        void * t205 = gm_l8;
        uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)t205) + 168));
        uint64_t r207; bool o208 = __builtin_add_overflow(t206, ((uint64_t)1ULL), &r207);
        if (o208) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 305, 5);
        uint64_t t209 = r207;
        GM_ST(uint64_t, (((uint8_t *)t204) + 168), t209);
        void * t210 = gm_l0;
        gm_b16_8 t211 = gm_l1;
        uint64_t t212 = gm_l2;
        uint64_t t213 = gm_l3;
        void * t214 = (void *)((uint8_t *)&F.l9);
        gm_f_lc_range_t3h0ho4((void *)&F.l17, (void *)NULL, cx, NULL, t210, t211, t212, t213, t214);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t215 = gm_l0;
        gm_b0_1 t216 = gm_f_lc_flush_f5g6lq4((void *)NULL, cx, NULL, t215);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t217 = gm_l8;
        void * t218 = gm_l8;
        uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)t218) + 168));
        uint64_t x222 = t219;
        uint64_t r220 = (uint64_t)(x222 - ((uint64_t)1ULL)); bool o221 = r220 > x222;
        if (o221) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 308, 5);
        uint64_t t223 = r220;
        GM_ST(uint64_t, (((uint8_t *)t217) + 168), t223);
        void * t224 = gm_l8;
        gm_b16_8 t225;
        GM_ST(void *, (uint8_t *)&t225, (void *)(gm_s2cuflhqkkuaq));
        GM_ST(uintptr_t, (uint8_t *)&t225 + 8, (uintptr_t)(1));
        gm_b0_1 t226 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t224, t225);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t227 = (uint8_t)!((((uint8_t *)&F.l17))[0] != 0);
        if (t227) {
        } else {
            gm_t08olq97rscn3 t228 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l17) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t228);
            goto gm_fdone;
        }
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_lc_segment_vaehsn2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3, void * a4, gm_b16_8 a5, uint8_t a6, uint32_t a7) {
    struct gm_fr_lc_segment_vaehsn2 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* a */
    uint64_t gm_l3; /* b */
    void * gm_l4; /* last */
    gm_b16_8 gm_l5; /* live */
    uint8_t gm_l6; /* split */
    uint32_t gm_l7; /* w */
    void * gm_l8; /* fg */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* j */
    uint32_t gm_l13; /* d */
    uint64_t gm_l14; /* u */
    gm_t88rcucg1b7uk gm_l15; /* t */
    gm_b16_8 gm_l16; /* v */
    GM_STACK_CHECK(&F, 1747u);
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
    gm_t9805qtonbsag gm_l18;
    gm_tf5srh4mp4b3i gm_l19;
    uint8_t gm_l20;
    {
        void * t14 = gm_l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        gm_l8 = t15;
        {
            {
                uint8_t t16 = gm_l6;
                if (!t16) {
                    goto gm_lb2;
                }
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t19 = gm_l2;
                if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srca7ftmqbpnt8o, 287, 18);
                int64_t t20 = GM_LD(int64_t, (((uint8_t *)t17) + (uintptr_t)t19 * 8));
                uint8_t t21 = ((t20 == ((int64_t)0LL)));
                if (!t21) {
                    goto gm_lb2;
                }
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t24 = gm_l3;
                if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srca7ftmqbpnt8o, 287, 35);
                int64_t t25 = GM_LD(int64_t, (((uint8_t *)t22) + (uintptr_t)t24 * 8));
                uint8_t t26 = ((t25 == ((int64_t)0LL)));
                if (!t26) {
                    goto gm_lb2;
                }
                uint32_t t27 = gm_l7;
                uint8_t t28 = (t27 >= ((uint32_t)60ULL));
                if (!t28) {
                    goto gm_lb2;
                }
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t31 = gm_l2;
                uint64_t t32 = gm_l3;
                uint64_t t33 = (uintptr_t)t31;
                uint64_t t34 = (uintptr_t)t32;
                if (t33 > t34 || t34 > (uintptr_t)t30) gm_trap_slice(t33, t34, t30, gm_srca7ftmqbpnt8o, 287, 94);
                uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)t31;
                gm_b16_8 t36;
                GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)t31 * 224)));
                GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
                uint8_t t37 = gm_f_reads_outer_temp_jo82l52_sso7d0d((void *)NULL, cx, NULL, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t38 = (uint8_t)!t37;
                if (!t38) {
                    goto gm_lb2;
                }
                void * t39 = gm_l0;
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t42 = gm_l2;
                uint64_t t43 = gm_l3;
                uint64_t t44 = (uintptr_t)t42;
                uint64_t t45 = (uintptr_t)t43;
                if (t44 > t45 || t45 > (uintptr_t)t41) gm_trap_slice(t44, t45, t41, gm_srca7ftmqbpnt8o, 287, 133);
                uint64_t t46 = ((uintptr_t)t43) - (uintptr_t)t42;
                gm_b16_8 t47;
                GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t40 + (uintptr_t)t42 * 224)));
                GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
                uint8_t t48 = gm_f_has_rung_target_rimsbdq_sso7d0d((void *)NULL, cx, NULL, t39, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t49 = (uint8_t)!t48;
                if (!t49) {
                    goto gm_lb2;
                }
                void * t50 = gm_l0;
                gm_b16_8 t51 = gm_l1;
                uint64_t t52 = gm_l2;
                uint64_t t53 = gm_l3;
                gm_f_lc_outline_j6r95ua_sso7d0d((void *)&(*(gm_tqgtd5gtgj65s *)gm_out), (void *)NULL, cx, NULL, t50, t51, t52, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
gm_lb2:;
        }
gm_lb1:;
        gm_ti1pf1a08scv7 t54;
        gm_f_hash_map_tl7apid_sso7d0d((void *)&t54, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t54;
        uint64_t t55 = gm_l2;
        gm_l11 = t55;
        uint64_t t56 = gm_l3;
        gm_l10 = t56;
        {
            {
                uint64_t t57 = gm_l11;
                uint64_t t58 = gm_l10;
                uint8_t t59 = (t57 < t58);
                if (!t59) {
                    goto gm_lb8;
                }
                uint64_t t60 = (uint64_t)((uint64_t)t58 - (uint64_t)((uint64_t)1ULL));
                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t62 = (t60 < t61);
                if (!t62) {
                    goto gm_lb8;
                }
                for (;;) {
                    uint64_t t63 = gm_l11;
                    uint64_t t64 = gm_l10;
                    uint8_t t65 = (t63 < t64);
                    if (!t65) {
                        goto gm_lb3;
                    }
                    {
                        {
                            {
                                uint64_t t66 = gm_l11;
                                gm_l12 = t66;
                                void * t67 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t69 = gm_l12;
                                void * t70 = (void *)(((uint8_t *)t67) + (uintptr_t)t69 * 224);
                                gm_t9805qtonbsag t71 = gm_f_dst_of_c0rv8d0(t70);
                                gm_l18 = t71;
                                uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                                if (t72) {
                                    uint32_t t73 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                                    gm_l13 = t73;
                                } else {
                                    goto gm_lb9;
                                }
                                void * t74 = gm_l4;
                                uint32_t t75 = gm_l13;
                                gm_tf5srh4mp4b3i t76 = gm_f_get_1ji4too(t74, t75);
                                gm_l19 = t76;
                                uint8_t t77 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                                if (t77) {
                                    uint64_t t78 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                    gm_l14 = t78;
                                } else {
                                    goto gm_lb9;
                                }
                                uint64_t t79 = gm_l14;
                                uint64_t t80 = gm_l3;
                                uint8_t t81 = (t79 < t80);
                                if (t81) {
                                    goto gm_lb9;
                                }
                                void * t82 = gm_l0;
                                void * t83 = GM_LD(void *, (((uint8_t *)t82) + 8));
                                void * t84 = GM_LD(void *, (((uint8_t *)t83) + 24));
                                uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t83) + 24) + 8));
                                uint32_t t86 = gm_l13;
                                if ((uintptr_t)t86 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t86, t85, gm_srca7ftmqbpnt8o, 296, 14);
                                gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t84) + (uintptr_t)t86 * 4));
                                gm_l15 = t87;
                                void * t88 = gm_l8;
                                void * t89 = GM_LD(void *, ((uint8_t *)t88));
                                void * t90 = (void *)(((uint8_t *)t89) + 8);
                                gm_t88rcucg1b7uk t91 = gm_l15;
                                uint64_t t92 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t90, t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t93 = ((t92 == ((uint64_t)0ULL)));
                                if (t93) {
                                    gm_l20 = ((uint8_t)1);
                                } else {
                                    void * t94 = gm_l8;
                                    void * t95 = GM_LD(void *, ((uint8_t *)t94));
                                    void * t96 = (void *)(((uint8_t *)t95) + 8);
                                    gm_t88rcucg1b7uk t97 = gm_l15;
                                    uint8_t t98 = gm_f_is_never_in5ftma(t96, GM_CONV(gm_csguankko4lmhd, t97));
                                    gm_l20 = t98;
                                }
                                uint8_t t99 = gm_l20;
                                if (t99) {
                                    goto gm_lb9;
                                }
                                void * t100 = gm_l8;
                                uint32_t t101 = gm_f_fresh_5kokjmg(t100);
                                gm_t88rcucg1b7uk t102;
                                GM_ST(uint32_t, ((uint8_t *)&t102 + 0), t101);
                                gm_b16_8 t103 = gm_f_format_otleu61_sso7d0d((void *)NULL, cx, NULL, t102);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l16 = t103;
                                void * t104 = gm_l8;
                                void * t105 = gm_l8;
                                uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)t105) + 248));
                                void * t107 = gm_l8;
                                void * t108 = GM_LD(void *, ((uint8_t *)t107));
                                void * t109 = (void *)(((uint8_t *)t108) + 8);
                                gm_t88rcucg1b7uk t110 = gm_l15;
                                uint64_t t111 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t109, t110);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t r112; bool o113 = __builtin_add_overflow(t106, t111, &r112);
                                if (o113) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 299, 9);
                                uint64_t t114 = r112;
                                GM_ST(uint64_t, (((uint8_t *)t104) + 248), t114);
                                void * t115 = gm_l8;
                                void * t116 = gm_l8;
                                void * t117 = GM_LD(void *, ((uint8_t *)t116));
                                void * t118 = (void *)(((uint8_t *)t117) + 8);
                                gm_t88rcucg1b7uk t119 = gm_l15;
                                gm_b16_8 t120 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t118, t119);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t121 = gm_l16;
                                gm_t6j6smj7qoctu t122;
                                GM_ST(gm_b16_8, ((uint8_t *)&t122 + 0), t120);
                                GM_ST(gm_b16_8, ((uint8_t *)&t122 + 16), t121);
                                gm_b0_1 t123 = gm_f_linef_35fm5u5_sso7d0d((void *)NULL, cx, NULL, t115, &t122);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t124 = (void *)((uint8_t *)&F.l9);
                                uint32_t t125 = gm_l13;
                                gm_b16_8 t126 = gm_l16;
                                gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&t126));
                                gm_b0_1 t128 = gm_f_put_po09vud_sso7d0d((void *)NULL, cx, NULL, t124, t125, t127);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb10;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 292, 5);
                        }
gm_lb10:;
                    }
gm_lb9:;
                    uint64_t t129 = gm_l11;
                    uint64_t t130 = (uint64_t)((uint64_t)t129 + (uint64_t)((uint64_t)1ULL));
                    gm_l11 = t130;
                }
            }
gm_lb8:;
            for (;;) {
                uint64_t t131 = gm_l11;
                uint64_t t132 = gm_l10;
                uint8_t t133 = (t131 < t132);
                if (!t133) {
                    goto gm_lb3;
                }
                {
                    {
                        {
                            uint64_t t134 = gm_l11;
                            gm_l12 = t134;
                            void * t135 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t137 = gm_l12;
                            if ((uintptr_t)t137 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t137, t136, gm_srca7ftmqbpnt8o, 293, 26);
                            void * t138 = (void *)(((uint8_t *)t135) + (uintptr_t)t137 * 224);
                            gm_t9805qtonbsag t139 = gm_f_dst_of_c0rv8d0(t138);
                            gm_l18 = t139;
                            uint8_t t140 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                            if (t140) {
                                uint32_t t141 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                                gm_l13 = t141;
                            } else {
                                goto gm_lb5;
                            }
                            void * t142 = gm_l4;
                            uint32_t t143 = gm_l13;
                            gm_tf5srh4mp4b3i t144 = gm_f_get_1ji4too(t142, t143);
                            gm_l19 = t144;
                            uint8_t t145 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                            if (t145) {
                                uint64_t t146 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                gm_l14 = t146;
                            } else {
                                goto gm_lb5;
                            }
                            uint64_t t147 = gm_l14;
                            uint64_t t148 = gm_l3;
                            uint8_t t149 = (t147 < t148);
                            if (t149) {
                                goto gm_lb5;
                            }
                            void * t150 = gm_l0;
                            void * t151 = GM_LD(void *, (((uint8_t *)t150) + 8));
                            void * t152 = GM_LD(void *, (((uint8_t *)t151) + 24));
                            uint64_t t153 = GM_LD(uint64_t, ((((uint8_t *)t151) + 24) + 8));
                            uint32_t t154 = gm_l13;
                            if ((uintptr_t)t154 >= (uintptr_t)(t153)) gm_trap_index((uintptr_t)t154, t153, gm_srca7ftmqbpnt8o, 296, 14);
                            gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t152) + (uintptr_t)t154 * 4));
                            gm_l15 = t155;
                            void * t156 = gm_l8;
                            void * t157 = GM_LD(void *, ((uint8_t *)t156));
                            void * t158 = (void *)(((uint8_t *)t157) + 8);
                            gm_t88rcucg1b7uk t159 = gm_l15;
                            uint64_t t160 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t158, t159);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t161 = ((t160 == ((uint64_t)0ULL)));
                            if (t161) {
                                gm_l20 = ((uint8_t)1);
                            } else {
                                void * t162 = gm_l8;
                                void * t163 = GM_LD(void *, ((uint8_t *)t162));
                                void * t164 = (void *)(((uint8_t *)t163) + 8);
                                gm_t88rcucg1b7uk t165 = gm_l15;
                                uint8_t t166 = gm_f_is_never_in5ftma(t164, GM_CONV(gm_csguankko4lmhd, t165));
                                gm_l20 = t166;
                            }
                            uint8_t t167 = gm_l20;
                            if (t167) {
                                goto gm_lb5;
                            }
                            void * t168 = gm_l8;
                            uint32_t t169 = gm_f_fresh_5kokjmg(t168);
                            gm_t88rcucg1b7uk t170;
                            GM_ST(uint32_t, ((uint8_t *)&t170 + 0), t169);
                            gm_b16_8 t171 = gm_f_format_otleu61_sso7d0d((void *)NULL, cx, NULL, t170);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l16 = t171;
                            void * t172 = gm_l8;
                            void * t173 = gm_l8;
                            uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)t173) + 248));
                            void * t175 = gm_l8;
                            void * t176 = GM_LD(void *, ((uint8_t *)t175));
                            void * t177 = (void *)(((uint8_t *)t176) + 8);
                            gm_t88rcucg1b7uk t178 = gm_l15;
                            uint64_t t179 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t177, t178);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t r180; bool o181 = __builtin_add_overflow(t174, t179, &r180);
                            if (o181) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 299, 9);
                            uint64_t t182 = r180;
                            GM_ST(uint64_t, (((uint8_t *)t172) + 248), t182);
                            void * t183 = gm_l8;
                            void * t184 = gm_l8;
                            void * t185 = GM_LD(void *, ((uint8_t *)t184));
                            void * t186 = (void *)(((uint8_t *)t185) + 8);
                            gm_t88rcucg1b7uk t187 = gm_l15;
                            gm_b16_8 t188 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t186, t187);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t189 = gm_l16;
                            gm_t6j6smj7qoctu t190;
                            GM_ST(gm_b16_8, ((uint8_t *)&t190 + 0), t188);
                            GM_ST(gm_b16_8, ((uint8_t *)&t190 + 16), t189);
                            gm_b0_1 t191 = gm_f_linef_35fm5u5_sso7d0d((void *)NULL, cx, NULL, t183, &t190);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t192 = (void *)((uint8_t *)&F.l9);
                            uint32_t t193 = gm_l13;
                            gm_b16_8 t194 = gm_l16;
                            gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&t194));
                            gm_b0_1 t196 = gm_f_put_po09vud_sso7d0d((void *)NULL, cx, NULL, t192, t193, t195);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 292, 5);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t197 = gm_l11;
                uint64_t t198 = (uint64_t)((uint64_t)t197 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t198;
            }
        }
gm_lb3:;
    }
    {
        void * t199 = gm_l0;
        gm_b0_1 t200 = gm_f_lc_flush_f5g6lq4_sso7d0d((void *)NULL, cx, NULL, t199);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t201 = gm_l8;
        gm_b16_8 t202;
        GM_ST(void *, (uint8_t *)&t202, (void *)(gm_sh40na9qbga3l));
        GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(1));
        gm_b0_1 t203 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t201, t202);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t204 = gm_l8;
        void * t205 = gm_l8;
        uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)t205) + 168));
        uint64_t r207; bool o208 = __builtin_add_overflow(t206, ((uint64_t)1ULL), &r207);
        if (o208) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 305, 5);
        uint64_t t209 = r207;
        GM_ST(uint64_t, (((uint8_t *)t204) + 168), t209);
        void * t210 = gm_l0;
        gm_b16_8 t211 = gm_l1;
        uint64_t t212 = gm_l2;
        uint64_t t213 = gm_l3;
        void * t214 = (void *)((uint8_t *)&F.l9);
        gm_f_lc_range_t3h0ho4_sso7d0d((void *)&F.l17, (void *)NULL, cx, NULL, t210, t211, t212, t213, t214);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t215 = gm_l0;
        gm_b0_1 t216 = gm_f_lc_flush_f5g6lq4_sso7d0d((void *)NULL, cx, NULL, t215);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t217 = gm_l8;
        void * t218 = gm_l8;
        uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)t218) + 168));
        uint64_t x222 = t219;
        uint64_t r220 = (uint64_t)(x222 - ((uint64_t)1ULL)); bool o221 = r220 > x222;
        if (o221) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 308, 5);
        uint64_t t223 = r220;
        GM_ST(uint64_t, (((uint8_t *)t217) + 168), t223);
        void * t224 = gm_l8;
        gm_b16_8 t225;
        GM_ST(void *, (uint8_t *)&t225, (void *)(gm_s2cuflhqkkuaq));
        GM_ST(uintptr_t, (uint8_t *)&t225 + 8, (uintptr_t)(1));
        gm_b0_1 t226 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t224, t225);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t227 = (uint8_t)!((((uint8_t *)&F.l17))[0] != 0);
        if (t227) {
        } else {
            gm_t08olq97rscn3 t228 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l17) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t228);
            goto gm_fdone;
        }
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_lc_segments_5bea1jk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_segments_5bea1jk F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    void * gm_l2; /* fg */
    uint64_t gm_l3; /* n */
    gm_b16_8 gm_l5; /* live */
    uint8_t gm_l6; /* split */
    uint32_t gm_l7; /* target */
    uint64_t gm_l8; /* start */
    uint32_t gm_l9; /* acc */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    uint32_t gm_l13; /* w */
    uint64_t gm_l14; /* end */
    uint8_t gm_l15; /* cut */
    GM_STACK_CHECK(&F, 1126u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_tqgtd5gtgj65s gm_l18;
    gm_tqgtd5gtgj65s gm_l19;
    uint8_t gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    uint8_t gm_l22;
    gm_tqgtd5gtgj65s gm_l23;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    gm_l2 = t15;
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t16;
    {
        gm_ti1pf1a08scv7 t17;
        gm_f_hash_map_s7cd6p5((void *)&t17, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t17;
    }
    gm_b16_8 t18 = gm_l1;
    void * t19 = (void *)((uint8_t *)&F.l4);
    gm_b16_8 t20 = gm_f_list_liveness_jhkdavn((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t20;
    void * t21 = gm_l2;
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t21) + 324));
    if (t22) {
        void * t23 = gm_l2;
        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t23) + 328) + 8));
        uint8_t t25 = ((t24 == ((uint64_t)0ULL)));
        gm_l17 = t25;
    } else {
        gm_l17 = ((uint8_t)0);
    }
    uint8_t t26 = gm_l17;
    if (t26) {
        void * t27 = gm_l2;
        gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 288));
        uint8_t t29 = 0;
        uint8_t t30 = ((uint8_t)0);
        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t28) + 8)); i++) if (gm_eq929lennfd3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t28))) + i * 1, ((uint8_t *)&t30))) { t29 = 1; break; }
        uint8_t t31 = (uint8_t)(!t29);
        gm_l16 = t31;
    } else {
        gm_l16 = ((uint8_t)0);
    }
    uint8_t t32 = gm_l16;
    gm_l6 = t32;
    uint8_t t33 = gm_l6;
    if (t33) {
        gm_l7 = ((uint32_t)600ULL);
    } else {
        gm_l7 = ((uint32_t)64ULL);
    }
    gm_l8 = ((uint64_t)0ULL);
    gm_l9 = ((uint32_t)0ULL);
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t34 = gm_l3;
    gm_l10 = t34;
    {
        for (;;) {
            uint64_t t35 = gm_l11;
            uint64_t t36 = gm_l10;
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t38 = gm_l11;
                        gm_l12 = t38;
                        void * t39 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t41 = gm_l12;
                        void * t42 = (void *)(((uint8_t *)t39) + (uintptr_t)t41 * 224);
                        uint32_t t43 = gm_l7;
                        uint32_t r44; bool o45 = __builtin_mul_overflow(t43, ((uint32_t)4ULL), &r44);
                        if (o45) gm_trap("integer overflow in `*`", gm_srca7ftmqbpnt8o, 138, 37);
                        uint32_t t46 = r44;
                        uint32_t t47 = gm_f_inst_weight_nmfd762(t42, t46);
                        gm_l13 = t47;
                        {
                            {
                                uint8_t t48 = gm_l6;
                                if (!t48) {
                                    goto gm_lb7;
                                }
                                uint32_t t49 = gm_l13;
                                uint32_t t50 = gm_l7;
                                uint8_t t51 = (t49 > t50);
                                if (!t51) {
                                    goto gm_lb7;
                                }
                                uint64_t t52 = gm_l8;
                                uint64_t t53 = gm_l12;
                                uint8_t t54 = (t52 < t53);
                                if (t54) {
                                    void * t55 = gm_l0;
                                    gm_b16_8 t56 = gm_l1;
                                    uint64_t t57 = gm_l8;
                                    uint64_t t58 = gm_l12;
                                    void * t59 = (void *)((uint8_t *)&F.l4);
                                    gm_b16_8 t60 = gm_l5;
                                    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                                    uint8_t t62 = gm_l6;
                                    uint32_t t63 = gm_l9;
                                    gm_f_lc_segment_vaehsn2((void *)&gm_l18, (void *)NULL, cx, NULL, t55, t56, t57, t58, t59, t61, t62, t63);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t64 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                                    if (t64) {
                                    } else {
                                        gm_t08olq97rscn3 t65 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l18) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t65);
                                        goto gm_fdone;
                                    }
                                }
                                void * t66 = gm_l0;
                                gm_b16_8 t67 = gm_l1;
                                uint64_t t68 = gm_l12;
                                uint64_t t69 = gm_l12;
                                uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                                if (o71) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 142, 40);
                                uint64_t t72 = r70;
                                void * t73 = (void *)((uint8_t *)&F.l4);
                                gm_b16_8 t74 = gm_l5;
                                gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
                                uint32_t t76 = gm_l13;
                                gm_f_lc_segment_vaehsn2((void *)&gm_l19, (void *)NULL, cx, NULL, t66, t67, t68, t72, t73, t75, ((uint8_t)0), t76);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t77 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                                if (t77) {
                                } else {
                                    gm_t08olq97rscn3 t78 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l19) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t78);
                                    goto gm_fdone;
                                }
                                uint64_t t79 = gm_l12;
                                uint64_t r80; bool o81 = __builtin_add_overflow(t79, ((uint64_t)1ULL), &r80);
                                if (o81) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 143, 21);
                                uint64_t t82 = r80;
                                gm_l8 = t82;
                                gm_l9 = ((uint32_t)0ULL);
                                goto gm_lb3;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint32_t t83 = gm_l9;
                        uint32_t t84 = gm_l13;
                        uint32_t r85; bool o86 = __builtin_add_overflow(t83, t84, &r85);
                        if (o86) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 147, 9);
                        uint32_t t87 = r85;
                        gm_l9 = t87;
                        uint64_t t88 = gm_l12;
                        uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
                        if (o90) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 148, 16);
                        uint64_t t91 = r89;
                        gm_l14 = t91;
                        uint64_t t92 = gm_l14;
                        uint64_t t93 = gm_l3;
                        uint8_t t94 = ((t92 == t93));
                        gm_l15 = t94;
                        {
                            {
                                uint8_t t95 = gm_l15;
                                uint8_t t96 = (uint8_t)!t95;
                                if (!t96) {
                                    goto gm_lb9;
                                }
                                uint32_t t97 = gm_l9;
                                uint32_t t98 = gm_l7;
                                uint8_t t99 = (t97 >= t98);
                                if (!t99) {
                                    goto gm_lb9;
                                }
                                void * t100 = gm_l0;
                                void * t101 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t103 = gm_l12;
                                void * t104 = (void *)(((uint8_t *)t101) + (uintptr_t)t103 * 224);
                                void * t105 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t107 = gm_l14;
                                if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srca7ftmqbpnt8o, 150, 64);
                                void * t108 = (void *)(((uint8_t *)t105) + (uintptr_t)t107 * 224);
                                gm_f_lc_dest_1pd62sn((void *)&gm_l21, (void *)NULL, cx, NULL, t100, t104, t108);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t109 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
                                        if (t109) {
                                            goto gm_lb11;
                                        }
                                        gm_l20 = ((uint8_t)1);
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    {
                                        gm_l20 = ((uint8_t)0);
                                        goto gm_lb10;
                                    }
gm_lb12:;
                                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 150, 42);
                                }
gm_lb10:;
                                uint8_t t110 = gm_l20;
                                if (!t110) {
                                    goto gm_lb9;
                                }
                                void * t111 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t113 = gm_l14;
                                if ((uintptr_t)t113 >= (uintptr_t)(t112)) gm_trap_index((uintptr_t)t113, t112, gm_srca7ftmqbpnt8o, 151, 19);
                                int64_t t114 = GM_LD(int64_t, (((uint8_t *)t111) + (uintptr_t)t113 * 8));
                                uint8_t t115 = ((t114 == ((int64_t)0LL)));
                                if (t115) {
                                    gm_l22 = ((uint8_t)1);
                                } else {
                                    uint32_t t116 = gm_l9;
                                    uint32_t t117 = gm_l7;
                                    uint32_t r118; bool o119 = __builtin_mul_overflow(t117, ((uint32_t)4ULL), &r118);
                                    if (o119) gm_trap("integer overflow in `*`", gm_srca7ftmqbpnt8o, 151, 44);
                                    uint32_t t120 = r118;
                                    uint8_t t121 = (t116 >= t120);
                                    gm_l22 = t121;
                                }
                                uint8_t t122 = gm_l22;
                                gm_l15 = t122;
                                goto gm_lb8;
                            }
gm_lb9:;
                        }
gm_lb8:;
                        uint8_t t123 = gm_l15;
                        uint8_t t124 = (uint8_t)!t123;
                        if (t124) {
                            goto gm_lb3;
                        }
                        void * t125 = gm_l0;
                        gm_b16_8 t126 = gm_l1;
                        uint64_t t127 = gm_l8;
                        uint64_t t128 = gm_l14;
                        void * t129 = (void *)((uint8_t *)&F.l4);
                        gm_b16_8 t130 = gm_l5;
                        gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&t130));
                        uint8_t t132 = gm_l6;
                        uint32_t t133 = gm_l9;
                        gm_f_lc_segment_vaehsn2((void *)&gm_l23, (void *)NULL, cx, NULL, t125, t126, t127, t128, t129, t131, t132, t133);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t134 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
                        if (t134) {
                        } else {
                            gm_t08olq97rscn3 t135 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l23) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t135);
                            goto gm_fdone;
                        }
                        uint64_t t136 = gm_l14;
                        gm_l8 = t136;
                        gm_l9 = ((uint32_t)0ULL);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 137, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t137 = gm_l11;
            uint64_t t138 = (uint64_t)((uint64_t)t137 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t138;
        }
    }
gm_lb1:;
    {
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_lc_segments_5bea1jk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_segments_5bea1jk F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    void * gm_l2; /* fg */
    uint64_t gm_l3; /* n */
    gm_b16_8 gm_l5; /* live */
    uint8_t gm_l6; /* split */
    uint32_t gm_l7; /* target */
    uint64_t gm_l8; /* start */
    uint32_t gm_l9; /* acc */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    uint32_t gm_l13; /* w */
    uint64_t gm_l14; /* end */
    uint8_t gm_l15; /* cut */
    GM_STACK_CHECK(&F, 1126u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_tqgtd5gtgj65s gm_l18;
    gm_tqgtd5gtgj65s gm_l19;
    uint8_t gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    uint8_t gm_l22;
    gm_tqgtd5gtgj65s gm_l23;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    gm_l2 = t15;
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t16;
    {
        gm_ti1pf1a08scv7 t17;
        gm_f_hash_map_s7cd6p5_sso7d0d((void *)&t17, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t17;
    }
    gm_b16_8 t18 = gm_l1;
    void * t19 = (void *)((uint8_t *)&F.l4);
    gm_b16_8 t20 = gm_f_list_liveness_jhkdavn_sso7d0d((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t20;
    void * t21 = gm_l2;
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t21) + 324));
    if (t22) {
        void * t23 = gm_l2;
        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t23) + 328) + 8));
        uint8_t t25 = ((t24 == ((uint64_t)0ULL)));
        gm_l17 = t25;
    } else {
        gm_l17 = ((uint8_t)0);
    }
    uint8_t t26 = gm_l17;
    if (t26) {
        void * t27 = gm_l2;
        gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 288));
        uint8_t t29 = 0;
        uint8_t t30 = ((uint8_t)0);
        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t28) + 8)); i++) if (gm_eq929lennfd3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t28))) + i * 1, ((uint8_t *)&t30))) { t29 = 1; break; }
        uint8_t t31 = (uint8_t)(!t29);
        gm_l16 = t31;
    } else {
        gm_l16 = ((uint8_t)0);
    }
    uint8_t t32 = gm_l16;
    gm_l6 = t32;
    uint8_t t33 = gm_l6;
    if (t33) {
        gm_l7 = ((uint32_t)600ULL);
    } else {
        gm_l7 = ((uint32_t)64ULL);
    }
    gm_l8 = ((uint64_t)0ULL);
    gm_l9 = ((uint32_t)0ULL);
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t34 = gm_l3;
    gm_l10 = t34;
    {
        for (;;) {
            uint64_t t35 = gm_l11;
            uint64_t t36 = gm_l10;
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t38 = gm_l11;
                        gm_l12 = t38;
                        void * t39 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t41 = gm_l12;
                        void * t42 = (void *)(((uint8_t *)t39) + (uintptr_t)t41 * 224);
                        uint32_t t43 = gm_l7;
                        uint32_t r44; bool o45 = __builtin_mul_overflow(t43, ((uint32_t)4ULL), &r44);
                        if (o45) gm_trap("integer overflow in `*`", gm_srca7ftmqbpnt8o, 138, 37);
                        uint32_t t46 = r44;
                        uint32_t t47 = gm_f_inst_weight_nmfd762(t42, t46);
                        gm_l13 = t47;
                        {
                            {
                                uint8_t t48 = gm_l6;
                                if (!t48) {
                                    goto gm_lb7;
                                }
                                uint32_t t49 = gm_l13;
                                uint32_t t50 = gm_l7;
                                uint8_t t51 = (t49 > t50);
                                if (!t51) {
                                    goto gm_lb7;
                                }
                                uint64_t t52 = gm_l8;
                                uint64_t t53 = gm_l12;
                                uint8_t t54 = (t52 < t53);
                                if (t54) {
                                    void * t55 = gm_l0;
                                    gm_b16_8 t56 = gm_l1;
                                    uint64_t t57 = gm_l8;
                                    uint64_t t58 = gm_l12;
                                    void * t59 = (void *)((uint8_t *)&F.l4);
                                    gm_b16_8 t60 = gm_l5;
                                    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                                    uint8_t t62 = gm_l6;
                                    uint32_t t63 = gm_l9;
                                    gm_f_lc_segment_vaehsn2_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t55, t56, t57, t58, t59, t61, t62, t63);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t64 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                                    if (t64) {
                                    } else {
                                        gm_t08olq97rscn3 t65 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l18) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t65);
                                        goto gm_fdone;
                                    }
                                }
                                void * t66 = gm_l0;
                                gm_b16_8 t67 = gm_l1;
                                uint64_t t68 = gm_l12;
                                uint64_t t69 = gm_l12;
                                uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                                if (o71) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 142, 40);
                                uint64_t t72 = r70;
                                void * t73 = (void *)((uint8_t *)&F.l4);
                                gm_b16_8 t74 = gm_l5;
                                gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
                                uint32_t t76 = gm_l13;
                                gm_f_lc_segment_vaehsn2_sso7d0d((void *)&gm_l19, (void *)NULL, cx, NULL, t66, t67, t68, t72, t73, t75, ((uint8_t)0), t76);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t77 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                                if (t77) {
                                } else {
                                    gm_t08olq97rscn3 t78 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l19) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t78);
                                    goto gm_fdone;
                                }
                                uint64_t t79 = gm_l12;
                                uint64_t r80; bool o81 = __builtin_add_overflow(t79, ((uint64_t)1ULL), &r80);
                                if (o81) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 143, 21);
                                uint64_t t82 = r80;
                                gm_l8 = t82;
                                gm_l9 = ((uint32_t)0ULL);
                                goto gm_lb3;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint32_t t83 = gm_l9;
                        uint32_t t84 = gm_l13;
                        uint32_t r85; bool o86 = __builtin_add_overflow(t83, t84, &r85);
                        if (o86) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 147, 9);
                        uint32_t t87 = r85;
                        gm_l9 = t87;
                        uint64_t t88 = gm_l12;
                        uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
                        if (o90) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 148, 16);
                        uint64_t t91 = r89;
                        gm_l14 = t91;
                        uint64_t t92 = gm_l14;
                        uint64_t t93 = gm_l3;
                        uint8_t t94 = ((t92 == t93));
                        gm_l15 = t94;
                        {
                            {
                                uint8_t t95 = gm_l15;
                                uint8_t t96 = (uint8_t)!t95;
                                if (!t96) {
                                    goto gm_lb9;
                                }
                                uint32_t t97 = gm_l9;
                                uint32_t t98 = gm_l7;
                                uint8_t t99 = (t97 >= t98);
                                if (!t99) {
                                    goto gm_lb9;
                                }
                                void * t100 = gm_l0;
                                void * t101 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t103 = gm_l12;
                                void * t104 = (void *)(((uint8_t *)t101) + (uintptr_t)t103 * 224);
                                void * t105 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t107 = gm_l14;
                                if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srca7ftmqbpnt8o, 150, 64);
                                void * t108 = (void *)(((uint8_t *)t105) + (uintptr_t)t107 * 224);
                                gm_f_lc_dest_1pd62sn_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t100, t104, t108);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t109 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
                                        if (t109) {
                                            goto gm_lb11;
                                        }
                                        gm_l20 = ((uint8_t)1);
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    {
                                        gm_l20 = ((uint8_t)0);
                                        goto gm_lb10;
                                    }
gm_lb12:;
                                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 150, 42);
                                }
gm_lb10:;
                                uint8_t t110 = gm_l20;
                                if (!t110) {
                                    goto gm_lb9;
                                }
                                void * t111 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t113 = gm_l14;
                                if ((uintptr_t)t113 >= (uintptr_t)(t112)) gm_trap_index((uintptr_t)t113, t112, gm_srca7ftmqbpnt8o, 151, 19);
                                int64_t t114 = GM_LD(int64_t, (((uint8_t *)t111) + (uintptr_t)t113 * 8));
                                uint8_t t115 = ((t114 == ((int64_t)0LL)));
                                if (t115) {
                                    gm_l22 = ((uint8_t)1);
                                } else {
                                    uint32_t t116 = gm_l9;
                                    uint32_t t117 = gm_l7;
                                    uint32_t r118; bool o119 = __builtin_mul_overflow(t117, ((uint32_t)4ULL), &r118);
                                    if (o119) gm_trap("integer overflow in `*`", gm_srca7ftmqbpnt8o, 151, 44);
                                    uint32_t t120 = r118;
                                    uint8_t t121 = (t116 >= t120);
                                    gm_l22 = t121;
                                }
                                uint8_t t122 = gm_l22;
                                gm_l15 = t122;
                                goto gm_lb8;
                            }
gm_lb9:;
                        }
gm_lb8:;
                        uint8_t t123 = gm_l15;
                        uint8_t t124 = (uint8_t)!t123;
                        if (t124) {
                            goto gm_lb3;
                        }
                        void * t125 = gm_l0;
                        gm_b16_8 t126 = gm_l1;
                        uint64_t t127 = gm_l8;
                        uint64_t t128 = gm_l14;
                        void * t129 = (void *)((uint8_t *)&F.l4);
                        gm_b16_8 t130 = gm_l5;
                        gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&t130));
                        uint8_t t132 = gm_l6;
                        uint32_t t133 = gm_l9;
                        gm_f_lc_segment_vaehsn2_sso7d0d((void *)&gm_l23, (void *)NULL, cx, NULL, t125, t126, t127, t128, t129, t131, t132, t133);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t134 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
                        if (t134) {
                        } else {
                            gm_t08olq97rscn3 t135 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l23) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t135);
                            goto gm_fdone;
                        }
                        uint64_t t136 = gm_l14;
                        gm_l8 = t136;
                        gm_l9 = ((uint32_t)0ULL);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 137, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t137 = gm_l11;
            uint64_t t138 = (uint64_t)((uint64_t)t137 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t138;
        }
    }
gm_lb1:;
    {
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) gm_b16_8 gm_f_list_liveness_jhkdavn(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_list_liveness_jhkdavn F;
    gm_b16_8 gm_l0; /* insts */
    uint64_t gm_l2; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint32_t gm_l7; /* d */
    gm_b16_8 gm_l8; /* live */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_tb31k5l794t7p gm_l11; /* x */
    uint64_t gm_l12; /* u */
    void * gm_l13; /* <tmp> */
    void * gm_l14; /* <tmp> */
    GM_STACK_CHECK(&F, 838u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_t9805qtonbsag gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t14;
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_polnktd((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t15;
    }
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t16 = gm_l2;
    gm_l4 = t16;
    {
        for (;;) {
            uint64_t t18 = gm_l5;
            uint64_t t19 = gm_l4;
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t21 = gm_l5;
                        F.l6 = t21;
                        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t24 = F.l6;
                        uint64_t t25 = F.l6;
                        uint64_t r26; bool o27 = __builtin_add_overflow(t25, ((uint64_t)1ULL), &r26);
                        if (o27) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 183, 34);
                        uint64_t t28 = r26;
                        uint64_t t29 = (uintptr_t)t24;
                        uint64_t t30 = (uintptr_t)t28;
                        if (t29 > t30 || t30 > (uintptr_t)t23) gm_trap_slice(t29, t30, t23, gm_srca7ftmqbpnt8o, 183, 25);
                        uint64_t t31 = ((uintptr_t)t28) - (uintptr_t)t24;
                        gm_b16_8 t32;
                        GM_ST(void *, (uint8_t *)&t32, (void *)(((uint8_t *)t22 + (uintptr_t)t24 * 224)));
                        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(t31));
                        gm_closure t33 = ((gm_closure){(void *)gm_f_fn_lgmju6m, (void *)&F.h, cx});
                        gm_b0_1 t34 = gm_f_visit_temp_uses_tpphtaq((void *)NULL, cx, NULL, t32, t33);
                        if (gm_unw.kind) {
                            goto gm_ll17;
                        }
                        {
                            {
                                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t37 = F.l6;
                                if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srca7ftmqbpnt8o, 184, 29);
                                void * t38 = (void *)(((uint8_t *)t35) + (uintptr_t)t37 * 224);
                                gm_t9805qtonbsag t39 = gm_f_dst_of_c0rv8d0(t38);
                                gm_l15 = t39;
                                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l15))[4] != 0);
                                if (!t40) {
                                    goto gm_lb7;
                                }
                                uint32_t t41 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
                                gm_l7 = t41;
                                void * t42 = (void *)((uint8_t *)&F.l3);
                                uint32_t t43 = gm_l7;
                                uint64_t t44 = F.l6;
                                gm_tb31k5l794t7p t45;
                                GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t45 + 0), t43);
                                GM_ST(uint64_t, ((uint8_t *)&t45 + 8), t44);
                                gm_b0_1 t46 = gm_f_push_f4bcfrt((void *)NULL, cx, NULL, t42, t45);
                                if (gm_unw.kind) {
                                    goto gm_ll17;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 182, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l5;
            uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t48;
        }
    }
    goto gm_ls49;
gm_ll17:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls49:;
gm_lb1:;
    {
        uint64_t t50 = gm_l2;
        uint64_t r51; bool o52 = __builtin_add_overflow(t50, ((uint64_t)1ULL), &r51);
        if (o52) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 186, 23);
        uint64_t t53 = r51;
        gm_b16_8 t54 = gm_f_make_fill_tk96ut9((void *)NULL, cx, NULL, t53, ((int64_t)0LL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k0aq559hoc3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t54;
    }
    gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_l9 = t55;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t57 = gm_l10;
            uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t59 = (t57 < t58);
            if (!t59) {
                goto gm_lb8;
            }
            {
                void * t60 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t62 = gm_l10;
                {
                    {
                        gm_tb31k5l794t7p t63 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t60) + (uintptr_t)t62 * 16));
                        gm_l11 = t63;
                        void * t64 = F.l1;
                        uint32_t t65 = GM_LD(uint32_t, ((uint8_t *)&gm_l11));
                        gm_tf5srh4mp4b3i t66 = gm_f_get_1ji4too(t64, t65);
                        gm_l16 = t66;
                        uint8_t t67 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
                        if (t67) {
                            uint64_t t68 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                            gm_l12 = t68;
                        } else {
                            goto gm_lb10;
                        }
                        uint64_t t69 = gm_l12;
                        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint8_t t71 = (t69 <= t70);
                        if (t71) {
                            goto gm_lb10;
                        }
                        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t r75; bool o76 = __builtin_add_overflow(t74, ((uint64_t)1ULL), &r75);
                        if (o76) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 190, 14);
                        uint64_t t77 = r75;
                        if ((uintptr_t)t77 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t77, t73, gm_srca7ftmqbpnt8o, 190, 9);
                        void * t78 = (void *)(((uint8_t *)t72) + (uintptr_t)t77 * 8);
                        gm_l13 = t78;
                        void * t79 = gm_l13;
                        void * t80 = gm_l13;
                        int64_t t81 = GM_LD(int64_t, ((uint8_t *)t80));
                        int64_t r82; bool o83 = __builtin_add_overflow(t81, ((int64_t)1LL), &r82);
                        if (o83) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 190, 9);
                        int64_t t84 = r82;
                        GM_ST(int64_t, ((uint8_t *)t79), t84);
                        uint64_t t85 = gm_l12;
                        uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                        if (o87) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 191, 12);
                        uint64_t t88 = r86;
                        uint64_t t89 = gm_l2;
                        uint8_t t90 = (t88 <= t89);
                        if (t90) {
                            void * t91 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t93 = gm_l12;
                            uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
                            if (o95) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 191, 30);
                            uint64_t t96 = r94;
                            if ((uintptr_t)t96 >= (uintptr_t)(t92)) gm_trap_index((uintptr_t)t96, t92, gm_srca7ftmqbpnt8o, 191, 25);
                            void * t97 = (void *)(((uint8_t *)t91) + (uintptr_t)t96 * 8);
                            gm_l14 = t97;
                            void * t98 = gm_l14;
                            void * t99 = gm_l14;
                            int64_t t100 = GM_LD(int64_t, ((uint8_t *)t99));
                            int64_t r101; bool o102 = __builtin_sub_overflow(t100, ((int64_t)1LL), &r101);
                            if (o102) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 191, 25);
                            int64_t t103 = r101;
                            GM_ST(int64_t, ((uint8_t *)t98), t103);
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 187, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t104 = gm_l10;
            uint64_t t105 = (uint64_t)((uint64_t)t104 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t105;
        }
    }
gm_lb8:;
    gm_b16_8 t106 = gm_l8;
    gm_f_finish_live_divt13u(t106);
    gm_b16_8 t107 = gm_l8;
    F.ret = t107;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_list_liveness_jhkdavn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_list_liveness_jhkdavn F;
    gm_b16_8 gm_l0; /* insts */
    uint64_t gm_l2; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint32_t gm_l7; /* d */
    gm_b16_8 gm_l8; /* live */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_tb31k5l794t7p gm_l11; /* x */
    uint64_t gm_l12; /* u */
    void * gm_l13; /* <tmp> */
    void * gm_l14; /* <tmp> */
    GM_STACK_CHECK(&F, 838u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_t9805qtonbsag gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t14;
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_polnktd_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t15;
    }
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t16 = gm_l2;
    gm_l4 = t16;
    {
        for (;;) {
            uint64_t t18 = gm_l5;
            uint64_t t19 = gm_l4;
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t21 = gm_l5;
                        F.l6 = t21;
                        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t24 = F.l6;
                        uint64_t t25 = F.l6;
                        uint64_t r26; bool o27 = __builtin_add_overflow(t25, ((uint64_t)1ULL), &r26);
                        if (o27) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 183, 34);
                        uint64_t t28 = r26;
                        uint64_t t29 = (uintptr_t)t24;
                        uint64_t t30 = (uintptr_t)t28;
                        if (t29 > t30 || t30 > (uintptr_t)t23) gm_trap_slice(t29, t30, t23, gm_srca7ftmqbpnt8o, 183, 25);
                        uint64_t t31 = ((uintptr_t)t28) - (uintptr_t)t24;
                        gm_b16_8 t32;
                        GM_ST(void *, (uint8_t *)&t32, (void *)(((uint8_t *)t22 + (uintptr_t)t24 * 224)));
                        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(t31));
                        gm_closure t33 = ((gm_closure){(void *)gm_f_fn_lgmju6m, (void *)&F.h, cx});
                        gm_b0_1 t34 = gm_f_visit_temp_uses_tpphtaq_sso7d0d((void *)NULL, cx, NULL, t32, t33);
                        if (gm_unw.kind) {
                            goto gm_ll17;
                        }
                        {
                            {
                                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t37 = F.l6;
                                if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srca7ftmqbpnt8o, 184, 29);
                                void * t38 = (void *)(((uint8_t *)t35) + (uintptr_t)t37 * 224);
                                gm_t9805qtonbsag t39 = gm_f_dst_of_c0rv8d0(t38);
                                gm_l15 = t39;
                                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l15))[4] != 0);
                                if (!t40) {
                                    goto gm_lb7;
                                }
                                uint32_t t41 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
                                gm_l7 = t41;
                                void * t42 = (void *)((uint8_t *)&F.l3);
                                uint32_t t43 = gm_l7;
                                uint64_t t44 = F.l6;
                                gm_tb31k5l794t7p t45;
                                GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t45 + 0), t43);
                                GM_ST(uint64_t, ((uint8_t *)&t45 + 8), t44);
                                gm_b0_1 t46 = gm_f_push_f4bcfrt_sso7d0d((void *)NULL, cx, NULL, t42, t45);
                                if (gm_unw.kind) {
                                    goto gm_ll17;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 182, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l5;
            uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t48;
        }
    }
    goto gm_ls49;
gm_ll17:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls49:;
gm_lb1:;
    {
        uint64_t t50 = gm_l2;
        uint64_t r51; bool o52 = __builtin_add_overflow(t50, ((uint64_t)1ULL), &r51);
        if (o52) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 186, 23);
        uint64_t t53 = r51;
        gm_b16_8 t54 = gm_f_make_fill_tk96ut9_sso7d0d((void *)NULL, cx, NULL, t53, ((int64_t)0LL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k0aq559hoc3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t54;
    }
    gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_l9 = t55;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t57 = gm_l10;
            uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t59 = (t57 < t58);
            if (!t59) {
                goto gm_lb8;
            }
            {
                void * t60 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t62 = gm_l10;
                {
                    {
                        gm_tb31k5l794t7p t63 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t60) + (uintptr_t)t62 * 16));
                        gm_l11 = t63;
                        void * t64 = F.l1;
                        uint32_t t65 = GM_LD(uint32_t, ((uint8_t *)&gm_l11));
                        gm_tf5srh4mp4b3i t66 = gm_f_get_1ji4too(t64, t65);
                        gm_l16 = t66;
                        uint8_t t67 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
                        if (t67) {
                            uint64_t t68 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                            gm_l12 = t68;
                        } else {
                            goto gm_lb10;
                        }
                        uint64_t t69 = gm_l12;
                        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint8_t t71 = (t69 <= t70);
                        if (t71) {
                            goto gm_lb10;
                        }
                        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t r75; bool o76 = __builtin_add_overflow(t74, ((uint64_t)1ULL), &r75);
                        if (o76) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 190, 14);
                        uint64_t t77 = r75;
                        if ((uintptr_t)t77 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t77, t73, gm_srca7ftmqbpnt8o, 190, 9);
                        void * t78 = (void *)(((uint8_t *)t72) + (uintptr_t)t77 * 8);
                        gm_l13 = t78;
                        void * t79 = gm_l13;
                        void * t80 = gm_l13;
                        int64_t t81 = GM_LD(int64_t, ((uint8_t *)t80));
                        int64_t r82; bool o83 = __builtin_add_overflow(t81, ((int64_t)1LL), &r82);
                        if (o83) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 190, 9);
                        int64_t t84 = r82;
                        GM_ST(int64_t, ((uint8_t *)t79), t84);
                        uint64_t t85 = gm_l12;
                        uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                        if (o87) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 191, 12);
                        uint64_t t88 = r86;
                        uint64_t t89 = gm_l2;
                        uint8_t t90 = (t88 <= t89);
                        if (t90) {
                            void * t91 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t93 = gm_l12;
                            uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
                            if (o95) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 191, 30);
                            uint64_t t96 = r94;
                            if ((uintptr_t)t96 >= (uintptr_t)(t92)) gm_trap_index((uintptr_t)t96, t92, gm_srca7ftmqbpnt8o, 191, 25);
                            void * t97 = (void *)(((uint8_t *)t91) + (uintptr_t)t96 * 8);
                            gm_l14 = t97;
                            void * t98 = gm_l14;
                            void * t99 = gm_l14;
                            int64_t t100 = GM_LD(int64_t, ((uint8_t *)t99));
                            int64_t r101; bool o102 = __builtin_sub_overflow(t100, ((int64_t)1LL), &r101);
                            if (o102) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 191, 25);
                            int64_t t103 = r101;
                            GM_ST(int64_t, ((uint8_t *)t98), t103);
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 187, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t104 = gm_l10;
            uint64_t t105 = (uint64_t)((uint64_t)t104 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t105;
        }
    }
gm_lb8:;
    gm_b16_8 t106 = gm_l8;
    gm_f_finish_live_divt13u(t106);
    gm_b16_8 t107 = gm_l8;
    F.ret = t107;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_list_weight_ocafiov(gm_b16_8 a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_list_weight_ocafiov F;
    gm_b16_8 gm_l0; /* insts */
    uint32_t gm_l1; /* cap */
    uint32_t gm_l2; /* n */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    GM_STACK_CHECK(&F, 186u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint32_t)0ULL);
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            uint64_t t9 = gm_l3;
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t11 = gm_l4;
                        gm_l5 = t11;
                        uint32_t t12 = gm_l2;
                        uint32_t t13 = gm_l1;
                        uint8_t t14 = (t12 >= t13);
                        if (t14) {
                            uint32_t t15 = gm_l1;
                            F.ret = t15;
                            goto gm_fret;
                        }
                        uint32_t t16 = gm_l2;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t19 = gm_l5;
                        void * t20 = (void *)(((uint8_t *)t17) + (uintptr_t)t19 * 224);
                        uint32_t t21 = gm_l1;
                        uint32_t t22 = gm_l2;
                        uint32_t x25 = t21;
                        uint32_t r23 = (uint32_t)(x25 - t22); bool o24 = r23 > x25;
                        if (o24) gm_trap("integer overflow in `-`", gm_srca7ftmqbpnt8o, 91, 37);
                        uint32_t t26 = r23;
                        uint32_t t27 = gm_f_inst_weight_nmfd762(t20, t26);
                        uint32_t r28; bool o29 = __builtin_add_overflow(t16, t27, &r28);
                        if (o29) gm_trap("integer overflow in `+`", gm_srca7ftmqbpnt8o, 91, 9);
                        uint32_t t30 = r28;
                        gm_l2 = t30;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srca7ftmqbpnt8o, 89, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l4;
            uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t32;
        }
    }
gm_lb1:;
    uint32_t t33 = gm_l2;
    uint32_t t34 = gm_l1;
    uint32_t t35 = (t33 < t34 ? t33 : t34);
    F.ret = t35;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_visit_temp_uses_tpphtaq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_visit_temp_uses_tpphtaq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1);
