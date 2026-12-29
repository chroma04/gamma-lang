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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k6jf5h67kj8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kc9i2iibg0t_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_keg1hjvn27h_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kgbbottinau_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjgls74n7fk_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; uint32_t f1; uint8_t p2[4]; int64_t f2; } gm_t7gmo6pqctshj;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint64_t f1; uint8_t f2; uint8_t pe[7]; } gm_terja4da2tj6r;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t7gmo6pqctshj) == 24 && _Alignof(gm_t7gmo6pqctshj) == 8 && offsetof(gm_t7gmo6pqctshj, f0) == 0 && offsetof(gm_t7gmo6pqctshj, f1) == 8 && offsetof(gm_t7gmo6pqctshj, f2) == 16, "layout of `Reloc`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; } gm_t8d5d2ep1fo6t;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_terja4da2tj6r) == 24 && _Alignof(gm_terja4da2tj6r) == 8 && offsetof(gm_terja4da2tj6r, f0) == 0 && offsetof(gm_terja4da2tj6r, f1) == 8 && offsetof(gm_terja4da2tj6r, f2) == 16, "layout of `Slot`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; } gm_tk22flr9mh3ql;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint32_t f5; } gm_tr5vd7anjomcj;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; uint32_t f6; uint32_t f7; uint32_t f8; uint32_t f9; uint8_t p10[4]; int64_t f10; } gm_tv02ib90236ti;
typedef struct { gm_tiilmfd16v3fc a[2]; } gm_t2nd1ludaumme;
_Static_assert(sizeof(gm_t8d5d2ep1fo6t) == 4 && _Alignof(gm_t8d5d2ep1fo6t) == 1 && offsetof(gm_t8d5d2ep1fo6t, f0) == 0 && offsetof(gm_t8d5d2ep1fo6t, f1) == 1 && offsetof(gm_t8d5d2ep1fo6t, f2) == 2 && offsetof(gm_t8d5d2ep1fo6t, f3) == 3, "layout of `(Punct, Punct, Punct, Punct)`");
typedef struct { void * f0; void * f1; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; gm_trqfvmjtt4sij f7; gm_trqfvmjtt4sij f8; uint64_t f9; uint64_t f10; } gm_t8lghukkmnpqm;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { gm_tiilmfd16v3fc f0; gm_tiilmfd16v3fc f1; } gm_thpblpa4qvek8;
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tk22flr9mh3ql) == 3 && _Alignof(gm_tk22flr9mh3ql) == 1 && offsetof(gm_tk22flr9mh3ql, f0) == 0 && offsetof(gm_tk22flr9mh3ql, f1) == 1 && offsetof(gm_tk22flr9mh3ql, f2) == 2, "layout of `(Punct, Punct, Punct)`");
typedef struct { gm_trqfvmjtt4sij f0; uint64_t f1; uint64_t f2; uint8_t f3; uint8_t f4; uint8_t p5[6]; uint64_t f5; gm_trqfvmjtt4sij f6; } gm_tq7l3f0hgmam0;
_Static_assert(sizeof(gm_tr5vd7anjomcj) == 24 && _Alignof(gm_tr5vd7anjomcj) == 4 && offsetof(gm_tr5vd7anjomcj, f0) == 0 && offsetof(gm_tr5vd7anjomcj, f1) == 4 && offsetof(gm_tr5vd7anjomcj, f2) == 8 && offsetof(gm_tr5vd7anjomcj, f3) == 12 && offsetof(gm_tr5vd7anjomcj, f4) == 16 && offsetof(gm_tr5vd7anjomcj, f5) == 20, "layout of `Site`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tv02ib90236ti) == 40 && _Alignof(gm_tv02ib90236ti) == 8 && offsetof(gm_tv02ib90236ti, f0) == 0 && offsetof(gm_tv02ib90236ti, f1) == 1 && offsetof(gm_tv02ib90236ti, f2) == 2 && offsetof(gm_tv02ib90236ti, f3) == 3 && offsetof(gm_tv02ib90236ti, f4) == 4 && offsetof(gm_tv02ib90236ti, f5) == 8 && offsetof(gm_tv02ib90236ti, f6) == 12 && offsetof(gm_tv02ib90236ti, f7) == 16 && offsetof(gm_tv02ib90236ti, f8) == 20 && offsetof(gm_tv02ib90236ti, f9) == 24 && offsetof(gm_tv02ib90236ti, f10) == 32, "layout of `Ins`");
_Static_assert(sizeof(gm_t2nd1ludaumme) == 48 && _Alignof(gm_t2nd1ludaumme) == 8 && offsetof(gm_t2nd1ludaumme, a) == 0, "layout of `[2](u32, []u32)`");
_Static_assert(sizeof(gm_t8lghukkmnpqm) == 312 && _Alignof(gm_t8lghukkmnpqm) == 8 && offsetof(gm_t8lghukkmnpqm, f0) == 0 && offsetof(gm_t8lghukkmnpqm, f1) == 8 && offsetof(gm_t8lghukkmnpqm, f2) == 16 && offsetof(gm_t8lghukkmnpqm, f3) == 56 && offsetof(gm_t8lghukkmnpqm, f4) == 96 && offsetof(gm_t8lghukkmnpqm, f5) == 136 && offsetof(gm_t8lghukkmnpqm, f6) == 176 && offsetof(gm_t8lghukkmnpqm, f7) == 216 && offsetof(gm_t8lghukkmnpqm, f8) == 256 && offsetof(gm_t8lghukkmnpqm, f9) == 296 && offsetof(gm_t8lghukkmnpqm, f10) == 304, "layout of `Program`");
_Static_assert(sizeof(gm_thpblpa4qvek8) == 48 && _Alignof(gm_thpblpa4qvek8) == 8 && offsetof(gm_thpblpa4qvek8, f0) == 0 && offsetof(gm_thpblpa4qvek8, f1) == 24, "layout of `((u32, []u32), (u32, []u32))`");
_Static_assert(sizeof(gm_tq7l3f0hgmam0) == 112 && _Alignof(gm_tq7l3f0hgmam0) == 8 && offsetof(gm_tq7l3f0hgmam0, f0) == 0 && offsetof(gm_tq7l3f0hgmam0, f1) == 40 && offsetof(gm_tq7l3f0hgmam0, f2) == 48 && offsetof(gm_tq7l3f0hgmam0, f3) == 56 && offsetof(gm_tq7l3f0hgmam0, f4) == 57 && offsetof(gm_tq7l3f0hgmam0, f5) == 64 && offsetof(gm_tq7l3f0hgmam0, f6) == 72, "layout of `Data`");
struct gm_fr_args_of_c1jph0l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_callees_first_p3dhn5j {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 l2; /* state */
    gm_trqfvmjtt4sij l3; /* stack */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_clear_h4369ui {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_clear_r9odesb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_copied_rmmradr {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_slice_73v4ttb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_aqcnocd {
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
struct gm_fr_empty_slice_kge4ibg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_24cu14q {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_7hs67uj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_skll13c {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_finished_0clq9ft {
    gm_frame h;
    void * l0; /* p */
    uint64_t l1; /* k */
    gm_b0_1 ret;
};
struct gm_fr_fn_0gqkv67 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_7141cs9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_go5rg8b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_jn8u5vf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_size_7pdvdv1 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_inline_calls_atailsa {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* old */
    uint8_t ret;
};
struct gm_fr_is_float_mt_r8s24bo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_k5efes8 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_tbksket {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_new_ins_0iqo16j {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_new_program_scui56o {
    gm_frame h;
    gm_t8lghukkmnpqm l2; /* p */
    gm_tq7l3f0hgmam0 l12; /* d */
    gm_t8lghukkmnpqm ret;
};
struct gm_fr_note_t0021t4 {
    gm_frame h;
    gm_b0_1 ret;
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
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reached_g2hgud5 {
    gm_frame h;
    void * l0; /* p */
    gm_b16_8 l1; /* seen */
    gm_b16_8 l2; /* data_seen */
    gm_trqfvmjtt4sij l3; /* work */
    gm_trqfvmjtt4sij l4; /* pending */
    gm_trqfvmjtt4sij l25; /* out */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_regrow_22funf4 {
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
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_obl3gdc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_8hbo1q9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_splice_cchu90a {
    gm_frame h;
    void * l0; /* f */
    uint32_t l1; /* b */
    gm_tv02ib90236ti l5; /* call */
    gm_trqfvmjtt4sij l6; /* args */
    uint32_t l10; /* after */
    gm_b16_8 l17; /* values */
    gm_trqfvmjtt4sij l28; /* firsts */
    gm_trqfvmjtt4sij l29; /* seconds */
    gm_thpblpa4qvek8 l49; /* <tmp> */
    gm_t2nd1ludaumme l50; /* <tmp> */
    uint32_t ret;
};
struct gm_fr_truncate_eoppkeo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_value_kc6r7sa {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_worth_plv0qd8 {
    gm_frame h;
    uint8_t ret;
};
inline bool gm_eqo89coao8kc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqskds3peaki(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_args_of_c1jph0l(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_callees_first_p3dhn5j(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_callees_first_p3dhn5j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_clear_h4369ui(void * a0);
inline __attribute__((aligned(4))) void gm_f_clear_r9odesb(void * a0);
inline __attribute__((aligned(4))) void gm_f_copied_rmmradr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_copied_rmmradr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_copied_rmmradr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_each_ref_3kg8mjn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_each_ref_3kg8mjn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) void gm_f_each_ref_b7elllb(void * a0, void * a1, gm_closure a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_aqcnocd(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kge4ibg(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_24cu14q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_24cu14q_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_24cu14q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_skll13c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_skll13c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_skll13c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_finished_0clq9ft(void * a0, uint64_t a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_0gqkv67(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_7141cs9(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_go5rg8b(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_jn8u5vf(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) uint64_t gm_f_fn_size_7pdvdv1(void * a0);
__attribute__((aligned(4))) void gm_f_for_each_target_ceojvht(void * a0, void * a1, gm_closure a2);
__attribute__((aligned(4))) uint8_t gm_f_inline_calls_atailsa(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) uint8_t gm_f_inline_calls_atailsa_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) uint8_t gm_f_inline_calls_atailsa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_mt_r8s24bo(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_list_fill_0gfcd42(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_list_fill_0gfcd42_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_list_fill_1077kim(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_list_fill_1077kim_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_list_fill_d655727(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_list_fill_d655727_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_list_fill_kncb6ob(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_list_fill_kncb6ob_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_k5efes8(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_k5efes8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_tbksket(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_tbksket_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_jpvm0kc(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_jpvm0kc_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_new_program_scui56o(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_new_program_scui56o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_t0021t4(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_reached_g2hgud5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_reached_g2hgud5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_22funf4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_22funf4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_22funf4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_obl3gdc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_obl3gdc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_obl3gdc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_splice_cchu90a(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) uint32_t gm_f_splice_cchu90a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) uint32_t gm_f_splice_cchu90a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) void gm_f_truncate_eoppkeo(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_update_preds_3o2akde(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_update_preds_3o2akde_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_update_preds_3o2akde_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_value_kc6r7sa(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) uint8_t gm_f_worth_plv0qd8(void * a0, uint64_t a1, uint8_t a2, uint64_t a3);
extern const uint8_t gm_cdeitfka372[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_2[1] __attribute__((aligned(1)));
extern const gm_k6jf5h67kj8_t gm_k6jf5h67kj8[1] __attribute__((aligned(8)));
extern const gm_kc9i2iibg0t_t gm_kc9i2iibg0t[1] __attribute__((aligned(8)));
extern const gm_keg1hjvn27h_t gm_keg1hjvn27h[1] __attribute__((aligned(8)));
extern const gm_kgbbottinau_t gm_kgbbottinau[1] __attribute__((aligned(8)));
extern const gm_kjgls74n7fk_t gm_kjgls74n7fk[1] __attribute__((aligned(8)));
extern const char gm_srcbg7brok07hu6[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcrgc9bkquf6nr[];
inline bool gm_eqo89coao8kc(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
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
inline __attribute__((aligned(4))) void gm_f_clear_h4369ui(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_h4369ui F;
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
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_clear_r9odesb(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_r9odesb F;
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
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_copied_rmmradr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_copied_rmmradr F;
    gm_b16_8 gm_l0; /* xs */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_go2qg0b((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b0_1 t5 = gm_f_reserve_8hbo1q9((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t7 = gm_l0;
    gm_b0_1 t8 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_copied_rmmradr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_copied_rmmradr F;
    gm_b16_8 gm_l0; /* xs */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b0_1 t5 = gm_f_reserve_8hbo1q9_s8bq5vr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t7 = gm_l0;
    gm_b0_1 t8 = gm_f_extend_7hs67uj_s8bq5vr((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_copied_rmmradr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_copied_rmmradr F;
    gm_b16_8 gm_l0; /* xs */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_go2qg0b_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b0_1 t5 = gm_f_reserve_8hbo1q9_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t7 = gm_l0;
    gm_b0_1 t8 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_aqcnocd(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_aqcnocd F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kge4ibg(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_kge4ibg F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_24cu14q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_24cu14q F;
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
        gm_b0_1 t16 = gm_f_regrow_obl3gdc((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 24);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_24cu14q_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_24cu14q F;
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
        gm_b0_1 t16 = gm_f_regrow_obl3gdc_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 24);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_24cu14q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_24cu14q F;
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
        gm_b0_1 t16 = gm_f_regrow_obl3gdc_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 24);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_skll13c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_skll13c F;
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
        gm_b0_1 t16 = gm_f_regrow_22funf4((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 24);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_skll13c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_skll13c F;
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
        gm_b0_1 t16 = gm_f_regrow_22funf4_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 24);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_skll13c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_skll13c F;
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
        gm_b0_1 t16 = gm_f_regrow_22funf4_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 24);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_0gqkv67(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_0gqkv67 F;
    uint32_t gm_l0; /* j */
    GM_STACK_CHECK(&F, 38u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_callees_first_p3dhn5j *)((&F.h)->up))->l2));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_callees_first_p3dhn5j *)((&F.h)->up))->l2) + 8));
    uint32_t t4 = gm_l0;
    if ((uintptr_t)t4 >= (uintptr_t)(t3)) gm_trap_index((uintptr_t)t4, t3, gm_srcbg7brok07hu6, 95, 67);
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)t4 * 1));
    uint8_t t6 = ((t5 == ((uint8_t)0ULL)));
    if (t6) {
        void * t7 = (void *)((uint8_t *)&((struct gm_fr_callees_first_p3dhn5j *)((&F.h)->up))->l3);
        uint32_t t8 = gm_l0;
        gm_b0_1 t9 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_7141cs9(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_7141cs9 F;
    uint32_t gm_l0; /* j */
    void * gm_l1; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, (((uint8_t *)&((struct gm_fr_new_program_scui56o *)((&F.h)->up))->l2) + 176));
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)&((struct gm_fr_new_program_scui56o *)((&F.h)->up))->l2) + 176) + 8));
    uint32_t t4 = gm_l0;
    if ((uintptr_t)t4 >= (uintptr_t)(t3)) gm_trap_index((uintptr_t)t4, t3, gm_srcbg7brok07hu6, 60, 42);
    void * t5 = (void *)(((uint8_t *)t2) + (uintptr_t)t4 * 4);
    gm_l1 = t5;
    void * t6 = gm_l1;
    void * t7 = gm_l1;
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)t7));
    uint32_t r9; bool o10 = __builtin_add_overflow(t8, ((uint32_t)1ULL), &r9);
    if (o10) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 60, 42);
    uint32_t t11 = r9;
    GM_ST(uint32_t, ((uint8_t *)t6), t11);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_jn8u5vf(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_jn8u5vf F;
    uint32_t gm_l0; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_finished_0clq9ft *)((&F.h)->up))->l1));
    uint8_t t5 = ((t3 == t4));
    if (t5) {
        void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_finished_0clq9ft *)((&F.h)->up))->l0));
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 136));
        uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t6) + 136) + 8));
        uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_finished_0clq9ft *)((&F.h)->up))->l1));
        if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srcbg7brok07hu6, 175, 51);
        GM_ST(uint8_t, (((uint8_t *)t7) + (uintptr_t)t9 * 1), ((uint8_t)1));
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_mt_r8s24bo(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_float_mt_r8s24bo F;
    gm_t9qkh0rsooc8d gm_l0; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)8ULL));
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)9ULL));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)10ULL));
    gm_tk22flr9mh3ql t6;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t6 + 1), t4);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t6 + 2), t5);
    uint8_t t7 = 0;
    if (gm_eqo89coao8kc(((uint8_t *)&t6) + 0, ((uint8_t *)&t2))) t7 = 1;
    if (gm_eqo89coao8kc(((uint8_t *)&t6) + 1, ((uint8_t *)&t2))) t7 = 1;
    if (gm_eqo89coao8kc(((uint8_t *)&t6) + 2, ((uint8_t *)&t2))) t7 = 1;
    uint8_t t8 = (uint8_t)(t7);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void gm_f_list_k5efes8(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_k5efes8 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_kge4ibg();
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
inline __attribute__((aligned(4))) void gm_f_list_k5efes8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_k5efes8 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_kge4ibg();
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
inline __attribute__((aligned(4))) void gm_f_list_tbksket(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_tbksket F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_aqcnocd();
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
inline __attribute__((aligned(4))) void gm_f_list_tbksket_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_tbksket F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_aqcnocd();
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_22funf4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_22funf4 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_22funf4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_22funf4 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_22funf4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_22funf4 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_obl3gdc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_obl3gdc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_obl3gdc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_obl3gdc F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_obl3gdc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_obl3gdc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) uint32_t gm_f_value_kc6r7sa(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_value_kc6r7sa F;
    uint32_t gm_l0; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t gm_l1;
    uint32_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint32_t)4294967295ULL)));
    if (t3) {
        gm_l1 = ((uint32_t)4294967295ULL);
    } else {
        void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_splice_cchu90a *)((&F.h)->up))->l17));
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_splice_cchu90a *)((&F.h)->up))->l17) + 8));
        uint32_t t6 = gm_l0;
        if ((uintptr_t)t6 >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)t6, t5, gm_srcbg7brok07hu6, 259, 61);
        uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)t4) + (uintptr_t)t6 * 4));
        gm_l1 = t7;
    }
    uint32_t t8 = gm_l1;
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_callees_first_p3dhn5j(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_callees_first_p3dhn5j F;
    void * gm_l0; /* p */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* root */
    uint32_t gm_l7; /* k */
    GM_STACK_CHECK(&F, 474u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_go2qg0b((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t10;
    }
    {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, (((uint8_t *)t11) + 8));
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 8));
        gm_b16_8 t14 = gm_f_make_fill_jpvm0kc((void *)NULL, cx, NULL, t13, ((uint8_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_keg1hjvn27h)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t14;
    }
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_go2qg0b((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t15;
    }
    gm_l5 = ((uint64_t)0ULL);
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 8));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t17) + 8));
    gm_l4 = t18;
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = gm_l4;
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t23 = gm_l5;
                        gm_l6 = t23;
                        void * t24 = (void *)((uint8_t *)&F.l3);
                        uint64_t t25 = gm_l6;
                        if (!((uint64_t)(t25) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 90, 20);
                        uint32_t t26 = (uint32_t)t25;
                        gm_b0_1 t27 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t24, t26);
                        if (gm_unw.kind) {
                            goto gm_ll19;
                        }
                        {
                            for (;;) {
                                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint8_t t30 = (t29 > ((uint64_t)0ULL));
                                if (!t30) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t31 = GM_LD(void *, ((uint8_t *)&F.l3));
                                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                    uint64_t x36 = t33;
                                    uint64_t r34 = (uint64_t)(x36 - ((uint64_t)1ULL)); bool o35 = r34 > x36;
                                    if (o35) gm_trap("integer overflow in `-`", gm_srcbg7brok07hu6, 92, 24);
                                    uint64_t t37 = r34;
                                    if ((uintptr_t)t37 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t37, t32, gm_srcbg7brok07hu6, 92, 18);
                                    uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)t31) + (uintptr_t)t37 * 4));
                                    gm_l7 = t38;
                                    void * t39 = GM_LD(void *, ((uint8_t *)&F.l2));
                                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                    uint32_t t41 = gm_l7;
                                    if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcbg7brok07hu6, 93, 16);
                                    uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)t39) + (uintptr_t)t41 * 1));
                                    uint8_t t43 = ((t42 == ((uint8_t)0ULL)));
                                    if (t43) {
                                        void * t44 = GM_LD(void *, ((uint8_t *)&F.l2));
                                        uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                        uint32_t t46 = gm_l7;
                                        if ((uintptr_t)t46 >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)t46, t45, gm_srcbg7brok07hu6, 94, 17);
                                        GM_ST(uint8_t, (((uint8_t *)t44) + (uintptr_t)t46 * 1), ((uint8_t)1ULL));
                                        void * t47 = gm_l0;
                                        void * t48 = gm_l0;
                                        void * t49 = GM_LD(void *, (((uint8_t *)t48) + 8));
                                        void * t50 = GM_LD(void *, ((uint8_t *)t49));
                                        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t49) + 8));
                                        uint32_t t52 = gm_l7;
                                        if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_srcbg7brok07hu6, 95, 29);
                                        void * t53 = (void *)(((uint8_t *)t50) + (uintptr_t)t52 * 424);
                                        gm_closure t54 = ((gm_closure){(void *)gm_f_fn_0gqkv67, (void *)&F.h, cx});
                                        gm_b0_1 t55 = gm_f_each_ref_3kg8mjn((void *)NULL, cx, NULL, t47, t53, t54);
                                        if (gm_unw.kind) {
                                            goto gm_ll28;
                                        }
                                    } else {
                                        void * t56 = (void *)((uint8_t *)&F.l3);
                                        gm_t9805qtonbsag t57 = gm_f_pop_570g79n(t56);
                                        void * t58 = GM_LD(void *, ((uint8_t *)&F.l2));
                                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                        uint32_t t60 = gm_l7;
                                        if ((uintptr_t)t60 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t60, t59, gm_srcbg7brok07hu6, 98, 20);
                                        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)t58) + (uintptr_t)t60 * 1));
                                        uint8_t t62 = ((t61 == ((uint8_t)1ULL)));
                                        if (t62) {
                                            void * t63 = GM_LD(void *, ((uint8_t *)&F.l2));
                                            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                            uint32_t t65 = gm_l7;
                                            if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_srcbg7brok07hu6, 99, 21);
                                            GM_ST(uint8_t, (((uint8_t *)t63) + (uintptr_t)t65 * 1), ((uint8_t)2ULL));
                                            void * t66 = (void *)((uint8_t *)&F.l1);
                                            uint32_t t67 = gm_l7;
                                            gm_b0_1 t68 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t66, t67);
                                            if (gm_unw.kind) {
                                                goto gm_ll28;
                                            }
                                        }
                                    }
                                }
gm_lb8:;
                            }
                        }
                        goto gm_ls69;
gm_ll28:;
                        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) {
                        gm_unw.kind = GM_NONE; goto gm_lb6; }
                        if (gm_unw.kind == GM_CONTINUE) {
                        gm_unw.kind = GM_NONE; goto gm_lb8; }
                        }
                        goto gm_ll19;
gm_ls69:;
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 89, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t70 = gm_l5;
            uint64_t t71 = (uint64_t)((uint64_t)t70 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t71;
        }
    }
    goto gm_ls72;
gm_ll19:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls72:;
gm_lb1:;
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
__attribute__((aligned(4))) void gm_f_callees_first_p3dhn5j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_callees_first_p3dhn5j F;
    void * gm_l0; /* p */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* root */
    uint32_t gm_l7; /* k */
    GM_STACK_CHECK(&F, 474u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_go2qg0b_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t10;
    }
    {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, (((uint8_t *)t11) + 8));
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 8));
        gm_b16_8 t14 = gm_f_make_fill_jpvm0kc_sso7d0d((void *)NULL, cx, NULL, t13, ((uint8_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_keg1hjvn27h)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t14;
    }
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_go2qg0b_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t15;
    }
    gm_l5 = ((uint64_t)0ULL);
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 8));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t17) + 8));
    gm_l4 = t18;
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = gm_l4;
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t23 = gm_l5;
                        gm_l6 = t23;
                        void * t24 = (void *)((uint8_t *)&F.l3);
                        uint64_t t25 = gm_l6;
                        if (!((uint64_t)(t25) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 90, 20);
                        uint32_t t26 = (uint32_t)t25;
                        gm_b0_1 t27 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t24, t26);
                        if (gm_unw.kind) {
                            goto gm_ll19;
                        }
                        {
                            for (;;) {
                                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint8_t t30 = (t29 > ((uint64_t)0ULL));
                                if (!t30) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t31 = GM_LD(void *, ((uint8_t *)&F.l3));
                                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                    uint64_t x36 = t33;
                                    uint64_t r34 = (uint64_t)(x36 - ((uint64_t)1ULL)); bool o35 = r34 > x36;
                                    if (o35) gm_trap("integer overflow in `-`", gm_srcbg7brok07hu6, 92, 24);
                                    uint64_t t37 = r34;
                                    if ((uintptr_t)t37 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t37, t32, gm_srcbg7brok07hu6, 92, 18);
                                    uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)t31) + (uintptr_t)t37 * 4));
                                    gm_l7 = t38;
                                    void * t39 = GM_LD(void *, ((uint8_t *)&F.l2));
                                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                    uint32_t t41 = gm_l7;
                                    if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcbg7brok07hu6, 93, 16);
                                    uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)t39) + (uintptr_t)t41 * 1));
                                    uint8_t t43 = ((t42 == ((uint8_t)0ULL)));
                                    if (t43) {
                                        void * t44 = GM_LD(void *, ((uint8_t *)&F.l2));
                                        uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                        uint32_t t46 = gm_l7;
                                        if ((uintptr_t)t46 >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)t46, t45, gm_srcbg7brok07hu6, 94, 17);
                                        GM_ST(uint8_t, (((uint8_t *)t44) + (uintptr_t)t46 * 1), ((uint8_t)1ULL));
                                        void * t47 = gm_l0;
                                        void * t48 = gm_l0;
                                        void * t49 = GM_LD(void *, (((uint8_t *)t48) + 8));
                                        void * t50 = GM_LD(void *, ((uint8_t *)t49));
                                        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t49) + 8));
                                        uint32_t t52 = gm_l7;
                                        if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_srcbg7brok07hu6, 95, 29);
                                        void * t53 = (void *)(((uint8_t *)t50) + (uintptr_t)t52 * 424);
                                        gm_closure t54 = ((gm_closure){(void *)gm_f_fn_0gqkv67, (void *)&F.h, cx});
                                        gm_b0_1 t55 = gm_f_each_ref_3kg8mjn_sso7d0d((void *)NULL, cx, NULL, t47, t53, t54);
                                        if (gm_unw.kind) {
                                            goto gm_ll28;
                                        }
                                    } else {
                                        void * t56 = (void *)((uint8_t *)&F.l3);
                                        gm_t9805qtonbsag t57 = gm_f_pop_570g79n(t56);
                                        void * t58 = GM_LD(void *, ((uint8_t *)&F.l2));
                                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                        uint32_t t60 = gm_l7;
                                        if ((uintptr_t)t60 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t60, t59, gm_srcbg7brok07hu6, 98, 20);
                                        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)t58) + (uintptr_t)t60 * 1));
                                        uint8_t t62 = ((t61 == ((uint8_t)1ULL)));
                                        if (t62) {
                                            void * t63 = GM_LD(void *, ((uint8_t *)&F.l2));
                                            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                            uint32_t t65 = gm_l7;
                                            if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_srcbg7brok07hu6, 99, 21);
                                            GM_ST(uint8_t, (((uint8_t *)t63) + (uintptr_t)t65 * 1), ((uint8_t)2ULL));
                                            void * t66 = (void *)((uint8_t *)&F.l1);
                                            uint32_t t67 = gm_l7;
                                            gm_b0_1 t68 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t66, t67);
                                            if (gm_unw.kind) {
                                                goto gm_ll28;
                                            }
                                        }
                                    }
                                }
gm_lb8:;
                            }
                        }
                        goto gm_ls69;
gm_ll28:;
                        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) {
                        gm_unw.kind = GM_NONE; goto gm_lb6; }
                        if (gm_unw.kind == GM_CONTINUE) {
                        gm_unw.kind = GM_NONE; goto gm_lb8; }
                        }
                        goto gm_ll19;
gm_ls69:;
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 89, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t70 = gm_l5;
            uint64_t t71 = (uint64_t)((uint64_t)t70 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t71;
        }
    }
    goto gm_ls72;
gm_ll19:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls72:;
gm_lb1:;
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
inline __attribute__((aligned(4))) void gm_f_finished_0clq9ft(void * a0, uint64_t a1, void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_finished_0clq9ft F;
    void * gm_l2; /* f */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_terja4da2tj6r gm_l5; /* s */
    void * gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 377u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    void * t7 = F.l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 56));
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 56) + 8));
    uint64_t t10 = F.l1;
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcbg7brok07hu6, 171, 5);
    void * t11 = gm_l2;
    uint64_t t12 = gm_f_fn_size_7pdvdv1(t11);
    GM_ST(uint64_t, (((uint8_t *)t8) + (uintptr_t)t10 * 8), t12);
    void * t13 = F.l0;
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 96));
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 96) + 8));
    uint64_t t16 = F.l1;
    if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcbg7brok07hu6, 172, 5);
    GM_ST(uint64_t, (((uint8_t *)t14) + (uintptr_t)t16 * 8), ((uint64_t)0ULL));
    void * t17 = gm_l2;
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 168));
    gm_l3 = t18;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l4;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t25 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t23) + (uintptr_t)t25 * 24), 24);
                        void * t26 = F.l0;
                        void * t27 = GM_LD(void *, (((uint8_t *)t26) + 96));
                        uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t26) + 96) + 8));
                        uint64_t t29 = F.l1;
                        if ((uintptr_t)t29 >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)t29, t28, gm_srcbg7brok07hu6, 173, 24);
                        void * t30 = (void *)(((uint8_t *)t27) + (uintptr_t)t29 * 8);
                        gm_l6 = t30;
                        void * t31 = gm_l6;
                        void * t32 = gm_l6;
                        uint64_t t33 = GM_LD(uint64_t, ((uint8_t *)t32));
                        uint64_t t34 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                        uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
                        if (o36) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 173, 24);
                        uint64_t t37 = r35;
                        GM_ST(uint64_t, ((uint8_t *)t31), t37);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 173, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t38 = gm_l4;
            uint64_t t39 = (uint64_t)((uint64_t)t38 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t39;
        }
    }
gm_lb1:;
    void * t40 = F.l0;
    void * t41 = GM_LD(void *, (((uint8_t *)t40) + 136));
    uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t40) + 136) + 8));
    uint64_t t43 = F.l1;
    if ((uintptr_t)t43 >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)t43, t42, gm_srcbg7brok07hu6, 174, 5);
    GM_ST(uint8_t, (((uint8_t *)t41) + (uintptr_t)t43 * 1), ((uint8_t)0));
    void * t44 = F.l0;
    void * t45 = gm_l2;
    gm_closure t46 = ((gm_closure){(void *)gm_f_fn_jn8u5vf, (void *)&F.h, cx});
    gm_f_each_ref_b7elllb(t44, t45, t46);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_0gqkv67(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_7141cs9(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_go5rg8b(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_go5rg8b F;
    uint32_t gm_l0; /* s */
    uint64_t gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 222u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = ((uint64_t)0ULL);
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_splice_cchu90a *)((&F.h)->up))->l0));
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 88));
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 88) + 8));
    uint32_t t10 = gm_l0;
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcbg7brok07hu6, 242, 77);
    uint64_t t11 = GM_LD(uint64_t, (((((uint8_t *)t8) + (uintptr_t)t10 * 88) + 40) + 8));
    gm_l1 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l2;
            uint64_t t13 = gm_l1;
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t15 = gm_l2;
                        gm_l3 = t15;
                        void * t16 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_splice_cchu90a *)((&F.h)->up))->l0));
                        void * t17 = GM_LD(void *, (((uint8_t *)t16) + 88));
                        uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 88) + 8));
                        uint32_t t19 = gm_l0;
                        if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcbg7brok07hu6, 242, 104);
                        void * t20 = GM_LD(void *, ((((uint8_t *)t17) + (uintptr_t)t19 * 88) + 40));
                        uint64_t t21 = GM_LD(uint64_t, (((((uint8_t *)t17) + (uintptr_t)t19 * 88) + 40) + 8));
                        uint64_t t22 = gm_l3;
                        if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcbg7brok07hu6, 242, 104);
                        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)t20) + (uintptr_t)t22 * 4));
                        uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_splice_cchu90a *)((&F.h)->up))->l1));
                        uint8_t t25 = ((t23 == t24));
                        if (t25) {
                            void * t26 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_splice_cchu90a *)((&F.h)->up))->l0));
                            void * t27 = GM_LD(void *, (((uint8_t *)t26) + 88));
                            uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t26) + 88) + 8));
                            uint32_t t29 = gm_l0;
                            if ((uintptr_t)t29 >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)t29, t28, gm_srcbg7brok07hu6, 242, 132);
                            void * t30 = GM_LD(void *, ((((uint8_t *)t27) + (uintptr_t)t29 * 88) + 40));
                            uint64_t t31 = GM_LD(uint64_t, (((((uint8_t *)t27) + (uintptr_t)t29 * 88) + 40) + 8));
                            uint64_t t32 = gm_l3;
                            if ((uintptr_t)t32 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t32, t31, gm_srcbg7brok07hu6, 242, 132);
                            uint32_t t33 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_splice_cchu90a *)((&F.h)->up))->l10));
                            GM_ST(uint32_t, (((uint8_t *)t30) + (uintptr_t)t32 * 4), t33);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 242, 65);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t34 = gm_l2;
            uint64_t t35 = (uint64_t)((uint64_t)t34 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t35;
        }
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_jn8u5vf(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) uint64_t gm_f_fn_size_7pdvdv1(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_size_7pdvdv1 F;
    void * gm_l0; /* f */
    uint64_t gm_l1; /* n */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* b */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 376u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l8;
    gm_l1 = ((uint64_t)0ULL);
    void * t33 = gm_l0;
    gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)t33) + 128));
    gm_l2 = t34;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t35 = gm_l3;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t40 = gm_l3;
                {
                    {
                        uint32_t t41 = GM_LD(uint32_t, (((uint8_t *)t38) + (uintptr_t)t40 * 4));
                        gm_l4 = t41;
                        void * t42 = gm_l0;
                        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 88));
                        uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 88) + 8));
                        uint32_t t45 = gm_l4;
                        if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srcbg7brok07hu6, 156, 18);
                        gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t43) + (uintptr_t)t45 * 88));
                        gm_l5 = t46;
                        gm_l6 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t47 = gm_l6;
                                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint8_t t49 = (t47 < t48);
                                if (!t49) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t50 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t52 = gm_l6;
                                    {
                                        {
                                            uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)t50) + (uintptr_t)t52 * 4));
                                            gm_l7 = t53;
                                            uint64_t t54 = gm_l1;
                                            void * t55 = gm_l0;
                                            void * t56 = GM_LD(void *, (((uint8_t *)t55) + 8));
                                            uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t55) + 8) + 8));
                                            uint32_t t58 = gm_l7;
                                            if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcbg7brok07hu6, 157, 24);
                                            {
                                                {
                                                    {
                                                        {
                                                            uint8_t t59 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)1ULL));
                                                            if (!t60) {
                                                                goto gm_lb14;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb14:;
                                                        {
                                                            uint8_t t61 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t62 = (uint8_t)(t61 == ((uint8_t)2ULL));
                                                            if (!t62) {
                                                                goto gm_lb15;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb15:;
                                                        {
                                                            uint8_t t63 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)3ULL));
                                                            if (!t64) {
                                                                goto gm_lb16;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb16:;
                                                        {
                                                            uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)4ULL));
                                                            if (!t66) {
                                                                goto gm_lb17;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb17:;
                                                        {
                                                            uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)6ULL));
                                                            if (!t68) {
                                                                goto gm_lb18;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb18:;
                                                        {
                                                            uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)7ULL));
                                                            if (!t70) {
                                                                goto gm_lb19;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb19:;
                                                        {
                                                            uint8_t t71 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t72 = (uint8_t)(t71 == ((uint8_t)0ULL));
                                                            if (!t72) {
                                                                goto gm_lb20;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb20:;
                                                        {
                                                            uint8_t t73 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t74 = (uint8_t)(t73 == ((uint8_t)8ULL));
                                                            if (!t74) {
                                                                goto gm_lb21;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb21:;
                                                        {
                                                            uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)66ULL));
                                                            if (!t76) {
                                                                goto gm_lb22;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb22:;
                                                        {
                                                            uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)72ULL));
                                                            if (!t78) {
                                                                goto gm_lb23;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb23:;
                                                        {
                                                            uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)79ULL));
                                                            if (!t80) {
                                                                goto gm_lb24;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb24:;
                                                        {
                                                            uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t82 = (uint8_t)(t81 == ((uint8_t)80ULL));
                                                            if (!t82) {
                                                                goto gm_lb25;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb25:;
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                    gm_l8 = ((uint64_t)0ULL);
                                                    goto gm_lb11;
                                                }
gm_lb12:;
                                                {
                                                    uint8_t t83 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)65ULL));
                                                    if (!t84) {
                                                        goto gm_lb26;
                                                    }
                                                    gm_l8 = ((uint64_t)4ULL);
                                                    goto gm_lb11;
                                                }
gm_lb26:;
                                                {
                                                    {
                                                        {
                                                            uint8_t t85 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)47ULL));
                                                            if (!t86) {
                                                                goto gm_lb29;
                                                            }
                                                            goto gm_lb28;
                                                        }
gm_lb29:;
                                                        {
                                                            uint8_t t87 = GM_LD(uint8_t, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 0));
                                                            uint8_t t88 = (uint8_t)(t87 == ((uint8_t)48ULL));
                                                            if (!t88) {
                                                                goto gm_lb30;
                                                            }
                                                            goto gm_lb28;
                                                        }
gm_lb30:;
                                                        goto gm_lb27;
                                                    }
gm_lb28:;
                                                    gm_l8 = ((uint64_t)2ULL);
                                                    goto gm_lb11;
                                                }
gm_lb27:;
                                                {
                                                    gm_l8 = ((uint64_t)1ULL);
                                                    goto gm_lb11;
                                                }
gm_lb31:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 157, 18);
                                            }
gm_lb11:;
                                            uint64_t t89 = gm_l8;
                                            uint64_t r90; bool o91 = __builtin_add_overflow(t54, t89, &r90);
                                            if (o91) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 157, 13);
                                            uint64_t t92 = r90;
                                            gm_l1 = t92;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 156, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t93 = gm_l6;
                                uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
                                gm_l6 = t94;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 155, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t95 = gm_l3;
            uint64_t t96 = (uint64_t)((uint64_t)t95 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t96;
        }
    }
gm_lb1:;
    uint64_t t97 = gm_l1;
    F.ret = t97;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_inline_calls_atailsa(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2) {
    struct gm_fr_inline_calls_atailsa F;
    void * gm_l0; /* p */
    void * gm_l1; /* f */
    uint64_t gm_l2; /* at */
    uint8_t gm_l3; /* any */
    uint8_t gm_l4; /* never_returns */
    uint64_t gm_l5; /* size */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* first */
    uint32_t gm_l10; /* b */
    uint64_t gm_l11; /* k */
    void * gm_l12; /* i */
    uint64_t gm_l13; /* s */
    uint64_t gm_l14; /* c */
    GM_STACK_CHECK(&F, 862u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_l3 = ((uint8_t)0);
    gm_l4 = ((uint8_t)0);
    void * t10 = gm_l1;
    uint64_t t11 = gm_f_fn_size_7pdvdv1(t10);
    gm_l5 = t11;
    {
        void * t12 = gm_l1;
        memmove(((uint8_t *)&F.l6), (((uint8_t *)t12) + 128), 40);
    }
    {
        void * t13 = gm_l1;
        gm_trqfvmjtt4sij t14;
        gm_f_list_go2qg0b((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t13) + 128), t14);
    }
    void * t15 = gm_l1;
    void * t16 = (void *)(((uint8_t *)t15) + 128);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
    gm_b0_1 t18 = gm_f_reserve_8hbo1q9((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_l7 = t19;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l8;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t25 = gm_l8;
                {
                    {
                        uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)t23) + (uintptr_t)t25 * 4));
                        gm_l9 = t26;
                        uint32_t t27 = gm_l9;
                        gm_l10 = t27;
                        void * t28 = gm_l1;
                        void * t29 = (void *)(((uint8_t *)t28) + 128);
                        uint32_t t30 = gm_l10;
                        gm_b0_1 t31 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t29, t30);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l11 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t32 = gm_l11;
                                void * t33 = gm_l1;
                                void * t34 = GM_LD(void *, (((uint8_t *)t33) + 88));
                                uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 88) + 8));
                                uint32_t t36 = gm_l10;
                                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srcbg7brok07hu6, 203, 19);
                                uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t34) + (uintptr_t)t36 * 88) + 8));
                                uint8_t t38 = (t32 < t37);
                                if (!t38) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t39 = gm_l1;
                                    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 8));
                                    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 8) + 8));
                                    void * t42 = gm_l1;
                                    void * t43 = GM_LD(void *, (((uint8_t *)t42) + 88));
                                    uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 88) + 8));
                                    uint32_t t45 = gm_l10;
                                    if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srcbg7brok07hu6, 204, 25);
                                    void * t46 = GM_LD(void *, (((uint8_t *)t43) + (uintptr_t)t45 * 88));
                                    uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 88) + 8));
                                    uint64_t t48 = gm_l11;
                                    if ((uintptr_t)t48 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t48, t47, gm_srcbg7brok07hu6, 204, 25);
                                    uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)t46) + (uintptr_t)t48 * 4));
                                    if ((uintptr_t)t49 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t49, t41, gm_srcbg7brok07hu6, 204, 19);
                                    void * t50 = (void *)(((uint8_t *)t40) + (uintptr_t)t49 * 40);
                                    gm_l12 = t50;
                                    uint64_t t51 = gm_l11;
                                    uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                                    if (o53) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 205, 13);
                                    uint64_t t54 = r52;
                                    gm_l11 = t54;
                                    void * t55 = gm_l12;
                                    gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t55));
                                    uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&t56) + 0));
                                    uint8_t t58 = (uint8_t)(!(t57 == ((uint8_t)65ULL)));
                                    gm_t9qkh0rsooc8d t59;
                                    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)65ULL));
                                    if (t58) {
                                        gm_l15 = ((uint8_t)1);
                                    } else {
                                        void * t60 = gm_l12;
                                        uint32_t t61 = GM_LD(uint32_t, (((uint8_t *)t60) + 8));
                                        uint8_t t62 = (!(t61 == ((uint32_t)4294967295ULL)));
                                        gm_l15 = t62;
                                    }
                                    uint8_t t63 = gm_l15;
                                    if (t63) {
                                        goto gm_lb8;
                                    }
                                    void * t64 = gm_l12;
                                    int64_t t65 = GM_LD(int64_t, (((uint8_t *)t64) + 32));
                                    if (!((int64_t)(t65) >= 0)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 207, 18);
                                    uint64_t t66 = (uint64_t)t65;
                                    gm_l13 = t66;
                                    uint64_t t67 = gm_l13;
                                    void * t68 = gm_l0;
                                    uint64_t t69 = GM_LD(uint64_t, ((((uint8_t *)t68) + 16) + 8));
                                    uint8_t t70 = (t67 >= t69);
                                    if (t70) {
                                        gm_l16 = ((uint8_t)1);
                                    } else {
                                        void * t71 = gm_l0;
                                        void * t72 = GM_LD(void *, (((uint8_t *)t71) + 16));
                                        uint64_t t73 = GM_LD(uint64_t, ((((uint8_t *)t71) + 16) + 8));
                                        uint64_t t74 = gm_l13;
                                        if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_srcbg7brok07hu6, 208, 36);
                                        uint32_t t75 = GM_LD(uint32_t, (((uint8_t *)t72) + (uintptr_t)t74 * 4));
                                        uint8_t t76 = ((t75 == ((uint32_t)4294967295ULL)));
                                        gm_l16 = t76;
                                    }
                                    uint8_t t77 = gm_l16;
                                    if (t77) {
                                        goto gm_lb8;
                                    }
                                    void * t78 = gm_l0;
                                    void * t79 = GM_LD(void *, (((uint8_t *)t78) + 16));
                                    uint64_t t80 = GM_LD(uint64_t, ((((uint8_t *)t78) + 16) + 8));
                                    uint64_t t81 = gm_l13;
                                    if ((uintptr_t)t81 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t81, t80, gm_srcbg7brok07hu6, 209, 24);
                                    uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)t79) + (uintptr_t)t81 * 4));
                                    uint64_t t83 = (uint64_t)t82;
                                    gm_l14 = t83;
                                    uint64_t t84 = gm_l14;
                                    uint64_t t85 = gm_l2;
                                    uint8_t t86 = ((t84 == t85));
                                    if (t86) {
                                        gm_l17 = ((uint8_t)1);
                                    } else {
                                        void * t87 = gm_l0;
                                        uint64_t t88 = gm_l14;
                                        void * t89 = gm_l1;
                                        void * t90 = GM_LD(void *, (((uint8_t *)t89) + 88));
                                        uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t89) + 88) + 8));
                                        uint32_t t92 = gm_l10;
                                        if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcbg7brok07hu6, 210, 42);
                                        uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t90) + (uintptr_t)t92 * 88) + 80));
                                        uint64_t t94 = gm_l5;
                                        uint8_t t95 = gm_f_worth_plv0qd8(t87, t88, t93, t94);
                                        uint8_t t96 = (uint8_t)!t95;
                                        gm_l17 = t96;
                                    }
                                    uint8_t t97 = gm_l17;
                                    if (t97) {
                                        goto gm_lb8;
                                    }
                                    uint64_t t98 = gm_l5;
                                    void * t99 = gm_l0;
                                    void * t100 = GM_LD(void *, (((uint8_t *)t99) + 56));
                                    uint64_t t101 = GM_LD(uint64_t, ((((uint8_t *)t99) + 56) + 8));
                                    uint64_t t102 = gm_l14;
                                    if ((uintptr_t)t102 >= (uintptr_t)(t101)) gm_trap_index((uintptr_t)t102, t101, gm_srcbg7brok07hu6, 211, 21);
                                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)t100) + (uintptr_t)t102 * 8));
                                    uint64_t r104; bool o105 = __builtin_add_overflow(t98, t103, &r104);
                                    if (o105) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 211, 13);
                                    uint64_t t106 = r104;
                                    gm_l5 = t106;
                                    void * t107 = gm_l1;
                                    uint32_t t108 = gm_l10;
                                    uint64_t t109 = gm_l11;
                                    uint64_t x112 = t109;
                                    uint64_t r110 = (uint64_t)(x112 - ((uint64_t)1ULL)); bool o111 = r110 > x112;
                                    if (o111) gm_trap("integer overflow in `-`", gm_srcbg7brok07hu6, 212, 29);
                                    uint64_t t113 = r110;
                                    void * t114 = gm_l0;
                                    void * t115 = GM_LD(void *, (((uint8_t *)t114) + 8));
                                    void * t116 = GM_LD(void *, ((uint8_t *)t115));
                                    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)t115) + 8));
                                    uint64_t t118 = gm_l14;
                                    if ((uintptr_t)t118 >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)t118, t117, gm_srcbg7brok07hu6, 212, 37);
                                    void * t119 = (void *)(((uint8_t *)t116) + (uintptr_t)t118 * 424);
                                    uint32_t t120 = gm_f_splice_cchu90a((void *)NULL, cx, NULL, t107, t108, t113, t119);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l10 = t120;
                                    gm_l11 = ((uint64_t)0ULL);
                                    gm_l3 = ((uint8_t)1);
                                    void * t121 = gm_l1;
                                    void * t122 = GM_LD(void *, (((uint8_t *)t121) + 88));
                                    uint64_t t123 = GM_LD(uint64_t, ((((uint8_t *)t121) + 88) + 8));
                                    uint32_t t124 = gm_l10;
                                    if ((uintptr_t)t124 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t124, t123, gm_srcbg7brok07hu6, 215, 16);
                                    uint64_t t125 = GM_LD(uint64_t, (((((uint8_t *)t122) + (uintptr_t)t124 * 88) + 40) + 8));
                                    uint8_t t126 = ((t125 == ((uint64_t)0ULL)));
                                    if (t126) {
                                        gm_l4 = ((uint8_t)1);
                                    }
                                }
gm_lb8:;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 199, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t127 = gm_l8;
            uint64_t t128 = (uint64_t)((uint64_t)t127 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t128;
        }
    }
gm_lb1:;
    uint8_t t129 = gm_l4;
    if (t129) {
        void * t130 = gm_l1;
        gm_b0_1 t131 = gm_f_update_preds_3o2akde((void *)NULL, cx, NULL, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t132 = gm_l3;
    F.ret = t132;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_inline_calls_atailsa_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2) {
    struct gm_fr_inline_calls_atailsa F;
    void * gm_l0; /* p */
    void * gm_l1; /* f */
    uint64_t gm_l2; /* at */
    uint8_t gm_l3; /* any */
    uint8_t gm_l4; /* never_returns */
    uint64_t gm_l5; /* size */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* first */
    uint32_t gm_l10; /* b */
    uint64_t gm_l11; /* k */
    void * gm_l12; /* i */
    uint64_t gm_l13; /* s */
    uint64_t gm_l14; /* c */
    GM_STACK_CHECK(&F, 862u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_l3 = ((uint8_t)0);
    gm_l4 = ((uint8_t)0);
    void * t10 = gm_l1;
    uint64_t t11 = gm_f_fn_size_7pdvdv1(t10);
    gm_l5 = t11;
    {
        void * t12 = gm_l1;
        memmove(((uint8_t *)&F.l6), (((uint8_t *)t12) + 128), 40);
    }
    {
        void * t13 = gm_l1;
        gm_trqfvmjtt4sij t14;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t13) + 128), t14);
    }
    void * t15 = gm_l1;
    void * t16 = (void *)(((uint8_t *)t15) + 128);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
    gm_b0_1 t18 = gm_f_reserve_8hbo1q9_s8bq5vr((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_l7 = t19;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l8;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t25 = gm_l8;
                {
                    {
                        uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)t23) + (uintptr_t)t25 * 4));
                        gm_l9 = t26;
                        uint32_t t27 = gm_l9;
                        gm_l10 = t27;
                        void * t28 = gm_l1;
                        void * t29 = (void *)(((uint8_t *)t28) + 128);
                        uint32_t t30 = gm_l10;
                        gm_b0_1 t31 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t29, t30);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l11 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t32 = gm_l11;
                                void * t33 = gm_l1;
                                void * t34 = GM_LD(void *, (((uint8_t *)t33) + 88));
                                uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 88) + 8));
                                uint32_t t36 = gm_l10;
                                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srcbg7brok07hu6, 203, 19);
                                uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t34) + (uintptr_t)t36 * 88) + 8));
                                uint8_t t38 = (t32 < t37);
                                if (!t38) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t39 = gm_l1;
                                    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 8));
                                    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 8) + 8));
                                    void * t42 = gm_l1;
                                    void * t43 = GM_LD(void *, (((uint8_t *)t42) + 88));
                                    uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 88) + 8));
                                    uint32_t t45 = gm_l10;
                                    if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srcbg7brok07hu6, 204, 25);
                                    void * t46 = GM_LD(void *, (((uint8_t *)t43) + (uintptr_t)t45 * 88));
                                    uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 88) + 8));
                                    uint64_t t48 = gm_l11;
                                    if ((uintptr_t)t48 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t48, t47, gm_srcbg7brok07hu6, 204, 25);
                                    uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)t46) + (uintptr_t)t48 * 4));
                                    if ((uintptr_t)t49 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t49, t41, gm_srcbg7brok07hu6, 204, 19);
                                    void * t50 = (void *)(((uint8_t *)t40) + (uintptr_t)t49 * 40);
                                    gm_l12 = t50;
                                    uint64_t t51 = gm_l11;
                                    uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                                    if (o53) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 205, 13);
                                    uint64_t t54 = r52;
                                    gm_l11 = t54;
                                    void * t55 = gm_l12;
                                    gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t55));
                                    uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&t56) + 0));
                                    uint8_t t58 = (uint8_t)(!(t57 == ((uint8_t)65ULL)));
                                    gm_t9qkh0rsooc8d t59;
                                    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)65ULL));
                                    if (t58) {
                                        gm_l15 = ((uint8_t)1);
                                    } else {
                                        void * t60 = gm_l12;
                                        uint32_t t61 = GM_LD(uint32_t, (((uint8_t *)t60) + 8));
                                        uint8_t t62 = (!(t61 == ((uint32_t)4294967295ULL)));
                                        gm_l15 = t62;
                                    }
                                    uint8_t t63 = gm_l15;
                                    if (t63) {
                                        goto gm_lb8;
                                    }
                                    void * t64 = gm_l12;
                                    int64_t t65 = GM_LD(int64_t, (((uint8_t *)t64) + 32));
                                    if (!((int64_t)(t65) >= 0)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 207, 18);
                                    uint64_t t66 = (uint64_t)t65;
                                    gm_l13 = t66;
                                    uint64_t t67 = gm_l13;
                                    void * t68 = gm_l0;
                                    uint64_t t69 = GM_LD(uint64_t, ((((uint8_t *)t68) + 16) + 8));
                                    uint8_t t70 = (t67 >= t69);
                                    if (t70) {
                                        gm_l16 = ((uint8_t)1);
                                    } else {
                                        void * t71 = gm_l0;
                                        void * t72 = GM_LD(void *, (((uint8_t *)t71) + 16));
                                        uint64_t t73 = GM_LD(uint64_t, ((((uint8_t *)t71) + 16) + 8));
                                        uint64_t t74 = gm_l13;
                                        if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_srcbg7brok07hu6, 208, 36);
                                        uint32_t t75 = GM_LD(uint32_t, (((uint8_t *)t72) + (uintptr_t)t74 * 4));
                                        uint8_t t76 = ((t75 == ((uint32_t)4294967295ULL)));
                                        gm_l16 = t76;
                                    }
                                    uint8_t t77 = gm_l16;
                                    if (t77) {
                                        goto gm_lb8;
                                    }
                                    void * t78 = gm_l0;
                                    void * t79 = GM_LD(void *, (((uint8_t *)t78) + 16));
                                    uint64_t t80 = GM_LD(uint64_t, ((((uint8_t *)t78) + 16) + 8));
                                    uint64_t t81 = gm_l13;
                                    if ((uintptr_t)t81 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t81, t80, gm_srcbg7brok07hu6, 209, 24);
                                    uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)t79) + (uintptr_t)t81 * 4));
                                    uint64_t t83 = (uint64_t)t82;
                                    gm_l14 = t83;
                                    uint64_t t84 = gm_l14;
                                    uint64_t t85 = gm_l2;
                                    uint8_t t86 = ((t84 == t85));
                                    if (t86) {
                                        gm_l17 = ((uint8_t)1);
                                    } else {
                                        void * t87 = gm_l0;
                                        uint64_t t88 = gm_l14;
                                        void * t89 = gm_l1;
                                        void * t90 = GM_LD(void *, (((uint8_t *)t89) + 88));
                                        uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t89) + 88) + 8));
                                        uint32_t t92 = gm_l10;
                                        if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcbg7brok07hu6, 210, 42);
                                        uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t90) + (uintptr_t)t92 * 88) + 80));
                                        uint64_t t94 = gm_l5;
                                        uint8_t t95 = gm_f_worth_plv0qd8(t87, t88, t93, t94);
                                        uint8_t t96 = (uint8_t)!t95;
                                        gm_l17 = t96;
                                    }
                                    uint8_t t97 = gm_l17;
                                    if (t97) {
                                        goto gm_lb8;
                                    }
                                    uint64_t t98 = gm_l5;
                                    void * t99 = gm_l0;
                                    void * t100 = GM_LD(void *, (((uint8_t *)t99) + 56));
                                    uint64_t t101 = GM_LD(uint64_t, ((((uint8_t *)t99) + 56) + 8));
                                    uint64_t t102 = gm_l14;
                                    if ((uintptr_t)t102 >= (uintptr_t)(t101)) gm_trap_index((uintptr_t)t102, t101, gm_srcbg7brok07hu6, 211, 21);
                                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)t100) + (uintptr_t)t102 * 8));
                                    uint64_t r104; bool o105 = __builtin_add_overflow(t98, t103, &r104);
                                    if (o105) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 211, 13);
                                    uint64_t t106 = r104;
                                    gm_l5 = t106;
                                    void * t107 = gm_l1;
                                    uint32_t t108 = gm_l10;
                                    uint64_t t109 = gm_l11;
                                    uint64_t x112 = t109;
                                    uint64_t r110 = (uint64_t)(x112 - ((uint64_t)1ULL)); bool o111 = r110 > x112;
                                    if (o111) gm_trap("integer overflow in `-`", gm_srcbg7brok07hu6, 212, 29);
                                    uint64_t t113 = r110;
                                    void * t114 = gm_l0;
                                    void * t115 = GM_LD(void *, (((uint8_t *)t114) + 8));
                                    void * t116 = GM_LD(void *, ((uint8_t *)t115));
                                    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)t115) + 8));
                                    uint64_t t118 = gm_l14;
                                    if ((uintptr_t)t118 >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)t118, t117, gm_srcbg7brok07hu6, 212, 37);
                                    void * t119 = (void *)(((uint8_t *)t116) + (uintptr_t)t118 * 424);
                                    uint32_t t120 = gm_f_splice_cchu90a_s8bq5vr((void *)NULL, cx, NULL, t107, t108, t113, t119);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l10 = t120;
                                    gm_l11 = ((uint64_t)0ULL);
                                    gm_l3 = ((uint8_t)1);
                                    void * t121 = gm_l1;
                                    void * t122 = GM_LD(void *, (((uint8_t *)t121) + 88));
                                    uint64_t t123 = GM_LD(uint64_t, ((((uint8_t *)t121) + 88) + 8));
                                    uint32_t t124 = gm_l10;
                                    if ((uintptr_t)t124 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t124, t123, gm_srcbg7brok07hu6, 215, 16);
                                    uint64_t t125 = GM_LD(uint64_t, (((((uint8_t *)t122) + (uintptr_t)t124 * 88) + 40) + 8));
                                    uint8_t t126 = ((t125 == ((uint64_t)0ULL)));
                                    if (t126) {
                                        gm_l4 = ((uint8_t)1);
                                    }
                                }
gm_lb8:;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 199, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t127 = gm_l8;
            uint64_t t128 = (uint64_t)((uint64_t)t127 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t128;
        }
    }
gm_lb1:;
    uint8_t t129 = gm_l4;
    if (t129) {
        void * t130 = gm_l1;
        gm_b0_1 t131 = gm_f_update_preds_3o2akde_s8bq5vr((void *)NULL, cx, NULL, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t132 = gm_l3;
    F.ret = t132;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_inline_calls_atailsa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2) {
    struct gm_fr_inline_calls_atailsa F;
    void * gm_l0; /* p */
    void * gm_l1; /* f */
    uint64_t gm_l2; /* at */
    uint8_t gm_l3; /* any */
    uint8_t gm_l4; /* never_returns */
    uint64_t gm_l5; /* size */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* first */
    uint32_t gm_l10; /* b */
    uint64_t gm_l11; /* k */
    void * gm_l12; /* i */
    uint64_t gm_l13; /* s */
    uint64_t gm_l14; /* c */
    GM_STACK_CHECK(&F, 862u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_l3 = ((uint8_t)0);
    gm_l4 = ((uint8_t)0);
    void * t10 = gm_l1;
    uint64_t t11 = gm_f_fn_size_7pdvdv1(t10);
    gm_l5 = t11;
    {
        void * t12 = gm_l1;
        memmove(((uint8_t *)&F.l6), (((uint8_t *)t12) + 128), 40);
    }
    {
        void * t13 = gm_l1;
        gm_trqfvmjtt4sij t14;
        gm_f_list_go2qg0b_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t13) + 128), t14);
    }
    void * t15 = gm_l1;
    void * t16 = (void *)(((uint8_t *)t15) + 128);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
    gm_b0_1 t18 = gm_f_reserve_8hbo1q9_sso7d0d((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_l7 = t19;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l8;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t25 = gm_l8;
                {
                    {
                        uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)t23) + (uintptr_t)t25 * 4));
                        gm_l9 = t26;
                        uint32_t t27 = gm_l9;
                        gm_l10 = t27;
                        void * t28 = gm_l1;
                        void * t29 = (void *)(((uint8_t *)t28) + 128);
                        uint32_t t30 = gm_l10;
                        gm_b0_1 t31 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t29, t30);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l11 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t32 = gm_l11;
                                void * t33 = gm_l1;
                                void * t34 = GM_LD(void *, (((uint8_t *)t33) + 88));
                                uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 88) + 8));
                                uint32_t t36 = gm_l10;
                                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srcbg7brok07hu6, 203, 19);
                                uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)t34) + (uintptr_t)t36 * 88) + 8));
                                uint8_t t38 = (t32 < t37);
                                if (!t38) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t39 = gm_l1;
                                    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 8));
                                    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 8) + 8));
                                    void * t42 = gm_l1;
                                    void * t43 = GM_LD(void *, (((uint8_t *)t42) + 88));
                                    uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 88) + 8));
                                    uint32_t t45 = gm_l10;
                                    if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srcbg7brok07hu6, 204, 25);
                                    void * t46 = GM_LD(void *, (((uint8_t *)t43) + (uintptr_t)t45 * 88));
                                    uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 88) + 8));
                                    uint64_t t48 = gm_l11;
                                    if ((uintptr_t)t48 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t48, t47, gm_srcbg7brok07hu6, 204, 25);
                                    uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)t46) + (uintptr_t)t48 * 4));
                                    if ((uintptr_t)t49 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t49, t41, gm_srcbg7brok07hu6, 204, 19);
                                    void * t50 = (void *)(((uint8_t *)t40) + (uintptr_t)t49 * 40);
                                    gm_l12 = t50;
                                    uint64_t t51 = gm_l11;
                                    uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                                    if (o53) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 205, 13);
                                    uint64_t t54 = r52;
                                    gm_l11 = t54;
                                    void * t55 = gm_l12;
                                    gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t55));
                                    uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&t56) + 0));
                                    uint8_t t58 = (uint8_t)(!(t57 == ((uint8_t)65ULL)));
                                    gm_t9qkh0rsooc8d t59;
                                    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)65ULL));
                                    if (t58) {
                                        gm_l15 = ((uint8_t)1);
                                    } else {
                                        void * t60 = gm_l12;
                                        uint32_t t61 = GM_LD(uint32_t, (((uint8_t *)t60) + 8));
                                        uint8_t t62 = (!(t61 == ((uint32_t)4294967295ULL)));
                                        gm_l15 = t62;
                                    }
                                    uint8_t t63 = gm_l15;
                                    if (t63) {
                                        goto gm_lb8;
                                    }
                                    void * t64 = gm_l12;
                                    int64_t t65 = GM_LD(int64_t, (((uint8_t *)t64) + 32));
                                    if (!((int64_t)(t65) >= 0)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 207, 18);
                                    uint64_t t66 = (uint64_t)t65;
                                    gm_l13 = t66;
                                    uint64_t t67 = gm_l13;
                                    void * t68 = gm_l0;
                                    uint64_t t69 = GM_LD(uint64_t, ((((uint8_t *)t68) + 16) + 8));
                                    uint8_t t70 = (t67 >= t69);
                                    if (t70) {
                                        gm_l16 = ((uint8_t)1);
                                    } else {
                                        void * t71 = gm_l0;
                                        void * t72 = GM_LD(void *, (((uint8_t *)t71) + 16));
                                        uint64_t t73 = GM_LD(uint64_t, ((((uint8_t *)t71) + 16) + 8));
                                        uint64_t t74 = gm_l13;
                                        if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_srcbg7brok07hu6, 208, 36);
                                        uint32_t t75 = GM_LD(uint32_t, (((uint8_t *)t72) + (uintptr_t)t74 * 4));
                                        uint8_t t76 = ((t75 == ((uint32_t)4294967295ULL)));
                                        gm_l16 = t76;
                                    }
                                    uint8_t t77 = gm_l16;
                                    if (t77) {
                                        goto gm_lb8;
                                    }
                                    void * t78 = gm_l0;
                                    void * t79 = GM_LD(void *, (((uint8_t *)t78) + 16));
                                    uint64_t t80 = GM_LD(uint64_t, ((((uint8_t *)t78) + 16) + 8));
                                    uint64_t t81 = gm_l13;
                                    if ((uintptr_t)t81 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t81, t80, gm_srcbg7brok07hu6, 209, 24);
                                    uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)t79) + (uintptr_t)t81 * 4));
                                    uint64_t t83 = (uint64_t)t82;
                                    gm_l14 = t83;
                                    uint64_t t84 = gm_l14;
                                    uint64_t t85 = gm_l2;
                                    uint8_t t86 = ((t84 == t85));
                                    if (t86) {
                                        gm_l17 = ((uint8_t)1);
                                    } else {
                                        void * t87 = gm_l0;
                                        uint64_t t88 = gm_l14;
                                        void * t89 = gm_l1;
                                        void * t90 = GM_LD(void *, (((uint8_t *)t89) + 88));
                                        uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t89) + 88) + 8));
                                        uint32_t t92 = gm_l10;
                                        if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcbg7brok07hu6, 210, 42);
                                        uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t90) + (uintptr_t)t92 * 88) + 80));
                                        uint64_t t94 = gm_l5;
                                        uint8_t t95 = gm_f_worth_plv0qd8(t87, t88, t93, t94);
                                        uint8_t t96 = (uint8_t)!t95;
                                        gm_l17 = t96;
                                    }
                                    uint8_t t97 = gm_l17;
                                    if (t97) {
                                        goto gm_lb8;
                                    }
                                    uint64_t t98 = gm_l5;
                                    void * t99 = gm_l0;
                                    void * t100 = GM_LD(void *, (((uint8_t *)t99) + 56));
                                    uint64_t t101 = GM_LD(uint64_t, ((((uint8_t *)t99) + 56) + 8));
                                    uint64_t t102 = gm_l14;
                                    if ((uintptr_t)t102 >= (uintptr_t)(t101)) gm_trap_index((uintptr_t)t102, t101, gm_srcbg7brok07hu6, 211, 21);
                                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)t100) + (uintptr_t)t102 * 8));
                                    uint64_t r104; bool o105 = __builtin_add_overflow(t98, t103, &r104);
                                    if (o105) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 211, 13);
                                    uint64_t t106 = r104;
                                    gm_l5 = t106;
                                    void * t107 = gm_l1;
                                    uint32_t t108 = gm_l10;
                                    uint64_t t109 = gm_l11;
                                    uint64_t x112 = t109;
                                    uint64_t r110 = (uint64_t)(x112 - ((uint64_t)1ULL)); bool o111 = r110 > x112;
                                    if (o111) gm_trap("integer overflow in `-`", gm_srcbg7brok07hu6, 212, 29);
                                    uint64_t t113 = r110;
                                    void * t114 = gm_l0;
                                    void * t115 = GM_LD(void *, (((uint8_t *)t114) + 8));
                                    void * t116 = GM_LD(void *, ((uint8_t *)t115));
                                    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)t115) + 8));
                                    uint64_t t118 = gm_l14;
                                    if ((uintptr_t)t118 >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)t118, t117, gm_srcbg7brok07hu6, 212, 37);
                                    void * t119 = (void *)(((uint8_t *)t116) + (uintptr_t)t118 * 424);
                                    uint32_t t120 = gm_f_splice_cchu90a_sso7d0d((void *)NULL, cx, NULL, t107, t108, t113, t119);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l10 = t120;
                                    gm_l11 = ((uint64_t)0ULL);
                                    gm_l3 = ((uint8_t)1);
                                    void * t121 = gm_l1;
                                    void * t122 = GM_LD(void *, (((uint8_t *)t121) + 88));
                                    uint64_t t123 = GM_LD(uint64_t, ((((uint8_t *)t121) + 88) + 8));
                                    uint32_t t124 = gm_l10;
                                    if ((uintptr_t)t124 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t124, t123, gm_srcbg7brok07hu6, 215, 16);
                                    uint64_t t125 = GM_LD(uint64_t, (((((uint8_t *)t122) + (uintptr_t)t124 * 88) + 40) + 8));
                                    uint8_t t126 = ((t125 == ((uint64_t)0ULL)));
                                    if (t126) {
                                        gm_l4 = ((uint8_t)1);
                                    }
                                }
gm_lb8:;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 199, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t127 = gm_l8;
            uint64_t t128 = (uint64_t)((uint64_t)t127 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t128;
        }
    }
gm_lb1:;
    uint8_t t129 = gm_l4;
    if (t129) {
        void * t130 = gm_l1;
        gm_b0_1 t131 = gm_f_update_preds_3o2akde_sso7d0d((void *)NULL, cx, NULL, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t132 = gm_l3;
    F.ret = t132;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_new_program_scui56o(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_new_program_scui56o F;
    void * gm_l0; /* m */
    void * gm_l1; /* fns */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* k */
    void * gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_t7gmo6pqctshj gm_l15; /* r */
    void * gm_l16; /* <tmp> */
    GM_STACK_CHECK(&F, 1539u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t24 = gm_l0;
        void * t25 = gm_l1;
        void * t26 = gm_l0;
        uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t26) + 16) + 8));
        gm_trqfvmjtt4sij t28;
        gm_f_list_fill_1077kim((void *)&t28, (void *)NULL, cx, NULL, t27, ((uint32_t)4294967295ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t29 = gm_l1;
        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 8));
        gm_trqfvmjtt4sij t31;
        gm_f_list_fill_kncb6ob((void *)&t31, (void *)NULL, cx, NULL, t30, ((uint64_t)18446744073709551615ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t32 = gm_l1;
        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 8));
        gm_trqfvmjtt4sij t34;
        gm_f_list_fill_0gfcd42((void *)&t34, (void *)NULL, cx, NULL, t33, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t35 = gm_l1;
        uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)t35) + 8));
        gm_trqfvmjtt4sij t37;
        gm_f_list_fill_d655727((void *)&t37, (void *)NULL, cx, NULL, t36, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t38 = gm_l1;
        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 8));
        gm_trqfvmjtt4sij t40;
        gm_f_list_fill_1077kim((void *)&t40, (void *)NULL, cx, NULL, t39, ((uint32_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t41;
        gm_f_list_tbksket((void *)&t41, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t42;
        gm_f_list_k5efes8((void *)&t42, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t8lghukkmnpqm t43;
        GM_ST(void *, ((uint8_t *)&t43 + 0), t24);
        GM_ST(void *, ((uint8_t *)&t43 + 8), t25);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 16), t28);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 56), t31);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 96), t34);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 136), t37);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 176), t40);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 216), t41);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 256), t42);
        GM_ST(uint64_t, ((uint8_t *)&t43 + 296), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t43 + 304), ((uint64_t)0ULL));
        F.l2 = t43;
    }
    gm_l4 = ((uint64_t)0ULL);
    void * t44 = gm_l1;
    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)t44) + 8));
    gm_l3 = t45;
    {
        for (;;) {
            uint64_t t47 = gm_l4;
            uint64_t t48 = gm_l3;
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t50 = gm_l4;
                        gm_l5 = t50;
                        void * t51 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                        uint64_t t52 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 16) + 8));
                        void * t53 = gm_l1;
                        void * t54 = GM_LD(void *, ((uint8_t *)t53));
                        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
                        uint64_t t56 = gm_l5;
                        if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srcbg7brok07hu6, 57, 35);
                        uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)t54) + (uintptr_t)t56 * 424));
                        if ((uintptr_t)t57 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t57, t52, gm_srcbg7brok07hu6, 57, 27);
                        uint64_t t58 = gm_l5;
                        if (!((uint64_t)(t58) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 57, 49);
                        uint32_t t59 = (uint32_t)t58;
                        GM_ST(uint32_t, (((uint8_t *)t51) + (uintptr_t)t57 * 4), t59);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 57, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t60 = gm_l4;
            uint64_t t61 = (uint64_t)((uint64_t)t60 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t61;
        }
    }
gm_lb1:;
    gm_l7 = ((uint64_t)0ULL);
    void * t62 = gm_l1;
    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
    gm_l6 = t63;
    {
        for (;;) {
            uint64_t t65 = gm_l7;
            uint64_t t66 = gm_l6;
            uint8_t t67 = (t65 < t66);
            if (!t67) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t68 = gm_l7;
                        gm_l8 = t68;
                        void * t69 = gm_l0;
                        void * t70 = GM_LD(void *, (((uint8_t *)t69) + 16));
                        uint64_t t71 = GM_LD(uint64_t, ((((uint8_t *)t69) + 16) + 8));
                        void * t72 = gm_l1;
                        void * t73 = GM_LD(void *, ((uint8_t *)t72));
                        uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)t72) + 8));
                        uint64_t t75 = gm_l8;
                        if ((uintptr_t)t75 >= (uintptr_t)(t74)) gm_trap_index((uintptr_t)t75, t74, gm_srcbg7brok07hu6, 59, 19);
                        uint32_t t76 = GM_LD(uint32_t, (((uint8_t *)t73) + (uintptr_t)t75 * 424));
                        if ((uintptr_t)t76 >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)t76, t71, gm_srcbg7brok07hu6, 59, 12);
                        uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)t70) + (uintptr_t)t76 * 56) + 24));
                        if (t77) {
                            void * t78 = GM_LD(void *, (((uint8_t *)&F.l2) + 176));
                            uint64_t t79 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 176) + 8));
                            uint64_t t80 = gm_l8;
                            if ((uintptr_t)t80 >= (uintptr_t)(t79)) gm_trap_index((uintptr_t)t80, t79, gm_srcbg7brok07hu6, 59, 40);
                            void * t81 = (void *)(((uint8_t *)t78) + (uintptr_t)t80 * 4);
                            gm_l9 = t81;
                            void * t82 = gm_l9;
                            void * t83 = gm_l9;
                            uint32_t t84 = GM_LD(uint32_t, ((uint8_t *)t83));
                            uint32_t r85; bool o86 = __builtin_add_overflow(t84, ((uint32_t)2ULL), &r85);
                            if (o86) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 59, 40);
                            uint32_t t87 = r85;
                            GM_ST(uint32_t, ((uint8_t *)t82), t87);
                        }
                        void * t88 = (void *)((uint8_t *)&F.l2);
                        void * t89 = gm_l1;
                        void * t90 = GM_LD(void *, ((uint8_t *)t89));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t89) + 8));
                        uint64_t t92 = gm_l8;
                        if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcbg7brok07hu6, 60, 21);
                        void * t93 = (void *)(((uint8_t *)t90) + (uintptr_t)t92 * 424);
                        gm_closure t94 = ((gm_closure){(void *)gm_f_fn_7141cs9, (void *)&F.h, cx});
                        gm_f_each_ref_b7elllb(t88, t93, t94);
                        if (gm_unw.kind) {
                            goto gm_ll64;
                        }
                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 296));
                        void * t96 = gm_l1;
                        void * t97 = GM_LD(void *, ((uint8_t *)t96));
                        uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t96) + 8));
                        uint64_t t99 = gm_l8;
                        if ((uintptr_t)t99 >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)t99, t98, gm_srcbg7brok07hu6, 61, 29);
                        void * t100 = (void *)(((uint8_t *)t97) + (uintptr_t)t99 * 424);
                        uint64_t t101 = gm_f_fn_size_7pdvdv1(t100);
                        uint64_t r102; bool o103 = __builtin_add_overflow(t95, t101, &r102);
                        if (o103) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 61, 9);
                        uint64_t t104 = r102;
                        GM_ST(uint64_t, (((uint8_t *)&F.l2) + 296), t104);
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 58, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t105 = gm_l7;
            uint64_t t106 = (uint64_t)((uint64_t)t105 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t106;
        }
    }
    goto gm_ls107;
gm_ll64:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb6; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb8; }
    }
    goto gm_lad;
gm_ls107:;
gm_lb6:;
    void * t108 = gm_l0;
    gm_b16_8 t109 = GM_LD(gm_b16_8, (((uint8_t *)t108) + 56));
    gm_l10 = t109;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t111 = gm_l11;
            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t113 = (t111 < t112);
            if (!t113) {
                goto gm_lb11;
            }
            {
                void * t114 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t116 = gm_l11;
                {
                    {
                        memmove(((uint8_t *)&F.l12), (((uint8_t *)t114) + (uintptr_t)t116 * 112), 112);
                        gm_b16_8 t117 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 72));
                        gm_l13 = t117;
                        gm_l14 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t119 = gm_l14;
                                uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint8_t t121 = (t119 < t120);
                                if (!t121) {
                                    goto gm_lb16;
                                }
                                {
                                    void * t122 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t124 = gm_l14;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l15), (((uint8_t *)t122) + (uintptr_t)t124 * 24), 24);
                                            {
                                                {
                                                    uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t126 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 16) + 8));
                                                    if (!((uint64_t)(t126) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 63, 54);
                                                    uint32_t t127 = (uint32_t)t126;
                                                    uint8_t t128 = (t125 < t127);
                                                    if (!t128) {
                                                        goto gm_lb22;
                                                    }
                                                    void * t129 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                                                    uint64_t t130 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 16) + 8));
                                                    uint32_t t131 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 8));
                                                    if ((uintptr_t)t131 >= (uintptr_t)(t130)) gm_trap_index((uintptr_t)t131, t130, gm_srcbg7brok07hu6, 63, 78);
                                                    uint32_t t132 = GM_LD(uint32_t, (((uint8_t *)t129) + (uintptr_t)t131 * 4));
                                                    uint8_t t133 = (!(t132 == ((uint32_t)4294967295ULL)));
                                                    if (!t133) {
                                                        goto gm_lb22;
                                                    }
                                                    void * t134 = GM_LD(void *, (((uint8_t *)&F.l2) + 176));
                                                    uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 176) + 8));
                                                    void * t136 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                                                    uint64_t t137 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 16) + 8));
                                                    uint32_t t138 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 8));
                                                    if ((uintptr_t)t138 >= (uintptr_t)(t137)) gm_trap_index((uintptr_t)t138, t137, gm_srcbg7brok07hu6, 63, 114);
                                                    uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)t136) + (uintptr_t)t138 * 4));
                                                    if ((uintptr_t)t139 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t139, t135, gm_srcbg7brok07hu6, 63, 107);
                                                    void * t140 = (void *)(((uint8_t *)t134) + (uintptr_t)t139 * 4);
                                                    gm_l16 = t140;
                                                    void * t141 = gm_l16;
                                                    void * t142 = gm_l16;
                                                    uint32_t t143 = GM_LD(uint32_t, ((uint8_t *)t142));
                                                    uint32_t r144; bool o145 = __builtin_add_overflow(t143, ((uint32_t)2ULL), &r144);
                                                    if (o145) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 63, 107);
                                                    uint32_t t146 = r144;
                                                    GM_ST(uint32_t, ((uint8_t *)t141), t146);
                                                    goto gm_lb21;
                                                }
gm_lb22:;
                                            }
gm_lb21:;
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 63, 23);
                                    }
gm_lb19:;
                                }
gm_lb18:;
                                uint64_t t147 = gm_l14;
                                uint64_t t148 = (uint64_t)((uint64_t)t147 + (uint64_t)((uint64_t)1ULL));
                                gm_l14 = t148;
                            }
                        }
gm_lb16:;
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 63, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t149 = gm_l11;
            uint64_t t150 = (uint64_t)((uint64_t)t149 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t150;
        }
    }
gm_lb11:;
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 312);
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
__attribute__((aligned(4))) void gm_f_new_program_scui56o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_new_program_scui56o F;
    void * gm_l0; /* m */
    void * gm_l1; /* fns */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* k */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* k */
    void * gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_t7gmo6pqctshj gm_l15; /* r */
    void * gm_l16; /* <tmp> */
    GM_STACK_CHECK(&F, 1539u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t24 = gm_l0;
        void * t25 = gm_l1;
        void * t26 = gm_l0;
        uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t26) + 16) + 8));
        gm_trqfvmjtt4sij t28;
        gm_f_list_fill_1077kim_sso7d0d((void *)&t28, (void *)NULL, cx, NULL, t27, ((uint32_t)4294967295ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t29 = gm_l1;
        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 8));
        gm_trqfvmjtt4sij t31;
        gm_f_list_fill_kncb6ob_sso7d0d((void *)&t31, (void *)NULL, cx, NULL, t30, ((uint64_t)18446744073709551615ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t32 = gm_l1;
        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 8));
        gm_trqfvmjtt4sij t34;
        gm_f_list_fill_0gfcd42_sso7d0d((void *)&t34, (void *)NULL, cx, NULL, t33, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t35 = gm_l1;
        uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)t35) + 8));
        gm_trqfvmjtt4sij t37;
        gm_f_list_fill_d655727_sso7d0d((void *)&t37, (void *)NULL, cx, NULL, t36, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t38 = gm_l1;
        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 8));
        gm_trqfvmjtt4sij t40;
        gm_f_list_fill_1077kim_sso7d0d((void *)&t40, (void *)NULL, cx, NULL, t39, ((uint32_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t41;
        gm_f_list_tbksket_sso7d0d((void *)&t41, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t42;
        gm_f_list_k5efes8_sso7d0d((void *)&t42, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t8lghukkmnpqm t43;
        GM_ST(void *, ((uint8_t *)&t43 + 0), t24);
        GM_ST(void *, ((uint8_t *)&t43 + 8), t25);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 16), t28);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 56), t31);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 96), t34);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 136), t37);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 176), t40);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 216), t41);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t43 + 256), t42);
        GM_ST(uint64_t, ((uint8_t *)&t43 + 296), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t43 + 304), ((uint64_t)0ULL));
        F.l2 = t43;
    }
    gm_l4 = ((uint64_t)0ULL);
    void * t44 = gm_l1;
    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)t44) + 8));
    gm_l3 = t45;
    {
        for (;;) {
            uint64_t t47 = gm_l4;
            uint64_t t48 = gm_l3;
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t50 = gm_l4;
                        gm_l5 = t50;
                        void * t51 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                        uint64_t t52 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 16) + 8));
                        void * t53 = gm_l1;
                        void * t54 = GM_LD(void *, ((uint8_t *)t53));
                        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
                        uint64_t t56 = gm_l5;
                        if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srcbg7brok07hu6, 57, 35);
                        uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)t54) + (uintptr_t)t56 * 424));
                        if ((uintptr_t)t57 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t57, t52, gm_srcbg7brok07hu6, 57, 27);
                        uint64_t t58 = gm_l5;
                        if (!((uint64_t)(t58) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 57, 49);
                        uint32_t t59 = (uint32_t)t58;
                        GM_ST(uint32_t, (((uint8_t *)t51) + (uintptr_t)t57 * 4), t59);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 57, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t60 = gm_l4;
            uint64_t t61 = (uint64_t)((uint64_t)t60 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t61;
        }
    }
gm_lb1:;
    gm_l7 = ((uint64_t)0ULL);
    void * t62 = gm_l1;
    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
    gm_l6 = t63;
    {
        for (;;) {
            uint64_t t65 = gm_l7;
            uint64_t t66 = gm_l6;
            uint8_t t67 = (t65 < t66);
            if (!t67) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t68 = gm_l7;
                        gm_l8 = t68;
                        void * t69 = gm_l0;
                        void * t70 = GM_LD(void *, (((uint8_t *)t69) + 16));
                        uint64_t t71 = GM_LD(uint64_t, ((((uint8_t *)t69) + 16) + 8));
                        void * t72 = gm_l1;
                        void * t73 = GM_LD(void *, ((uint8_t *)t72));
                        uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)t72) + 8));
                        uint64_t t75 = gm_l8;
                        if ((uintptr_t)t75 >= (uintptr_t)(t74)) gm_trap_index((uintptr_t)t75, t74, gm_srcbg7brok07hu6, 59, 19);
                        uint32_t t76 = GM_LD(uint32_t, (((uint8_t *)t73) + (uintptr_t)t75 * 424));
                        if ((uintptr_t)t76 >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)t76, t71, gm_srcbg7brok07hu6, 59, 12);
                        uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)t70) + (uintptr_t)t76 * 56) + 24));
                        if (t77) {
                            void * t78 = GM_LD(void *, (((uint8_t *)&F.l2) + 176));
                            uint64_t t79 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 176) + 8));
                            uint64_t t80 = gm_l8;
                            if ((uintptr_t)t80 >= (uintptr_t)(t79)) gm_trap_index((uintptr_t)t80, t79, gm_srcbg7brok07hu6, 59, 40);
                            void * t81 = (void *)(((uint8_t *)t78) + (uintptr_t)t80 * 4);
                            gm_l9 = t81;
                            void * t82 = gm_l9;
                            void * t83 = gm_l9;
                            uint32_t t84 = GM_LD(uint32_t, ((uint8_t *)t83));
                            uint32_t r85; bool o86 = __builtin_add_overflow(t84, ((uint32_t)2ULL), &r85);
                            if (o86) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 59, 40);
                            uint32_t t87 = r85;
                            GM_ST(uint32_t, ((uint8_t *)t82), t87);
                        }
                        void * t88 = (void *)((uint8_t *)&F.l2);
                        void * t89 = gm_l1;
                        void * t90 = GM_LD(void *, ((uint8_t *)t89));
                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t89) + 8));
                        uint64_t t92 = gm_l8;
                        if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcbg7brok07hu6, 60, 21);
                        void * t93 = (void *)(((uint8_t *)t90) + (uintptr_t)t92 * 424);
                        gm_closure t94 = ((gm_closure){(void *)gm_f_fn_7141cs9, (void *)&F.h, cx});
                        gm_f_each_ref_b7elllb(t88, t93, t94);
                        if (gm_unw.kind) {
                            goto gm_ll64;
                        }
                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 296));
                        void * t96 = gm_l1;
                        void * t97 = GM_LD(void *, ((uint8_t *)t96));
                        uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t96) + 8));
                        uint64_t t99 = gm_l8;
                        if ((uintptr_t)t99 >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)t99, t98, gm_srcbg7brok07hu6, 61, 29);
                        void * t100 = (void *)(((uint8_t *)t97) + (uintptr_t)t99 * 424);
                        uint64_t t101 = gm_f_fn_size_7pdvdv1(t100);
                        uint64_t r102; bool o103 = __builtin_add_overflow(t95, t101, &r102);
                        if (o103) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 61, 9);
                        uint64_t t104 = r102;
                        GM_ST(uint64_t, (((uint8_t *)&F.l2) + 296), t104);
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 58, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t105 = gm_l7;
            uint64_t t106 = (uint64_t)((uint64_t)t105 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t106;
        }
    }
    goto gm_ls107;
gm_ll64:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb6; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb8; }
    }
    goto gm_lad;
gm_ls107:;
gm_lb6:;
    void * t108 = gm_l0;
    gm_b16_8 t109 = GM_LD(gm_b16_8, (((uint8_t *)t108) + 56));
    gm_l10 = t109;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t111 = gm_l11;
            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t113 = (t111 < t112);
            if (!t113) {
                goto gm_lb11;
            }
            {
                void * t114 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t116 = gm_l11;
                {
                    {
                        memmove(((uint8_t *)&F.l12), (((uint8_t *)t114) + (uintptr_t)t116 * 112), 112);
                        gm_b16_8 t117 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 72));
                        gm_l13 = t117;
                        gm_l14 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t119 = gm_l14;
                                uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint8_t t121 = (t119 < t120);
                                if (!t121) {
                                    goto gm_lb16;
                                }
                                {
                                    void * t122 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t124 = gm_l14;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l15), (((uint8_t *)t122) + (uintptr_t)t124 * 24), 24);
                                            {
                                                {
                                                    uint32_t t125 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t126 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 16) + 8));
                                                    if (!((uint64_t)(t126) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 63, 54);
                                                    uint32_t t127 = (uint32_t)t126;
                                                    uint8_t t128 = (t125 < t127);
                                                    if (!t128) {
                                                        goto gm_lb22;
                                                    }
                                                    void * t129 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                                                    uint64_t t130 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 16) + 8));
                                                    uint32_t t131 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 8));
                                                    if ((uintptr_t)t131 >= (uintptr_t)(t130)) gm_trap_index((uintptr_t)t131, t130, gm_srcbg7brok07hu6, 63, 78);
                                                    uint32_t t132 = GM_LD(uint32_t, (((uint8_t *)t129) + (uintptr_t)t131 * 4));
                                                    uint8_t t133 = (!(t132 == ((uint32_t)4294967295ULL)));
                                                    if (!t133) {
                                                        goto gm_lb22;
                                                    }
                                                    void * t134 = GM_LD(void *, (((uint8_t *)&F.l2) + 176));
                                                    uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 176) + 8));
                                                    void * t136 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                                                    uint64_t t137 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 16) + 8));
                                                    uint32_t t138 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 8));
                                                    if ((uintptr_t)t138 >= (uintptr_t)(t137)) gm_trap_index((uintptr_t)t138, t137, gm_srcbg7brok07hu6, 63, 114);
                                                    uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)t136) + (uintptr_t)t138 * 4));
                                                    if ((uintptr_t)t139 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t139, t135, gm_srcbg7brok07hu6, 63, 107);
                                                    void * t140 = (void *)(((uint8_t *)t134) + (uintptr_t)t139 * 4);
                                                    gm_l16 = t140;
                                                    void * t141 = gm_l16;
                                                    void * t142 = gm_l16;
                                                    uint32_t t143 = GM_LD(uint32_t, ((uint8_t *)t142));
                                                    uint32_t r144; bool o145 = __builtin_add_overflow(t143, ((uint32_t)2ULL), &r144);
                                                    if (o145) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 63, 107);
                                                    uint32_t t146 = r144;
                                                    GM_ST(uint32_t, ((uint8_t *)t141), t146);
                                                    goto gm_lb21;
                                                }
gm_lb22:;
                                            }
gm_lb21:;
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 63, 23);
                                    }
gm_lb19:;
                                }
gm_lb18:;
                                uint64_t t147 = gm_l14;
                                uint64_t t148 = (uint64_t)((uint64_t)t147 + (uint64_t)((uint64_t)1ULL));
                                gm_l14 = t148;
                            }
                        }
gm_lb16:;
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 63, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t149 = gm_l11;
            uint64_t t150 = (uint64_t)((uint64_t)t149 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t150;
        }
    }
gm_lb11:;
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 312);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_note_t0021t4(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_note_t0021t4 F;
    uint64_t gm_l0; /* s */
    uint32_t gm_l1; /* k */
    uint32_t gm_l2; /* d */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_t7gmo6pqctshj gm_l5; /* r */
    GM_STACK_CHECK(&F, 458u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l0));
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t13) + 16) + 8));
    uint8_t t15 = (t11 >= t14);
    if (t15) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            uint64_t t16 = gm_l0;
            void * t17 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l0));
            uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 16) + 8));
            uint8_t t19 = (t16 < t18);
            if (!t19) {
                goto gm_lb2;
            }
            void * t20 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l0));
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 16));
            uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 16) + 8));
            uint64_t t23 = gm_l0;
            if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcbg7brok07hu6, 117, 32);
            uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t21) + (uintptr_t)t23 * 4));
            uint8_t t25 = (!(t24 == ((uint32_t)4294967295ULL)));
            if (!t25) {
                goto gm_lb2;
            }
            void * t26 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l0));
            void * t27 = GM_LD(void *, (((uint8_t *)t26) + 16));
            uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t26) + 16) + 8));
            uint64_t t29 = gm_l0;
            if ((uintptr_t)t29 >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)t29, t28, gm_srcbg7brok07hu6, 118, 18);
            uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t27) + (uintptr_t)t29 * 4));
            gm_l1 = t30;
            void * t31 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l1));
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l1) + 8));
            uint32_t t33 = gm_l1;
            if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcbg7brok07hu6, 119, 20);
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)t31) + (uintptr_t)t33 * 1));
            uint8_t t35 = (uint8_t)!t34;
            if (t35) {
                void * t36 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l1));
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l1) + 8));
                uint32_t t38 = gm_l1;
                if ((uintptr_t)t38 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t38, t37, gm_srcbg7brok07hu6, 120, 17);
                GM_ST(uint8_t, (((uint8_t *)t36) + (uintptr_t)t38 * 1), ((uint8_t)1));
                void * t39 = (void *)((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l3);
                uint32_t t40 = gm_l1;
                gm_b0_1 t41 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t39, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                void * t42 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l0));
                void * t43 = GM_LD(void *, ((uint8_t *)t42));
                void * t44 = GM_LD(void *, (((uint8_t *)t43) + 16));
                uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t43) + 16) + 8));
                uint64_t t46 = gm_l0;
                if ((uintptr_t)t46 >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)t46, t45, gm_srcbg7brok07hu6, 123, 30);
                uint8_t t47 = GM_LD(uint8_t, (((((uint8_t *)t44) + (uintptr_t)t46 * 56) + 16) + 0));
                uint8_t t48 = (uint8_t)(t47 == ((uint8_t)1ULL));
                if (!t48) {
                    goto gm_lb4;
                }
                uint32_t t49 = GM_LD(uint32_t, (((((uint8_t *)t44) + (uintptr_t)t46 * 56) + 16) + 4));
                gm_l2 = t49;
                void * t50 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l2));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l2) + 8));
                uint32_t t52 = gm_l2;
                if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_srcbg7brok07hu6, 123, 55);
                uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)t50) + (uintptr_t)t52 * 1));
                uint8_t t54 = (uint8_t)!t53;
                if (!t54) {
                    goto gm_lb4;
                }
                void * t55 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l2));
                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l2) + 8));
                uint32_t t57 = gm_l2;
                if ((uintptr_t)t57 >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)t57, t56, gm_srcbg7brok07hu6, 124, 13);
                GM_ST(uint8_t, (((uint8_t *)t55) + (uintptr_t)t57 * 1), ((uint8_t)1));
                void * t58 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l0));
                void * t59 = GM_LD(void *, ((uint8_t *)t58));
                void * t60 = GM_LD(void *, (((uint8_t *)t59) + 56));
                uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t59) + 56) + 8));
                uint32_t t62 = gm_l2;
                if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srcbg7brok07hu6, 125, 22);
                gm_b16_8 t63 = GM_LD(gm_b16_8, ((((uint8_t *)t60) + (uintptr_t)t62 * 112) + 72));
                gm_l3 = t63;
                gm_l4 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t64 = gm_l4;
                        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t66 = (t64 < t65);
                        if (!t66) {
                            goto gm_lb5;
                        }
                        {
                            void * t67 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t69 = gm_l4;
                            {
                                {
                                    memmove(((uint8_t *)&gm_l5), (((uint8_t *)t67) + (uintptr_t)t69 * 24), 24);
                                    void * t70 = (void *)((uint8_t *)&((struct gm_fr_reached_g2hgud5 *)((&F.h)->up))->l4);
                                    uint32_t t71 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
                                    gm_b0_1 t72 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t70, t71);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 125, 13);
                            }
gm_lb8:;
                        }
gm_lb7:;
                        uint64_t t73 = gm_l4;
                        uint64_t t74 = (uint64_t)((uint64_t)t73 + (uint64_t)((uint64_t)1ULL));
                        gm_l4 = t74;
                    }
                }
gm_lb5:;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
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
__attribute__((aligned(4))) void gm_f_reached_g2hgud5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_reached_g2hgud5 F;
    gm_closure gm_l5; /* note */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* s */
    uint32_t gm_l9; /* s */
    uint32_t gm_l10; /* k */
    void * gm_l11; /* f */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_tr5vd7anjomcj gm_l14; /* s */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint32_t gm_l17; /* b */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* v */
    void * gm_l21; /* i */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* d */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* k */
    GM_STACK_CHECK(&F, 1566u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_t9805qtonbsag gm_l29;
    gm_t9805qtonbsag gm_l30;
    uint8_t gm_l31;
    {
        void * t40 = F.l0;
        void * t41 = GM_LD(void *, (((uint8_t *)t40) + 8));
        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)t41) + 8));
        gm_b16_8 t43 = gm_f_make_fill_6j075c3((void *)NULL, cx, NULL, t42, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kc9i2iibg0t)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t43;
        void * t44 = F.l0;
        void * t45 = GM_LD(void *, ((uint8_t *)t44));
        uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 56) + 8));
        gm_b16_8 t47 = gm_f_make_fill_6j075c3((void *)NULL, cx, NULL, t46, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kgbbottinau)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t47;
        gm_trqfvmjtt4sij t48;
        gm_f_list_go2qg0b((void *)&t48, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t48;
        gm_trqfvmjtt4sij t49;
        gm_f_list_go2qg0b((void *)&t49, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t49;
        gm_closure t50 = ((gm_closure){(void *)gm_f_note_t0021t4, (void *)&F.h, cx});
        gm_l5 = t50;
        gm_l7 = ((uint64_t)0ULL);
        void * t51 = F.l0;
        void * t52 = GM_LD(void *, ((uint8_t *)t51));
        uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t52) + 16) + 8));
        gm_l6 = t53;
        {
            for (;;) {
                uint64_t t55 = gm_l7;
                uint64_t t56 = gm_l6;
                uint8_t t57 = (t55 < t56);
                if (!t57) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t58 = gm_l7;
                            gm_l8 = t58;
                            void * t59 = F.l0;
                            void * t60 = GM_LD(void *, ((uint8_t *)t59));
                            void * t61 = GM_LD(void *, (((uint8_t *)t60) + 16));
                            uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t60) + 16) + 8));
                            uint64_t t63 = gm_l8;
                            if ((uintptr_t)t63 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t63, t62, gm_srcbg7brok07hu6, 128, 35);
                            uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)t61) + (uintptr_t)t63 * 56) + 24));
                            if (t64) {
                                gm_closure t65 = gm_l5;
                                uint64_t t66 = gm_l8;
                                gm_closure t67 = t65;
                                gm_node *ccx68 = t67.cx;
                                gm_node cn69; { gm_node *f = gm_find(cx, 587034433); if (f) { cn69 = *f; cn69.next = ccx68; ccx68 = &cn69; } }
                                void * t70 = t67.code;
                                gm_b0_1 t71;
                                if (GM_PTR_TAGGED(t70)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t70))(t66);
                                } else {
                                    t71 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t70)(t67.env, ccx68, NULL, t66);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll54;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 128, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t72 = gm_l7;
                uint64_t t73 = (uint64_t)((uint64_t)t72 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t73;
            }
        }
        goto gm_ls74;
gm_ll54:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls74:;
gm_lb1:;
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb6;
                }
                {
                    {
                        for (;;) {
                            void * t77 = (void *)((uint8_t *)&F.l4);
                            gm_t9805qtonbsag t78 = gm_f_pop_570g79n(t77);
                            gm_l29 = t78;
                            uint8_t t79 = (uint8_t)((((uint8_t *)&gm_l29))[4] != 0);
                            if (!t79) {
                                goto gm_lb9;
                            }
                            uint32_t t80 = GM_LD(uint32_t, ((uint8_t *)&gm_l29));
                            gm_l9 = t80;
                            {
                                gm_closure t81 = gm_l5;
                                uint32_t t82 = gm_l9;
                                uint64_t t83 = (uint64_t)t82;
                                gm_closure t84 = t81;
                                gm_node *ccx85 = t84.cx;
                                gm_node cn86; { gm_node *f = gm_find(cx, 587034433); if (f) { cn86 = *f; cn86.next = ccx85; ccx85 = &cn86; } }
                                void * t87 = t84.code;
                                gm_b0_1 t88;
                                if (GM_PTR_TAGGED(t87)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t87))(t83);
                                } else {
                                    t88 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t87)(t84.env, ccx85, NULL, t83);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll76;
                                }
                            }
gm_lb11:;
                        }
                    }
                    goto gm_ls89;
gm_ll76:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb9; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb11; }
                    }
                    goto gm_ll75;
gm_ls89:;
gm_lb9:;
                    void * t90 = (void *)((uint8_t *)&F.l3);
                    gm_t9805qtonbsag t91 = gm_f_pop_570g79n(t90);
                    gm_l30 = t91;
                    uint8_t t92 = (uint8_t)((((uint8_t *)&gm_l30))[4] != 0);
                    if (t92) {
                        uint32_t t93 = GM_LD(uint32_t, ((uint8_t *)&gm_l30));
                        gm_l10 = t93;
                    } else {
                        goto gm_lb6;
                    }
                    void * t94 = F.l0;
                    void * t95 = GM_LD(void *, (((uint8_t *)t94) + 8));
                    void * t96 = GM_LD(void *, ((uint8_t *)t95));
                    uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)t95) + 8));
                    uint32_t t98 = gm_l10;
                    if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_srcbg7brok07hu6, 132, 15);
                    void * t99 = (void *)(((uint8_t *)t96) + (uintptr_t)t98 * 424);
                    gm_l11 = t99;
                    void * t100 = gm_l11;
                    gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)t100) + 208));
                    gm_l12 = t101;
                    gm_l13 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t103 = gm_l13;
                            uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint8_t t105 = (t103 < t104);
                            if (!t105) {
                                goto gm_lb12;
                            }
                            {
                                void * t106 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint64_t t108 = gm_l13;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l14), (((uint8_t *)t106) + (uintptr_t)t108 * 24), 24);
                                        void * t109 = (void *)((uint8_t *)&F.l4);
                                        uint32_t t110 = GM_LD(uint32_t, (((uint8_t *)&gm_l14) + 4));
                                        gm_b0_1 t111 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t109, t110);
                                        if (gm_unw.kind) {
                                            goto gm_ll102;
                                        }
                                        goto gm_lb15;
                                    }
gm_lb16:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 133, 9);
                                }
gm_lb15:;
                            }
gm_lb14:;
                            uint64_t t112 = gm_l13;
                            uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                            gm_l13 = t113;
                        }
                    }
                    goto gm_ls114;
gm_ll102:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb12; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb14; }
                    }
                    goto gm_ll75;
gm_ls114:;
gm_lb12:;
                    void * t115 = gm_l11;
                    gm_b16_8 t116 = GM_LD(gm_b16_8, (((uint8_t *)t115) + 128));
                    gm_l15 = t116;
                    gm_l16 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t118 = gm_l16;
                            uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint8_t t120 = (t118 < t119);
                            if (!t120) {
                                goto gm_lb17;
                            }
                            {
                                void * t121 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t123 = gm_l16;
                                {
                                    {
                                        uint32_t t124 = GM_LD(uint32_t, (((uint8_t *)t121) + (uintptr_t)t123 * 4));
                                        gm_l17 = t124;
                                        void * t125 = gm_l11;
                                        void * t126 = GM_LD(void *, (((uint8_t *)t125) + 88));
                                        uint64_t t127 = GM_LD(uint64_t, ((((uint8_t *)t125) + 88) + 8));
                                        uint32_t t128 = gm_l17;
                                        if ((uintptr_t)t128 >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)t128, t127, gm_srcbg7brok07hu6, 135, 22);
                                        gm_b16_8 t129 = GM_LD(gm_b16_8, (((uint8_t *)t126) + (uintptr_t)t128 * 88));
                                        gm_l18 = t129;
                                        gm_l19 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t131 = gm_l19;
                                                uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                uint8_t t133 = (t131 < t132);
                                                if (!t133) {
                                                    goto gm_lb22;
                                                }
                                                {
                                                    void * t134 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                                    uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                    uint64_t t136 = gm_l19;
                                                    {
                                                        {
                                                            uint32_t t137 = GM_LD(uint32_t, (((uint8_t *)t134) + (uintptr_t)t136 * 4));
                                                            gm_l20 = t137;
                                                            void * t138 = gm_l11;
                                                            void * t139 = GM_LD(void *, (((uint8_t *)t138) + 8));
                                                            uint64_t t140 = GM_LD(uint64_t, ((((uint8_t *)t138) + 8) + 8));
                                                            uint32_t t141 = gm_l20;
                                                            if ((uintptr_t)t141 >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)t141, t140, gm_srcbg7brok07hu6, 136, 23);
                                                            void * t142 = (void *)(((uint8_t *)t139) + (uintptr_t)t141 * 40);
                                                            gm_l21 = t142;
                                                            void * t143 = gm_l21;
                                                            gm_t9qkh0rsooc8d t144 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t143));
                                                            gm_t9qkh0rsooc8d t145;
                                                            GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)4ULL));
                                                            gm_t9qkh0rsooc8d t146;
                                                            GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)5ULL));
                                                            gm_t9qkh0rsooc8d t147;
                                                            GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)45ULL));
                                                            gm_t9qkh0rsooc8d t148;
                                                            GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)46ULL));
                                                            gm_t8d5d2ep1fo6t t149;
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t149 + 0), t145);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t149 + 1), t146);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t149 + 2), t147);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t149 + 3), t148);
                                                            uint8_t t150 = 0;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t149) + 0, ((uint8_t *)&t144))) t150 = 1;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t149) + 1, ((uint8_t *)&t144))) t150 = 1;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t149) + 2, ((uint8_t *)&t144))) t150 = 1;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t149) + 3, ((uint8_t *)&t144))) t150 = 1;
                                                            uint8_t t151 = (uint8_t)(t150);
                                                            if (t151) {
                                                                void * t152 = (void *)((uint8_t *)&F.l4);
                                                                void * t153 = gm_l21;
                                                                uint32_t t154 = GM_LD(uint32_t, (((uint8_t *)t153) + 20));
                                                                gm_b0_1 t155 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t152, t154);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll130;
                                                                }
                                                            } else {
                                                                {
                                                                    {
                                                                        void * t156 = gm_l21;
                                                                        gm_t9qkh0rsooc8d t157 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t156));
                                                                        uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)&t157) + 0));
                                                                        uint8_t t159 = (uint8_t)((t158 == ((uint8_t)65ULL)));
                                                                        if (!t159) {
                                                                            goto gm_lb28;
                                                                        }
                                                                        void * t160 = gm_l21;
                                                                        uint32_t t161 = GM_LD(uint32_t, (((uint8_t *)t160) + 8));
                                                                        uint8_t t162 = ((t161 == ((uint32_t)4294967295ULL)));
                                                                        if (!t162) {
                                                                            goto gm_lb28;
                                                                        }
                                                                        void * t163 = (void *)((uint8_t *)&F.l4);
                                                                        void * t164 = gm_l21;
                                                                        int64_t t165 = GM_LD(int64_t, (((uint8_t *)t164) + 32));
                                                                        gm_t9qkh0rsooc8d t166;
                                                                        GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)65ULL));
                                                                        if (!((int64_t)(t165) >= 0 && (int64_t)(t165) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 137, 141);
                                                                        uint32_t t167 = (uint32_t)t165;
                                                                        gm_b0_1 t168 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t163, t167);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll130;
                                                                        }
                                                                        goto gm_lb27;
                                                                    }
gm_lb28:;
                                                                }
gm_lb27:;
                                                            }
                                                            goto gm_lb25;
                                                        }
gm_lb26:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 135, 13);
                                                    }
gm_lb25:;
                                                }
gm_lb24:;
                                                uint64_t t169 = gm_l19;
                                                uint64_t t170 = (uint64_t)((uint64_t)t169 + (uint64_t)((uint64_t)1ULL));
                                                gm_l19 = t170;
                                            }
                                        }
                                        goto gm_ls171;
gm_ll130:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                        if (gm_unw.kind == GM_BREAK) {
                                        gm_unw.kind = GM_NONE; goto gm_lb22; }
                                        if (gm_unw.kind == GM_CONTINUE) {
                                        gm_unw.kind = GM_NONE; goto gm_lb24; }
                                        }
                                        goto gm_ll117;
gm_ls171:;
gm_lb22:;
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 134, 9);
                                }
gm_lb20:;
                            }
gm_lb19:;
                            uint64_t t172 = gm_l16;
                            uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                            gm_l16 = t173;
                        }
                    }
                    goto gm_ls174;
gm_ll117:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb17; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb19; }
                    }
                    goto gm_ll75;
gm_ls174:;
gm_lb17:;
                }
gm_lb8:;
            }
        }
        goto gm_ls175;
gm_ll75:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls175:;
gm_lb6:;
    }
    {
        gm_l23 = ((uint64_t)0ULL);
        uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_l22 = t176;
        {
            for (;;) {
                uint64_t t178 = gm_l23;
                uint64_t t179 = gm_l22;
                uint8_t t180 = (t178 < t179);
                if (!t180) {
                    goto gm_lb29;
                }
                {
                    {
                        {
                            uint64_t t181 = gm_l23;
                            gm_l24 = t181;
                            void * t182 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            uint64_t t184 = gm_l24;
                            if ((uintptr_t)t184 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t184, t183, gm_srcbg7brok07hu6, 142, 12);
                            uint8_t t185 = GM_LD(uint8_t, (((uint8_t *)t182) + (uintptr_t)t184 * 1));
                            if (t185) {
                                gm_l31 = ((uint8_t)1);
                            } else {
                                void * t186 = F.l0;
                                void * t187 = GM_LD(void *, ((uint8_t *)t186));
                                void * t188 = GM_LD(void *, (((uint8_t *)t187) + 56));
                                uint64_t t189 = GM_LD(uint64_t, ((((uint8_t *)t187) + 56) + 8));
                                uint64_t t190 = gm_l24;
                                if ((uintptr_t)t190 >= (uintptr_t)(t189)) gm_trap_index((uintptr_t)t190, t189, gm_srcbg7brok07hu6, 142, 28);
                                uint64_t t191 = GM_LD(uint64_t, (((((uint8_t *)t188) + (uintptr_t)t190 * 112) + 72) + 8));
                                uint8_t t192 = ((t191 == ((uint64_t)0ULL)));
                                gm_l31 = t192;
                            }
                            uint8_t t193 = gm_l31;
                            if (t193) {
                                goto gm_lb31;
                            }
                            void * t194 = F.l0;
                            void * t195 = GM_LD(void *, ((uint8_t *)t194));
                            void * t196 = GM_LD(void *, (((uint8_t *)t195) + 56));
                            uint64_t t197 = GM_LD(uint64_t, ((((uint8_t *)t195) + 56) + 8));
                            uint64_t t198 = gm_l24;
                            if ((uintptr_t)t198 >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)t198, t197, gm_srcbg7brok07hu6, 143, 9);
                            void * t199 = (void *)((((uint8_t *)t196) + (uintptr_t)t198 * 112) + 72);
                            gm_f_clear_r9odesb(t199);
                            void * t200 = F.l0;
                            void * t201 = GM_LD(void *, ((uint8_t *)t200));
                            void * t202 = GM_LD(void *, (((uint8_t *)t201) + 56));
                            uint64_t t203 = GM_LD(uint64_t, ((((uint8_t *)t201) + 56) + 8));
                            uint64_t t204 = gm_l24;
                            if ((uintptr_t)t204 >= (uintptr_t)(t203)) gm_trap_index((uintptr_t)t204, t203, gm_srcbg7brok07hu6, 144, 9);
                            void * t205 = (void *)(((uint8_t *)t202) + (uintptr_t)t204 * 112);
                            gm_f_clear_h4369ui(t205);
                            void * t206 = F.l0;
                            void * t207 = GM_LD(void *, ((uint8_t *)t206));
                            void * t208 = GM_LD(void *, (((uint8_t *)t207) + 56));
                            uint64_t t209 = GM_LD(uint64_t, ((((uint8_t *)t207) + 56) + 8));
                            uint64_t t210 = gm_l24;
                            if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_srcbg7brok07hu6, 145, 9);
                            GM_ST(uint64_t, ((((uint8_t *)t208) + (uintptr_t)t210 * 112) + 40), ((uint64_t)0ULL));
                            goto gm_lb32;
                        }
gm_lb33:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 141, 5);
                    }
gm_lb32:;
                }
gm_lb31:;
                uint64_t t211 = gm_l23;
                uint64_t t212 = (uint64_t)((uint64_t)t211 + (uint64_t)((uint64_t)1ULL));
                gm_l23 = t212;
            }
        }
gm_lb29:;
        gm_trqfvmjtt4sij t213;
        gm_f_list_5dhgg4i((void *)&t213, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l25 = t213;
        gm_l27 = ((uint64_t)0ULL);
    }
    {
        void * t214 = F.l0;
        void * t215 = GM_LD(void *, (((uint8_t *)t214) + 8));
        uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)t215) + 8));
        gm_l26 = t216;
        {
            for (;;) {
                uint64_t t218 = gm_l27;
                uint64_t t219 = gm_l26;
                uint8_t t220 = (t218 < t219);
                if (!t220) {
                    goto gm_lb34;
                }
                {
                    {
                        {
                            uint64_t t221 = gm_l27;
                            gm_l28 = t221;
                            void * t222 = GM_LD(void *, ((uint8_t *)&F.l1));
                            uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
                            uint64_t t224 = gm_l28;
                            if ((uintptr_t)t224 >= (uintptr_t)(t223)) gm_trap_index((uintptr_t)t224, t223, gm_srcbg7brok07hu6, 148, 32);
                            uint8_t t225 = GM_LD(uint8_t, (((uint8_t *)t222) + (uintptr_t)t224 * 1));
                            if (t225) {
                                void * t226 = (void *)((uint8_t *)&F.l25);
                                uint64_t t227 = gm_l28;
                                gm_b0_1 t228 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t226, t227);
                                if (gm_unw.kind) {
                                    goto gm_ll217;
                                }
                            }
                            goto gm_lb37;
                        }
gm_lb38:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 148, 5);
                    }
gm_lb37:;
                }
gm_lb36:;
                uint64_t t229 = gm_l27;
                uint64_t t230 = (uint64_t)((uint64_t)t229 + (uint64_t)((uint64_t)1ULL));
                gm_l27 = t230;
            }
        }
        goto gm_ls231;
gm_ll217:;
        if (gm_unw.frame == &F.h && gm_unw.label == 7) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb34; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb36; }
        }
        goto gm_lad;
gm_ls231:;
gm_lb34:;
        memmove(gm_out, ((uint8_t *)&F.l25), 40);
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
__attribute__((aligned(4))) void gm_f_reached_g2hgud5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_reached_g2hgud5 F;
    gm_closure gm_l5; /* note */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* s */
    uint32_t gm_l9; /* s */
    uint32_t gm_l10; /* k */
    void * gm_l11; /* f */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_tr5vd7anjomcj gm_l14; /* s */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint32_t gm_l17; /* b */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* v */
    void * gm_l21; /* i */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* d */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* k */
    GM_STACK_CHECK(&F, 1566u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_t9805qtonbsag gm_l29;
    gm_t9805qtonbsag gm_l30;
    uint8_t gm_l31;
    {
        void * t40 = F.l0;
        void * t41 = GM_LD(void *, (((uint8_t *)t40) + 8));
        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)t41) + 8));
        gm_b16_8 t43 = gm_f_make_fill_6j075c3_sso7d0d((void *)NULL, cx, NULL, t42, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kc9i2iibg0t)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t43;
        void * t44 = F.l0;
        void * t45 = GM_LD(void *, ((uint8_t *)t44));
        uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 56) + 8));
        gm_b16_8 t47 = gm_f_make_fill_6j075c3_sso7d0d((void *)NULL, cx, NULL, t46, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kgbbottinau)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t47;
        gm_trqfvmjtt4sij t48;
        gm_f_list_go2qg0b_sso7d0d((void *)&t48, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t48;
        gm_trqfvmjtt4sij t49;
        gm_f_list_go2qg0b_sso7d0d((void *)&t49, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t49;
        gm_closure t50 = ((gm_closure){(void *)gm_f_note_t0021t4, (void *)&F.h, cx});
        gm_l5 = t50;
        gm_l7 = ((uint64_t)0ULL);
        void * t51 = F.l0;
        void * t52 = GM_LD(void *, ((uint8_t *)t51));
        uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t52) + 16) + 8));
        gm_l6 = t53;
        {
            for (;;) {
                uint64_t t55 = gm_l7;
                uint64_t t56 = gm_l6;
                uint8_t t57 = (t55 < t56);
                if (!t57) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t58 = gm_l7;
                            gm_l8 = t58;
                            void * t59 = F.l0;
                            void * t60 = GM_LD(void *, ((uint8_t *)t59));
                            void * t61 = GM_LD(void *, (((uint8_t *)t60) + 16));
                            uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t60) + 16) + 8));
                            uint64_t t63 = gm_l8;
                            if ((uintptr_t)t63 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t63, t62, gm_srcbg7brok07hu6, 128, 35);
                            uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)t61) + (uintptr_t)t63 * 56) + 24));
                            if (t64) {
                                gm_closure t65 = gm_l5;
                                uint64_t t66 = gm_l8;
                                gm_closure t67 = t65;
                                gm_node *ccx68 = t67.cx;
                                gm_node cn69; { gm_node *f = gm_find(cx, 587034433); if (f) { cn69 = *f; cn69.next = ccx68; ccx68 = &cn69; } }
                                void * t70 = t67.code;
                                gm_b0_1 t71;
                                if (GM_PTR_TAGGED(t70)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t70))(t66);
                                } else {
                                    t71 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t70)(t67.env, ccx68, NULL, t66);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll54;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 128, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t72 = gm_l7;
                uint64_t t73 = (uint64_t)((uint64_t)t72 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t73;
            }
        }
        goto gm_ls74;
gm_ll54:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls74:;
gm_lb1:;
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb6;
                }
                {
                    {
                        for (;;) {
                            void * t77 = (void *)((uint8_t *)&F.l4);
                            gm_t9805qtonbsag t78 = gm_f_pop_570g79n(t77);
                            gm_l29 = t78;
                            uint8_t t79 = (uint8_t)((((uint8_t *)&gm_l29))[4] != 0);
                            if (!t79) {
                                goto gm_lb9;
                            }
                            uint32_t t80 = GM_LD(uint32_t, ((uint8_t *)&gm_l29));
                            gm_l9 = t80;
                            {
                                gm_closure t81 = gm_l5;
                                uint32_t t82 = gm_l9;
                                uint64_t t83 = (uint64_t)t82;
                                gm_closure t84 = t81;
                                gm_node *ccx85 = t84.cx;
                                gm_node cn86; { gm_node *f = gm_find(cx, 587034433); if (f) { cn86 = *f; cn86.next = ccx85; ccx85 = &cn86; } }
                                void * t87 = t84.code;
                                gm_b0_1 t88;
                                if (GM_PTR_TAGGED(t87)) {
                                    ((void (*)(uint64_t))GM_PTR_UNTAG(t87))(t83);
                                } else {
                                    t88 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t))t87)(t84.env, ccx85, NULL, t83);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll76;
                                }
                            }
gm_lb11:;
                        }
                    }
                    goto gm_ls89;
gm_ll76:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb9; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb11; }
                    }
                    goto gm_ll75;
gm_ls89:;
gm_lb9:;
                    void * t90 = (void *)((uint8_t *)&F.l3);
                    gm_t9805qtonbsag t91 = gm_f_pop_570g79n(t90);
                    gm_l30 = t91;
                    uint8_t t92 = (uint8_t)((((uint8_t *)&gm_l30))[4] != 0);
                    if (t92) {
                        uint32_t t93 = GM_LD(uint32_t, ((uint8_t *)&gm_l30));
                        gm_l10 = t93;
                    } else {
                        goto gm_lb6;
                    }
                    void * t94 = F.l0;
                    void * t95 = GM_LD(void *, (((uint8_t *)t94) + 8));
                    void * t96 = GM_LD(void *, ((uint8_t *)t95));
                    uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)t95) + 8));
                    uint32_t t98 = gm_l10;
                    if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_srcbg7brok07hu6, 132, 15);
                    void * t99 = (void *)(((uint8_t *)t96) + (uintptr_t)t98 * 424);
                    gm_l11 = t99;
                    void * t100 = gm_l11;
                    gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)t100) + 208));
                    gm_l12 = t101;
                    gm_l13 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t103 = gm_l13;
                            uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint8_t t105 = (t103 < t104);
                            if (!t105) {
                                goto gm_lb12;
                            }
                            {
                                void * t106 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint64_t t108 = gm_l13;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l14), (((uint8_t *)t106) + (uintptr_t)t108 * 24), 24);
                                        void * t109 = (void *)((uint8_t *)&F.l4);
                                        uint32_t t110 = GM_LD(uint32_t, (((uint8_t *)&gm_l14) + 4));
                                        gm_b0_1 t111 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t109, t110);
                                        if (gm_unw.kind) {
                                            goto gm_ll102;
                                        }
                                        goto gm_lb15;
                                    }
gm_lb16:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 133, 9);
                                }
gm_lb15:;
                            }
gm_lb14:;
                            uint64_t t112 = gm_l13;
                            uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                            gm_l13 = t113;
                        }
                    }
                    goto gm_ls114;
gm_ll102:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb12; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb14; }
                    }
                    goto gm_ll75;
gm_ls114:;
gm_lb12:;
                    void * t115 = gm_l11;
                    gm_b16_8 t116 = GM_LD(gm_b16_8, (((uint8_t *)t115) + 128));
                    gm_l15 = t116;
                    gm_l16 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t118 = gm_l16;
                            uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint8_t t120 = (t118 < t119);
                            if (!t120) {
                                goto gm_lb17;
                            }
                            {
                                void * t121 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t123 = gm_l16;
                                {
                                    {
                                        uint32_t t124 = GM_LD(uint32_t, (((uint8_t *)t121) + (uintptr_t)t123 * 4));
                                        gm_l17 = t124;
                                        void * t125 = gm_l11;
                                        void * t126 = GM_LD(void *, (((uint8_t *)t125) + 88));
                                        uint64_t t127 = GM_LD(uint64_t, ((((uint8_t *)t125) + 88) + 8));
                                        uint32_t t128 = gm_l17;
                                        if ((uintptr_t)t128 >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)t128, t127, gm_srcbg7brok07hu6, 135, 22);
                                        gm_b16_8 t129 = GM_LD(gm_b16_8, (((uint8_t *)t126) + (uintptr_t)t128 * 88));
                                        gm_l18 = t129;
                                        gm_l19 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t131 = gm_l19;
                                                uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                uint8_t t133 = (t131 < t132);
                                                if (!t133) {
                                                    goto gm_lb22;
                                                }
                                                {
                                                    void * t134 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                                    uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                    uint64_t t136 = gm_l19;
                                                    {
                                                        {
                                                            uint32_t t137 = GM_LD(uint32_t, (((uint8_t *)t134) + (uintptr_t)t136 * 4));
                                                            gm_l20 = t137;
                                                            void * t138 = gm_l11;
                                                            void * t139 = GM_LD(void *, (((uint8_t *)t138) + 8));
                                                            uint64_t t140 = GM_LD(uint64_t, ((((uint8_t *)t138) + 8) + 8));
                                                            uint32_t t141 = gm_l20;
                                                            if ((uintptr_t)t141 >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)t141, t140, gm_srcbg7brok07hu6, 136, 23);
                                                            void * t142 = (void *)(((uint8_t *)t139) + (uintptr_t)t141 * 40);
                                                            gm_l21 = t142;
                                                            void * t143 = gm_l21;
                                                            gm_t9qkh0rsooc8d t144 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t143));
                                                            gm_t9qkh0rsooc8d t145;
                                                            GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)4ULL));
                                                            gm_t9qkh0rsooc8d t146;
                                                            GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)5ULL));
                                                            gm_t9qkh0rsooc8d t147;
                                                            GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)45ULL));
                                                            gm_t9qkh0rsooc8d t148;
                                                            GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)46ULL));
                                                            gm_t8d5d2ep1fo6t t149;
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t149 + 0), t145);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t149 + 1), t146);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t149 + 2), t147);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t149 + 3), t148);
                                                            uint8_t t150 = 0;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t149) + 0, ((uint8_t *)&t144))) t150 = 1;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t149) + 1, ((uint8_t *)&t144))) t150 = 1;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t149) + 2, ((uint8_t *)&t144))) t150 = 1;
                                                            if (gm_eqskds3peaki(((uint8_t *)&t149) + 3, ((uint8_t *)&t144))) t150 = 1;
                                                            uint8_t t151 = (uint8_t)(t150);
                                                            if (t151) {
                                                                void * t152 = (void *)((uint8_t *)&F.l4);
                                                                void * t153 = gm_l21;
                                                                uint32_t t154 = GM_LD(uint32_t, (((uint8_t *)t153) + 20));
                                                                gm_b0_1 t155 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t152, t154);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll130;
                                                                }
                                                            } else {
                                                                {
                                                                    {
                                                                        void * t156 = gm_l21;
                                                                        gm_t9qkh0rsooc8d t157 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t156));
                                                                        uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)&t157) + 0));
                                                                        uint8_t t159 = (uint8_t)((t158 == ((uint8_t)65ULL)));
                                                                        if (!t159) {
                                                                            goto gm_lb28;
                                                                        }
                                                                        void * t160 = gm_l21;
                                                                        uint32_t t161 = GM_LD(uint32_t, (((uint8_t *)t160) + 8));
                                                                        uint8_t t162 = ((t161 == ((uint32_t)4294967295ULL)));
                                                                        if (!t162) {
                                                                            goto gm_lb28;
                                                                        }
                                                                        void * t163 = (void *)((uint8_t *)&F.l4);
                                                                        void * t164 = gm_l21;
                                                                        int64_t t165 = GM_LD(int64_t, (((uint8_t *)t164) + 32));
                                                                        gm_t9qkh0rsooc8d t166;
                                                                        GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)65ULL));
                                                                        if (!((int64_t)(t165) >= 0 && (int64_t)(t165) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 137, 141);
                                                                        uint32_t t167 = (uint32_t)t165;
                                                                        gm_b0_1 t168 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t163, t167);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll130;
                                                                        }
                                                                        goto gm_lb27;
                                                                    }
gm_lb28:;
                                                                }
gm_lb27:;
                                                            }
                                                            goto gm_lb25;
                                                        }
gm_lb26:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 135, 13);
                                                    }
gm_lb25:;
                                                }
gm_lb24:;
                                                uint64_t t169 = gm_l19;
                                                uint64_t t170 = (uint64_t)((uint64_t)t169 + (uint64_t)((uint64_t)1ULL));
                                                gm_l19 = t170;
                                            }
                                        }
                                        goto gm_ls171;
gm_ll130:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                        if (gm_unw.kind == GM_BREAK) {
                                        gm_unw.kind = GM_NONE; goto gm_lb22; }
                                        if (gm_unw.kind == GM_CONTINUE) {
                                        gm_unw.kind = GM_NONE; goto gm_lb24; }
                                        }
                                        goto gm_ll117;
gm_ls171:;
gm_lb22:;
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 134, 9);
                                }
gm_lb20:;
                            }
gm_lb19:;
                            uint64_t t172 = gm_l16;
                            uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                            gm_l16 = t173;
                        }
                    }
                    goto gm_ls174;
gm_ll117:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb17; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb19; }
                    }
                    goto gm_ll75;
gm_ls174:;
gm_lb17:;
                }
gm_lb8:;
            }
        }
        goto gm_ls175;
gm_ll75:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls175:;
gm_lb6:;
    }
    {
        gm_l23 = ((uint64_t)0ULL);
        uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_l22 = t176;
        {
            for (;;) {
                uint64_t t178 = gm_l23;
                uint64_t t179 = gm_l22;
                uint8_t t180 = (t178 < t179);
                if (!t180) {
                    goto gm_lb29;
                }
                {
                    {
                        {
                            uint64_t t181 = gm_l23;
                            gm_l24 = t181;
                            void * t182 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            uint64_t t184 = gm_l24;
                            if ((uintptr_t)t184 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t184, t183, gm_srcbg7brok07hu6, 142, 12);
                            uint8_t t185 = GM_LD(uint8_t, (((uint8_t *)t182) + (uintptr_t)t184 * 1));
                            if (t185) {
                                gm_l31 = ((uint8_t)1);
                            } else {
                                void * t186 = F.l0;
                                void * t187 = GM_LD(void *, ((uint8_t *)t186));
                                void * t188 = GM_LD(void *, (((uint8_t *)t187) + 56));
                                uint64_t t189 = GM_LD(uint64_t, ((((uint8_t *)t187) + 56) + 8));
                                uint64_t t190 = gm_l24;
                                if ((uintptr_t)t190 >= (uintptr_t)(t189)) gm_trap_index((uintptr_t)t190, t189, gm_srcbg7brok07hu6, 142, 28);
                                uint64_t t191 = GM_LD(uint64_t, (((((uint8_t *)t188) + (uintptr_t)t190 * 112) + 72) + 8));
                                uint8_t t192 = ((t191 == ((uint64_t)0ULL)));
                                gm_l31 = t192;
                            }
                            uint8_t t193 = gm_l31;
                            if (t193) {
                                goto gm_lb31;
                            }
                            void * t194 = F.l0;
                            void * t195 = GM_LD(void *, ((uint8_t *)t194));
                            void * t196 = GM_LD(void *, (((uint8_t *)t195) + 56));
                            uint64_t t197 = GM_LD(uint64_t, ((((uint8_t *)t195) + 56) + 8));
                            uint64_t t198 = gm_l24;
                            if ((uintptr_t)t198 >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)t198, t197, gm_srcbg7brok07hu6, 143, 9);
                            void * t199 = (void *)((((uint8_t *)t196) + (uintptr_t)t198 * 112) + 72);
                            gm_f_clear_r9odesb(t199);
                            void * t200 = F.l0;
                            void * t201 = GM_LD(void *, ((uint8_t *)t200));
                            void * t202 = GM_LD(void *, (((uint8_t *)t201) + 56));
                            uint64_t t203 = GM_LD(uint64_t, ((((uint8_t *)t201) + 56) + 8));
                            uint64_t t204 = gm_l24;
                            if ((uintptr_t)t204 >= (uintptr_t)(t203)) gm_trap_index((uintptr_t)t204, t203, gm_srcbg7brok07hu6, 144, 9);
                            void * t205 = (void *)(((uint8_t *)t202) + (uintptr_t)t204 * 112);
                            gm_f_clear_h4369ui(t205);
                            void * t206 = F.l0;
                            void * t207 = GM_LD(void *, ((uint8_t *)t206));
                            void * t208 = GM_LD(void *, (((uint8_t *)t207) + 56));
                            uint64_t t209 = GM_LD(uint64_t, ((((uint8_t *)t207) + 56) + 8));
                            uint64_t t210 = gm_l24;
                            if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_srcbg7brok07hu6, 145, 9);
                            GM_ST(uint64_t, ((((uint8_t *)t208) + (uintptr_t)t210 * 112) + 40), ((uint64_t)0ULL));
                            goto gm_lb32;
                        }
gm_lb33:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 141, 5);
                    }
gm_lb32:;
                }
gm_lb31:;
                uint64_t t211 = gm_l23;
                uint64_t t212 = (uint64_t)((uint64_t)t211 + (uint64_t)((uint64_t)1ULL));
                gm_l23 = t212;
            }
        }
gm_lb29:;
        gm_trqfvmjtt4sij t213;
        gm_f_list_5dhgg4i_sso7d0d((void *)&t213, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l25 = t213;
        gm_l27 = ((uint64_t)0ULL);
    }
    {
        void * t214 = F.l0;
        void * t215 = GM_LD(void *, (((uint8_t *)t214) + 8));
        uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)t215) + 8));
        gm_l26 = t216;
        {
            for (;;) {
                uint64_t t218 = gm_l27;
                uint64_t t219 = gm_l26;
                uint8_t t220 = (t218 < t219);
                if (!t220) {
                    goto gm_lb34;
                }
                {
                    {
                        {
                            uint64_t t221 = gm_l27;
                            gm_l28 = t221;
                            void * t222 = GM_LD(void *, ((uint8_t *)&F.l1));
                            uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
                            uint64_t t224 = gm_l28;
                            if ((uintptr_t)t224 >= (uintptr_t)(t223)) gm_trap_index((uintptr_t)t224, t223, gm_srcbg7brok07hu6, 148, 32);
                            uint8_t t225 = GM_LD(uint8_t, (((uint8_t *)t222) + (uintptr_t)t224 * 1));
                            if (t225) {
                                void * t226 = (void *)((uint8_t *)&F.l25);
                                uint64_t t227 = gm_l28;
                                gm_b0_1 t228 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t226, t227);
                                if (gm_unw.kind) {
                                    goto gm_ll217;
                                }
                            }
                            goto gm_lb37;
                        }
gm_lb38:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 148, 5);
                    }
gm_lb37:;
                }
gm_lb36:;
                uint64_t t229 = gm_l27;
                uint64_t t230 = (uint64_t)((uint64_t)t229 + (uint64_t)((uint64_t)1ULL));
                gm_l27 = t230;
            }
        }
        goto gm_ls231;
gm_ll217:;
        if (gm_unw.frame == &F.h && gm_unw.label == 7) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb34; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb36; }
        }
        goto gm_lad;
gm_ls231:;
gm_lb34:;
        memmove(gm_out, ((uint8_t *)&F.l25), 40);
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
__attribute__((aligned(4))) uint32_t gm_f_splice_cchu90a(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3) {
    struct gm_fr_splice_cchu90a F;
    uint64_t gm_l2; /* at */
    void * gm_l3; /* c */
    uint32_t gm_l4; /* v */
    uint8_t gm_l7; /* cold */
    gm_b16_8 gm_l8; /* rest */
    uint32_t gm_l9; /* second */
    uint32_t gm_l11; /* line */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint32_t gm_l14; /* w */
    uint32_t gm_l15; /* again */
    gm_b16_8 gm_l16; /* blocks */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* x */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint32_t gm_l23; /* w */
    void * gm_l24; /* i */
    uint32_t gm_l25; /* slots */
    uint32_t gm_l26; /* sites */
    gm_closure gm_l27; /* value */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint32_t gm_l32; /* x */
    void * gm_l33; /* to */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint32_t gm_l36; /* y */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint32_t gm_l39; /* w */
    void * gm_l40; /* i */
    void * gm_l41; /* j */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* a */
    gm_b16_8 gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    uint32_t gm_l47; /* t */
    void * gm_l48; /* out */
    gm_b16_8 gm_l51; /* <tmp> */
    uint64_t gm_l52; /* <tmp> */
    uint32_t gm_l53; /* w */
    gm_b16_8 gm_l54; /* vals */
    gm_t9qkh0rsooc8d gm_l55; /* ty */
    void * gm_l56; /* ins */
    uint32_t gm_l57; /* entry */
    gm_b16_8 gm_l58; /* <tmp> */
    uint64_t gm_l59; /* <tmp> */
    uint32_t gm_l60; /* x */
    GM_STACK_CHECK(&F, 4804u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l61;
    uint32_t gm_l62;
    uint32_t gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    gm_t9qkh0rsooc8d gm_l67;
    {
        void * t76 = F.l0;
        void * t77 = GM_LD(void *, (((uint8_t *)t76) + 88));
        uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t76) + 88) + 8));
        uint32_t t79 = F.l1;
        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcbg7brok07hu6, 226, 10);
        void * t80 = GM_LD(void *, (((uint8_t *)t77) + (uintptr_t)t79 * 88));
        uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)t77) + (uintptr_t)t79 * 88) + 8));
        uint64_t t82 = gm_l2;
        if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srcbg7brok07hu6, 226, 10);
        uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)t80) + (uintptr_t)t82 * 4));
        gm_l4 = t83;
        void * t84 = F.l0;
        void * t85 = GM_LD(void *, (((uint8_t *)t84) + 8));
        uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t84) + 8) + 8));
        uint32_t t87 = gm_l4;
        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcbg7brok07hu6, 227, 13);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t85) + (uintptr_t)t87 * 40), 40);
        void * t88 = F.l0;
        void * t89 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t90 = gm_f_args_of_c1jph0l(t88, t89);
        gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
        gm_f_copied_rmmradr((void *)&F.l6, (void *)NULL, cx, NULL, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t92 = F.l0;
        void * t93 = GM_LD(void *, (((uint8_t *)t92) + 88));
        uint64_t t94 = GM_LD(uint64_t, ((((uint8_t *)t92) + 88) + 8));
        uint32_t t95 = F.l1;
        if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_srcbg7brok07hu6, 229, 13);
        uint8_t t96 = GM_LD(uint8_t, ((((uint8_t *)t93) + (uintptr_t)t95 * 88) + 80));
        gm_l7 = t96;
        void * t97 = F.l0;
        void * t98 = GM_LD(void *, (((uint8_t *)t97) + 88));
        uint64_t t99 = GM_LD(uint64_t, ((((uint8_t *)t97) + 88) + 8));
        uint32_t t100 = F.l1;
        if ((uintptr_t)t100 >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)t100, t99, gm_srcbg7brok07hu6, 230, 13);
        void * t101 = GM_LD(void *, (((uint8_t *)t98) + (uintptr_t)t100 * 88));
        uint64_t t102 = GM_LD(uint64_t, ((((uint8_t *)t98) + (uintptr_t)t100 * 88) + 8));
        uint64_t t103 = gm_l2;
        uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
        if (o105) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 230, 29);
        uint64_t t106 = r104;
        uint64_t t107 = (uintptr_t)t106;
        uint64_t t108 = (uintptr_t)t102;
        if (t107 > t108 || t108 > (uintptr_t)t102) gm_trap_slice(t107, t108, t102, gm_srcbg7brok07hu6, 230, 13);
        uint64_t t109 = ((uintptr_t)t102) - (uintptr_t)t106;
        gm_b16_8 t110;
        GM_ST(void *, (uint8_t *)&t110, (void *)(((uint8_t *)t101 + (uintptr_t)t106 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(t109));
        gm_l8 = t110;
        gm_l9 = ((uint32_t)4294967295ULL);
        {
            {
                uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t112 = (t111 > ((uint64_t)0ULL));
                if (!t112) {
                    goto gm_lb2;
                }
                void * t113 = F.l0;
                void * t114 = GM_LD(void *, (((uint8_t *)t113) + 8));
                uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t113) + 8) + 8));
                void * t116 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)t116) + (uintptr_t)((uint64_t)0ULL) * 4));
                if ((uintptr_t)t118 >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)t118, t115, gm_srcbg7brok07hu6, 232, 25);
                gm_t9qkh0rsooc8d t119 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t114) + (uintptr_t)t118 * 40));
                uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&t119) + 0));
                uint8_t t121 = (uint8_t)((t120 == ((uint8_t)66ULL)));
                if (!t121) {
                    goto gm_lb2;
                }
                void * t122 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint32_t t124 = GM_LD(uint32_t, (((uint8_t *)t122) + (uintptr_t)((uint64_t)0ULL) * 4));
                gm_t9qkh0rsooc8d t125;
                GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)66ULL));
                gm_l9 = t124;
                void * t126 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t128 = (uintptr_t)((uint64_t)1ULL);
                uint64_t t129 = (uintptr_t)t127;
                if (t128 > t129 || t129 > (uintptr_t)t127) gm_trap_slice(t128, t129, t127, gm_srcbg7brok07hu6, 234, 16);
                uint64_t t130 = ((uintptr_t)t127) - (uintptr_t)((uint64_t)1ULL);
                gm_b16_8 t131;
                GM_ST(void *, (uint8_t *)&t131, (void *)(((uint8_t *)t126 + (uintptr_t)((uint64_t)1ULL) * 4)));
                GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(t130));
                gm_l8 = t131;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        void * t132 = F.l0;
        uint32_t t133 = gm_f_new_block_9e7d5je((void *)NULL, cx, NULL, t132);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t133;
        void * t134 = F.l0;
        void * t135 = GM_LD(void *, (((uint8_t *)t134) + 88));
        uint64_t t136 = GM_LD(uint64_t, ((((uint8_t *)t134) + 88) + 8));
        uint32_t t137 = F.l10;
        if ((uintptr_t)t137 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t137, t136, gm_srcbg7brok07hu6, 237, 5);
        uint8_t t138 = gm_l7;
        GM_ST(uint8_t, ((((uint8_t *)t135) + (uintptr_t)t137 * 88) + 80), t138);
        gm_l11 = ((uint32_t)4294967295ULL);
        void * t139 = F.l0;
        void * t140 = GM_LD(void *, (((uint8_t *)t139) + 88));
        uint64_t t141 = GM_LD(uint64_t, ((((uint8_t *)t139) + 88) + 8));
        uint32_t t142 = F.l1;
        if ((uintptr_t)t142 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t142, t141, gm_srcbg7brok07hu6, 240, 14);
        void * t143 = GM_LD(void *, (((uint8_t *)t140) + (uintptr_t)t142 * 88));
        uint64_t t144 = GM_LD(uint64_t, ((((uint8_t *)t140) + (uintptr_t)t142 * 88) + 8));
        uint64_t t145 = gm_l2;
        uint64_t t146 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t147 = (uintptr_t)t145;
        if (t146 > t147 || t147 > (uintptr_t)t144) gm_trap_slice(t146, t147, t144, gm_srcbg7brok07hu6, 240, 14);
        uint64_t t148 = ((uintptr_t)t145) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t149;
        GM_ST(void *, (uint8_t *)&t149, (void *)(((uint8_t *)t143 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(t148));
        gm_l12 = t149;
        gm_l13 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t151 = gm_l13;
                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t153 = (t151 < t152);
                if (!t153) {
                    goto gm_lb3;
                }
                {
                    void * t154 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t156 = gm_l13;
                    {
                        {
                            uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)t154) + (uintptr_t)t156 * 4));
                            gm_l14 = t157;
                            void * t158 = F.l0;
                            void * t159 = GM_LD(void *, (((uint8_t *)t158) + 8));
                            uint64_t t160 = GM_LD(uint64_t, ((((uint8_t *)t158) + 8) + 8));
                            uint32_t t161 = gm_l14;
                            if ((uintptr_t)t161 >= (uintptr_t)(t160)) gm_trap_index((uintptr_t)t161, t160, gm_srcbg7brok07hu6, 240, 41);
                            gm_t9qkh0rsooc8d t162 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t159) + (uintptr_t)t161 * 40));
                            uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&t162) + 0));
                            uint8_t t164 = (uint8_t)((t163 == ((uint8_t)71ULL)));
                            gm_t9qkh0rsooc8d t165;
                            GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)71ULL));
                            if (t164) {
                                uint32_t t166 = gm_l14;
                                gm_l11 = t166;
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 240, 5);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t167 = gm_l13;
                uint64_t t168 = (uint64_t)((uint64_t)t167 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t168;
            }
        }
gm_lb3:;
        uint32_t t169 = gm_l11;
        uint8_t t170 = ((t169 == ((uint32_t)4294967295ULL)));
        if (t170) {
            gm_l15 = ((uint32_t)4294967295ULL);
        } else {
            void * t171 = F.l0;
            void * t172 = F.l0;
            void * t173 = GM_LD(void *, (((uint8_t *)t172) + 8));
            uint64_t t174 = GM_LD(uint64_t, ((((uint8_t *)t172) + 8) + 8));
            uint32_t t175 = gm_l11;
            if ((uintptr_t)t175 >= (uintptr_t)(t174)) gm_trap_index((uintptr_t)t175, t174, gm_srcbg7brok07hu6, 241, 53);
            uint32_t t176 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t171, &(*(gm_tv02ib90236ti *)(((uint8_t *)t173) + (uintptr_t)t175 * 40)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t176;
        }
    }
    {
        void * t177 = F.l0;
        void * t178 = F.l0;
        void * t179 = GM_LD(void *, (((uint8_t *)t178) + 8));
        uint64_t t180 = GM_LD(uint64_t, ((((uint8_t *)t178) + 8) + 8));
        void * t181 = GM_LD(void *, ((uint8_t *)&gm_l8));
        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        uint64_t x186 = t183;
        uint64_t r184 = (uint64_t)(x186 - ((uint64_t)1ULL)); bool o185 = r184 > x186;
        if (o185) gm_trap("integer overflow in `-`", gm_srcbg7brok07hu6, 242, 36);
        uint64_t t187 = r184;
        if ((uintptr_t)t187 >= (uintptr_t)(t182)) gm_trap_index((uintptr_t)t187, t182, gm_srcbg7brok07hu6, 242, 31);
        uint32_t t188 = GM_LD(uint32_t, (((uint8_t *)t181) + (uintptr_t)t187 * 4));
        if ((uintptr_t)t188 >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)t188, t180, gm_srcbg7brok07hu6, 242, 25);
        void * t189 = (void *)(((uint8_t *)t179) + (uintptr_t)t188 * 40);
        gm_closure t190 = ((gm_closure){(void *)gm_f_fn_go5rg8b, (void *)&F.h, cx});
        gm_f_for_each_target_ceojvht(t177, t189, t190);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t191 = gm_l3;
        uint64_t t192 = GM_LD(uint64_t, ((((uint8_t *)t191) + 88) + 8));
        gm_b16_8 t193 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t192, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjgls74n7fk)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t193;
        void * t194 = gm_l3;
        uint64_t t195 = GM_LD(uint64_t, ((((uint8_t *)t194) + 8) + 8));
        gm_b16_8 t196 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t195, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k6jf5h67kj8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t196;
        void * t197 = gm_l3;
        gm_b16_8 t198 = GM_LD(gm_b16_8, (((uint8_t *)t197) + 128));
        gm_l18 = t198;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t200 = gm_l19;
                uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint8_t t202 = (t200 < t201);
                if (!t202) {
                    goto gm_lb8;
                }
                {
                    void * t203 = GM_LD(void *, ((uint8_t *)&gm_l18));
                    uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint64_t t205 = gm_l19;
                    {
                        {
                            uint32_t t206 = GM_LD(uint32_t, (((uint8_t *)t203) + (uintptr_t)t205 * 4));
                            gm_l20 = t206;
                            void * t207 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint32_t t209 = gm_l20;
                            if ((uintptr_t)t209 >= (uintptr_t)(t208)) gm_trap_index((uintptr_t)t209, t208, gm_srcbg7brok07hu6, 247, 9);
                            void * t210 = F.l0;
                            uint32_t t211 = gm_f_new_block_9e7d5je((void *)NULL, cx, NULL, t210);
                            if (gm_unw.kind) {
                                goto gm_ll199;
                            }
                            GM_ST(uint32_t, (((uint8_t *)t207) + (uintptr_t)t209 * 4), t211);
                            void * t212 = F.l0;
                            void * t213 = GM_LD(void *, (((uint8_t *)t212) + 88));
                            uint64_t t214 = GM_LD(uint64_t, ((((uint8_t *)t212) + 88) + 8));
                            void * t215 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint32_t t217 = gm_l20;
                            if ((uintptr_t)t217 >= (uintptr_t)(t216)) gm_trap_index((uintptr_t)t217, t216, gm_srcbg7brok07hu6, 248, 18);
                            uint32_t t218 = GM_LD(uint32_t, (((uint8_t *)t215) + (uintptr_t)t217 * 4));
                            if ((uintptr_t)t218 >= (uintptr_t)(t214)) gm_trap_index((uintptr_t)t218, t214, gm_srcbg7brok07hu6, 248, 9);
                            uint8_t t219 = gm_l7;
                            if (t219) {
                                gm_l61 = ((uint8_t)1);
                            } else {
                                void * t220 = gm_l3;
                                void * t221 = GM_LD(void *, (((uint8_t *)t220) + 88));
                                uint64_t t222 = GM_LD(uint64_t, ((((uint8_t *)t220) + 88) + 8));
                                uint32_t t223 = gm_l20;
                                if ((uintptr_t)t223 >= (uintptr_t)(t222)) gm_trap_index((uintptr_t)t223, t222, gm_srcbg7brok07hu6, 248, 44);
                                uint8_t t224 = GM_LD(uint8_t, ((((uint8_t *)t221) + (uintptr_t)t223 * 88) + 80));
                                gm_l61 = t224;
                            }
                            uint8_t t225 = gm_l61;
                            GM_ST(uint8_t, ((((uint8_t *)t213) + (uintptr_t)t218 * 88) + 80), t225);
                            void * t226 = F.l0;
                            void * t227 = GM_LD(void *, (((uint8_t *)t226) + 88));
                            uint64_t t228 = GM_LD(uint64_t, ((((uint8_t *)t226) + 88) + 8));
                            void * t229 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint32_t t231 = gm_l20;
                            if ((uintptr_t)t231 >= (uintptr_t)(t230)) gm_trap_index((uintptr_t)t231, t230, gm_srcbg7brok07hu6, 249, 18);
                            uint32_t t232 = GM_LD(uint32_t, (((uint8_t *)t229) + (uintptr_t)t231 * 4));
                            if ((uintptr_t)t232 >= (uintptr_t)(t228)) gm_trap_index((uintptr_t)t232, t228, gm_srcbg7brok07hu6, 249, 9);
                            void * t233 = gm_l3;
                            void * t234 = GM_LD(void *, (((uint8_t *)t233) + 88));
                            uint64_t t235 = GM_LD(uint64_t, ((((uint8_t *)t233) + 88) + 8));
                            uint32_t t236 = gm_l20;
                            if ((uintptr_t)t236 >= (uintptr_t)(t235)) gm_trap_index((uintptr_t)t236, t235, gm_srcbg7brok07hu6, 249, 36);
                            uint8_t t237 = GM_LD(uint8_t, ((((uint8_t *)t234) + (uintptr_t)t236 * 88) + 81));
                            GM_ST(uint8_t, ((((uint8_t *)t227) + (uintptr_t)t232 * 88) + 81), t237);
                            void * t238 = gm_l3;
                            void * t239 = GM_LD(void *, (((uint8_t *)t238) + 88));
                            uint64_t t240 = GM_LD(uint64_t, ((((uint8_t *)t238) + 88) + 8));
                            uint32_t t241 = gm_l20;
                            if ((uintptr_t)t241 >= (uintptr_t)(t240)) gm_trap_index((uintptr_t)t241, t240, gm_srcbg7brok07hu6, 250, 18);
                            gm_b16_8 t242 = GM_LD(gm_b16_8, (((uint8_t *)t239) + (uintptr_t)t241 * 88));
                            gm_l21 = t242;
                            gm_l22 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t244 = gm_l22;
                                    uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                    uint8_t t246 = (t244 < t245);
                                    if (!t246) {
                                        goto gm_lb13;
                                    }
                                    {
                                        void * t247 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                        uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                        uint64_t t249 = gm_l22;
                                        {
                                            {
                                                uint32_t t250 = GM_LD(uint32_t, (((uint8_t *)t247) + (uintptr_t)t249 * 4));
                                                gm_l23 = t250;
                                                void * t251 = gm_l3;
                                                void * t252 = GM_LD(void *, (((uint8_t *)t251) + 8));
                                                uint64_t t253 = GM_LD(uint64_t, ((((uint8_t *)t251) + 8) + 8));
                                                uint32_t t254 = gm_l23;
                                                if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srcbg7brok07hu6, 251, 19);
                                                void * t255 = (void *)(((uint8_t *)t252) + (uintptr_t)t254 * 40);
                                                gm_l24 = t255;
                                                void * t256 = GM_LD(void *, ((uint8_t *)&F.l17));
                                                uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                                uint32_t t258 = gm_l23;
                                                if ((uintptr_t)t258 >= (uintptr_t)(t257)) gm_trap_index((uintptr_t)t258, t257, gm_srcbg7brok07hu6, 252, 13);
                                                void * t259 = gm_l24;
                                                gm_t9qkh0rsooc8d t260 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t259));
                                                uint8_t t261 = GM_LD(uint8_t, (((uint8_t *)&t260) + 0));
                                                uint8_t t262 = (uint8_t)((t261 == ((uint8_t)6ULL)));
                                                gm_t9qkh0rsooc8d t263;
                                                GM_ST(uint8_t, ((uint8_t *)&t263 + 0), ((uint8_t)6ULL));
                                                if (t262) {
                                                    void * t264 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                    uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                    void * t266 = gm_l24;
                                                    uint32_t t267 = GM_LD(uint32_t, (((uint8_t *)t266) + 20));
                                                    if ((uintptr_t)t267 >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)t267, t265, gm_srcbg7brok07hu6, 252, 46);
                                                    uint32_t t268 = GM_LD(uint32_t, (((uint8_t *)t264) + (uintptr_t)t267 * 4));
                                                    uint32_t t269 = (uint32_t)~((uint32_t)3758096384ULL);
                                                    uint32_t t270 = (uint32_t)(t268 & t269);
                                                    gm_l62 = t270;
                                                } else {
                                                    void * t271 = F.l0;
                                                    void * t272 = gm_l24;
                                                    uint32_t t273 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t271, &(*(gm_tv02ib90236ti *)((uint8_t *)t272)));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll243;
                                                    }
                                                    gm_l62 = t273;
                                                }
                                                uint32_t t274 = gm_l62;
                                                GM_ST(uint32_t, (((uint8_t *)t256) + (uintptr_t)t258 * 4), t274);
                                                goto gm_lb16;
                                            }
gm_lb17:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 250, 9);
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    uint64_t t275 = gm_l22;
                                    uint64_t t276 = (uint64_t)((uint64_t)t275 + (uint64_t)((uint64_t)1ULL));
                                    gm_l22 = t276;
                                }
                            }
                            goto gm_ls277;
gm_ll243:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb15; }
                            }
                            goto gm_ll199;
gm_ls277:;
gm_lb13:;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 246, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t278 = gm_l19;
                uint64_t t279 = (uint64_t)((uint64_t)t278 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t279;
            }
        }
        goto gm_ls280;
gm_ll199:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb10; }
        }
        goto gm_lad;
gm_ls280:;
gm_lb8:;
    }
    {
        void * t281 = F.l0;
        uint64_t t282 = GM_LD(uint64_t, ((((uint8_t *)t281) + 168) + 8));
        if (!((uint64_t)(t282) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 255, 14);
        uint32_t t283 = (uint32_t)t282;
        gm_l25 = t283;
        void * t284 = F.l0;
        void * t285 = (void *)(((uint8_t *)t284) + 168);
        void * t286 = gm_l3;
        gm_b16_8 t287 = GM_LD(gm_b16_8, (((uint8_t *)t286) + 168));
        gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&t287));
        gm_b0_1 t289 = gm_f_extend_24cu14q((void *)NULL, cx, NULL, t285, t288);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t290 = F.l0;
        uint64_t t291 = GM_LD(uint64_t, ((((uint8_t *)t290) + 208) + 8));
        if (!((uint64_t)(t291) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 257, 14);
        uint32_t t292 = (uint32_t)t291;
        gm_l26 = t292;
        void * t293 = F.l0;
        void * t294 = (void *)(((uint8_t *)t293) + 208);
        void * t295 = gm_l3;
        gm_b16_8 t296 = GM_LD(gm_b16_8, (((uint8_t *)t295) + 208));
        gm_b16_8 t297 = GM_LD(gm_b16_8, ((uint8_t *)&t296));
        gm_b0_1 t298 = gm_f_extend_skll13c((void *)NULL, cx, NULL, t294, t297);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t299 = ((gm_closure){(void *)gm_f_value_kc6r7sa, (void *)&F.h, cx});
        gm_l27 = t299;
        gm_trqfvmjtt4sij t300;
        gm_f_list_go2qg0b((void *)&t300, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l28 = t300;
        gm_trqfvmjtt4sij t301;
        gm_f_list_go2qg0b((void *)&t301, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l29 = t301;
        void * t302 = gm_l3;
        gm_b16_8 t303 = GM_LD(gm_b16_8, (((uint8_t *)t302) + 128));
        gm_l30 = t303;
        gm_l31 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t305 = gm_l31;
                    uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    uint8_t t307 = (t305 < t306);
                    if (!t307) {
                        goto gm_lb18;
                    }
                    {
                        {
                            void * t308 = GM_LD(void *, ((uint8_t *)&gm_l30));
                            uint64_t t309 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t t310 = gm_l31;
                            {
                                {
                                    {
                                        {
                                            uint32_t t311 = GM_LD(uint32_t, (((uint8_t *)t308) + (uintptr_t)t310 * 4));
                                            gm_l32 = t311;
                                            void * t312 = F.l0;
                                            void * t313 = GM_LD(void *, (((uint8_t *)t312) + 88));
                                            uint64_t t314 = GM_LD(uint64_t, ((((uint8_t *)t312) + 88) + 8));
                                            void * t315 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                            uint64_t t316 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                            uint32_t t317 = gm_l32;
                                            if ((uintptr_t)t317 >= (uintptr_t)(t316)) gm_trap_index((uintptr_t)t317, t316, gm_srcbg7brok07hu6, 263, 25);
                                            uint32_t t318 = GM_LD(uint32_t, (((uint8_t *)t315) + (uintptr_t)t317 * 4));
                                            if ((uintptr_t)t318 >= (uintptr_t)(t314)) gm_trap_index((uintptr_t)t318, t314, gm_srcbg7brok07hu6, 263, 16);
                                            void * t319 = (void *)(((uint8_t *)t313) + (uintptr_t)t318 * 88);
                                            gm_l33 = t319;
                                            void * t320 = gm_l3;
                                            void * t321 = GM_LD(void *, (((uint8_t *)t320) + 88));
                                            uint64_t t322 = GM_LD(uint64_t, ((((uint8_t *)t320) + 88) + 8));
                                            uint32_t t323 = gm_l32;
                                            if ((uintptr_t)t323 >= (uintptr_t)(t322)) gm_trap_index((uintptr_t)t323, t322, gm_srcbg7brok07hu6, 264, 18);
                                            gm_b16_8 t324 = GM_LD(gm_b16_8, ((((uint8_t *)t321) + (uintptr_t)t323 * 88) + 40));
                                            gm_l34 = t324;
                                            gm_l35 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t326 = gm_l35;
                                                    uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                    uint8_t t328 = (t326 < t327);
                                                    if (!t328) {
                                                        goto gm_lb23;
                                                    }
                                                    {
                                                        void * t329 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                                        uint64_t t330 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                        uint64_t t331 = gm_l35;
                                                        {
                                                            {
                                                                uint32_t t332 = GM_LD(uint32_t, (((uint8_t *)t329) + (uintptr_t)t331 * 4));
                                                                gm_l36 = t332;
                                                                void * t333 = gm_l33;
                                                                void * t334 = (void *)(((uint8_t *)t333) + 40);
                                                                void * t335 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                uint32_t t337 = gm_l36;
                                                                if ((uintptr_t)t337 >= (uintptr_t)(t336)) gm_trap_index((uintptr_t)t337, t336, gm_srcbg7brok07hu6, 264, 52);
                                                                uint32_t t338 = GM_LD(uint32_t, (((uint8_t *)t335) + (uintptr_t)t337 * 4));
                                                                gm_b0_1 t339 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t334, t338);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll325;
                                                                }
                                                                goto gm_lb26;
                                                            }
gm_lb27:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 264, 9);
                                                        }
gm_lb26:;
                                                    }
gm_lb25:;
                                                    uint64_t t340 = gm_l35;
                                                    uint64_t t341 = (uint64_t)((uint64_t)t340 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l35 = t341;
                                                }
                                            }
                                            goto gm_ls342;
gm_ll325:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb25; }
                                            }
                                            goto gm_ll304;
gm_ls342:;
gm_lb23:;
                                            void * t343 = gm_l3;
                                            void * t344 = GM_LD(void *, (((uint8_t *)t343) + 88));
                                            uint64_t t345 = GM_LD(uint64_t, ((((uint8_t *)t343) + 88) + 8));
                                            uint32_t t346 = gm_l32;
                                            if ((uintptr_t)t346 >= (uintptr_t)(t345)) gm_trap_index((uintptr_t)t346, t345, gm_srcbg7brok07hu6, 265, 18);
                                            gm_b16_8 t347 = GM_LD(gm_b16_8, (((uint8_t *)t344) + (uintptr_t)t346 * 88));
                                            gm_l37 = t347;
                                            gm_l38 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    {
                                                        uint64_t t349 = gm_l38;
                                                        uint64_t t350 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                        uint8_t t351 = (t349 < t350);
                                                        if (!t351) {
                                                            goto gm_lb28;
                                                        }
                                                        {
                                                            {
                                                                void * t352 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                                uint64_t t353 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                                uint64_t t354 = gm_l38;
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint32_t t355 = GM_LD(uint32_t, (((uint8_t *)t352) + (uintptr_t)t354 * 4));
                                                                                gm_l39 = t355;
                                                                                void * t356 = gm_l3;
                                                                                void * t357 = GM_LD(void *, (((uint8_t *)t356) + 8));
                                                                                uint64_t t358 = GM_LD(uint64_t, ((((uint8_t *)t356) + 8) + 8));
                                                                                uint32_t t359 = gm_l39;
                                                                                if ((uintptr_t)t359 >= (uintptr_t)(t358)) gm_trap_index((uintptr_t)t359, t358, gm_srcbg7brok07hu6, 266, 19);
                                                                                void * t360 = (void *)(((uint8_t *)t357) + (uintptr_t)t359 * 40);
                                                                                gm_l40 = t360;
                                                                                void * t361 = gm_l40;
                                                                                gm_t9qkh0rsooc8d t362 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t361));
                                                                                uint8_t t363 = GM_LD(uint8_t, (((uint8_t *)&t362) + 0));
                                                                                uint8_t t364 = (uint8_t)((t363 == ((uint8_t)6ULL)));
                                                                                gm_t9qkh0rsooc8d t365;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t365 + 0), ((uint8_t)6ULL));
                                                                                if (t364) {
                                                                                    goto gm_lb30;
                                                                                }
                                                                                void * t366 = gm_l33;
                                                                                void * t367 = (void *)((uint8_t *)t366);
                                                                                void * t368 = GM_LD(void *, ((uint8_t *)&F.l17));
                                                                                uint64_t t369 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                                                                uint32_t t370 = gm_l39;
                                                                                if ((uintptr_t)t370 >= (uintptr_t)(t369)) gm_trap_index((uintptr_t)t370, t369, gm_srcbg7brok07hu6, 268, 25);
                                                                                uint32_t t371 = GM_LD(uint32_t, (((uint8_t *)t368) + (uintptr_t)t370 * 4));
                                                                                gm_b0_1 t372 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t367, t371);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll348;
                                                                                }
                                                                                void * t373 = F.l0;
                                                                                void * t374 = GM_LD(void *, (((uint8_t *)t373) + 8));
                                                                                uint64_t t375 = GM_LD(uint64_t, ((((uint8_t *)t373) + 8) + 8));
                                                                                void * t376 = GM_LD(void *, ((uint8_t *)&F.l17));
                                                                                uint64_t t377 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                                                                uint32_t t378 = gm_l39;
                                                                                if ((uintptr_t)t378 >= (uintptr_t)(t377)) gm_trap_index((uintptr_t)t378, t377, gm_srcbg7brok07hu6, 269, 25);
                                                                                uint32_t t379 = GM_LD(uint32_t, (((uint8_t *)t376) + (uintptr_t)t378 * 4));
                                                                                if ((uintptr_t)t379 >= (uintptr_t)(t375)) gm_trap_index((uintptr_t)t379, t375, gm_srcbg7brok07hu6, 269, 19);
                                                                                void * t380 = (void *)(((uint8_t *)t374) + (uintptr_t)t379 * 40);
                                                                                gm_l41 = t380;
                                                                                void * t381 = gm_l41;
                                                                                gm_closure t382 = gm_l27;
                                                                                void * t383 = gm_l40;
                                                                                uint32_t t384 = GM_LD(uint32_t, (((uint8_t *)t383) + 8));
                                                                                gm_closure t385 = t382;
                                                                                gm_node *ccx386 = t385.cx;
                                                                                void * t387 = t385.code;
                                                                                uint32_t t388;
                                                                                if (GM_PTR_TAGGED(t387)) {
                                                                                    t388 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t387))(t384);
                                                                                } else {
                                                                                    t388 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t387)(t385.env, ccx386, NULL, t384);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll348;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t381) + 8), t388);
                                                                                void * t389 = gm_l41;
                                                                                gm_closure t390 = gm_l27;
                                                                                void * t391 = gm_l40;
                                                                                uint32_t t392 = GM_LD(uint32_t, (((uint8_t *)t391) + 12));
                                                                                gm_closure t393 = t390;
                                                                                gm_node *ccx394 = t393.cx;
                                                                                void * t395 = t393.code;
                                                                                uint32_t t396;
                                                                                if (GM_PTR_TAGGED(t395)) {
                                                                                    t396 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t395))(t392);
                                                                                } else {
                                                                                    t396 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t395)(t393.env, ccx394, NULL, t392);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll348;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t389) + 12), t396);
                                                                                void * t397 = gm_l40;
                                                                                gm_t9qkh0rsooc8d t398 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t397));
                                                                                uint8_t t399 = GM_LD(uint8_t, (((uint8_t *)&t398) + 0));
                                                                                uint8_t t400 = (uint8_t)(!(t399 == ((uint8_t)77ULL)));
                                                                                gm_t9qkh0rsooc8d t401;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t401 + 0), ((uint8_t)77ULL));
                                                                                if (t400) {
                                                                                    void * t402 = gm_l41;
                                                                                    gm_closure t403 = gm_l27;
                                                                                    void * t404 = gm_l40;
                                                                                    uint32_t t405 = GM_LD(uint32_t, (((uint8_t *)t404) + 16));
                                                                                    gm_closure t406 = t403;
                                                                                    gm_node *ccx407 = t406.cx;
                                                                                    void * t408 = t406.code;
                                                                                    uint32_t t409;
                                                                                    if (GM_PTR_TAGGED(t408)) {
                                                                                        t409 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t408))(t405);
                                                                                    } else {
                                                                                        t409 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t408)(t406.env, ccx407, NULL, t405);
                                                                                    }
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_ll348;
                                                                                    }
                                                                                    GM_ST(uint32_t, (((uint8_t *)t402) + 16), t409);
                                                                                }
                                                                                void * t410 = gm_l40;
                                                                                {
                                                                                    {
                                                                                        uint8_t t411 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                        uint8_t t412 = (uint8_t)(t411 == ((uint8_t)3ULL));
                                                                                        if (!t412) {
                                                                                            goto gm_lb34;
                                                                                        }
                                                                                        void * t413 = gm_l41;
                                                                                        void * t414 = gm_l41;
                                                                                        uint32_t t415 = GM_LD(uint32_t, (((uint8_t *)t414) + 20));
                                                                                        uint32_t t416 = gm_l25;
                                                                                        uint32_t r417; bool o418 = __builtin_add_overflow(t415, t416, &r417);
                                                                                        if (o418) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 274, 28);
                                                                                        uint32_t t419 = r417;
                                                                                        GM_ST(uint32_t, (((uint8_t *)t413) + 20), t419);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb34:;
                                                                                    {
                                                                                        {
                                                                                            {
                                                                                                uint8_t t420 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t421 = (uint8_t)(t420 == ((uint8_t)39ULL));
                                                                                                if (!t421) {
                                                                                                    goto gm_lb37;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb37:;
                                                                                            {
                                                                                                uint8_t t422 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t423 = (uint8_t)(t422 == ((uint8_t)40ULL));
                                                                                                if (!t423) {
                                                                                                    goto gm_lb38;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb38:;
                                                                                            {
                                                                                                uint8_t t424 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t425 = (uint8_t)(t424 == ((uint8_t)41ULL));
                                                                                                if (!t425) {
                                                                                                    goto gm_lb39;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb39:;
                                                                                            {
                                                                                                uint8_t t426 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t427 = (uint8_t)(t426 == ((uint8_t)42ULL));
                                                                                                if (!t427) {
                                                                                                    goto gm_lb40;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb40:;
                                                                                            {
                                                                                                uint8_t t428 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t429 = (uint8_t)(t428 == ((uint8_t)79ULL));
                                                                                                if (!t429) {
                                                                                                    goto gm_lb41;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb41:;
                                                                                            goto gm_lb35;
                                                                                        }
gm_lb36:;
                                                                                        void * t430 = gm_l41;
                                                                                        void * t431 = gm_l41;
                                                                                        uint32_t t432 = GM_LD(uint32_t, (((uint8_t *)t431) + 20));
                                                                                        uint32_t t433 = gm_l26;
                                                                                        uint32_t r434; bool o435 = __builtin_add_overflow(t432, t433, &r434);
                                                                                        if (o435) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 275, 65);
                                                                                        uint32_t t436 = r434;
                                                                                        GM_ST(uint32_t, (((uint8_t *)t430) + 20), t436);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb35:;
                                                                                    {
                                                                                        {
                                                                                            {
                                                                                                uint8_t t437 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t438 = (uint8_t)(t437 == ((uint8_t)7ULL));
                                                                                                if (!t438) {
                                                                                                    goto gm_lb44;
                                                                                                }
                                                                                                goto gm_lb43;
                                                                                            }
gm_lb44:;
                                                                                            {
                                                                                                uint8_t t439 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t440 = (uint8_t)(t439 == ((uint8_t)65ULL));
                                                                                                if (!t440) {
                                                                                                    goto gm_lb45;
                                                                                                }
                                                                                                goto gm_lb43;
                                                                                            }
gm_lb45:;
                                                                                            goto gm_lb42;
                                                                                        }
gm_lb43:;
                                                                                        void * t441 = gm_l41;
                                                                                        void * t442 = F.l0;
                                                                                        uint64_t t443 = GM_LD(uint64_t, ((((uint8_t *)t442) + 48) + 8));
                                                                                        if (!((uint64_t)(t443) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 277, 27);
                                                                                        uint32_t t444 = (uint32_t)t443;
                                                                                        GM_ST(uint32_t, (((uint8_t *)t441) + 20), t444);
                                                                                        void * t445 = gm_l3;
                                                                                        void * t446 = gm_l40;
                                                                                        gm_b16_8 t447 = gm_f_args_of_c1jph0l(t445, t446);
                                                                                        gm_l42 = t447;
                                                                                        gm_l43 = ((uint64_t)0ULL);
                                                                                        {
                                                                                            for (;;) {
                                                                                                uint64_t t449 = gm_l43;
                                                                                                uint64_t t450 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                                                uint8_t t451 = (t449 < t450);
                                                                                                if (!t451) {
                                                                                                    goto gm_lb46;
                                                                                                }
                                                                                                {
                                                                                                    void * t452 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                                                                    uint64_t t453 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                                                    uint64_t t454 = gm_l43;
                                                                                                    {
                                                                                                        {
                                                                                                            uint32_t t455 = GM_LD(uint32_t, (((uint8_t *)t452) + (uintptr_t)t454 * 4));
                                                                                                            gm_l44 = t455;
                                                                                                            void * t456 = F.l0;
                                                                                                            void * t457 = (void *)(((uint8_t *)t456) + 48);
                                                                                                            uint32_t t458 = gm_l44;
                                                                                                            uint8_t t459 = ((t458 == ((uint32_t)4294967295ULL)));
                                                                                                            if (t459) {
                                                                                                                gm_l63 = ((uint32_t)4294967295ULL);
                                                                                                            } else {
                                                                                                                void * t460 = GM_LD(void *, ((uint8_t *)&F.l17));
                                                                                                                uint64_t t461 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                                                                                                uint32_t t462 = gm_l44;
                                                                                                                uint32_t t463 = (uint32_t)~((uint32_t)3758096384ULL);
                                                                                                                uint32_t t464 = (uint32_t)(t462 & t463);
                                                                                                                if ((uintptr_t)t464 >= (uintptr_t)(t461)) gm_trap_index((uintptr_t)t464, t461, gm_srcbg7brok07hu6, 278, 83);
                                                                                                                uint32_t t465 = GM_LD(uint32_t, (((uint8_t *)t460) + (uintptr_t)t464 * 4));
                                                                                                                uint32_t t466 = gm_l44;
                                                                                                                uint32_t t467 = (uint32_t)(t466 & ((uint32_t)3758096384ULL));
                                                                                                                uint32_t t468 = (uint32_t)(t465 | t467);
                                                                                                                gm_l63 = t468;
                                                                                                            }
                                                                                                            uint32_t t469 = gm_l63;
                                                                                                            gm_b0_1 t470 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t457, t469);
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll448;
                                                                                                            }
                                                                                                            goto gm_lb49;
                                                                                                        }
gm_lb50:;
                                                                                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 278, 21);
                                                                                                    }
gm_lb49:;
                                                                                                }
gm_lb48:;
                                                                                                uint64_t t471 = gm_l43;
                                                                                                uint64_t t472 = (uint64_t)((uint64_t)t471 + (uint64_t)((uint64_t)1ULL));
                                                                                                gm_l43 = t472;
                                                                                            }
                                                                                        }
                                                                                        goto gm_ls473;
gm_ll448:;
                                                                                        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                                                        if (gm_unw.kind == GM_BREAK) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb46; }
                                                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb48; }
                                                                                        }
                                                                                        goto gm_ll348;
gm_ls473:;
gm_lb46:;
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb42:;
                                                                                    {
                                                                                        uint8_t t474 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                        uint8_t t475 = (uint8_t)(t474 == ((uint8_t)77ULL));
                                                                                        if (!t475) {
                                                                                            goto gm_lb51;
                                                                                        }
                                                                                        void * t476 = gm_l41;
                                                                                        void * t477 = F.l0;
                                                                                        uint64_t t478 = GM_LD(uint64_t, ((((uint8_t *)t477) + 48) + 8));
                                                                                        if (!((uint64_t)(t478) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 281, 27);
                                                                                        uint32_t t479 = (uint32_t)t478;
                                                                                        GM_ST(uint32_t, (((uint8_t *)t476) + 20), t479);
                                                                                        void * t480 = gm_l3;
                                                                                        void * t481 = gm_l40;
                                                                                        gm_b16_8 t482 = gm_f_args_of_c1jph0l(t480, t481);
                                                                                        gm_l45 = t482;
                                                                                        gm_l46 = ((uint64_t)0ULL);
                                                                                        {
                                                                                            for (;;) {
                                                                                                uint64_t t484 = gm_l46;
                                                                                                uint64_t t485 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                                                                uint8_t t486 = (t484 < t485);
                                                                                                if (!t486) {
                                                                                                    goto gm_lb52;
                                                                                                }
                                                                                                {
                                                                                                    void * t487 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                                                                    uint64_t t488 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                                                                    uint64_t t489 = gm_l46;
                                                                                                    {
                                                                                                        {
                                                                                                            uint32_t t490 = GM_LD(uint32_t, (((uint8_t *)t487) + (uintptr_t)t489 * 4));
                                                                                                            gm_l47 = t490;
                                                                                                            void * t491 = F.l0;
                                                                                                            void * t492 = (void *)(((uint8_t *)t491) + 48);
                                                                                                            void * t493 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                                            uint64_t t494 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                                            uint32_t t495 = gm_l47;
                                                                                                            if ((uintptr_t)t495 >= (uintptr_t)(t494)) gm_trap_index((uintptr_t)t495, t494, gm_srcbg7brok07hu6, 282, 57);
                                                                                                            uint32_t t496 = GM_LD(uint32_t, (((uint8_t *)t493) + (uintptr_t)t495 * 4));
                                                                                                            gm_b0_1 t497 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t492, t496);
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll483;
                                                                                                            }
                                                                                                            goto gm_lb55;
                                                                                                        }
gm_lb56:;
                                                                                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 282, 21);
                                                                                                    }
gm_lb55:;
                                                                                                }
gm_lb54:;
                                                                                                uint64_t t498 = gm_l46;
                                                                                                uint64_t t499 = (uint64_t)((uint64_t)t498 + (uint64_t)((uint64_t)1ULL));
                                                                                                gm_l46 = t499;
                                                                                            }
                                                                                        }
                                                                                        goto gm_ls500;
gm_ll483:;
                                                                                        if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                                                        if (gm_unw.kind == GM_BREAK) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb52; }
                                                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb54; }
                                                                                        }
                                                                                        goto gm_ll348;
gm_ls500:;
gm_lb52:;
                                                                                        void * t501 = gm_l41;
                                                                                        void * t502 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t503 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        void * t504 = gm_l40;
                                                                                        uint32_t t505 = GM_LD(uint32_t, (((uint8_t *)t504) + 16));
                                                                                        if ((uintptr_t)t505 >= (uintptr_t)(t503)) gm_trap_index((uintptr_t)t505, t503, gm_srcbg7brok07hu6, 283, 27);
                                                                                        uint32_t t506 = GM_LD(uint32_t, (((uint8_t *)t502) + (uintptr_t)t505 * 4));
                                                                                        GM_ST(uint32_t, (((uint8_t *)t501) + 16), t506);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb51:;
                                                                                    {
                                                                                        uint8_t t507 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                        uint8_t t508 = (uint8_t)(t507 == ((uint8_t)72ULL));
                                                                                        if (!t508) {
                                                                                            goto gm_lb57;
                                                                                        }
                                                                                        void * t509 = gm_l41;
                                                                                        void * t510 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t511 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        void * t512 = gm_l40;
                                                                                        uint32_t t513 = GM_LD(uint32_t, (((uint8_t *)t512) + 20));
                                                                                        if ((uintptr_t)t513 >= (uintptr_t)(t511)) gm_trap_index((uintptr_t)t513, t511, gm_srcbg7brok07hu6, 285, 33);
                                                                                        uint32_t t514 = GM_LD(uint32_t, (((uint8_t *)t510) + (uintptr_t)t513 * 4));
                                                                                        GM_ST(uint32_t, (((uint8_t *)t509) + 20), t514);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb57:;
                                                                                    {
                                                                                        {
                                                                                            {
                                                                                                uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t516 = (uint8_t)(t515 == ((uint8_t)73ULL));
                                                                                                if (!t516) {
                                                                                                    goto gm_lb60;
                                                                                                }
                                                                                                goto gm_lb59;
                                                                                            }
gm_lb60:;
                                                                                            {
                                                                                                uint8_t t517 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t518 = (uint8_t)(t517 == ((uint8_t)74ULL));
                                                                                                if (!t518) {
                                                                                                    goto gm_lb61;
                                                                                                }
                                                                                                goto gm_lb59;
                                                                                            }
gm_lb61:;
                                                                                            {
                                                                                                uint8_t t519 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t520 = (uint8_t)(t519 == ((uint8_t)75ULL));
                                                                                                if (!t520) {
                                                                                                    goto gm_lb62;
                                                                                                }
                                                                                                goto gm_lb59;
                                                                                            }
gm_lb62:;
                                                                                            goto gm_lb58;
                                                                                        }
gm_lb59:;
                                                                                        void * t521 = gm_l41;
                                                                                        void * t522 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t523 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        void * t524 = gm_l40;
                                                                                        uint32_t t525 = GM_LD(uint32_t, (((uint8_t *)t524) + 20));
                                                                                        if ((uintptr_t)t525 >= (uintptr_t)(t523)) gm_trap_index((uintptr_t)t525, t523, gm_srcbg7brok07hu6, 287, 27);
                                                                                        uint32_t t526 = GM_LD(uint32_t, (((uint8_t *)t522) + (uintptr_t)t525 * 4));
                                                                                        GM_ST(uint32_t, (((uint8_t *)t521) + 20), t526);
                                                                                        void * t527 = gm_l41;
                                                                                        void * t528 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t529 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        void * t530 = gm_l40;
                                                                                        uint32_t t531 = GM_LD(uint32_t, (((uint8_t *)t530) + 24));
                                                                                        if ((uintptr_t)t531 >= (uintptr_t)(t529)) gm_trap_index((uintptr_t)t531, t529, gm_srcbg7brok07hu6, 288, 27);
                                                                                        uint32_t t532 = GM_LD(uint32_t, (((uint8_t *)t528) + (uintptr_t)t531 * 4));
                                                                                        GM_ST(uint32_t, (((uint8_t *)t527) + 24), t532);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb58:;
                                                                                    {
                                                                                        uint8_t t533 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                        uint8_t t534 = (uint8_t)(t533 == ((uint8_t)78ULL));
                                                                                        if (!t534) {
                                                                                            goto gm_lb63;
                                                                                        }
                                                                                        void * t535 = (void *)((uint8_t *)&F.l28);
                                                                                        void * t536 = gm_l41;
                                                                                        uint32_t t537 = GM_LD(uint32_t, (((uint8_t *)t536) + 8));
                                                                                        gm_b0_1 t538 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t535, t537);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll348;
                                                                                        }
                                                                                        void * t539 = (void *)((uint8_t *)&F.l29);
                                                                                        void * t540 = gm_l41;
                                                                                        uint32_t t541 = GM_LD(uint32_t, (((uint8_t *)t540) + 12));
                                                                                        gm_b0_1 t542 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t539, t541);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll348;
                                                                                        }
                                                                                        void * t543 = F.l0;
                                                                                        void * t544 = GM_LD(void *, (((uint8_t *)t543) + 88));
                                                                                        uint64_t t545 = GM_LD(uint64_t, ((((uint8_t *)t543) + 88) + 8));
                                                                                        uint32_t t546 = F.l10;
                                                                                        if ((uintptr_t)t546 >= (uintptr_t)(t545)) gm_trap_index((uintptr_t)t546, t545, gm_srcbg7brok07hu6, 293, 21);
                                                                                        void * t547 = (void *)((((uint8_t *)t544) + (uintptr_t)t546 * 88) + 40);
                                                                                        void * t548 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t549 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        uint32_t t550 = gm_l32;
                                                                                        if ((uintptr_t)t550 >= (uintptr_t)(t549)) gm_trap_index((uintptr_t)t550, t549, gm_srcbg7brok07hu6, 293, 48);
                                                                                        uint32_t t551 = GM_LD(uint32_t, (((uint8_t *)t548) + (uintptr_t)t550 * 4));
                                                                                        gm_b0_1 t552 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t547, t551);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll348;
                                                                                        }
                                                                                        void * t553 = gm_l41;
                                                                                        gm_t9qkh0rsooc8d t554 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                                                        gm_t9qkh0rsooc8d t555 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                        gm_t9qkh0rsooc8d t556 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                        uint32_t t557 = F.l10;
                                                                                        gm_t9qkh0rsooc8d t558;
                                                                                        GM_ST(uint8_t, ((uint8_t *)&t558 + 0), ((uint8_t)72ULL));
                                                                                        gm_tv02ib90236ti t559;
                                                                                        GM_ST(uint8_t, (uint8_t *)&t559 + 5, 0);
                                                                                        GM_ST(uint16_t, (uint8_t *)&t559 + 6, 0);
                                                                                        GM_ST(uint32_t, (uint8_t *)&t559 + 28, 0);
                                                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t559 + 0), t558);
                                                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t559 + 1), t554);
                                                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t559 + 2), t555);
                                                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t559 + 3), t556);
                                                                                        GM_ST(uint8_t, ((uint8_t *)&t559 + 4), ((uint8_t)1ULL));
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 8), ((uint32_t)4294967295ULL));
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 12), ((uint32_t)4294967295ULL));
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 16), ((uint32_t)4294967295ULL));
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 20), t557);
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 24), ((uint32_t)0ULL));
                                                                                        GM_ST(int64_t, ((uint8_t *)&t559 + 32), ((int64_t)0LL));
                                                                                        GM_ST(gm_tv02ib90236ti, ((uint8_t *)t553), t559);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb63:;
                                                                                    {
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb64:;
                                                                                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 273, 13);
                                                                                }
gm_lb33:;
                                                                            }
                                                                            {
                                                                                goto gm_lb31;
                                                                            }
                                                                        }
gm_lb32:;
                                                                    }
                                                                    {
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 265, 9);
                                                                    }
                                                                }
gm_lb31:;
                                                            }
                                                        }
gm_lb30:;
                                                    }
                                                    {
                                                        uint64_t t560 = gm_l38;
                                                        uint64_t t561 = (uint64_t)((uint64_t)t560 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l38 = t561;
                                                    }
                                                }
                                            }
                                            goto gm_ls562;
gm_ll348:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb28; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb30; }
                                            }
                                            goto gm_ll304;
gm_ls562:;
gm_lb28:;
                                        }
                                        {
                                            goto gm_lb21;
                                        }
                                    }
gm_lb22:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 262, 5);
                                }
                            }
gm_lb21:;
                        }
                    }
gm_lb20:;
                }
                {
                    uint64_t t563 = gm_l31;
                    uint64_t t564 = (uint64_t)((uint64_t)t563 + (uint64_t)((uint64_t)1ULL));
                    gm_l31 = t564;
                }
            }
        }
        goto gm_ls565;
gm_ll304:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb20; }
        }
        goto gm_lad;
gm_ls565:;
gm_lb18:;
    }
    {
        void * t566 = F.l0;
        void * t567 = GM_LD(void *, (((uint8_t *)t566) + 88));
        uint64_t t568 = GM_LD(uint64_t, ((((uint8_t *)t566) + 88) + 8));
        uint32_t t569 = F.l10;
        if ((uintptr_t)t569 >= (uintptr_t)(t568)) gm_trap_index((uintptr_t)t569, t568, gm_srcbg7brok07hu6, 301, 13);
        void * t570 = (void *)(((uint8_t *)t567) + (uintptr_t)t569 * 88);
        gm_l48 = t570;
        uint32_t t571 = gm_l4;
        gm_b16_8 t572 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
        gm_tiilmfd16v3fc t573;
        GM_ST(uint32_t, (uint8_t *)&t573 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t573 + 0), t571);
        GM_ST(gm_b16_8, ((uint8_t *)&t573 + 8), t572);
        uint32_t t574 = gm_l9;
        gm_b16_8 t575 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
        gm_tiilmfd16v3fc t576;
        GM_ST(uint32_t, (uint8_t *)&t576 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t576 + 0), t574);
        GM_ST(gm_b16_8, ((uint8_t *)&t576 + 8), t575);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&F.l49 + 0), t573);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&F.l49 + 24), t576);
        gm_tiilmfd16v3fc t577 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&F.l49));
        gm_tiilmfd16v3fc t578 = GM_LD(gm_tiilmfd16v3fc, (((uint8_t *)&F.l49) + 24));
        gm_t2nd1ludaumme t579;
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t579 + 0), t577);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t579 + 24), t578);
        F.l50 = t579;
        void * t580 = (void *)((uint8_t *)&F.l50);
        uint64_t t581 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t582;
        GM_ST(void *, (uint8_t *)&t582, (void *)(((uint8_t *)t580 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t582 + 8, (uintptr_t)(t581));
        gm_l51 = t582;
        gm_l52 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t584 = gm_l52;
                uint64_t t585 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                uint8_t t586 = (t584 < t585);
                if (!t586) {
                    goto gm_lb65;
                }
                {
                    void * t587 = GM_LD(void *, ((uint8_t *)&gm_l51));
                    uint64_t t588 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                    uint64_t t589 = gm_l52;
                    {
                        {
                            uint32_t t590 = GM_LD(uint32_t, (((uint8_t *)t587) + (uintptr_t)t589 * 24));
                            gm_l53 = t590;
                            gm_b16_8 t591 = GM_LD(gm_b16_8, ((((uint8_t *)t587) + (uintptr_t)t589 * 24) + 8));
                            gm_l54 = t591;
                            uint32_t t592 = gm_l53;
                            uint8_t t593 = ((t592 == ((uint32_t)4294967295ULL)));
                            if (t593) {
                                gm_l64 = ((uint8_t)1);
                            } else {
                                void * t594 = F.l0;
                                void * t595 = GM_LD(void *, (((uint8_t *)t594) + 8));
                                uint64_t t596 = GM_LD(uint64_t, ((((uint8_t *)t594) + 8) + 8));
                                uint32_t t597 = gm_l53;
                                if ((uintptr_t)t597 >= (uintptr_t)(t596)) gm_trap_index((uintptr_t)t597, t596, gm_srcbg7brok07hu6, 303, 25);
                                gm_t9qkh0rsooc8d t598 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t595) + (uintptr_t)t597 * 40) + 1));
                                uint8_t t599 = GM_LD(uint8_t, (((uint8_t *)&t598) + 0));
                                uint8_t t600 = (uint8_t)((t599 == ((uint8_t)0ULL)));
                                gm_t9qkh0rsooc8d t601;
                                GM_ST(uint8_t, ((uint8_t *)&t601 + 0), ((uint8_t)0ULL));
                                gm_l64 = t600;
                            }
                            uint8_t t602 = gm_l64;
                            if (t602) {
                                goto gm_lb67;
                            }
                            void * t603 = F.l0;
                            void * t604 = GM_LD(void *, (((uint8_t *)t603) + 8));
                            uint64_t t605 = GM_LD(uint64_t, ((((uint8_t *)t603) + 8) + 8));
                            uint32_t t606 = gm_l53;
                            if ((uintptr_t)t606 >= (uintptr_t)(t605)) gm_trap_index((uintptr_t)t606, t605, gm_srcbg7brok07hu6, 304, 15);
                            gm_t9qkh0rsooc8d t607 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t604) + (uintptr_t)t606 * 40) + 1));
                            gm_l55 = t607;
                            void * t608 = gm_l48;
                            uint32_t t609 = gm_l53;
                            gm_b0_1 t610 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t608, t609);
                            if (gm_unw.kind) {
                                goto gm_ll583;
                            }
                            uint64_t t611 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                            uint8_t t612 = ((t611 == ((uint64_t)0ULL)));
                            if (t612) {
                                gm_l65 = ((uint8_t)1);
                            } else {
                                uint64_t t613 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                uint8_t t614 = ((t613 == ((uint64_t)1ULL)));
                                if (t614) {
                                    void * t615 = GM_LD(void *, ((uint8_t *)&gm_l54));
                                    uint64_t t616 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t616)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t616, gm_srcbg7brok07hu6, 306, 48);
                                    uint32_t t617 = GM_LD(uint32_t, (((uint8_t *)t615) + (uintptr_t)((uint64_t)0ULL) * 4));
                                    uint8_t t618 = ((t617 == ((uint32_t)4294967295ULL)));
                                    gm_l66 = t618;
                                } else {
                                    gm_l66 = ((uint8_t)0);
                                }
                                uint8_t t619 = gm_l66;
                                gm_l65 = t619;
                            }
                            uint8_t t620 = gm_l65;
                            if (t620) {
                                void * t621 = F.l0;
                                void * t622 = GM_LD(void *, (((uint8_t *)t621) + 8));
                                uint64_t t623 = GM_LD(uint64_t, ((((uint8_t *)t621) + 8) + 8));
                                uint32_t t624 = gm_l53;
                                if ((uintptr_t)t624 >= (uintptr_t)(t623)) gm_trap_index((uintptr_t)t624, t623, gm_srcbg7brok07hu6, 307, 13);
                                gm_t9qkh0rsooc8d t625 = gm_l55;
                                uint8_t t626 = gm_f_is_float_mt_r8s24bo(t625);
                                if (t626) {
                                    gm_t9qkh0rsooc8d t627;
                                    GM_ST(uint8_t, ((uint8_t *)&t627 + 0), ((uint8_t)2ULL));
                                    gm_l67 = t627;
                                } else {
                                    gm_t9qkh0rsooc8d t628;
                                    GM_ST(uint8_t, ((uint8_t *)&t628 + 0), ((uint8_t)1ULL));
                                    gm_l67 = t628;
                                }
                                gm_t9qkh0rsooc8d t629 = gm_l67;
                                gm_t9qkh0rsooc8d t630 = gm_l55;
                                gm_t9qkh0rsooc8d t631 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t632 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                gm_tv02ib90236ti t633;
                                GM_ST(uint8_t, (uint8_t *)&t633 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t633 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t633 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t633 + 0), t629);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t633 + 1), t630);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t633 + 2), t631);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t633 + 3), t632);
                                GM_ST(uint8_t, ((uint8_t *)&t633 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t633 + 32), ((int64_t)0LL));
                                GM_ST(gm_tv02ib90236ti, (((uint8_t *)t622) + (uintptr_t)t624 * 40), t633);
                            } else {
                                uint64_t t634 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                uint8_t t635 = ((t634 == ((uint64_t)1ULL)));
                                if (t635) {
                                    void * t636 = F.l0;
                                    void * t637 = GM_LD(void *, (((uint8_t *)t636) + 8));
                                    uint64_t t638 = GM_LD(uint64_t, ((((uint8_t *)t636) + 8) + 8));
                                    uint32_t t639 = gm_l53;
                                    if ((uintptr_t)t639 >= (uintptr_t)(t638)) gm_trap_index((uintptr_t)t639, t638, gm_srcbg7brok07hu6, 309, 13);
                                    gm_t9qkh0rsooc8d t640 = gm_l55;
                                    gm_t9qkh0rsooc8d t641 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                    gm_t9qkh0rsooc8d t642 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                    void * t643 = GM_LD(void *, ((uint8_t *)&gm_l54));
                                    uint64_t t644 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t644)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t644, gm_srcbg7brok07hu6, 309, 50);
                                    uint32_t t645 = GM_LD(uint32_t, (((uint8_t *)t643) + (uintptr_t)((uint64_t)0ULL) * 4));
                                    gm_t9qkh0rsooc8d t646;
                                    GM_ST(uint8_t, ((uint8_t *)&t646 + 0), ((uint8_t)8ULL));
                                    gm_tv02ib90236ti t647;
                                    GM_ST(uint8_t, (uint8_t *)&t647 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t647 + 6, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t647 + 28, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 0), t646);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 1), t640);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 2), t641);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 3), t642);
                                    GM_ST(uint8_t, ((uint8_t *)&t647 + 4), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 8), t645);
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 12), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 16), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 20), ((uint32_t)0ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 24), ((uint32_t)0ULL));
                                    GM_ST(int64_t, ((uint8_t *)&t647 + 32), ((int64_t)0LL));
                                    GM_ST(gm_tv02ib90236ti, (((uint8_t *)t637) + (uintptr_t)t639 * 40), t647);
                                } else {
                                    void * t648 = F.l0;
                                    void * t649 = GM_LD(void *, (((uint8_t *)t648) + 8));
                                    uint64_t t650 = GM_LD(uint64_t, ((((uint8_t *)t648) + 8) + 8));
                                    uint32_t t651 = gm_l53;
                                    if ((uintptr_t)t651 >= (uintptr_t)(t650)) gm_trap_index((uintptr_t)t651, t650, gm_srcbg7brok07hu6, 311, 13);
                                    gm_t9qkh0rsooc8d t652 = gm_l55;
                                    gm_t9qkh0rsooc8d t653 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                    gm_t9qkh0rsooc8d t654 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                    void * t655 = F.l0;
                                    uint64_t t656 = GM_LD(uint64_t, ((((uint8_t *)t655) + 48) + 8));
                                    gm_t9qkh0rsooc8d t657;
                                    GM_ST(uint8_t, ((uint8_t *)&t657 + 0), ((uint8_t)7ULL));
                                    if (!((uint64_t)(t656) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 311, 49);
                                    uint32_t t658 = (uint32_t)t656;
                                    uint64_t t659 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                    if (!((uint64_t)(t659) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 311, 72);
                                    uint32_t t660 = (uint32_t)t659;
                                    gm_tv02ib90236ti t661;
                                    GM_ST(uint8_t, (uint8_t *)&t661 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t661 + 6, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t661 + 28, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t661 + 0), t657);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t661 + 1), t652);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t661 + 2), t653);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t661 + 3), t654);
                                    GM_ST(uint8_t, ((uint8_t *)&t661 + 4), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 8), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 12), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 16), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 20), t658);
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 24), t660);
                                    GM_ST(int64_t, ((uint8_t *)&t661 + 32), ((int64_t)0LL));
                                    GM_ST(gm_tv02ib90236ti, (((uint8_t *)t649) + (uintptr_t)t651 * 40), t661);
                                    void * t662 = F.l0;
                                    void * t663 = (void *)(((uint8_t *)t662) + 48);
                                    gm_b16_8 t664 = gm_l54;
                                    gm_b16_8 t665 = GM_LD(gm_b16_8, ((uint8_t *)&t664));
                                    gm_b0_1 t666 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t663, t665);
                                    if (gm_unw.kind) {
                                        goto gm_ll583;
                                    }
                                }
                            }
                            goto gm_lb68;
                        }
gm_lb69:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 302, 5);
                    }
gm_lb68:;
                }
gm_lb67:;
                uint64_t t667 = gm_l52;
                uint64_t t668 = (uint64_t)((uint64_t)t667 + (uint64_t)((uint64_t)1ULL));
                gm_l52 = t668;
            }
        }
        goto gm_ls669;
gm_ll583:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb65; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb67; }
        }
        goto gm_lad;
gm_ls669:;
gm_lb65:;
    }
    {
        uint32_t t670 = gm_l15;
        uint8_t t671 = (!(t670 == ((uint32_t)4294967295ULL)));
        if (t671) {
            void * t672 = gm_l48;
            uint32_t t673 = gm_l15;
            gm_b0_1 t674 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t672, t673);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t675 = gm_l48;
        gm_b16_8 t676 = gm_l8;
        gm_b16_8 t677 = GM_LD(gm_b16_8, ((uint8_t *)&t676));
        gm_b0_1 t678 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t675, t677);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t679 = F.l0;
        void * t680 = GM_LD(void *, (((uint8_t *)t679) + 88));
        uint64_t t681 = GM_LD(uint64_t, ((((uint8_t *)t679) + 88) + 8));
        uint32_t t682 = F.l1;
        if ((uintptr_t)t682 >= (uintptr_t)(t681)) gm_trap_index((uintptr_t)t682, t681, gm_srcbg7brok07hu6, 317, 13);
        void * t683 = (void *)(((uint8_t *)t680) + (uintptr_t)t682 * 88);
        gm_l56 = t683;
        void * t684 = gm_l56;
        uint64_t t685 = gm_l2;
        gm_f_truncate_eoppkeo(t684, t685);
        void * t686 = GM_LD(void *, ((uint8_t *)&gm_l16));
        uint64_t t687 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
        void * t688 = gm_l3;
        void * t689 = GM_LD(void *, (((uint8_t *)t688) + 128));
        uint64_t t690 = GM_LD(uint64_t, ((((uint8_t *)t688) + 128) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t690)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t690, gm_srcbg7brok07hu6, 319, 21);
        uint32_t t691 = GM_LD(uint32_t, (((uint8_t *)t689) + (uintptr_t)((uint64_t)0ULL) * 4));
        if ((uintptr_t)t691 >= (uintptr_t)(t687)) gm_trap_index((uintptr_t)t691, t687, gm_srcbg7brok07hu6, 319, 14);
        uint32_t t692 = GM_LD(uint32_t, (((uint8_t *)t686) + (uintptr_t)t691 * 4));
        gm_l57 = t692;
        void * t693 = F.l0;
        void * t694 = GM_LD(void *, (((uint8_t *)t693) + 88));
        uint64_t t695 = GM_LD(uint64_t, ((((uint8_t *)t693) + 88) + 8));
        uint32_t t696 = gm_l57;
        if ((uintptr_t)t696 >= (uintptr_t)(t695)) gm_trap_index((uintptr_t)t696, t695, gm_srcbg7brok07hu6, 320, 5);
        void * t697 = (void *)((((uint8_t *)t694) + (uintptr_t)t696 * 88) + 40);
        uint32_t t698 = F.l1;
        gm_b0_1 t699 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t697, t698);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t700 = gm_l56;
        void * t701 = F.l0;
        gm_t9qkh0rsooc8d t702 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t703 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t704 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t705 = gm_l57;
        gm_t9qkh0rsooc8d t706;
        GM_ST(uint8_t, ((uint8_t *)&t706 + 0), ((uint8_t)72ULL));
        gm_tv02ib90236ti t707;
        GM_ST(uint8_t, (uint8_t *)&t707 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t707 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t707 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 0), t706);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 1), t702);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 2), t703);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 3), t704);
        GM_ST(uint8_t, ((uint8_t *)&t707 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t707 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t707 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t707 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t707 + 20), t705);
        GM_ST(uint32_t, ((uint8_t *)&t707 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t707 + 32), ((int64_t)0LL));
        uint32_t t708 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t701, &t707);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t709 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t700, t708);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t710 = gm_l3;
        gm_b16_8 t711 = GM_LD(gm_b16_8, (((uint8_t *)t710) + 128));
        gm_l58 = t711;
        gm_l59 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t713 = gm_l59;
                uint64_t t714 = GM_LD(uint64_t, (((uint8_t *)&gm_l58) + 8));
                uint8_t t715 = (t713 < t714);
                if (!t715) {
                    goto gm_lb70;
                }
                {
                    void * t716 = GM_LD(void *, ((uint8_t *)&gm_l58));
                    uint64_t t717 = GM_LD(uint64_t, (((uint8_t *)&gm_l58) + 8));
                    uint64_t t718 = gm_l59;
                    {
                        {
                            uint32_t t719 = GM_LD(uint32_t, (((uint8_t *)t716) + (uintptr_t)t718 * 4));
                            gm_l60 = t719;
                            void * t720 = F.l0;
                            void * t721 = (void *)(((uint8_t *)t720) + 128);
                            void * t722 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t723 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint32_t t724 = gm_l60;
                            if ((uintptr_t)t724 >= (uintptr_t)(t723)) gm_trap_index((uintptr_t)t724, t723, gm_srcbg7brok07hu6, 322, 37);
                            uint32_t t725 = GM_LD(uint32_t, (((uint8_t *)t722) + (uintptr_t)t724 * 4));
                            gm_b0_1 t726 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t721, t725);
                            if (gm_unw.kind) {
                                goto gm_ll712;
                            }
                            goto gm_lb73;
                        }
gm_lb74:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 322, 5);
                    }
gm_lb73:;
                }
gm_lb72:;
                uint64_t t727 = gm_l59;
                uint64_t t728 = (uint64_t)((uint64_t)t727 + (uint64_t)((uint64_t)1ULL));
                gm_l59 = t728;
            }
        }
        goto gm_ls729;
gm_ll712:;
        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb70; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb72; }
        }
        goto gm_lad;
gm_ls729:;
gm_lb70:;
    }
    {
        void * t730 = F.l0;
        void * t731 = (void *)(((uint8_t *)t730) + 128);
        uint32_t t732 = F.l10;
        gm_b0_1 t733 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t731, t732);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t734 = F.l10;
        F.ret = t734;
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
__attribute__((aligned(4))) uint32_t gm_f_splice_cchu90a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3) {
    struct gm_fr_splice_cchu90a F;
    uint64_t gm_l2; /* at */
    void * gm_l3; /* c */
    uint32_t gm_l4; /* v */
    uint8_t gm_l7; /* cold */
    gm_b16_8 gm_l8; /* rest */
    uint32_t gm_l9; /* second */
    uint32_t gm_l11; /* line */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint32_t gm_l14; /* w */
    uint32_t gm_l15; /* again */
    gm_b16_8 gm_l16; /* blocks */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* x */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint32_t gm_l23; /* w */
    void * gm_l24; /* i */
    uint32_t gm_l25; /* slots */
    uint32_t gm_l26; /* sites */
    gm_closure gm_l27; /* value */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint32_t gm_l32; /* x */
    void * gm_l33; /* to */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint32_t gm_l36; /* y */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint32_t gm_l39; /* w */
    void * gm_l40; /* i */
    void * gm_l41; /* j */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* a */
    gm_b16_8 gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    uint32_t gm_l47; /* t */
    void * gm_l48; /* out */
    gm_b16_8 gm_l51; /* <tmp> */
    uint64_t gm_l52; /* <tmp> */
    uint32_t gm_l53; /* w */
    gm_b16_8 gm_l54; /* vals */
    gm_t9qkh0rsooc8d gm_l55; /* ty */
    void * gm_l56; /* ins */
    uint32_t gm_l57; /* entry */
    gm_b16_8 gm_l58; /* <tmp> */
    uint64_t gm_l59; /* <tmp> */
    uint32_t gm_l60; /* x */
    GM_STACK_CHECK(&F, 4804u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l61;
    uint32_t gm_l62;
    uint32_t gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    gm_t9qkh0rsooc8d gm_l67;
    {
        void * t76 = F.l0;
        void * t77 = GM_LD(void *, (((uint8_t *)t76) + 88));
        uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t76) + 88) + 8));
        uint32_t t79 = F.l1;
        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcbg7brok07hu6, 226, 10);
        void * t80 = GM_LD(void *, (((uint8_t *)t77) + (uintptr_t)t79 * 88));
        uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)t77) + (uintptr_t)t79 * 88) + 8));
        uint64_t t82 = gm_l2;
        if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srcbg7brok07hu6, 226, 10);
        uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)t80) + (uintptr_t)t82 * 4));
        gm_l4 = t83;
        void * t84 = F.l0;
        void * t85 = GM_LD(void *, (((uint8_t *)t84) + 8));
        uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t84) + 8) + 8));
        uint32_t t87 = gm_l4;
        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcbg7brok07hu6, 227, 13);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t85) + (uintptr_t)t87 * 40), 40);
        void * t88 = F.l0;
        void * t89 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t90 = gm_f_args_of_c1jph0l(t88, t89);
        gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
        gm_f_copied_rmmradr_s8bq5vr((void *)&F.l6, (void *)NULL, cx, NULL, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t92 = F.l0;
        void * t93 = GM_LD(void *, (((uint8_t *)t92) + 88));
        uint64_t t94 = GM_LD(uint64_t, ((((uint8_t *)t92) + 88) + 8));
        uint32_t t95 = F.l1;
        if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_srcbg7brok07hu6, 229, 13);
        uint8_t t96 = GM_LD(uint8_t, ((((uint8_t *)t93) + (uintptr_t)t95 * 88) + 80));
        gm_l7 = t96;
        void * t97 = F.l0;
        void * t98 = GM_LD(void *, (((uint8_t *)t97) + 88));
        uint64_t t99 = GM_LD(uint64_t, ((((uint8_t *)t97) + 88) + 8));
        uint32_t t100 = F.l1;
        if ((uintptr_t)t100 >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)t100, t99, gm_srcbg7brok07hu6, 230, 13);
        void * t101 = GM_LD(void *, (((uint8_t *)t98) + (uintptr_t)t100 * 88));
        uint64_t t102 = GM_LD(uint64_t, ((((uint8_t *)t98) + (uintptr_t)t100 * 88) + 8));
        uint64_t t103 = gm_l2;
        uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
        if (o105) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 230, 29);
        uint64_t t106 = r104;
        uint64_t t107 = (uintptr_t)t106;
        uint64_t t108 = (uintptr_t)t102;
        if (t107 > t108 || t108 > (uintptr_t)t102) gm_trap_slice(t107, t108, t102, gm_srcbg7brok07hu6, 230, 13);
        uint64_t t109 = ((uintptr_t)t102) - (uintptr_t)t106;
        gm_b16_8 t110;
        GM_ST(void *, (uint8_t *)&t110, (void *)(((uint8_t *)t101 + (uintptr_t)t106 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(t109));
        gm_l8 = t110;
        gm_l9 = ((uint32_t)4294967295ULL);
        {
            {
                uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t112 = (t111 > ((uint64_t)0ULL));
                if (!t112) {
                    goto gm_lb2;
                }
                void * t113 = F.l0;
                void * t114 = GM_LD(void *, (((uint8_t *)t113) + 8));
                uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t113) + 8) + 8));
                void * t116 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)t116) + (uintptr_t)((uint64_t)0ULL) * 4));
                if ((uintptr_t)t118 >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)t118, t115, gm_srcbg7brok07hu6, 232, 25);
                gm_t9qkh0rsooc8d t119 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t114) + (uintptr_t)t118 * 40));
                uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&t119) + 0));
                uint8_t t121 = (uint8_t)((t120 == ((uint8_t)66ULL)));
                if (!t121) {
                    goto gm_lb2;
                }
                void * t122 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint32_t t124 = GM_LD(uint32_t, (((uint8_t *)t122) + (uintptr_t)((uint64_t)0ULL) * 4));
                gm_t9qkh0rsooc8d t125;
                GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)66ULL));
                gm_l9 = t124;
                void * t126 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t128 = (uintptr_t)((uint64_t)1ULL);
                uint64_t t129 = (uintptr_t)t127;
                if (t128 > t129 || t129 > (uintptr_t)t127) gm_trap_slice(t128, t129, t127, gm_srcbg7brok07hu6, 234, 16);
                uint64_t t130 = ((uintptr_t)t127) - (uintptr_t)((uint64_t)1ULL);
                gm_b16_8 t131;
                GM_ST(void *, (uint8_t *)&t131, (void *)(((uint8_t *)t126 + (uintptr_t)((uint64_t)1ULL) * 4)));
                GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(t130));
                gm_l8 = t131;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        void * t132 = F.l0;
        uint32_t t133 = gm_f_new_block_9e7d5je_s8bq5vr((void *)NULL, cx, NULL, t132);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t133;
        void * t134 = F.l0;
        void * t135 = GM_LD(void *, (((uint8_t *)t134) + 88));
        uint64_t t136 = GM_LD(uint64_t, ((((uint8_t *)t134) + 88) + 8));
        uint32_t t137 = F.l10;
        if ((uintptr_t)t137 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t137, t136, gm_srcbg7brok07hu6, 237, 5);
        uint8_t t138 = gm_l7;
        GM_ST(uint8_t, ((((uint8_t *)t135) + (uintptr_t)t137 * 88) + 80), t138);
        gm_l11 = ((uint32_t)4294967295ULL);
        void * t139 = F.l0;
        void * t140 = GM_LD(void *, (((uint8_t *)t139) + 88));
        uint64_t t141 = GM_LD(uint64_t, ((((uint8_t *)t139) + 88) + 8));
        uint32_t t142 = F.l1;
        if ((uintptr_t)t142 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t142, t141, gm_srcbg7brok07hu6, 240, 14);
        void * t143 = GM_LD(void *, (((uint8_t *)t140) + (uintptr_t)t142 * 88));
        uint64_t t144 = GM_LD(uint64_t, ((((uint8_t *)t140) + (uintptr_t)t142 * 88) + 8));
        uint64_t t145 = gm_l2;
        uint64_t t146 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t147 = (uintptr_t)t145;
        if (t146 > t147 || t147 > (uintptr_t)t144) gm_trap_slice(t146, t147, t144, gm_srcbg7brok07hu6, 240, 14);
        uint64_t t148 = ((uintptr_t)t145) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t149;
        GM_ST(void *, (uint8_t *)&t149, (void *)(((uint8_t *)t143 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(t148));
        gm_l12 = t149;
        gm_l13 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t151 = gm_l13;
                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t153 = (t151 < t152);
                if (!t153) {
                    goto gm_lb3;
                }
                {
                    void * t154 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t156 = gm_l13;
                    {
                        {
                            uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)t154) + (uintptr_t)t156 * 4));
                            gm_l14 = t157;
                            void * t158 = F.l0;
                            void * t159 = GM_LD(void *, (((uint8_t *)t158) + 8));
                            uint64_t t160 = GM_LD(uint64_t, ((((uint8_t *)t158) + 8) + 8));
                            uint32_t t161 = gm_l14;
                            if ((uintptr_t)t161 >= (uintptr_t)(t160)) gm_trap_index((uintptr_t)t161, t160, gm_srcbg7brok07hu6, 240, 41);
                            gm_t9qkh0rsooc8d t162 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t159) + (uintptr_t)t161 * 40));
                            uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&t162) + 0));
                            uint8_t t164 = (uint8_t)((t163 == ((uint8_t)71ULL)));
                            gm_t9qkh0rsooc8d t165;
                            GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)71ULL));
                            if (t164) {
                                uint32_t t166 = gm_l14;
                                gm_l11 = t166;
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 240, 5);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t167 = gm_l13;
                uint64_t t168 = (uint64_t)((uint64_t)t167 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t168;
            }
        }
gm_lb3:;
        uint32_t t169 = gm_l11;
        uint8_t t170 = ((t169 == ((uint32_t)4294967295ULL)));
        if (t170) {
            gm_l15 = ((uint32_t)4294967295ULL);
        } else {
            void * t171 = F.l0;
            void * t172 = F.l0;
            void * t173 = GM_LD(void *, (((uint8_t *)t172) + 8));
            uint64_t t174 = GM_LD(uint64_t, ((((uint8_t *)t172) + 8) + 8));
            uint32_t t175 = gm_l11;
            if ((uintptr_t)t175 >= (uintptr_t)(t174)) gm_trap_index((uintptr_t)t175, t174, gm_srcbg7brok07hu6, 241, 53);
            uint32_t t176 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t171, &(*(gm_tv02ib90236ti *)(((uint8_t *)t173) + (uintptr_t)t175 * 40)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t176;
        }
    }
    {
        void * t177 = F.l0;
        void * t178 = F.l0;
        void * t179 = GM_LD(void *, (((uint8_t *)t178) + 8));
        uint64_t t180 = GM_LD(uint64_t, ((((uint8_t *)t178) + 8) + 8));
        void * t181 = GM_LD(void *, ((uint8_t *)&gm_l8));
        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        uint64_t x186 = t183;
        uint64_t r184 = (uint64_t)(x186 - ((uint64_t)1ULL)); bool o185 = r184 > x186;
        if (o185) gm_trap("integer overflow in `-`", gm_srcbg7brok07hu6, 242, 36);
        uint64_t t187 = r184;
        if ((uintptr_t)t187 >= (uintptr_t)(t182)) gm_trap_index((uintptr_t)t187, t182, gm_srcbg7brok07hu6, 242, 31);
        uint32_t t188 = GM_LD(uint32_t, (((uint8_t *)t181) + (uintptr_t)t187 * 4));
        if ((uintptr_t)t188 >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)t188, t180, gm_srcbg7brok07hu6, 242, 25);
        void * t189 = (void *)(((uint8_t *)t179) + (uintptr_t)t188 * 40);
        gm_closure t190 = ((gm_closure){(void *)gm_f_fn_go5rg8b, (void *)&F.h, cx});
        gm_f_for_each_target_ceojvht(t177, t189, t190);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t191 = gm_l3;
        uint64_t t192 = GM_LD(uint64_t, ((((uint8_t *)t191) + 88) + 8));
        gm_b16_8 t193 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t192, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjgls74n7fk)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t193;
        void * t194 = gm_l3;
        uint64_t t195 = GM_LD(uint64_t, ((((uint8_t *)t194) + 8) + 8));
        gm_b16_8 t196 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t195, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k6jf5h67kj8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t196;
        void * t197 = gm_l3;
        gm_b16_8 t198 = GM_LD(gm_b16_8, (((uint8_t *)t197) + 128));
        gm_l18 = t198;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t200 = gm_l19;
                uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint8_t t202 = (t200 < t201);
                if (!t202) {
                    goto gm_lb8;
                }
                {
                    void * t203 = GM_LD(void *, ((uint8_t *)&gm_l18));
                    uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint64_t t205 = gm_l19;
                    {
                        {
                            uint32_t t206 = GM_LD(uint32_t, (((uint8_t *)t203) + (uintptr_t)t205 * 4));
                            gm_l20 = t206;
                            void * t207 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint32_t t209 = gm_l20;
                            if ((uintptr_t)t209 >= (uintptr_t)(t208)) gm_trap_index((uintptr_t)t209, t208, gm_srcbg7brok07hu6, 247, 9);
                            void * t210 = F.l0;
                            uint32_t t211 = gm_f_new_block_9e7d5je_s8bq5vr((void *)NULL, cx, NULL, t210);
                            if (gm_unw.kind) {
                                goto gm_ll199;
                            }
                            GM_ST(uint32_t, (((uint8_t *)t207) + (uintptr_t)t209 * 4), t211);
                            void * t212 = F.l0;
                            void * t213 = GM_LD(void *, (((uint8_t *)t212) + 88));
                            uint64_t t214 = GM_LD(uint64_t, ((((uint8_t *)t212) + 88) + 8));
                            void * t215 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint32_t t217 = gm_l20;
                            if ((uintptr_t)t217 >= (uintptr_t)(t216)) gm_trap_index((uintptr_t)t217, t216, gm_srcbg7brok07hu6, 248, 18);
                            uint32_t t218 = GM_LD(uint32_t, (((uint8_t *)t215) + (uintptr_t)t217 * 4));
                            if ((uintptr_t)t218 >= (uintptr_t)(t214)) gm_trap_index((uintptr_t)t218, t214, gm_srcbg7brok07hu6, 248, 9);
                            uint8_t t219 = gm_l7;
                            if (t219) {
                                gm_l61 = ((uint8_t)1);
                            } else {
                                void * t220 = gm_l3;
                                void * t221 = GM_LD(void *, (((uint8_t *)t220) + 88));
                                uint64_t t222 = GM_LD(uint64_t, ((((uint8_t *)t220) + 88) + 8));
                                uint32_t t223 = gm_l20;
                                if ((uintptr_t)t223 >= (uintptr_t)(t222)) gm_trap_index((uintptr_t)t223, t222, gm_srcbg7brok07hu6, 248, 44);
                                uint8_t t224 = GM_LD(uint8_t, ((((uint8_t *)t221) + (uintptr_t)t223 * 88) + 80));
                                gm_l61 = t224;
                            }
                            uint8_t t225 = gm_l61;
                            GM_ST(uint8_t, ((((uint8_t *)t213) + (uintptr_t)t218 * 88) + 80), t225);
                            void * t226 = F.l0;
                            void * t227 = GM_LD(void *, (((uint8_t *)t226) + 88));
                            uint64_t t228 = GM_LD(uint64_t, ((((uint8_t *)t226) + 88) + 8));
                            void * t229 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint32_t t231 = gm_l20;
                            if ((uintptr_t)t231 >= (uintptr_t)(t230)) gm_trap_index((uintptr_t)t231, t230, gm_srcbg7brok07hu6, 249, 18);
                            uint32_t t232 = GM_LD(uint32_t, (((uint8_t *)t229) + (uintptr_t)t231 * 4));
                            if ((uintptr_t)t232 >= (uintptr_t)(t228)) gm_trap_index((uintptr_t)t232, t228, gm_srcbg7brok07hu6, 249, 9);
                            void * t233 = gm_l3;
                            void * t234 = GM_LD(void *, (((uint8_t *)t233) + 88));
                            uint64_t t235 = GM_LD(uint64_t, ((((uint8_t *)t233) + 88) + 8));
                            uint32_t t236 = gm_l20;
                            if ((uintptr_t)t236 >= (uintptr_t)(t235)) gm_trap_index((uintptr_t)t236, t235, gm_srcbg7brok07hu6, 249, 36);
                            uint8_t t237 = GM_LD(uint8_t, ((((uint8_t *)t234) + (uintptr_t)t236 * 88) + 81));
                            GM_ST(uint8_t, ((((uint8_t *)t227) + (uintptr_t)t232 * 88) + 81), t237);
                            void * t238 = gm_l3;
                            void * t239 = GM_LD(void *, (((uint8_t *)t238) + 88));
                            uint64_t t240 = GM_LD(uint64_t, ((((uint8_t *)t238) + 88) + 8));
                            uint32_t t241 = gm_l20;
                            if ((uintptr_t)t241 >= (uintptr_t)(t240)) gm_trap_index((uintptr_t)t241, t240, gm_srcbg7brok07hu6, 250, 18);
                            gm_b16_8 t242 = GM_LD(gm_b16_8, (((uint8_t *)t239) + (uintptr_t)t241 * 88));
                            gm_l21 = t242;
                            gm_l22 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t244 = gm_l22;
                                    uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                    uint8_t t246 = (t244 < t245);
                                    if (!t246) {
                                        goto gm_lb13;
                                    }
                                    {
                                        void * t247 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                        uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                        uint64_t t249 = gm_l22;
                                        {
                                            {
                                                uint32_t t250 = GM_LD(uint32_t, (((uint8_t *)t247) + (uintptr_t)t249 * 4));
                                                gm_l23 = t250;
                                                void * t251 = gm_l3;
                                                void * t252 = GM_LD(void *, (((uint8_t *)t251) + 8));
                                                uint64_t t253 = GM_LD(uint64_t, ((((uint8_t *)t251) + 8) + 8));
                                                uint32_t t254 = gm_l23;
                                                if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srcbg7brok07hu6, 251, 19);
                                                void * t255 = (void *)(((uint8_t *)t252) + (uintptr_t)t254 * 40);
                                                gm_l24 = t255;
                                                void * t256 = GM_LD(void *, ((uint8_t *)&F.l17));
                                                uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                                uint32_t t258 = gm_l23;
                                                if ((uintptr_t)t258 >= (uintptr_t)(t257)) gm_trap_index((uintptr_t)t258, t257, gm_srcbg7brok07hu6, 252, 13);
                                                void * t259 = gm_l24;
                                                gm_t9qkh0rsooc8d t260 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t259));
                                                uint8_t t261 = GM_LD(uint8_t, (((uint8_t *)&t260) + 0));
                                                uint8_t t262 = (uint8_t)((t261 == ((uint8_t)6ULL)));
                                                gm_t9qkh0rsooc8d t263;
                                                GM_ST(uint8_t, ((uint8_t *)&t263 + 0), ((uint8_t)6ULL));
                                                if (t262) {
                                                    void * t264 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                    uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                    void * t266 = gm_l24;
                                                    uint32_t t267 = GM_LD(uint32_t, (((uint8_t *)t266) + 20));
                                                    if ((uintptr_t)t267 >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)t267, t265, gm_srcbg7brok07hu6, 252, 46);
                                                    uint32_t t268 = GM_LD(uint32_t, (((uint8_t *)t264) + (uintptr_t)t267 * 4));
                                                    uint32_t t269 = (uint32_t)~((uint32_t)3758096384ULL);
                                                    uint32_t t270 = (uint32_t)(t268 & t269);
                                                    gm_l62 = t270;
                                                } else {
                                                    void * t271 = F.l0;
                                                    void * t272 = gm_l24;
                                                    uint32_t t273 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t271, &(*(gm_tv02ib90236ti *)((uint8_t *)t272)));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll243;
                                                    }
                                                    gm_l62 = t273;
                                                }
                                                uint32_t t274 = gm_l62;
                                                GM_ST(uint32_t, (((uint8_t *)t256) + (uintptr_t)t258 * 4), t274);
                                                goto gm_lb16;
                                            }
gm_lb17:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 250, 9);
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    uint64_t t275 = gm_l22;
                                    uint64_t t276 = (uint64_t)((uint64_t)t275 + (uint64_t)((uint64_t)1ULL));
                                    gm_l22 = t276;
                                }
                            }
                            goto gm_ls277;
gm_ll243:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb15; }
                            }
                            goto gm_ll199;
gm_ls277:;
gm_lb13:;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 246, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t278 = gm_l19;
                uint64_t t279 = (uint64_t)((uint64_t)t278 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t279;
            }
        }
        goto gm_ls280;
gm_ll199:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb10; }
        }
        goto gm_lad;
gm_ls280:;
gm_lb8:;
    }
    {
        void * t281 = F.l0;
        uint64_t t282 = GM_LD(uint64_t, ((((uint8_t *)t281) + 168) + 8));
        if (!((uint64_t)(t282) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 255, 14);
        uint32_t t283 = (uint32_t)t282;
        gm_l25 = t283;
        void * t284 = F.l0;
        void * t285 = (void *)(((uint8_t *)t284) + 168);
        void * t286 = gm_l3;
        gm_b16_8 t287 = GM_LD(gm_b16_8, (((uint8_t *)t286) + 168));
        gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&t287));
        gm_b0_1 t289 = gm_f_extend_24cu14q_s8bq5vr((void *)NULL, cx, NULL, t285, t288);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t290 = F.l0;
        uint64_t t291 = GM_LD(uint64_t, ((((uint8_t *)t290) + 208) + 8));
        if (!((uint64_t)(t291) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 257, 14);
        uint32_t t292 = (uint32_t)t291;
        gm_l26 = t292;
        void * t293 = F.l0;
        void * t294 = (void *)(((uint8_t *)t293) + 208);
        void * t295 = gm_l3;
        gm_b16_8 t296 = GM_LD(gm_b16_8, (((uint8_t *)t295) + 208));
        gm_b16_8 t297 = GM_LD(gm_b16_8, ((uint8_t *)&t296));
        gm_b0_1 t298 = gm_f_extend_skll13c_s8bq5vr((void *)NULL, cx, NULL, t294, t297);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t299 = ((gm_closure){(void *)gm_f_value_kc6r7sa, (void *)&F.h, cx});
        gm_l27 = t299;
        gm_trqfvmjtt4sij t300;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t300, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l28 = t300;
        gm_trqfvmjtt4sij t301;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t301, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l29 = t301;
        void * t302 = gm_l3;
        gm_b16_8 t303 = GM_LD(gm_b16_8, (((uint8_t *)t302) + 128));
        gm_l30 = t303;
        gm_l31 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t305 = gm_l31;
                    uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    uint8_t t307 = (t305 < t306);
                    if (!t307) {
                        goto gm_lb18;
                    }
                    {
                        {
                            void * t308 = GM_LD(void *, ((uint8_t *)&gm_l30));
                            uint64_t t309 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t t310 = gm_l31;
                            {
                                {
                                    {
                                        {
                                            uint32_t t311 = GM_LD(uint32_t, (((uint8_t *)t308) + (uintptr_t)t310 * 4));
                                            gm_l32 = t311;
                                            void * t312 = F.l0;
                                            void * t313 = GM_LD(void *, (((uint8_t *)t312) + 88));
                                            uint64_t t314 = GM_LD(uint64_t, ((((uint8_t *)t312) + 88) + 8));
                                            void * t315 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                            uint64_t t316 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                            uint32_t t317 = gm_l32;
                                            if ((uintptr_t)t317 >= (uintptr_t)(t316)) gm_trap_index((uintptr_t)t317, t316, gm_srcbg7brok07hu6, 263, 25);
                                            uint32_t t318 = GM_LD(uint32_t, (((uint8_t *)t315) + (uintptr_t)t317 * 4));
                                            if ((uintptr_t)t318 >= (uintptr_t)(t314)) gm_trap_index((uintptr_t)t318, t314, gm_srcbg7brok07hu6, 263, 16);
                                            void * t319 = (void *)(((uint8_t *)t313) + (uintptr_t)t318 * 88);
                                            gm_l33 = t319;
                                            void * t320 = gm_l3;
                                            void * t321 = GM_LD(void *, (((uint8_t *)t320) + 88));
                                            uint64_t t322 = GM_LD(uint64_t, ((((uint8_t *)t320) + 88) + 8));
                                            uint32_t t323 = gm_l32;
                                            if ((uintptr_t)t323 >= (uintptr_t)(t322)) gm_trap_index((uintptr_t)t323, t322, gm_srcbg7brok07hu6, 264, 18);
                                            gm_b16_8 t324 = GM_LD(gm_b16_8, ((((uint8_t *)t321) + (uintptr_t)t323 * 88) + 40));
                                            gm_l34 = t324;
                                            gm_l35 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t326 = gm_l35;
                                                    uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                    uint8_t t328 = (t326 < t327);
                                                    if (!t328) {
                                                        goto gm_lb23;
                                                    }
                                                    {
                                                        void * t329 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                                        uint64_t t330 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                        uint64_t t331 = gm_l35;
                                                        {
                                                            {
                                                                uint32_t t332 = GM_LD(uint32_t, (((uint8_t *)t329) + (uintptr_t)t331 * 4));
                                                                gm_l36 = t332;
                                                                void * t333 = gm_l33;
                                                                void * t334 = (void *)(((uint8_t *)t333) + 40);
                                                                void * t335 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                uint32_t t337 = gm_l36;
                                                                if ((uintptr_t)t337 >= (uintptr_t)(t336)) gm_trap_index((uintptr_t)t337, t336, gm_srcbg7brok07hu6, 264, 52);
                                                                uint32_t t338 = GM_LD(uint32_t, (((uint8_t *)t335) + (uintptr_t)t337 * 4));
                                                                gm_b0_1 t339 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t334, t338);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll325;
                                                                }
                                                                goto gm_lb26;
                                                            }
gm_lb27:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 264, 9);
                                                        }
gm_lb26:;
                                                    }
gm_lb25:;
                                                    uint64_t t340 = gm_l35;
                                                    uint64_t t341 = (uint64_t)((uint64_t)t340 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l35 = t341;
                                                }
                                            }
                                            goto gm_ls342;
gm_ll325:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb25; }
                                            }
                                            goto gm_ll304;
gm_ls342:;
gm_lb23:;
                                            void * t343 = gm_l3;
                                            void * t344 = GM_LD(void *, (((uint8_t *)t343) + 88));
                                            uint64_t t345 = GM_LD(uint64_t, ((((uint8_t *)t343) + 88) + 8));
                                            uint32_t t346 = gm_l32;
                                            if ((uintptr_t)t346 >= (uintptr_t)(t345)) gm_trap_index((uintptr_t)t346, t345, gm_srcbg7brok07hu6, 265, 18);
                                            gm_b16_8 t347 = GM_LD(gm_b16_8, (((uint8_t *)t344) + (uintptr_t)t346 * 88));
                                            gm_l37 = t347;
                                            gm_l38 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    {
                                                        uint64_t t349 = gm_l38;
                                                        uint64_t t350 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                        uint8_t t351 = (t349 < t350);
                                                        if (!t351) {
                                                            goto gm_lb28;
                                                        }
                                                        {
                                                            {
                                                                void * t352 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                                uint64_t t353 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                                uint64_t t354 = gm_l38;
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint32_t t355 = GM_LD(uint32_t, (((uint8_t *)t352) + (uintptr_t)t354 * 4));
                                                                                gm_l39 = t355;
                                                                                void * t356 = gm_l3;
                                                                                void * t357 = GM_LD(void *, (((uint8_t *)t356) + 8));
                                                                                uint64_t t358 = GM_LD(uint64_t, ((((uint8_t *)t356) + 8) + 8));
                                                                                uint32_t t359 = gm_l39;
                                                                                if ((uintptr_t)t359 >= (uintptr_t)(t358)) gm_trap_index((uintptr_t)t359, t358, gm_srcbg7brok07hu6, 266, 19);
                                                                                void * t360 = (void *)(((uint8_t *)t357) + (uintptr_t)t359 * 40);
                                                                                gm_l40 = t360;
                                                                                void * t361 = gm_l40;
                                                                                gm_t9qkh0rsooc8d t362 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t361));
                                                                                uint8_t t363 = GM_LD(uint8_t, (((uint8_t *)&t362) + 0));
                                                                                uint8_t t364 = (uint8_t)((t363 == ((uint8_t)6ULL)));
                                                                                gm_t9qkh0rsooc8d t365;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t365 + 0), ((uint8_t)6ULL));
                                                                                if (t364) {
                                                                                    goto gm_lb30;
                                                                                }
                                                                                void * t366 = gm_l33;
                                                                                void * t367 = (void *)((uint8_t *)t366);
                                                                                void * t368 = GM_LD(void *, ((uint8_t *)&F.l17));
                                                                                uint64_t t369 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                                                                uint32_t t370 = gm_l39;
                                                                                if ((uintptr_t)t370 >= (uintptr_t)(t369)) gm_trap_index((uintptr_t)t370, t369, gm_srcbg7brok07hu6, 268, 25);
                                                                                uint32_t t371 = GM_LD(uint32_t, (((uint8_t *)t368) + (uintptr_t)t370 * 4));
                                                                                gm_b0_1 t372 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t367, t371);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll348;
                                                                                }
                                                                                void * t373 = F.l0;
                                                                                void * t374 = GM_LD(void *, (((uint8_t *)t373) + 8));
                                                                                uint64_t t375 = GM_LD(uint64_t, ((((uint8_t *)t373) + 8) + 8));
                                                                                void * t376 = GM_LD(void *, ((uint8_t *)&F.l17));
                                                                                uint64_t t377 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                                                                uint32_t t378 = gm_l39;
                                                                                if ((uintptr_t)t378 >= (uintptr_t)(t377)) gm_trap_index((uintptr_t)t378, t377, gm_srcbg7brok07hu6, 269, 25);
                                                                                uint32_t t379 = GM_LD(uint32_t, (((uint8_t *)t376) + (uintptr_t)t378 * 4));
                                                                                if ((uintptr_t)t379 >= (uintptr_t)(t375)) gm_trap_index((uintptr_t)t379, t375, gm_srcbg7brok07hu6, 269, 19);
                                                                                void * t380 = (void *)(((uint8_t *)t374) + (uintptr_t)t379 * 40);
                                                                                gm_l41 = t380;
                                                                                void * t381 = gm_l41;
                                                                                gm_closure t382 = gm_l27;
                                                                                void * t383 = gm_l40;
                                                                                uint32_t t384 = GM_LD(uint32_t, (((uint8_t *)t383) + 8));
                                                                                gm_closure t385 = t382;
                                                                                gm_node *ccx386 = t385.cx;
                                                                                void * t387 = t385.code;
                                                                                uint32_t t388;
                                                                                if (GM_PTR_TAGGED(t387)) {
                                                                                    t388 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t387))(t384);
                                                                                } else {
                                                                                    t388 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t387)(t385.env, ccx386, NULL, t384);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll348;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t381) + 8), t388);
                                                                                void * t389 = gm_l41;
                                                                                gm_closure t390 = gm_l27;
                                                                                void * t391 = gm_l40;
                                                                                uint32_t t392 = GM_LD(uint32_t, (((uint8_t *)t391) + 12));
                                                                                gm_closure t393 = t390;
                                                                                gm_node *ccx394 = t393.cx;
                                                                                void * t395 = t393.code;
                                                                                uint32_t t396;
                                                                                if (GM_PTR_TAGGED(t395)) {
                                                                                    t396 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t395))(t392);
                                                                                } else {
                                                                                    t396 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t395)(t393.env, ccx394, NULL, t392);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll348;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t389) + 12), t396);
                                                                                void * t397 = gm_l40;
                                                                                gm_t9qkh0rsooc8d t398 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t397));
                                                                                uint8_t t399 = GM_LD(uint8_t, (((uint8_t *)&t398) + 0));
                                                                                uint8_t t400 = (uint8_t)(!(t399 == ((uint8_t)77ULL)));
                                                                                gm_t9qkh0rsooc8d t401;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t401 + 0), ((uint8_t)77ULL));
                                                                                if (t400) {
                                                                                    void * t402 = gm_l41;
                                                                                    gm_closure t403 = gm_l27;
                                                                                    void * t404 = gm_l40;
                                                                                    uint32_t t405 = GM_LD(uint32_t, (((uint8_t *)t404) + 16));
                                                                                    gm_closure t406 = t403;
                                                                                    gm_node *ccx407 = t406.cx;
                                                                                    void * t408 = t406.code;
                                                                                    uint32_t t409;
                                                                                    if (GM_PTR_TAGGED(t408)) {
                                                                                        t409 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t408))(t405);
                                                                                    } else {
                                                                                        t409 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t408)(t406.env, ccx407, NULL, t405);
                                                                                    }
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_ll348;
                                                                                    }
                                                                                    GM_ST(uint32_t, (((uint8_t *)t402) + 16), t409);
                                                                                }
                                                                                void * t410 = gm_l40;
                                                                                {
                                                                                    {
                                                                                        uint8_t t411 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                        uint8_t t412 = (uint8_t)(t411 == ((uint8_t)3ULL));
                                                                                        if (!t412) {
                                                                                            goto gm_lb34;
                                                                                        }
                                                                                        void * t413 = gm_l41;
                                                                                        void * t414 = gm_l41;
                                                                                        uint32_t t415 = GM_LD(uint32_t, (((uint8_t *)t414) + 20));
                                                                                        uint32_t t416 = gm_l25;
                                                                                        uint32_t r417; bool o418 = __builtin_add_overflow(t415, t416, &r417);
                                                                                        if (o418) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 274, 28);
                                                                                        uint32_t t419 = r417;
                                                                                        GM_ST(uint32_t, (((uint8_t *)t413) + 20), t419);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb34:;
                                                                                    {
                                                                                        {
                                                                                            {
                                                                                                uint8_t t420 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t421 = (uint8_t)(t420 == ((uint8_t)39ULL));
                                                                                                if (!t421) {
                                                                                                    goto gm_lb37;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb37:;
                                                                                            {
                                                                                                uint8_t t422 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t423 = (uint8_t)(t422 == ((uint8_t)40ULL));
                                                                                                if (!t423) {
                                                                                                    goto gm_lb38;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb38:;
                                                                                            {
                                                                                                uint8_t t424 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t425 = (uint8_t)(t424 == ((uint8_t)41ULL));
                                                                                                if (!t425) {
                                                                                                    goto gm_lb39;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb39:;
                                                                                            {
                                                                                                uint8_t t426 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t427 = (uint8_t)(t426 == ((uint8_t)42ULL));
                                                                                                if (!t427) {
                                                                                                    goto gm_lb40;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb40:;
                                                                                            {
                                                                                                uint8_t t428 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t429 = (uint8_t)(t428 == ((uint8_t)79ULL));
                                                                                                if (!t429) {
                                                                                                    goto gm_lb41;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb41:;
                                                                                            goto gm_lb35;
                                                                                        }
gm_lb36:;
                                                                                        void * t430 = gm_l41;
                                                                                        void * t431 = gm_l41;
                                                                                        uint32_t t432 = GM_LD(uint32_t, (((uint8_t *)t431) + 20));
                                                                                        uint32_t t433 = gm_l26;
                                                                                        uint32_t r434; bool o435 = __builtin_add_overflow(t432, t433, &r434);
                                                                                        if (o435) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 275, 65);
                                                                                        uint32_t t436 = r434;
                                                                                        GM_ST(uint32_t, (((uint8_t *)t430) + 20), t436);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb35:;
                                                                                    {
                                                                                        {
                                                                                            {
                                                                                                uint8_t t437 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t438 = (uint8_t)(t437 == ((uint8_t)7ULL));
                                                                                                if (!t438) {
                                                                                                    goto gm_lb44;
                                                                                                }
                                                                                                goto gm_lb43;
                                                                                            }
gm_lb44:;
                                                                                            {
                                                                                                uint8_t t439 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t440 = (uint8_t)(t439 == ((uint8_t)65ULL));
                                                                                                if (!t440) {
                                                                                                    goto gm_lb45;
                                                                                                }
                                                                                                goto gm_lb43;
                                                                                            }
gm_lb45:;
                                                                                            goto gm_lb42;
                                                                                        }
gm_lb43:;
                                                                                        void * t441 = gm_l41;
                                                                                        void * t442 = F.l0;
                                                                                        uint64_t t443 = GM_LD(uint64_t, ((((uint8_t *)t442) + 48) + 8));
                                                                                        if (!((uint64_t)(t443) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 277, 27);
                                                                                        uint32_t t444 = (uint32_t)t443;
                                                                                        GM_ST(uint32_t, (((uint8_t *)t441) + 20), t444);
                                                                                        void * t445 = gm_l3;
                                                                                        void * t446 = gm_l40;
                                                                                        gm_b16_8 t447 = gm_f_args_of_c1jph0l(t445, t446);
                                                                                        gm_l42 = t447;
                                                                                        gm_l43 = ((uint64_t)0ULL);
                                                                                        {
                                                                                            for (;;) {
                                                                                                uint64_t t449 = gm_l43;
                                                                                                uint64_t t450 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                                                uint8_t t451 = (t449 < t450);
                                                                                                if (!t451) {
                                                                                                    goto gm_lb46;
                                                                                                }
                                                                                                {
                                                                                                    void * t452 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                                                                    uint64_t t453 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                                                    uint64_t t454 = gm_l43;
                                                                                                    {
                                                                                                        {
                                                                                                            uint32_t t455 = GM_LD(uint32_t, (((uint8_t *)t452) + (uintptr_t)t454 * 4));
                                                                                                            gm_l44 = t455;
                                                                                                            void * t456 = F.l0;
                                                                                                            void * t457 = (void *)(((uint8_t *)t456) + 48);
                                                                                                            uint32_t t458 = gm_l44;
                                                                                                            uint8_t t459 = ((t458 == ((uint32_t)4294967295ULL)));
                                                                                                            if (t459) {
                                                                                                                gm_l63 = ((uint32_t)4294967295ULL);
                                                                                                            } else {
                                                                                                                void * t460 = GM_LD(void *, ((uint8_t *)&F.l17));
                                                                                                                uint64_t t461 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                                                                                                uint32_t t462 = gm_l44;
                                                                                                                uint32_t t463 = (uint32_t)~((uint32_t)3758096384ULL);
                                                                                                                uint32_t t464 = (uint32_t)(t462 & t463);
                                                                                                                if ((uintptr_t)t464 >= (uintptr_t)(t461)) gm_trap_index((uintptr_t)t464, t461, gm_srcbg7brok07hu6, 278, 83);
                                                                                                                uint32_t t465 = GM_LD(uint32_t, (((uint8_t *)t460) + (uintptr_t)t464 * 4));
                                                                                                                uint32_t t466 = gm_l44;
                                                                                                                uint32_t t467 = (uint32_t)(t466 & ((uint32_t)3758096384ULL));
                                                                                                                uint32_t t468 = (uint32_t)(t465 | t467);
                                                                                                                gm_l63 = t468;
                                                                                                            }
                                                                                                            uint32_t t469 = gm_l63;
                                                                                                            gm_b0_1 t470 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t457, t469);
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll448;
                                                                                                            }
                                                                                                            goto gm_lb49;
                                                                                                        }
gm_lb50:;
                                                                                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 278, 21);
                                                                                                    }
gm_lb49:;
                                                                                                }
gm_lb48:;
                                                                                                uint64_t t471 = gm_l43;
                                                                                                uint64_t t472 = (uint64_t)((uint64_t)t471 + (uint64_t)((uint64_t)1ULL));
                                                                                                gm_l43 = t472;
                                                                                            }
                                                                                        }
                                                                                        goto gm_ls473;
gm_ll448:;
                                                                                        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                                                        if (gm_unw.kind == GM_BREAK) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb46; }
                                                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb48; }
                                                                                        }
                                                                                        goto gm_ll348;
gm_ls473:;
gm_lb46:;
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb42:;
                                                                                    {
                                                                                        uint8_t t474 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                        uint8_t t475 = (uint8_t)(t474 == ((uint8_t)77ULL));
                                                                                        if (!t475) {
                                                                                            goto gm_lb51;
                                                                                        }
                                                                                        void * t476 = gm_l41;
                                                                                        void * t477 = F.l0;
                                                                                        uint64_t t478 = GM_LD(uint64_t, ((((uint8_t *)t477) + 48) + 8));
                                                                                        if (!((uint64_t)(t478) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 281, 27);
                                                                                        uint32_t t479 = (uint32_t)t478;
                                                                                        GM_ST(uint32_t, (((uint8_t *)t476) + 20), t479);
                                                                                        void * t480 = gm_l3;
                                                                                        void * t481 = gm_l40;
                                                                                        gm_b16_8 t482 = gm_f_args_of_c1jph0l(t480, t481);
                                                                                        gm_l45 = t482;
                                                                                        gm_l46 = ((uint64_t)0ULL);
                                                                                        {
                                                                                            for (;;) {
                                                                                                uint64_t t484 = gm_l46;
                                                                                                uint64_t t485 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                                                                uint8_t t486 = (t484 < t485);
                                                                                                if (!t486) {
                                                                                                    goto gm_lb52;
                                                                                                }
                                                                                                {
                                                                                                    void * t487 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                                                                    uint64_t t488 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                                                                    uint64_t t489 = gm_l46;
                                                                                                    {
                                                                                                        {
                                                                                                            uint32_t t490 = GM_LD(uint32_t, (((uint8_t *)t487) + (uintptr_t)t489 * 4));
                                                                                                            gm_l47 = t490;
                                                                                                            void * t491 = F.l0;
                                                                                                            void * t492 = (void *)(((uint8_t *)t491) + 48);
                                                                                                            void * t493 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                                            uint64_t t494 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                                            uint32_t t495 = gm_l47;
                                                                                                            if ((uintptr_t)t495 >= (uintptr_t)(t494)) gm_trap_index((uintptr_t)t495, t494, gm_srcbg7brok07hu6, 282, 57);
                                                                                                            uint32_t t496 = GM_LD(uint32_t, (((uint8_t *)t493) + (uintptr_t)t495 * 4));
                                                                                                            gm_b0_1 t497 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t492, t496);
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll483;
                                                                                                            }
                                                                                                            goto gm_lb55;
                                                                                                        }
gm_lb56:;
                                                                                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 282, 21);
                                                                                                    }
gm_lb55:;
                                                                                                }
gm_lb54:;
                                                                                                uint64_t t498 = gm_l46;
                                                                                                uint64_t t499 = (uint64_t)((uint64_t)t498 + (uint64_t)((uint64_t)1ULL));
                                                                                                gm_l46 = t499;
                                                                                            }
                                                                                        }
                                                                                        goto gm_ls500;
gm_ll483:;
                                                                                        if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                                                        if (gm_unw.kind == GM_BREAK) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb52; }
                                                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb54; }
                                                                                        }
                                                                                        goto gm_ll348;
gm_ls500:;
gm_lb52:;
                                                                                        void * t501 = gm_l41;
                                                                                        void * t502 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t503 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        void * t504 = gm_l40;
                                                                                        uint32_t t505 = GM_LD(uint32_t, (((uint8_t *)t504) + 16));
                                                                                        if ((uintptr_t)t505 >= (uintptr_t)(t503)) gm_trap_index((uintptr_t)t505, t503, gm_srcbg7brok07hu6, 283, 27);
                                                                                        uint32_t t506 = GM_LD(uint32_t, (((uint8_t *)t502) + (uintptr_t)t505 * 4));
                                                                                        GM_ST(uint32_t, (((uint8_t *)t501) + 16), t506);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb51:;
                                                                                    {
                                                                                        uint8_t t507 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                        uint8_t t508 = (uint8_t)(t507 == ((uint8_t)72ULL));
                                                                                        if (!t508) {
                                                                                            goto gm_lb57;
                                                                                        }
                                                                                        void * t509 = gm_l41;
                                                                                        void * t510 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t511 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        void * t512 = gm_l40;
                                                                                        uint32_t t513 = GM_LD(uint32_t, (((uint8_t *)t512) + 20));
                                                                                        if ((uintptr_t)t513 >= (uintptr_t)(t511)) gm_trap_index((uintptr_t)t513, t511, gm_srcbg7brok07hu6, 285, 33);
                                                                                        uint32_t t514 = GM_LD(uint32_t, (((uint8_t *)t510) + (uintptr_t)t513 * 4));
                                                                                        GM_ST(uint32_t, (((uint8_t *)t509) + 20), t514);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb57:;
                                                                                    {
                                                                                        {
                                                                                            {
                                                                                                uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t516 = (uint8_t)(t515 == ((uint8_t)73ULL));
                                                                                                if (!t516) {
                                                                                                    goto gm_lb60;
                                                                                                }
                                                                                                goto gm_lb59;
                                                                                            }
gm_lb60:;
                                                                                            {
                                                                                                uint8_t t517 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t518 = (uint8_t)(t517 == ((uint8_t)74ULL));
                                                                                                if (!t518) {
                                                                                                    goto gm_lb61;
                                                                                                }
                                                                                                goto gm_lb59;
                                                                                            }
gm_lb61:;
                                                                                            {
                                                                                                uint8_t t519 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t520 = (uint8_t)(t519 == ((uint8_t)75ULL));
                                                                                                if (!t520) {
                                                                                                    goto gm_lb62;
                                                                                                }
                                                                                                goto gm_lb59;
                                                                                            }
gm_lb62:;
                                                                                            goto gm_lb58;
                                                                                        }
gm_lb59:;
                                                                                        void * t521 = gm_l41;
                                                                                        void * t522 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t523 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        void * t524 = gm_l40;
                                                                                        uint32_t t525 = GM_LD(uint32_t, (((uint8_t *)t524) + 20));
                                                                                        if ((uintptr_t)t525 >= (uintptr_t)(t523)) gm_trap_index((uintptr_t)t525, t523, gm_srcbg7brok07hu6, 287, 27);
                                                                                        uint32_t t526 = GM_LD(uint32_t, (((uint8_t *)t522) + (uintptr_t)t525 * 4));
                                                                                        GM_ST(uint32_t, (((uint8_t *)t521) + 20), t526);
                                                                                        void * t527 = gm_l41;
                                                                                        void * t528 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t529 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        void * t530 = gm_l40;
                                                                                        uint32_t t531 = GM_LD(uint32_t, (((uint8_t *)t530) + 24));
                                                                                        if ((uintptr_t)t531 >= (uintptr_t)(t529)) gm_trap_index((uintptr_t)t531, t529, gm_srcbg7brok07hu6, 288, 27);
                                                                                        uint32_t t532 = GM_LD(uint32_t, (((uint8_t *)t528) + (uintptr_t)t531 * 4));
                                                                                        GM_ST(uint32_t, (((uint8_t *)t527) + 24), t532);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb58:;
                                                                                    {
                                                                                        uint8_t t533 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                        uint8_t t534 = (uint8_t)(t533 == ((uint8_t)78ULL));
                                                                                        if (!t534) {
                                                                                            goto gm_lb63;
                                                                                        }
                                                                                        void * t535 = (void *)((uint8_t *)&F.l28);
                                                                                        void * t536 = gm_l41;
                                                                                        uint32_t t537 = GM_LD(uint32_t, (((uint8_t *)t536) + 8));
                                                                                        gm_b0_1 t538 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t535, t537);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll348;
                                                                                        }
                                                                                        void * t539 = (void *)((uint8_t *)&F.l29);
                                                                                        void * t540 = gm_l41;
                                                                                        uint32_t t541 = GM_LD(uint32_t, (((uint8_t *)t540) + 12));
                                                                                        gm_b0_1 t542 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t539, t541);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll348;
                                                                                        }
                                                                                        void * t543 = F.l0;
                                                                                        void * t544 = GM_LD(void *, (((uint8_t *)t543) + 88));
                                                                                        uint64_t t545 = GM_LD(uint64_t, ((((uint8_t *)t543) + 88) + 8));
                                                                                        uint32_t t546 = F.l10;
                                                                                        if ((uintptr_t)t546 >= (uintptr_t)(t545)) gm_trap_index((uintptr_t)t546, t545, gm_srcbg7brok07hu6, 293, 21);
                                                                                        void * t547 = (void *)((((uint8_t *)t544) + (uintptr_t)t546 * 88) + 40);
                                                                                        void * t548 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t549 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        uint32_t t550 = gm_l32;
                                                                                        if ((uintptr_t)t550 >= (uintptr_t)(t549)) gm_trap_index((uintptr_t)t550, t549, gm_srcbg7brok07hu6, 293, 48);
                                                                                        uint32_t t551 = GM_LD(uint32_t, (((uint8_t *)t548) + (uintptr_t)t550 * 4));
                                                                                        gm_b0_1 t552 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t547, t551);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll348;
                                                                                        }
                                                                                        void * t553 = gm_l41;
                                                                                        gm_t9qkh0rsooc8d t554 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                                                        gm_t9qkh0rsooc8d t555 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                        gm_t9qkh0rsooc8d t556 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                        uint32_t t557 = F.l10;
                                                                                        gm_t9qkh0rsooc8d t558;
                                                                                        GM_ST(uint8_t, ((uint8_t *)&t558 + 0), ((uint8_t)72ULL));
                                                                                        gm_tv02ib90236ti t559;
                                                                                        GM_ST(uint8_t, (uint8_t *)&t559 + 5, 0);
                                                                                        GM_ST(uint16_t, (uint8_t *)&t559 + 6, 0);
                                                                                        GM_ST(uint32_t, (uint8_t *)&t559 + 28, 0);
                                                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t559 + 0), t558);
                                                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t559 + 1), t554);
                                                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t559 + 2), t555);
                                                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t559 + 3), t556);
                                                                                        GM_ST(uint8_t, ((uint8_t *)&t559 + 4), ((uint8_t)1ULL));
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 8), ((uint32_t)4294967295ULL));
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 12), ((uint32_t)4294967295ULL));
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 16), ((uint32_t)4294967295ULL));
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 20), t557);
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 24), ((uint32_t)0ULL));
                                                                                        GM_ST(int64_t, ((uint8_t *)&t559 + 32), ((int64_t)0LL));
                                                                                        GM_ST(gm_tv02ib90236ti, ((uint8_t *)t553), t559);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb63:;
                                                                                    {
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb64:;
                                                                                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 273, 13);
                                                                                }
gm_lb33:;
                                                                            }
                                                                            {
                                                                                goto gm_lb31;
                                                                            }
                                                                        }
gm_lb32:;
                                                                    }
                                                                    {
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 265, 9);
                                                                    }
                                                                }
gm_lb31:;
                                                            }
                                                        }
gm_lb30:;
                                                    }
                                                    {
                                                        uint64_t t560 = gm_l38;
                                                        uint64_t t561 = (uint64_t)((uint64_t)t560 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l38 = t561;
                                                    }
                                                }
                                            }
                                            goto gm_ls562;
gm_ll348:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb28; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb30; }
                                            }
                                            goto gm_ll304;
gm_ls562:;
gm_lb28:;
                                        }
                                        {
                                            goto gm_lb21;
                                        }
                                    }
gm_lb22:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 262, 5);
                                }
                            }
gm_lb21:;
                        }
                    }
gm_lb20:;
                }
                {
                    uint64_t t563 = gm_l31;
                    uint64_t t564 = (uint64_t)((uint64_t)t563 + (uint64_t)((uint64_t)1ULL));
                    gm_l31 = t564;
                }
            }
        }
        goto gm_ls565;
gm_ll304:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb20; }
        }
        goto gm_lad;
gm_ls565:;
gm_lb18:;
    }
    {
        void * t566 = F.l0;
        void * t567 = GM_LD(void *, (((uint8_t *)t566) + 88));
        uint64_t t568 = GM_LD(uint64_t, ((((uint8_t *)t566) + 88) + 8));
        uint32_t t569 = F.l10;
        if ((uintptr_t)t569 >= (uintptr_t)(t568)) gm_trap_index((uintptr_t)t569, t568, gm_srcbg7brok07hu6, 301, 13);
        void * t570 = (void *)(((uint8_t *)t567) + (uintptr_t)t569 * 88);
        gm_l48 = t570;
        uint32_t t571 = gm_l4;
        gm_b16_8 t572 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
        gm_tiilmfd16v3fc t573;
        GM_ST(uint32_t, (uint8_t *)&t573 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t573 + 0), t571);
        GM_ST(gm_b16_8, ((uint8_t *)&t573 + 8), t572);
        uint32_t t574 = gm_l9;
        gm_b16_8 t575 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
        gm_tiilmfd16v3fc t576;
        GM_ST(uint32_t, (uint8_t *)&t576 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t576 + 0), t574);
        GM_ST(gm_b16_8, ((uint8_t *)&t576 + 8), t575);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&F.l49 + 0), t573);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&F.l49 + 24), t576);
        gm_tiilmfd16v3fc t577 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&F.l49));
        gm_tiilmfd16v3fc t578 = GM_LD(gm_tiilmfd16v3fc, (((uint8_t *)&F.l49) + 24));
        gm_t2nd1ludaumme t579;
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t579 + 0), t577);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t579 + 24), t578);
        F.l50 = t579;
        void * t580 = (void *)((uint8_t *)&F.l50);
        uint64_t t581 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t582;
        GM_ST(void *, (uint8_t *)&t582, (void *)(((uint8_t *)t580 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t582 + 8, (uintptr_t)(t581));
        gm_l51 = t582;
        gm_l52 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t584 = gm_l52;
                uint64_t t585 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                uint8_t t586 = (t584 < t585);
                if (!t586) {
                    goto gm_lb65;
                }
                {
                    void * t587 = GM_LD(void *, ((uint8_t *)&gm_l51));
                    uint64_t t588 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                    uint64_t t589 = gm_l52;
                    {
                        {
                            uint32_t t590 = GM_LD(uint32_t, (((uint8_t *)t587) + (uintptr_t)t589 * 24));
                            gm_l53 = t590;
                            gm_b16_8 t591 = GM_LD(gm_b16_8, ((((uint8_t *)t587) + (uintptr_t)t589 * 24) + 8));
                            gm_l54 = t591;
                            uint32_t t592 = gm_l53;
                            uint8_t t593 = ((t592 == ((uint32_t)4294967295ULL)));
                            if (t593) {
                                gm_l64 = ((uint8_t)1);
                            } else {
                                void * t594 = F.l0;
                                void * t595 = GM_LD(void *, (((uint8_t *)t594) + 8));
                                uint64_t t596 = GM_LD(uint64_t, ((((uint8_t *)t594) + 8) + 8));
                                uint32_t t597 = gm_l53;
                                if ((uintptr_t)t597 >= (uintptr_t)(t596)) gm_trap_index((uintptr_t)t597, t596, gm_srcbg7brok07hu6, 303, 25);
                                gm_t9qkh0rsooc8d t598 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t595) + (uintptr_t)t597 * 40) + 1));
                                uint8_t t599 = GM_LD(uint8_t, (((uint8_t *)&t598) + 0));
                                uint8_t t600 = (uint8_t)((t599 == ((uint8_t)0ULL)));
                                gm_t9qkh0rsooc8d t601;
                                GM_ST(uint8_t, ((uint8_t *)&t601 + 0), ((uint8_t)0ULL));
                                gm_l64 = t600;
                            }
                            uint8_t t602 = gm_l64;
                            if (t602) {
                                goto gm_lb67;
                            }
                            void * t603 = F.l0;
                            void * t604 = GM_LD(void *, (((uint8_t *)t603) + 8));
                            uint64_t t605 = GM_LD(uint64_t, ((((uint8_t *)t603) + 8) + 8));
                            uint32_t t606 = gm_l53;
                            if ((uintptr_t)t606 >= (uintptr_t)(t605)) gm_trap_index((uintptr_t)t606, t605, gm_srcbg7brok07hu6, 304, 15);
                            gm_t9qkh0rsooc8d t607 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t604) + (uintptr_t)t606 * 40) + 1));
                            gm_l55 = t607;
                            void * t608 = gm_l48;
                            uint32_t t609 = gm_l53;
                            gm_b0_1 t610 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t608, t609);
                            if (gm_unw.kind) {
                                goto gm_ll583;
                            }
                            uint64_t t611 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                            uint8_t t612 = ((t611 == ((uint64_t)0ULL)));
                            if (t612) {
                                gm_l65 = ((uint8_t)1);
                            } else {
                                uint64_t t613 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                uint8_t t614 = ((t613 == ((uint64_t)1ULL)));
                                if (t614) {
                                    void * t615 = GM_LD(void *, ((uint8_t *)&gm_l54));
                                    uint64_t t616 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t616)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t616, gm_srcbg7brok07hu6, 306, 48);
                                    uint32_t t617 = GM_LD(uint32_t, (((uint8_t *)t615) + (uintptr_t)((uint64_t)0ULL) * 4));
                                    uint8_t t618 = ((t617 == ((uint32_t)4294967295ULL)));
                                    gm_l66 = t618;
                                } else {
                                    gm_l66 = ((uint8_t)0);
                                }
                                uint8_t t619 = gm_l66;
                                gm_l65 = t619;
                            }
                            uint8_t t620 = gm_l65;
                            if (t620) {
                                void * t621 = F.l0;
                                void * t622 = GM_LD(void *, (((uint8_t *)t621) + 8));
                                uint64_t t623 = GM_LD(uint64_t, ((((uint8_t *)t621) + 8) + 8));
                                uint32_t t624 = gm_l53;
                                if ((uintptr_t)t624 >= (uintptr_t)(t623)) gm_trap_index((uintptr_t)t624, t623, gm_srcbg7brok07hu6, 307, 13);
                                gm_t9qkh0rsooc8d t625 = gm_l55;
                                uint8_t t626 = gm_f_is_float_mt_r8s24bo(t625);
                                if (t626) {
                                    gm_t9qkh0rsooc8d t627;
                                    GM_ST(uint8_t, ((uint8_t *)&t627 + 0), ((uint8_t)2ULL));
                                    gm_l67 = t627;
                                } else {
                                    gm_t9qkh0rsooc8d t628;
                                    GM_ST(uint8_t, ((uint8_t *)&t628 + 0), ((uint8_t)1ULL));
                                    gm_l67 = t628;
                                }
                                gm_t9qkh0rsooc8d t629 = gm_l67;
                                gm_t9qkh0rsooc8d t630 = gm_l55;
                                gm_t9qkh0rsooc8d t631 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t632 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                gm_tv02ib90236ti t633;
                                GM_ST(uint8_t, (uint8_t *)&t633 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t633 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t633 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t633 + 0), t629);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t633 + 1), t630);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t633 + 2), t631);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t633 + 3), t632);
                                GM_ST(uint8_t, ((uint8_t *)&t633 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t633 + 32), ((int64_t)0LL));
                                GM_ST(gm_tv02ib90236ti, (((uint8_t *)t622) + (uintptr_t)t624 * 40), t633);
                            } else {
                                uint64_t t634 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                uint8_t t635 = ((t634 == ((uint64_t)1ULL)));
                                if (t635) {
                                    void * t636 = F.l0;
                                    void * t637 = GM_LD(void *, (((uint8_t *)t636) + 8));
                                    uint64_t t638 = GM_LD(uint64_t, ((((uint8_t *)t636) + 8) + 8));
                                    uint32_t t639 = gm_l53;
                                    if ((uintptr_t)t639 >= (uintptr_t)(t638)) gm_trap_index((uintptr_t)t639, t638, gm_srcbg7brok07hu6, 309, 13);
                                    gm_t9qkh0rsooc8d t640 = gm_l55;
                                    gm_t9qkh0rsooc8d t641 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                    gm_t9qkh0rsooc8d t642 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                    void * t643 = GM_LD(void *, ((uint8_t *)&gm_l54));
                                    uint64_t t644 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t644)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t644, gm_srcbg7brok07hu6, 309, 50);
                                    uint32_t t645 = GM_LD(uint32_t, (((uint8_t *)t643) + (uintptr_t)((uint64_t)0ULL) * 4));
                                    gm_t9qkh0rsooc8d t646;
                                    GM_ST(uint8_t, ((uint8_t *)&t646 + 0), ((uint8_t)8ULL));
                                    gm_tv02ib90236ti t647;
                                    GM_ST(uint8_t, (uint8_t *)&t647 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t647 + 6, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t647 + 28, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 0), t646);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 1), t640);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 2), t641);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 3), t642);
                                    GM_ST(uint8_t, ((uint8_t *)&t647 + 4), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 8), t645);
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 12), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 16), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 20), ((uint32_t)0ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 24), ((uint32_t)0ULL));
                                    GM_ST(int64_t, ((uint8_t *)&t647 + 32), ((int64_t)0LL));
                                    GM_ST(gm_tv02ib90236ti, (((uint8_t *)t637) + (uintptr_t)t639 * 40), t647);
                                } else {
                                    void * t648 = F.l0;
                                    void * t649 = GM_LD(void *, (((uint8_t *)t648) + 8));
                                    uint64_t t650 = GM_LD(uint64_t, ((((uint8_t *)t648) + 8) + 8));
                                    uint32_t t651 = gm_l53;
                                    if ((uintptr_t)t651 >= (uintptr_t)(t650)) gm_trap_index((uintptr_t)t651, t650, gm_srcbg7brok07hu6, 311, 13);
                                    gm_t9qkh0rsooc8d t652 = gm_l55;
                                    gm_t9qkh0rsooc8d t653 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                    gm_t9qkh0rsooc8d t654 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                    void * t655 = F.l0;
                                    uint64_t t656 = GM_LD(uint64_t, ((((uint8_t *)t655) + 48) + 8));
                                    gm_t9qkh0rsooc8d t657;
                                    GM_ST(uint8_t, ((uint8_t *)&t657 + 0), ((uint8_t)7ULL));
                                    if (!((uint64_t)(t656) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 311, 49);
                                    uint32_t t658 = (uint32_t)t656;
                                    uint64_t t659 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                    if (!((uint64_t)(t659) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 311, 72);
                                    uint32_t t660 = (uint32_t)t659;
                                    gm_tv02ib90236ti t661;
                                    GM_ST(uint8_t, (uint8_t *)&t661 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t661 + 6, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t661 + 28, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t661 + 0), t657);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t661 + 1), t652);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t661 + 2), t653);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t661 + 3), t654);
                                    GM_ST(uint8_t, ((uint8_t *)&t661 + 4), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 8), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 12), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 16), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 20), t658);
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 24), t660);
                                    GM_ST(int64_t, ((uint8_t *)&t661 + 32), ((int64_t)0LL));
                                    GM_ST(gm_tv02ib90236ti, (((uint8_t *)t649) + (uintptr_t)t651 * 40), t661);
                                    void * t662 = F.l0;
                                    void * t663 = (void *)(((uint8_t *)t662) + 48);
                                    gm_b16_8 t664 = gm_l54;
                                    gm_b16_8 t665 = GM_LD(gm_b16_8, ((uint8_t *)&t664));
                                    gm_b0_1 t666 = gm_f_extend_7hs67uj_s8bq5vr((void *)NULL, cx, NULL, t663, t665);
                                    if (gm_unw.kind) {
                                        goto gm_ll583;
                                    }
                                }
                            }
                            goto gm_lb68;
                        }
gm_lb69:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 302, 5);
                    }
gm_lb68:;
                }
gm_lb67:;
                uint64_t t667 = gm_l52;
                uint64_t t668 = (uint64_t)((uint64_t)t667 + (uint64_t)((uint64_t)1ULL));
                gm_l52 = t668;
            }
        }
        goto gm_ls669;
gm_ll583:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb65; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb67; }
        }
        goto gm_lad;
gm_ls669:;
gm_lb65:;
    }
    {
        uint32_t t670 = gm_l15;
        uint8_t t671 = (!(t670 == ((uint32_t)4294967295ULL)));
        if (t671) {
            void * t672 = gm_l48;
            uint32_t t673 = gm_l15;
            gm_b0_1 t674 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t672, t673);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t675 = gm_l48;
        gm_b16_8 t676 = gm_l8;
        gm_b16_8 t677 = GM_LD(gm_b16_8, ((uint8_t *)&t676));
        gm_b0_1 t678 = gm_f_extend_7hs67uj_s8bq5vr((void *)NULL, cx, NULL, t675, t677);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t679 = F.l0;
        void * t680 = GM_LD(void *, (((uint8_t *)t679) + 88));
        uint64_t t681 = GM_LD(uint64_t, ((((uint8_t *)t679) + 88) + 8));
        uint32_t t682 = F.l1;
        if ((uintptr_t)t682 >= (uintptr_t)(t681)) gm_trap_index((uintptr_t)t682, t681, gm_srcbg7brok07hu6, 317, 13);
        void * t683 = (void *)(((uint8_t *)t680) + (uintptr_t)t682 * 88);
        gm_l56 = t683;
        void * t684 = gm_l56;
        uint64_t t685 = gm_l2;
        gm_f_truncate_eoppkeo(t684, t685);
        void * t686 = GM_LD(void *, ((uint8_t *)&gm_l16));
        uint64_t t687 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
        void * t688 = gm_l3;
        void * t689 = GM_LD(void *, (((uint8_t *)t688) + 128));
        uint64_t t690 = GM_LD(uint64_t, ((((uint8_t *)t688) + 128) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t690)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t690, gm_srcbg7brok07hu6, 319, 21);
        uint32_t t691 = GM_LD(uint32_t, (((uint8_t *)t689) + (uintptr_t)((uint64_t)0ULL) * 4));
        if ((uintptr_t)t691 >= (uintptr_t)(t687)) gm_trap_index((uintptr_t)t691, t687, gm_srcbg7brok07hu6, 319, 14);
        uint32_t t692 = GM_LD(uint32_t, (((uint8_t *)t686) + (uintptr_t)t691 * 4));
        gm_l57 = t692;
        void * t693 = F.l0;
        void * t694 = GM_LD(void *, (((uint8_t *)t693) + 88));
        uint64_t t695 = GM_LD(uint64_t, ((((uint8_t *)t693) + 88) + 8));
        uint32_t t696 = gm_l57;
        if ((uintptr_t)t696 >= (uintptr_t)(t695)) gm_trap_index((uintptr_t)t696, t695, gm_srcbg7brok07hu6, 320, 5);
        void * t697 = (void *)((((uint8_t *)t694) + (uintptr_t)t696 * 88) + 40);
        uint32_t t698 = F.l1;
        gm_b0_1 t699 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t697, t698);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t700 = gm_l56;
        void * t701 = F.l0;
        gm_t9qkh0rsooc8d t702 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t703 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t704 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t705 = gm_l57;
        gm_t9qkh0rsooc8d t706;
        GM_ST(uint8_t, ((uint8_t *)&t706 + 0), ((uint8_t)72ULL));
        gm_tv02ib90236ti t707;
        GM_ST(uint8_t, (uint8_t *)&t707 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t707 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t707 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 0), t706);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 1), t702);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 2), t703);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 3), t704);
        GM_ST(uint8_t, ((uint8_t *)&t707 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t707 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t707 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t707 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t707 + 20), t705);
        GM_ST(uint32_t, ((uint8_t *)&t707 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t707 + 32), ((int64_t)0LL));
        uint32_t t708 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t701, &t707);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t709 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t700, t708);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t710 = gm_l3;
        gm_b16_8 t711 = GM_LD(gm_b16_8, (((uint8_t *)t710) + 128));
        gm_l58 = t711;
        gm_l59 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t713 = gm_l59;
                uint64_t t714 = GM_LD(uint64_t, (((uint8_t *)&gm_l58) + 8));
                uint8_t t715 = (t713 < t714);
                if (!t715) {
                    goto gm_lb70;
                }
                {
                    void * t716 = GM_LD(void *, ((uint8_t *)&gm_l58));
                    uint64_t t717 = GM_LD(uint64_t, (((uint8_t *)&gm_l58) + 8));
                    uint64_t t718 = gm_l59;
                    {
                        {
                            uint32_t t719 = GM_LD(uint32_t, (((uint8_t *)t716) + (uintptr_t)t718 * 4));
                            gm_l60 = t719;
                            void * t720 = F.l0;
                            void * t721 = (void *)(((uint8_t *)t720) + 128);
                            void * t722 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t723 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint32_t t724 = gm_l60;
                            if ((uintptr_t)t724 >= (uintptr_t)(t723)) gm_trap_index((uintptr_t)t724, t723, gm_srcbg7brok07hu6, 322, 37);
                            uint32_t t725 = GM_LD(uint32_t, (((uint8_t *)t722) + (uintptr_t)t724 * 4));
                            gm_b0_1 t726 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t721, t725);
                            if (gm_unw.kind) {
                                goto gm_ll712;
                            }
                            goto gm_lb73;
                        }
gm_lb74:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 322, 5);
                    }
gm_lb73:;
                }
gm_lb72:;
                uint64_t t727 = gm_l59;
                uint64_t t728 = (uint64_t)((uint64_t)t727 + (uint64_t)((uint64_t)1ULL));
                gm_l59 = t728;
            }
        }
        goto gm_ls729;
gm_ll712:;
        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb70; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb72; }
        }
        goto gm_lad;
gm_ls729:;
gm_lb70:;
    }
    {
        void * t730 = F.l0;
        void * t731 = (void *)(((uint8_t *)t730) + 128);
        uint32_t t732 = F.l10;
        gm_b0_1 t733 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t731, t732);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t734 = F.l10;
        F.ret = t734;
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
__attribute__((aligned(4))) uint32_t gm_f_splice_cchu90a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3) {
    struct gm_fr_splice_cchu90a F;
    uint64_t gm_l2; /* at */
    void * gm_l3; /* c */
    uint32_t gm_l4; /* v */
    uint8_t gm_l7; /* cold */
    gm_b16_8 gm_l8; /* rest */
    uint32_t gm_l9; /* second */
    uint32_t gm_l11; /* line */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint32_t gm_l14; /* w */
    uint32_t gm_l15; /* again */
    gm_b16_8 gm_l16; /* blocks */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* x */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint32_t gm_l23; /* w */
    void * gm_l24; /* i */
    uint32_t gm_l25; /* slots */
    uint32_t gm_l26; /* sites */
    gm_closure gm_l27; /* value */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint32_t gm_l32; /* x */
    void * gm_l33; /* to */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint32_t gm_l36; /* y */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint32_t gm_l39; /* w */
    void * gm_l40; /* i */
    void * gm_l41; /* j */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* a */
    gm_b16_8 gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    uint32_t gm_l47; /* t */
    void * gm_l48; /* out */
    gm_b16_8 gm_l51; /* <tmp> */
    uint64_t gm_l52; /* <tmp> */
    uint32_t gm_l53; /* w */
    gm_b16_8 gm_l54; /* vals */
    gm_t9qkh0rsooc8d gm_l55; /* ty */
    void * gm_l56; /* ins */
    uint32_t gm_l57; /* entry */
    gm_b16_8 gm_l58; /* <tmp> */
    uint64_t gm_l59; /* <tmp> */
    uint32_t gm_l60; /* x */
    GM_STACK_CHECK(&F, 4804u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l61;
    uint32_t gm_l62;
    uint32_t gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    gm_t9qkh0rsooc8d gm_l67;
    {
        void * t76 = F.l0;
        void * t77 = GM_LD(void *, (((uint8_t *)t76) + 88));
        uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t76) + 88) + 8));
        uint32_t t79 = F.l1;
        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcbg7brok07hu6, 226, 10);
        void * t80 = GM_LD(void *, (((uint8_t *)t77) + (uintptr_t)t79 * 88));
        uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)t77) + (uintptr_t)t79 * 88) + 8));
        uint64_t t82 = gm_l2;
        if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srcbg7brok07hu6, 226, 10);
        uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)t80) + (uintptr_t)t82 * 4));
        gm_l4 = t83;
        void * t84 = F.l0;
        void * t85 = GM_LD(void *, (((uint8_t *)t84) + 8));
        uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t84) + 8) + 8));
        uint32_t t87 = gm_l4;
        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcbg7brok07hu6, 227, 13);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t85) + (uintptr_t)t87 * 40), 40);
        void * t88 = F.l0;
        void * t89 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t90 = gm_f_args_of_c1jph0l(t88, t89);
        gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
        gm_f_copied_rmmradr_sso7d0d((void *)&F.l6, (void *)NULL, cx, NULL, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t92 = F.l0;
        void * t93 = GM_LD(void *, (((uint8_t *)t92) + 88));
        uint64_t t94 = GM_LD(uint64_t, ((((uint8_t *)t92) + 88) + 8));
        uint32_t t95 = F.l1;
        if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_srcbg7brok07hu6, 229, 13);
        uint8_t t96 = GM_LD(uint8_t, ((((uint8_t *)t93) + (uintptr_t)t95 * 88) + 80));
        gm_l7 = t96;
        void * t97 = F.l0;
        void * t98 = GM_LD(void *, (((uint8_t *)t97) + 88));
        uint64_t t99 = GM_LD(uint64_t, ((((uint8_t *)t97) + 88) + 8));
        uint32_t t100 = F.l1;
        if ((uintptr_t)t100 >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)t100, t99, gm_srcbg7brok07hu6, 230, 13);
        void * t101 = GM_LD(void *, (((uint8_t *)t98) + (uintptr_t)t100 * 88));
        uint64_t t102 = GM_LD(uint64_t, ((((uint8_t *)t98) + (uintptr_t)t100 * 88) + 8));
        uint64_t t103 = gm_l2;
        uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
        if (o105) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 230, 29);
        uint64_t t106 = r104;
        uint64_t t107 = (uintptr_t)t106;
        uint64_t t108 = (uintptr_t)t102;
        if (t107 > t108 || t108 > (uintptr_t)t102) gm_trap_slice(t107, t108, t102, gm_srcbg7brok07hu6, 230, 13);
        uint64_t t109 = ((uintptr_t)t102) - (uintptr_t)t106;
        gm_b16_8 t110;
        GM_ST(void *, (uint8_t *)&t110, (void *)(((uint8_t *)t101 + (uintptr_t)t106 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(t109));
        gm_l8 = t110;
        gm_l9 = ((uint32_t)4294967295ULL);
        {
            {
                uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t112 = (t111 > ((uint64_t)0ULL));
                if (!t112) {
                    goto gm_lb2;
                }
                void * t113 = F.l0;
                void * t114 = GM_LD(void *, (((uint8_t *)t113) + 8));
                uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t113) + 8) + 8));
                void * t116 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)t116) + (uintptr_t)((uint64_t)0ULL) * 4));
                if ((uintptr_t)t118 >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)t118, t115, gm_srcbg7brok07hu6, 232, 25);
                gm_t9qkh0rsooc8d t119 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t114) + (uintptr_t)t118 * 40));
                uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&t119) + 0));
                uint8_t t121 = (uint8_t)((t120 == ((uint8_t)66ULL)));
                if (!t121) {
                    goto gm_lb2;
                }
                void * t122 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint32_t t124 = GM_LD(uint32_t, (((uint8_t *)t122) + (uintptr_t)((uint64_t)0ULL) * 4));
                gm_t9qkh0rsooc8d t125;
                GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)66ULL));
                gm_l9 = t124;
                void * t126 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t128 = (uintptr_t)((uint64_t)1ULL);
                uint64_t t129 = (uintptr_t)t127;
                if (t128 > t129 || t129 > (uintptr_t)t127) gm_trap_slice(t128, t129, t127, gm_srcbg7brok07hu6, 234, 16);
                uint64_t t130 = ((uintptr_t)t127) - (uintptr_t)((uint64_t)1ULL);
                gm_b16_8 t131;
                GM_ST(void *, (uint8_t *)&t131, (void *)(((uint8_t *)t126 + (uintptr_t)((uint64_t)1ULL) * 4)));
                GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(t130));
                gm_l8 = t131;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        void * t132 = F.l0;
        uint32_t t133 = gm_f_new_block_9e7d5je_sso7d0d((void *)NULL, cx, NULL, t132);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t133;
        void * t134 = F.l0;
        void * t135 = GM_LD(void *, (((uint8_t *)t134) + 88));
        uint64_t t136 = GM_LD(uint64_t, ((((uint8_t *)t134) + 88) + 8));
        uint32_t t137 = F.l10;
        if ((uintptr_t)t137 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t137, t136, gm_srcbg7brok07hu6, 237, 5);
        uint8_t t138 = gm_l7;
        GM_ST(uint8_t, ((((uint8_t *)t135) + (uintptr_t)t137 * 88) + 80), t138);
        gm_l11 = ((uint32_t)4294967295ULL);
        void * t139 = F.l0;
        void * t140 = GM_LD(void *, (((uint8_t *)t139) + 88));
        uint64_t t141 = GM_LD(uint64_t, ((((uint8_t *)t139) + 88) + 8));
        uint32_t t142 = F.l1;
        if ((uintptr_t)t142 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t142, t141, gm_srcbg7brok07hu6, 240, 14);
        void * t143 = GM_LD(void *, (((uint8_t *)t140) + (uintptr_t)t142 * 88));
        uint64_t t144 = GM_LD(uint64_t, ((((uint8_t *)t140) + (uintptr_t)t142 * 88) + 8));
        uint64_t t145 = gm_l2;
        uint64_t t146 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t147 = (uintptr_t)t145;
        if (t146 > t147 || t147 > (uintptr_t)t144) gm_trap_slice(t146, t147, t144, gm_srcbg7brok07hu6, 240, 14);
        uint64_t t148 = ((uintptr_t)t145) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t149;
        GM_ST(void *, (uint8_t *)&t149, (void *)(((uint8_t *)t143 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(t148));
        gm_l12 = t149;
        gm_l13 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t151 = gm_l13;
                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t153 = (t151 < t152);
                if (!t153) {
                    goto gm_lb3;
                }
                {
                    void * t154 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t156 = gm_l13;
                    {
                        {
                            uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)t154) + (uintptr_t)t156 * 4));
                            gm_l14 = t157;
                            void * t158 = F.l0;
                            void * t159 = GM_LD(void *, (((uint8_t *)t158) + 8));
                            uint64_t t160 = GM_LD(uint64_t, ((((uint8_t *)t158) + 8) + 8));
                            uint32_t t161 = gm_l14;
                            if ((uintptr_t)t161 >= (uintptr_t)(t160)) gm_trap_index((uintptr_t)t161, t160, gm_srcbg7brok07hu6, 240, 41);
                            gm_t9qkh0rsooc8d t162 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t159) + (uintptr_t)t161 * 40));
                            uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&t162) + 0));
                            uint8_t t164 = (uint8_t)((t163 == ((uint8_t)71ULL)));
                            gm_t9qkh0rsooc8d t165;
                            GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)71ULL));
                            if (t164) {
                                uint32_t t166 = gm_l14;
                                gm_l11 = t166;
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 240, 5);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t167 = gm_l13;
                uint64_t t168 = (uint64_t)((uint64_t)t167 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t168;
            }
        }
gm_lb3:;
        uint32_t t169 = gm_l11;
        uint8_t t170 = ((t169 == ((uint32_t)4294967295ULL)));
        if (t170) {
            gm_l15 = ((uint32_t)4294967295ULL);
        } else {
            void * t171 = F.l0;
            void * t172 = F.l0;
            void * t173 = GM_LD(void *, (((uint8_t *)t172) + 8));
            uint64_t t174 = GM_LD(uint64_t, ((((uint8_t *)t172) + 8) + 8));
            uint32_t t175 = gm_l11;
            if ((uintptr_t)t175 >= (uintptr_t)(t174)) gm_trap_index((uintptr_t)t175, t174, gm_srcbg7brok07hu6, 241, 53);
            uint32_t t176 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t171, &(*(gm_tv02ib90236ti *)(((uint8_t *)t173) + (uintptr_t)t175 * 40)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t176;
        }
    }
    {
        void * t177 = F.l0;
        void * t178 = F.l0;
        void * t179 = GM_LD(void *, (((uint8_t *)t178) + 8));
        uint64_t t180 = GM_LD(uint64_t, ((((uint8_t *)t178) + 8) + 8));
        void * t181 = GM_LD(void *, ((uint8_t *)&gm_l8));
        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        uint64_t x186 = t183;
        uint64_t r184 = (uint64_t)(x186 - ((uint64_t)1ULL)); bool o185 = r184 > x186;
        if (o185) gm_trap("integer overflow in `-`", gm_srcbg7brok07hu6, 242, 36);
        uint64_t t187 = r184;
        if ((uintptr_t)t187 >= (uintptr_t)(t182)) gm_trap_index((uintptr_t)t187, t182, gm_srcbg7brok07hu6, 242, 31);
        uint32_t t188 = GM_LD(uint32_t, (((uint8_t *)t181) + (uintptr_t)t187 * 4));
        if ((uintptr_t)t188 >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)t188, t180, gm_srcbg7brok07hu6, 242, 25);
        void * t189 = (void *)(((uint8_t *)t179) + (uintptr_t)t188 * 40);
        gm_closure t190 = ((gm_closure){(void *)gm_f_fn_go5rg8b, (void *)&F.h, cx});
        gm_f_for_each_target_ceojvht(t177, t189, t190);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t191 = gm_l3;
        uint64_t t192 = GM_LD(uint64_t, ((((uint8_t *)t191) + 88) + 8));
        gm_b16_8 t193 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t192, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjgls74n7fk)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t193;
        void * t194 = gm_l3;
        uint64_t t195 = GM_LD(uint64_t, ((((uint8_t *)t194) + 8) + 8));
        gm_b16_8 t196 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t195, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k6jf5h67kj8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t196;
        void * t197 = gm_l3;
        gm_b16_8 t198 = GM_LD(gm_b16_8, (((uint8_t *)t197) + 128));
        gm_l18 = t198;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t200 = gm_l19;
                uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint8_t t202 = (t200 < t201);
                if (!t202) {
                    goto gm_lb8;
                }
                {
                    void * t203 = GM_LD(void *, ((uint8_t *)&gm_l18));
                    uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint64_t t205 = gm_l19;
                    {
                        {
                            uint32_t t206 = GM_LD(uint32_t, (((uint8_t *)t203) + (uintptr_t)t205 * 4));
                            gm_l20 = t206;
                            void * t207 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint32_t t209 = gm_l20;
                            if ((uintptr_t)t209 >= (uintptr_t)(t208)) gm_trap_index((uintptr_t)t209, t208, gm_srcbg7brok07hu6, 247, 9);
                            void * t210 = F.l0;
                            uint32_t t211 = gm_f_new_block_9e7d5je_sso7d0d((void *)NULL, cx, NULL, t210);
                            if (gm_unw.kind) {
                                goto gm_ll199;
                            }
                            GM_ST(uint32_t, (((uint8_t *)t207) + (uintptr_t)t209 * 4), t211);
                            void * t212 = F.l0;
                            void * t213 = GM_LD(void *, (((uint8_t *)t212) + 88));
                            uint64_t t214 = GM_LD(uint64_t, ((((uint8_t *)t212) + 88) + 8));
                            void * t215 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint32_t t217 = gm_l20;
                            if ((uintptr_t)t217 >= (uintptr_t)(t216)) gm_trap_index((uintptr_t)t217, t216, gm_srcbg7brok07hu6, 248, 18);
                            uint32_t t218 = GM_LD(uint32_t, (((uint8_t *)t215) + (uintptr_t)t217 * 4));
                            if ((uintptr_t)t218 >= (uintptr_t)(t214)) gm_trap_index((uintptr_t)t218, t214, gm_srcbg7brok07hu6, 248, 9);
                            uint8_t t219 = gm_l7;
                            if (t219) {
                                gm_l61 = ((uint8_t)1);
                            } else {
                                void * t220 = gm_l3;
                                void * t221 = GM_LD(void *, (((uint8_t *)t220) + 88));
                                uint64_t t222 = GM_LD(uint64_t, ((((uint8_t *)t220) + 88) + 8));
                                uint32_t t223 = gm_l20;
                                if ((uintptr_t)t223 >= (uintptr_t)(t222)) gm_trap_index((uintptr_t)t223, t222, gm_srcbg7brok07hu6, 248, 44);
                                uint8_t t224 = GM_LD(uint8_t, ((((uint8_t *)t221) + (uintptr_t)t223 * 88) + 80));
                                gm_l61 = t224;
                            }
                            uint8_t t225 = gm_l61;
                            GM_ST(uint8_t, ((((uint8_t *)t213) + (uintptr_t)t218 * 88) + 80), t225);
                            void * t226 = F.l0;
                            void * t227 = GM_LD(void *, (((uint8_t *)t226) + 88));
                            uint64_t t228 = GM_LD(uint64_t, ((((uint8_t *)t226) + 88) + 8));
                            void * t229 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint32_t t231 = gm_l20;
                            if ((uintptr_t)t231 >= (uintptr_t)(t230)) gm_trap_index((uintptr_t)t231, t230, gm_srcbg7brok07hu6, 249, 18);
                            uint32_t t232 = GM_LD(uint32_t, (((uint8_t *)t229) + (uintptr_t)t231 * 4));
                            if ((uintptr_t)t232 >= (uintptr_t)(t228)) gm_trap_index((uintptr_t)t232, t228, gm_srcbg7brok07hu6, 249, 9);
                            void * t233 = gm_l3;
                            void * t234 = GM_LD(void *, (((uint8_t *)t233) + 88));
                            uint64_t t235 = GM_LD(uint64_t, ((((uint8_t *)t233) + 88) + 8));
                            uint32_t t236 = gm_l20;
                            if ((uintptr_t)t236 >= (uintptr_t)(t235)) gm_trap_index((uintptr_t)t236, t235, gm_srcbg7brok07hu6, 249, 36);
                            uint8_t t237 = GM_LD(uint8_t, ((((uint8_t *)t234) + (uintptr_t)t236 * 88) + 81));
                            GM_ST(uint8_t, ((((uint8_t *)t227) + (uintptr_t)t232 * 88) + 81), t237);
                            void * t238 = gm_l3;
                            void * t239 = GM_LD(void *, (((uint8_t *)t238) + 88));
                            uint64_t t240 = GM_LD(uint64_t, ((((uint8_t *)t238) + 88) + 8));
                            uint32_t t241 = gm_l20;
                            if ((uintptr_t)t241 >= (uintptr_t)(t240)) gm_trap_index((uintptr_t)t241, t240, gm_srcbg7brok07hu6, 250, 18);
                            gm_b16_8 t242 = GM_LD(gm_b16_8, (((uint8_t *)t239) + (uintptr_t)t241 * 88));
                            gm_l21 = t242;
                            gm_l22 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t244 = gm_l22;
                                    uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                    uint8_t t246 = (t244 < t245);
                                    if (!t246) {
                                        goto gm_lb13;
                                    }
                                    {
                                        void * t247 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                        uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                        uint64_t t249 = gm_l22;
                                        {
                                            {
                                                uint32_t t250 = GM_LD(uint32_t, (((uint8_t *)t247) + (uintptr_t)t249 * 4));
                                                gm_l23 = t250;
                                                void * t251 = gm_l3;
                                                void * t252 = GM_LD(void *, (((uint8_t *)t251) + 8));
                                                uint64_t t253 = GM_LD(uint64_t, ((((uint8_t *)t251) + 8) + 8));
                                                uint32_t t254 = gm_l23;
                                                if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srcbg7brok07hu6, 251, 19);
                                                void * t255 = (void *)(((uint8_t *)t252) + (uintptr_t)t254 * 40);
                                                gm_l24 = t255;
                                                void * t256 = GM_LD(void *, ((uint8_t *)&F.l17));
                                                uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                                uint32_t t258 = gm_l23;
                                                if ((uintptr_t)t258 >= (uintptr_t)(t257)) gm_trap_index((uintptr_t)t258, t257, gm_srcbg7brok07hu6, 252, 13);
                                                void * t259 = gm_l24;
                                                gm_t9qkh0rsooc8d t260 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t259));
                                                uint8_t t261 = GM_LD(uint8_t, (((uint8_t *)&t260) + 0));
                                                uint8_t t262 = (uint8_t)((t261 == ((uint8_t)6ULL)));
                                                gm_t9qkh0rsooc8d t263;
                                                GM_ST(uint8_t, ((uint8_t *)&t263 + 0), ((uint8_t)6ULL));
                                                if (t262) {
                                                    void * t264 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                    uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                    void * t266 = gm_l24;
                                                    uint32_t t267 = GM_LD(uint32_t, (((uint8_t *)t266) + 20));
                                                    if ((uintptr_t)t267 >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)t267, t265, gm_srcbg7brok07hu6, 252, 46);
                                                    uint32_t t268 = GM_LD(uint32_t, (((uint8_t *)t264) + (uintptr_t)t267 * 4));
                                                    uint32_t t269 = (uint32_t)~((uint32_t)3758096384ULL);
                                                    uint32_t t270 = (uint32_t)(t268 & t269);
                                                    gm_l62 = t270;
                                                } else {
                                                    void * t271 = F.l0;
                                                    void * t272 = gm_l24;
                                                    uint32_t t273 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t271, &(*(gm_tv02ib90236ti *)((uint8_t *)t272)));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll243;
                                                    }
                                                    gm_l62 = t273;
                                                }
                                                uint32_t t274 = gm_l62;
                                                GM_ST(uint32_t, (((uint8_t *)t256) + (uintptr_t)t258 * 4), t274);
                                                goto gm_lb16;
                                            }
gm_lb17:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 250, 9);
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    uint64_t t275 = gm_l22;
                                    uint64_t t276 = (uint64_t)((uint64_t)t275 + (uint64_t)((uint64_t)1ULL));
                                    gm_l22 = t276;
                                }
                            }
                            goto gm_ls277;
gm_ll243:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb15; }
                            }
                            goto gm_ll199;
gm_ls277:;
gm_lb13:;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 246, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t278 = gm_l19;
                uint64_t t279 = (uint64_t)((uint64_t)t278 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t279;
            }
        }
        goto gm_ls280;
gm_ll199:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb10; }
        }
        goto gm_lad;
gm_ls280:;
gm_lb8:;
    }
    {
        void * t281 = F.l0;
        uint64_t t282 = GM_LD(uint64_t, ((((uint8_t *)t281) + 168) + 8));
        if (!((uint64_t)(t282) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 255, 14);
        uint32_t t283 = (uint32_t)t282;
        gm_l25 = t283;
        void * t284 = F.l0;
        void * t285 = (void *)(((uint8_t *)t284) + 168);
        void * t286 = gm_l3;
        gm_b16_8 t287 = GM_LD(gm_b16_8, (((uint8_t *)t286) + 168));
        gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&t287));
        gm_b0_1 t289 = gm_f_extend_24cu14q_sso7d0d((void *)NULL, cx, NULL, t285, t288);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t290 = F.l0;
        uint64_t t291 = GM_LD(uint64_t, ((((uint8_t *)t290) + 208) + 8));
        if (!((uint64_t)(t291) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 257, 14);
        uint32_t t292 = (uint32_t)t291;
        gm_l26 = t292;
        void * t293 = F.l0;
        void * t294 = (void *)(((uint8_t *)t293) + 208);
        void * t295 = gm_l3;
        gm_b16_8 t296 = GM_LD(gm_b16_8, (((uint8_t *)t295) + 208));
        gm_b16_8 t297 = GM_LD(gm_b16_8, ((uint8_t *)&t296));
        gm_b0_1 t298 = gm_f_extend_skll13c_sso7d0d((void *)NULL, cx, NULL, t294, t297);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t299 = ((gm_closure){(void *)gm_f_value_kc6r7sa, (void *)&F.h, cx});
        gm_l27 = t299;
        gm_trqfvmjtt4sij t300;
        gm_f_list_go2qg0b_sso7d0d((void *)&t300, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l28 = t300;
        gm_trqfvmjtt4sij t301;
        gm_f_list_go2qg0b_sso7d0d((void *)&t301, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l29 = t301;
        void * t302 = gm_l3;
        gm_b16_8 t303 = GM_LD(gm_b16_8, (((uint8_t *)t302) + 128));
        gm_l30 = t303;
        gm_l31 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t305 = gm_l31;
                    uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    uint8_t t307 = (t305 < t306);
                    if (!t307) {
                        goto gm_lb18;
                    }
                    {
                        {
                            void * t308 = GM_LD(void *, ((uint8_t *)&gm_l30));
                            uint64_t t309 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t t310 = gm_l31;
                            {
                                {
                                    {
                                        {
                                            uint32_t t311 = GM_LD(uint32_t, (((uint8_t *)t308) + (uintptr_t)t310 * 4));
                                            gm_l32 = t311;
                                            void * t312 = F.l0;
                                            void * t313 = GM_LD(void *, (((uint8_t *)t312) + 88));
                                            uint64_t t314 = GM_LD(uint64_t, ((((uint8_t *)t312) + 88) + 8));
                                            void * t315 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                            uint64_t t316 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                            uint32_t t317 = gm_l32;
                                            if ((uintptr_t)t317 >= (uintptr_t)(t316)) gm_trap_index((uintptr_t)t317, t316, gm_srcbg7brok07hu6, 263, 25);
                                            uint32_t t318 = GM_LD(uint32_t, (((uint8_t *)t315) + (uintptr_t)t317 * 4));
                                            if ((uintptr_t)t318 >= (uintptr_t)(t314)) gm_trap_index((uintptr_t)t318, t314, gm_srcbg7brok07hu6, 263, 16);
                                            void * t319 = (void *)(((uint8_t *)t313) + (uintptr_t)t318 * 88);
                                            gm_l33 = t319;
                                            void * t320 = gm_l3;
                                            void * t321 = GM_LD(void *, (((uint8_t *)t320) + 88));
                                            uint64_t t322 = GM_LD(uint64_t, ((((uint8_t *)t320) + 88) + 8));
                                            uint32_t t323 = gm_l32;
                                            if ((uintptr_t)t323 >= (uintptr_t)(t322)) gm_trap_index((uintptr_t)t323, t322, gm_srcbg7brok07hu6, 264, 18);
                                            gm_b16_8 t324 = GM_LD(gm_b16_8, ((((uint8_t *)t321) + (uintptr_t)t323 * 88) + 40));
                                            gm_l34 = t324;
                                            gm_l35 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t326 = gm_l35;
                                                    uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                    uint8_t t328 = (t326 < t327);
                                                    if (!t328) {
                                                        goto gm_lb23;
                                                    }
                                                    {
                                                        void * t329 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                                        uint64_t t330 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                        uint64_t t331 = gm_l35;
                                                        {
                                                            {
                                                                uint32_t t332 = GM_LD(uint32_t, (((uint8_t *)t329) + (uintptr_t)t331 * 4));
                                                                gm_l36 = t332;
                                                                void * t333 = gm_l33;
                                                                void * t334 = (void *)(((uint8_t *)t333) + 40);
                                                                void * t335 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                uint32_t t337 = gm_l36;
                                                                if ((uintptr_t)t337 >= (uintptr_t)(t336)) gm_trap_index((uintptr_t)t337, t336, gm_srcbg7brok07hu6, 264, 52);
                                                                uint32_t t338 = GM_LD(uint32_t, (((uint8_t *)t335) + (uintptr_t)t337 * 4));
                                                                gm_b0_1 t339 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t334, t338);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll325;
                                                                }
                                                                goto gm_lb26;
                                                            }
gm_lb27:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 264, 9);
                                                        }
gm_lb26:;
                                                    }
gm_lb25:;
                                                    uint64_t t340 = gm_l35;
                                                    uint64_t t341 = (uint64_t)((uint64_t)t340 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l35 = t341;
                                                }
                                            }
                                            goto gm_ls342;
gm_ll325:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb25; }
                                            }
                                            goto gm_ll304;
gm_ls342:;
gm_lb23:;
                                            void * t343 = gm_l3;
                                            void * t344 = GM_LD(void *, (((uint8_t *)t343) + 88));
                                            uint64_t t345 = GM_LD(uint64_t, ((((uint8_t *)t343) + 88) + 8));
                                            uint32_t t346 = gm_l32;
                                            if ((uintptr_t)t346 >= (uintptr_t)(t345)) gm_trap_index((uintptr_t)t346, t345, gm_srcbg7brok07hu6, 265, 18);
                                            gm_b16_8 t347 = GM_LD(gm_b16_8, (((uint8_t *)t344) + (uintptr_t)t346 * 88));
                                            gm_l37 = t347;
                                            gm_l38 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    {
                                                        uint64_t t349 = gm_l38;
                                                        uint64_t t350 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                        uint8_t t351 = (t349 < t350);
                                                        if (!t351) {
                                                            goto gm_lb28;
                                                        }
                                                        {
                                                            {
                                                                void * t352 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                                uint64_t t353 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                                uint64_t t354 = gm_l38;
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint32_t t355 = GM_LD(uint32_t, (((uint8_t *)t352) + (uintptr_t)t354 * 4));
                                                                                gm_l39 = t355;
                                                                                void * t356 = gm_l3;
                                                                                void * t357 = GM_LD(void *, (((uint8_t *)t356) + 8));
                                                                                uint64_t t358 = GM_LD(uint64_t, ((((uint8_t *)t356) + 8) + 8));
                                                                                uint32_t t359 = gm_l39;
                                                                                if ((uintptr_t)t359 >= (uintptr_t)(t358)) gm_trap_index((uintptr_t)t359, t358, gm_srcbg7brok07hu6, 266, 19);
                                                                                void * t360 = (void *)(((uint8_t *)t357) + (uintptr_t)t359 * 40);
                                                                                gm_l40 = t360;
                                                                                void * t361 = gm_l40;
                                                                                gm_t9qkh0rsooc8d t362 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t361));
                                                                                uint8_t t363 = GM_LD(uint8_t, (((uint8_t *)&t362) + 0));
                                                                                uint8_t t364 = (uint8_t)((t363 == ((uint8_t)6ULL)));
                                                                                gm_t9qkh0rsooc8d t365;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t365 + 0), ((uint8_t)6ULL));
                                                                                if (t364) {
                                                                                    goto gm_lb30;
                                                                                }
                                                                                void * t366 = gm_l33;
                                                                                void * t367 = (void *)((uint8_t *)t366);
                                                                                void * t368 = GM_LD(void *, ((uint8_t *)&F.l17));
                                                                                uint64_t t369 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                                                                uint32_t t370 = gm_l39;
                                                                                if ((uintptr_t)t370 >= (uintptr_t)(t369)) gm_trap_index((uintptr_t)t370, t369, gm_srcbg7brok07hu6, 268, 25);
                                                                                uint32_t t371 = GM_LD(uint32_t, (((uint8_t *)t368) + (uintptr_t)t370 * 4));
                                                                                gm_b0_1 t372 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t367, t371);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll348;
                                                                                }
                                                                                void * t373 = F.l0;
                                                                                void * t374 = GM_LD(void *, (((uint8_t *)t373) + 8));
                                                                                uint64_t t375 = GM_LD(uint64_t, ((((uint8_t *)t373) + 8) + 8));
                                                                                void * t376 = GM_LD(void *, ((uint8_t *)&F.l17));
                                                                                uint64_t t377 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                                                                uint32_t t378 = gm_l39;
                                                                                if ((uintptr_t)t378 >= (uintptr_t)(t377)) gm_trap_index((uintptr_t)t378, t377, gm_srcbg7brok07hu6, 269, 25);
                                                                                uint32_t t379 = GM_LD(uint32_t, (((uint8_t *)t376) + (uintptr_t)t378 * 4));
                                                                                if ((uintptr_t)t379 >= (uintptr_t)(t375)) gm_trap_index((uintptr_t)t379, t375, gm_srcbg7brok07hu6, 269, 19);
                                                                                void * t380 = (void *)(((uint8_t *)t374) + (uintptr_t)t379 * 40);
                                                                                gm_l41 = t380;
                                                                                void * t381 = gm_l41;
                                                                                gm_closure t382 = gm_l27;
                                                                                void * t383 = gm_l40;
                                                                                uint32_t t384 = GM_LD(uint32_t, (((uint8_t *)t383) + 8));
                                                                                gm_closure t385 = t382;
                                                                                gm_node *ccx386 = t385.cx;
                                                                                void * t387 = t385.code;
                                                                                uint32_t t388;
                                                                                if (GM_PTR_TAGGED(t387)) {
                                                                                    t388 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t387))(t384);
                                                                                } else {
                                                                                    t388 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t387)(t385.env, ccx386, NULL, t384);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll348;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t381) + 8), t388);
                                                                                void * t389 = gm_l41;
                                                                                gm_closure t390 = gm_l27;
                                                                                void * t391 = gm_l40;
                                                                                uint32_t t392 = GM_LD(uint32_t, (((uint8_t *)t391) + 12));
                                                                                gm_closure t393 = t390;
                                                                                gm_node *ccx394 = t393.cx;
                                                                                void * t395 = t393.code;
                                                                                uint32_t t396;
                                                                                if (GM_PTR_TAGGED(t395)) {
                                                                                    t396 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t395))(t392);
                                                                                } else {
                                                                                    t396 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t395)(t393.env, ccx394, NULL, t392);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll348;
                                                                                }
                                                                                GM_ST(uint32_t, (((uint8_t *)t389) + 12), t396);
                                                                                void * t397 = gm_l40;
                                                                                gm_t9qkh0rsooc8d t398 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t397));
                                                                                uint8_t t399 = GM_LD(uint8_t, (((uint8_t *)&t398) + 0));
                                                                                uint8_t t400 = (uint8_t)(!(t399 == ((uint8_t)77ULL)));
                                                                                gm_t9qkh0rsooc8d t401;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t401 + 0), ((uint8_t)77ULL));
                                                                                if (t400) {
                                                                                    void * t402 = gm_l41;
                                                                                    gm_closure t403 = gm_l27;
                                                                                    void * t404 = gm_l40;
                                                                                    uint32_t t405 = GM_LD(uint32_t, (((uint8_t *)t404) + 16));
                                                                                    gm_closure t406 = t403;
                                                                                    gm_node *ccx407 = t406.cx;
                                                                                    void * t408 = t406.code;
                                                                                    uint32_t t409;
                                                                                    if (GM_PTR_TAGGED(t408)) {
                                                                                        t409 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t408))(t405);
                                                                                    } else {
                                                                                        t409 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t408)(t406.env, ccx407, NULL, t405);
                                                                                    }
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_ll348;
                                                                                    }
                                                                                    GM_ST(uint32_t, (((uint8_t *)t402) + 16), t409);
                                                                                }
                                                                                void * t410 = gm_l40;
                                                                                {
                                                                                    {
                                                                                        uint8_t t411 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                        uint8_t t412 = (uint8_t)(t411 == ((uint8_t)3ULL));
                                                                                        if (!t412) {
                                                                                            goto gm_lb34;
                                                                                        }
                                                                                        void * t413 = gm_l41;
                                                                                        void * t414 = gm_l41;
                                                                                        uint32_t t415 = GM_LD(uint32_t, (((uint8_t *)t414) + 20));
                                                                                        uint32_t t416 = gm_l25;
                                                                                        uint32_t r417; bool o418 = __builtin_add_overflow(t415, t416, &r417);
                                                                                        if (o418) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 274, 28);
                                                                                        uint32_t t419 = r417;
                                                                                        GM_ST(uint32_t, (((uint8_t *)t413) + 20), t419);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb34:;
                                                                                    {
                                                                                        {
                                                                                            {
                                                                                                uint8_t t420 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t421 = (uint8_t)(t420 == ((uint8_t)39ULL));
                                                                                                if (!t421) {
                                                                                                    goto gm_lb37;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb37:;
                                                                                            {
                                                                                                uint8_t t422 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t423 = (uint8_t)(t422 == ((uint8_t)40ULL));
                                                                                                if (!t423) {
                                                                                                    goto gm_lb38;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb38:;
                                                                                            {
                                                                                                uint8_t t424 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t425 = (uint8_t)(t424 == ((uint8_t)41ULL));
                                                                                                if (!t425) {
                                                                                                    goto gm_lb39;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb39:;
                                                                                            {
                                                                                                uint8_t t426 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t427 = (uint8_t)(t426 == ((uint8_t)42ULL));
                                                                                                if (!t427) {
                                                                                                    goto gm_lb40;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb40:;
                                                                                            {
                                                                                                uint8_t t428 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t429 = (uint8_t)(t428 == ((uint8_t)79ULL));
                                                                                                if (!t429) {
                                                                                                    goto gm_lb41;
                                                                                                }
                                                                                                goto gm_lb36;
                                                                                            }
gm_lb41:;
                                                                                            goto gm_lb35;
                                                                                        }
gm_lb36:;
                                                                                        void * t430 = gm_l41;
                                                                                        void * t431 = gm_l41;
                                                                                        uint32_t t432 = GM_LD(uint32_t, (((uint8_t *)t431) + 20));
                                                                                        uint32_t t433 = gm_l26;
                                                                                        uint32_t r434; bool o435 = __builtin_add_overflow(t432, t433, &r434);
                                                                                        if (o435) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 275, 65);
                                                                                        uint32_t t436 = r434;
                                                                                        GM_ST(uint32_t, (((uint8_t *)t430) + 20), t436);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb35:;
                                                                                    {
                                                                                        {
                                                                                            {
                                                                                                uint8_t t437 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t438 = (uint8_t)(t437 == ((uint8_t)7ULL));
                                                                                                if (!t438) {
                                                                                                    goto gm_lb44;
                                                                                                }
                                                                                                goto gm_lb43;
                                                                                            }
gm_lb44:;
                                                                                            {
                                                                                                uint8_t t439 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t440 = (uint8_t)(t439 == ((uint8_t)65ULL));
                                                                                                if (!t440) {
                                                                                                    goto gm_lb45;
                                                                                                }
                                                                                                goto gm_lb43;
                                                                                            }
gm_lb45:;
                                                                                            goto gm_lb42;
                                                                                        }
gm_lb43:;
                                                                                        void * t441 = gm_l41;
                                                                                        void * t442 = F.l0;
                                                                                        uint64_t t443 = GM_LD(uint64_t, ((((uint8_t *)t442) + 48) + 8));
                                                                                        if (!((uint64_t)(t443) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 277, 27);
                                                                                        uint32_t t444 = (uint32_t)t443;
                                                                                        GM_ST(uint32_t, (((uint8_t *)t441) + 20), t444);
                                                                                        void * t445 = gm_l3;
                                                                                        void * t446 = gm_l40;
                                                                                        gm_b16_8 t447 = gm_f_args_of_c1jph0l(t445, t446);
                                                                                        gm_l42 = t447;
                                                                                        gm_l43 = ((uint64_t)0ULL);
                                                                                        {
                                                                                            for (;;) {
                                                                                                uint64_t t449 = gm_l43;
                                                                                                uint64_t t450 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                                                uint8_t t451 = (t449 < t450);
                                                                                                if (!t451) {
                                                                                                    goto gm_lb46;
                                                                                                }
                                                                                                {
                                                                                                    void * t452 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                                                                    uint64_t t453 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                                                    uint64_t t454 = gm_l43;
                                                                                                    {
                                                                                                        {
                                                                                                            uint32_t t455 = GM_LD(uint32_t, (((uint8_t *)t452) + (uintptr_t)t454 * 4));
                                                                                                            gm_l44 = t455;
                                                                                                            void * t456 = F.l0;
                                                                                                            void * t457 = (void *)(((uint8_t *)t456) + 48);
                                                                                                            uint32_t t458 = gm_l44;
                                                                                                            uint8_t t459 = ((t458 == ((uint32_t)4294967295ULL)));
                                                                                                            if (t459) {
                                                                                                                gm_l63 = ((uint32_t)4294967295ULL);
                                                                                                            } else {
                                                                                                                void * t460 = GM_LD(void *, ((uint8_t *)&F.l17));
                                                                                                                uint64_t t461 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                                                                                                uint32_t t462 = gm_l44;
                                                                                                                uint32_t t463 = (uint32_t)~((uint32_t)3758096384ULL);
                                                                                                                uint32_t t464 = (uint32_t)(t462 & t463);
                                                                                                                if ((uintptr_t)t464 >= (uintptr_t)(t461)) gm_trap_index((uintptr_t)t464, t461, gm_srcbg7brok07hu6, 278, 83);
                                                                                                                uint32_t t465 = GM_LD(uint32_t, (((uint8_t *)t460) + (uintptr_t)t464 * 4));
                                                                                                                uint32_t t466 = gm_l44;
                                                                                                                uint32_t t467 = (uint32_t)(t466 & ((uint32_t)3758096384ULL));
                                                                                                                uint32_t t468 = (uint32_t)(t465 | t467);
                                                                                                                gm_l63 = t468;
                                                                                                            }
                                                                                                            uint32_t t469 = gm_l63;
                                                                                                            gm_b0_1 t470 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t457, t469);
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll448;
                                                                                                            }
                                                                                                            goto gm_lb49;
                                                                                                        }
gm_lb50:;
                                                                                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 278, 21);
                                                                                                    }
gm_lb49:;
                                                                                                }
gm_lb48:;
                                                                                                uint64_t t471 = gm_l43;
                                                                                                uint64_t t472 = (uint64_t)((uint64_t)t471 + (uint64_t)((uint64_t)1ULL));
                                                                                                gm_l43 = t472;
                                                                                            }
                                                                                        }
                                                                                        goto gm_ls473;
gm_ll448:;
                                                                                        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                                                        if (gm_unw.kind == GM_BREAK) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb46; }
                                                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb48; }
                                                                                        }
                                                                                        goto gm_ll348;
gm_ls473:;
gm_lb46:;
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb42:;
                                                                                    {
                                                                                        uint8_t t474 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                        uint8_t t475 = (uint8_t)(t474 == ((uint8_t)77ULL));
                                                                                        if (!t475) {
                                                                                            goto gm_lb51;
                                                                                        }
                                                                                        void * t476 = gm_l41;
                                                                                        void * t477 = F.l0;
                                                                                        uint64_t t478 = GM_LD(uint64_t, ((((uint8_t *)t477) + 48) + 8));
                                                                                        if (!((uint64_t)(t478) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 281, 27);
                                                                                        uint32_t t479 = (uint32_t)t478;
                                                                                        GM_ST(uint32_t, (((uint8_t *)t476) + 20), t479);
                                                                                        void * t480 = gm_l3;
                                                                                        void * t481 = gm_l40;
                                                                                        gm_b16_8 t482 = gm_f_args_of_c1jph0l(t480, t481);
                                                                                        gm_l45 = t482;
                                                                                        gm_l46 = ((uint64_t)0ULL);
                                                                                        {
                                                                                            for (;;) {
                                                                                                uint64_t t484 = gm_l46;
                                                                                                uint64_t t485 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                                                                uint8_t t486 = (t484 < t485);
                                                                                                if (!t486) {
                                                                                                    goto gm_lb52;
                                                                                                }
                                                                                                {
                                                                                                    void * t487 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                                                                    uint64_t t488 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                                                                    uint64_t t489 = gm_l46;
                                                                                                    {
                                                                                                        {
                                                                                                            uint32_t t490 = GM_LD(uint32_t, (((uint8_t *)t487) + (uintptr_t)t489 * 4));
                                                                                                            gm_l47 = t490;
                                                                                                            void * t491 = F.l0;
                                                                                                            void * t492 = (void *)(((uint8_t *)t491) + 48);
                                                                                                            void * t493 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                                            uint64_t t494 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                                            uint32_t t495 = gm_l47;
                                                                                                            if ((uintptr_t)t495 >= (uintptr_t)(t494)) gm_trap_index((uintptr_t)t495, t494, gm_srcbg7brok07hu6, 282, 57);
                                                                                                            uint32_t t496 = GM_LD(uint32_t, (((uint8_t *)t493) + (uintptr_t)t495 * 4));
                                                                                                            gm_b0_1 t497 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t492, t496);
                                                                                                            if (gm_unw.kind) {
                                                                                                                goto gm_ll483;
                                                                                                            }
                                                                                                            goto gm_lb55;
                                                                                                        }
gm_lb56:;
                                                                                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 282, 21);
                                                                                                    }
gm_lb55:;
                                                                                                }
gm_lb54:;
                                                                                                uint64_t t498 = gm_l46;
                                                                                                uint64_t t499 = (uint64_t)((uint64_t)t498 + (uint64_t)((uint64_t)1ULL));
                                                                                                gm_l46 = t499;
                                                                                            }
                                                                                        }
                                                                                        goto gm_ls500;
gm_ll483:;
                                                                                        if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                                                        if (gm_unw.kind == GM_BREAK) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb52; }
                                                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                                                        gm_unw.kind = GM_NONE; goto gm_lb54; }
                                                                                        }
                                                                                        goto gm_ll348;
gm_ls500:;
gm_lb52:;
                                                                                        void * t501 = gm_l41;
                                                                                        void * t502 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t503 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        void * t504 = gm_l40;
                                                                                        uint32_t t505 = GM_LD(uint32_t, (((uint8_t *)t504) + 16));
                                                                                        if ((uintptr_t)t505 >= (uintptr_t)(t503)) gm_trap_index((uintptr_t)t505, t503, gm_srcbg7brok07hu6, 283, 27);
                                                                                        uint32_t t506 = GM_LD(uint32_t, (((uint8_t *)t502) + (uintptr_t)t505 * 4));
                                                                                        GM_ST(uint32_t, (((uint8_t *)t501) + 16), t506);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb51:;
                                                                                    {
                                                                                        uint8_t t507 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                        uint8_t t508 = (uint8_t)(t507 == ((uint8_t)72ULL));
                                                                                        if (!t508) {
                                                                                            goto gm_lb57;
                                                                                        }
                                                                                        void * t509 = gm_l41;
                                                                                        void * t510 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t511 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        void * t512 = gm_l40;
                                                                                        uint32_t t513 = GM_LD(uint32_t, (((uint8_t *)t512) + 20));
                                                                                        if ((uintptr_t)t513 >= (uintptr_t)(t511)) gm_trap_index((uintptr_t)t513, t511, gm_srcbg7brok07hu6, 285, 33);
                                                                                        uint32_t t514 = GM_LD(uint32_t, (((uint8_t *)t510) + (uintptr_t)t513 * 4));
                                                                                        GM_ST(uint32_t, (((uint8_t *)t509) + 20), t514);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb57:;
                                                                                    {
                                                                                        {
                                                                                            {
                                                                                                uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t516 = (uint8_t)(t515 == ((uint8_t)73ULL));
                                                                                                if (!t516) {
                                                                                                    goto gm_lb60;
                                                                                                }
                                                                                                goto gm_lb59;
                                                                                            }
gm_lb60:;
                                                                                            {
                                                                                                uint8_t t517 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t518 = (uint8_t)(t517 == ((uint8_t)74ULL));
                                                                                                if (!t518) {
                                                                                                    goto gm_lb61;
                                                                                                }
                                                                                                goto gm_lb59;
                                                                                            }
gm_lb61:;
                                                                                            {
                                                                                                uint8_t t519 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                                uint8_t t520 = (uint8_t)(t519 == ((uint8_t)75ULL));
                                                                                                if (!t520) {
                                                                                                    goto gm_lb62;
                                                                                                }
                                                                                                goto gm_lb59;
                                                                                            }
gm_lb62:;
                                                                                            goto gm_lb58;
                                                                                        }
gm_lb59:;
                                                                                        void * t521 = gm_l41;
                                                                                        void * t522 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t523 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        void * t524 = gm_l40;
                                                                                        uint32_t t525 = GM_LD(uint32_t, (((uint8_t *)t524) + 20));
                                                                                        if ((uintptr_t)t525 >= (uintptr_t)(t523)) gm_trap_index((uintptr_t)t525, t523, gm_srcbg7brok07hu6, 287, 27);
                                                                                        uint32_t t526 = GM_LD(uint32_t, (((uint8_t *)t522) + (uintptr_t)t525 * 4));
                                                                                        GM_ST(uint32_t, (((uint8_t *)t521) + 20), t526);
                                                                                        void * t527 = gm_l41;
                                                                                        void * t528 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t529 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        void * t530 = gm_l40;
                                                                                        uint32_t t531 = GM_LD(uint32_t, (((uint8_t *)t530) + 24));
                                                                                        if ((uintptr_t)t531 >= (uintptr_t)(t529)) gm_trap_index((uintptr_t)t531, t529, gm_srcbg7brok07hu6, 288, 27);
                                                                                        uint32_t t532 = GM_LD(uint32_t, (((uint8_t *)t528) + (uintptr_t)t531 * 4));
                                                                                        GM_ST(uint32_t, (((uint8_t *)t527) + 24), t532);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb58:;
                                                                                    {
                                                                                        uint8_t t533 = GM_LD(uint8_t, (((uint8_t *)t410) + 0));
                                                                                        uint8_t t534 = (uint8_t)(t533 == ((uint8_t)78ULL));
                                                                                        if (!t534) {
                                                                                            goto gm_lb63;
                                                                                        }
                                                                                        void * t535 = (void *)((uint8_t *)&F.l28);
                                                                                        void * t536 = gm_l41;
                                                                                        uint32_t t537 = GM_LD(uint32_t, (((uint8_t *)t536) + 8));
                                                                                        gm_b0_1 t538 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t535, t537);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll348;
                                                                                        }
                                                                                        void * t539 = (void *)((uint8_t *)&F.l29);
                                                                                        void * t540 = gm_l41;
                                                                                        uint32_t t541 = GM_LD(uint32_t, (((uint8_t *)t540) + 12));
                                                                                        gm_b0_1 t542 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t539, t541);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll348;
                                                                                        }
                                                                                        void * t543 = F.l0;
                                                                                        void * t544 = GM_LD(void *, (((uint8_t *)t543) + 88));
                                                                                        uint64_t t545 = GM_LD(uint64_t, ((((uint8_t *)t543) + 88) + 8));
                                                                                        uint32_t t546 = F.l10;
                                                                                        if ((uintptr_t)t546 >= (uintptr_t)(t545)) gm_trap_index((uintptr_t)t546, t545, gm_srcbg7brok07hu6, 293, 21);
                                                                                        void * t547 = (void *)((((uint8_t *)t544) + (uintptr_t)t546 * 88) + 40);
                                                                                        void * t548 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                                        uint64_t t549 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                                        uint32_t t550 = gm_l32;
                                                                                        if ((uintptr_t)t550 >= (uintptr_t)(t549)) gm_trap_index((uintptr_t)t550, t549, gm_srcbg7brok07hu6, 293, 48);
                                                                                        uint32_t t551 = GM_LD(uint32_t, (((uint8_t *)t548) + (uintptr_t)t550 * 4));
                                                                                        gm_b0_1 t552 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t547, t551);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_ll348;
                                                                                        }
                                                                                        void * t553 = gm_l41;
                                                                                        gm_t9qkh0rsooc8d t554 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                                                                        gm_t9qkh0rsooc8d t555 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                                                                        gm_t9qkh0rsooc8d t556 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                                                                        uint32_t t557 = F.l10;
                                                                                        gm_t9qkh0rsooc8d t558;
                                                                                        GM_ST(uint8_t, ((uint8_t *)&t558 + 0), ((uint8_t)72ULL));
                                                                                        gm_tv02ib90236ti t559;
                                                                                        GM_ST(uint8_t, (uint8_t *)&t559 + 5, 0);
                                                                                        GM_ST(uint16_t, (uint8_t *)&t559 + 6, 0);
                                                                                        GM_ST(uint32_t, (uint8_t *)&t559 + 28, 0);
                                                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t559 + 0), t558);
                                                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t559 + 1), t554);
                                                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t559 + 2), t555);
                                                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t559 + 3), t556);
                                                                                        GM_ST(uint8_t, ((uint8_t *)&t559 + 4), ((uint8_t)1ULL));
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 8), ((uint32_t)4294967295ULL));
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 12), ((uint32_t)4294967295ULL));
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 16), ((uint32_t)4294967295ULL));
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 20), t557);
                                                                                        GM_ST(uint32_t, ((uint8_t *)&t559 + 24), ((uint32_t)0ULL));
                                                                                        GM_ST(int64_t, ((uint8_t *)&t559 + 32), ((int64_t)0LL));
                                                                                        GM_ST(gm_tv02ib90236ti, ((uint8_t *)t553), t559);
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb63:;
                                                                                    {
                                                                                        goto gm_lb33;
                                                                                    }
gm_lb64:;
                                                                                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 273, 13);
                                                                                }
gm_lb33:;
                                                                            }
                                                                            {
                                                                                goto gm_lb31;
                                                                            }
                                                                        }
gm_lb32:;
                                                                    }
                                                                    {
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 265, 9);
                                                                    }
                                                                }
gm_lb31:;
                                                            }
                                                        }
gm_lb30:;
                                                    }
                                                    {
                                                        uint64_t t560 = gm_l38;
                                                        uint64_t t561 = (uint64_t)((uint64_t)t560 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l38 = t561;
                                                    }
                                                }
                                            }
                                            goto gm_ls562;
gm_ll348:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                            if (gm_unw.kind == GM_BREAK) {
                                            gm_unw.kind = GM_NONE; goto gm_lb28; }
                                            if (gm_unw.kind == GM_CONTINUE) {
                                            gm_unw.kind = GM_NONE; goto gm_lb30; }
                                            }
                                            goto gm_ll304;
gm_ls562:;
gm_lb28:;
                                        }
                                        {
                                            goto gm_lb21;
                                        }
                                    }
gm_lb22:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 262, 5);
                                }
                            }
gm_lb21:;
                        }
                    }
gm_lb20:;
                }
                {
                    uint64_t t563 = gm_l31;
                    uint64_t t564 = (uint64_t)((uint64_t)t563 + (uint64_t)((uint64_t)1ULL));
                    gm_l31 = t564;
                }
            }
        }
        goto gm_ls565;
gm_ll304:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb20; }
        }
        goto gm_lad;
gm_ls565:;
gm_lb18:;
    }
    {
        void * t566 = F.l0;
        void * t567 = GM_LD(void *, (((uint8_t *)t566) + 88));
        uint64_t t568 = GM_LD(uint64_t, ((((uint8_t *)t566) + 88) + 8));
        uint32_t t569 = F.l10;
        if ((uintptr_t)t569 >= (uintptr_t)(t568)) gm_trap_index((uintptr_t)t569, t568, gm_srcbg7brok07hu6, 301, 13);
        void * t570 = (void *)(((uint8_t *)t567) + (uintptr_t)t569 * 88);
        gm_l48 = t570;
        uint32_t t571 = gm_l4;
        gm_b16_8 t572 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
        gm_tiilmfd16v3fc t573;
        GM_ST(uint32_t, (uint8_t *)&t573 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t573 + 0), t571);
        GM_ST(gm_b16_8, ((uint8_t *)&t573 + 8), t572);
        uint32_t t574 = gm_l9;
        gm_b16_8 t575 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
        gm_tiilmfd16v3fc t576;
        GM_ST(uint32_t, (uint8_t *)&t576 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t576 + 0), t574);
        GM_ST(gm_b16_8, ((uint8_t *)&t576 + 8), t575);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&F.l49 + 0), t573);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&F.l49 + 24), t576);
        gm_tiilmfd16v3fc t577 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&F.l49));
        gm_tiilmfd16v3fc t578 = GM_LD(gm_tiilmfd16v3fc, (((uint8_t *)&F.l49) + 24));
        gm_t2nd1ludaumme t579;
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t579 + 0), t577);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t579 + 24), t578);
        F.l50 = t579;
        void * t580 = (void *)((uint8_t *)&F.l50);
        uint64_t t581 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t582;
        GM_ST(void *, (uint8_t *)&t582, (void *)(((uint8_t *)t580 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t582 + 8, (uintptr_t)(t581));
        gm_l51 = t582;
        gm_l52 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t584 = gm_l52;
                uint64_t t585 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                uint8_t t586 = (t584 < t585);
                if (!t586) {
                    goto gm_lb65;
                }
                {
                    void * t587 = GM_LD(void *, ((uint8_t *)&gm_l51));
                    uint64_t t588 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                    uint64_t t589 = gm_l52;
                    {
                        {
                            uint32_t t590 = GM_LD(uint32_t, (((uint8_t *)t587) + (uintptr_t)t589 * 24));
                            gm_l53 = t590;
                            gm_b16_8 t591 = GM_LD(gm_b16_8, ((((uint8_t *)t587) + (uintptr_t)t589 * 24) + 8));
                            gm_l54 = t591;
                            uint32_t t592 = gm_l53;
                            uint8_t t593 = ((t592 == ((uint32_t)4294967295ULL)));
                            if (t593) {
                                gm_l64 = ((uint8_t)1);
                            } else {
                                void * t594 = F.l0;
                                void * t595 = GM_LD(void *, (((uint8_t *)t594) + 8));
                                uint64_t t596 = GM_LD(uint64_t, ((((uint8_t *)t594) + 8) + 8));
                                uint32_t t597 = gm_l53;
                                if ((uintptr_t)t597 >= (uintptr_t)(t596)) gm_trap_index((uintptr_t)t597, t596, gm_srcbg7brok07hu6, 303, 25);
                                gm_t9qkh0rsooc8d t598 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t595) + (uintptr_t)t597 * 40) + 1));
                                uint8_t t599 = GM_LD(uint8_t, (((uint8_t *)&t598) + 0));
                                uint8_t t600 = (uint8_t)((t599 == ((uint8_t)0ULL)));
                                gm_t9qkh0rsooc8d t601;
                                GM_ST(uint8_t, ((uint8_t *)&t601 + 0), ((uint8_t)0ULL));
                                gm_l64 = t600;
                            }
                            uint8_t t602 = gm_l64;
                            if (t602) {
                                goto gm_lb67;
                            }
                            void * t603 = F.l0;
                            void * t604 = GM_LD(void *, (((uint8_t *)t603) + 8));
                            uint64_t t605 = GM_LD(uint64_t, ((((uint8_t *)t603) + 8) + 8));
                            uint32_t t606 = gm_l53;
                            if ((uintptr_t)t606 >= (uintptr_t)(t605)) gm_trap_index((uintptr_t)t606, t605, gm_srcbg7brok07hu6, 304, 15);
                            gm_t9qkh0rsooc8d t607 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t604) + (uintptr_t)t606 * 40) + 1));
                            gm_l55 = t607;
                            void * t608 = gm_l48;
                            uint32_t t609 = gm_l53;
                            gm_b0_1 t610 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t608, t609);
                            if (gm_unw.kind) {
                                goto gm_ll583;
                            }
                            uint64_t t611 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                            uint8_t t612 = ((t611 == ((uint64_t)0ULL)));
                            if (t612) {
                                gm_l65 = ((uint8_t)1);
                            } else {
                                uint64_t t613 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                uint8_t t614 = ((t613 == ((uint64_t)1ULL)));
                                if (t614) {
                                    void * t615 = GM_LD(void *, ((uint8_t *)&gm_l54));
                                    uint64_t t616 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t616)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t616, gm_srcbg7brok07hu6, 306, 48);
                                    uint32_t t617 = GM_LD(uint32_t, (((uint8_t *)t615) + (uintptr_t)((uint64_t)0ULL) * 4));
                                    uint8_t t618 = ((t617 == ((uint32_t)4294967295ULL)));
                                    gm_l66 = t618;
                                } else {
                                    gm_l66 = ((uint8_t)0);
                                }
                                uint8_t t619 = gm_l66;
                                gm_l65 = t619;
                            }
                            uint8_t t620 = gm_l65;
                            if (t620) {
                                void * t621 = F.l0;
                                void * t622 = GM_LD(void *, (((uint8_t *)t621) + 8));
                                uint64_t t623 = GM_LD(uint64_t, ((((uint8_t *)t621) + 8) + 8));
                                uint32_t t624 = gm_l53;
                                if ((uintptr_t)t624 >= (uintptr_t)(t623)) gm_trap_index((uintptr_t)t624, t623, gm_srcbg7brok07hu6, 307, 13);
                                gm_t9qkh0rsooc8d t625 = gm_l55;
                                uint8_t t626 = gm_f_is_float_mt_r8s24bo(t625);
                                if (t626) {
                                    gm_t9qkh0rsooc8d t627;
                                    GM_ST(uint8_t, ((uint8_t *)&t627 + 0), ((uint8_t)2ULL));
                                    gm_l67 = t627;
                                } else {
                                    gm_t9qkh0rsooc8d t628;
                                    GM_ST(uint8_t, ((uint8_t *)&t628 + 0), ((uint8_t)1ULL));
                                    gm_l67 = t628;
                                }
                                gm_t9qkh0rsooc8d t629 = gm_l67;
                                gm_t9qkh0rsooc8d t630 = gm_l55;
                                gm_t9qkh0rsooc8d t631 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t632 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                gm_tv02ib90236ti t633;
                                GM_ST(uint8_t, (uint8_t *)&t633 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t633 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t633 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t633 + 0), t629);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t633 + 1), t630);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t633 + 2), t631);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t633 + 3), t632);
                                GM_ST(uint8_t, ((uint8_t *)&t633 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t633 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t633 + 32), ((int64_t)0LL));
                                GM_ST(gm_tv02ib90236ti, (((uint8_t *)t622) + (uintptr_t)t624 * 40), t633);
                            } else {
                                uint64_t t634 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                uint8_t t635 = ((t634 == ((uint64_t)1ULL)));
                                if (t635) {
                                    void * t636 = F.l0;
                                    void * t637 = GM_LD(void *, (((uint8_t *)t636) + 8));
                                    uint64_t t638 = GM_LD(uint64_t, ((((uint8_t *)t636) + 8) + 8));
                                    uint32_t t639 = gm_l53;
                                    if ((uintptr_t)t639 >= (uintptr_t)(t638)) gm_trap_index((uintptr_t)t639, t638, gm_srcbg7brok07hu6, 309, 13);
                                    gm_t9qkh0rsooc8d t640 = gm_l55;
                                    gm_t9qkh0rsooc8d t641 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                    gm_t9qkh0rsooc8d t642 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                    void * t643 = GM_LD(void *, ((uint8_t *)&gm_l54));
                                    uint64_t t644 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t644)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t644, gm_srcbg7brok07hu6, 309, 50);
                                    uint32_t t645 = GM_LD(uint32_t, (((uint8_t *)t643) + (uintptr_t)((uint64_t)0ULL) * 4));
                                    gm_t9qkh0rsooc8d t646;
                                    GM_ST(uint8_t, ((uint8_t *)&t646 + 0), ((uint8_t)8ULL));
                                    gm_tv02ib90236ti t647;
                                    GM_ST(uint8_t, (uint8_t *)&t647 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t647 + 6, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t647 + 28, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 0), t646);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 1), t640);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 2), t641);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 3), t642);
                                    GM_ST(uint8_t, ((uint8_t *)&t647 + 4), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 8), t645);
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 12), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 16), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 20), ((uint32_t)0ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t647 + 24), ((uint32_t)0ULL));
                                    GM_ST(int64_t, ((uint8_t *)&t647 + 32), ((int64_t)0LL));
                                    GM_ST(gm_tv02ib90236ti, (((uint8_t *)t637) + (uintptr_t)t639 * 40), t647);
                                } else {
                                    void * t648 = F.l0;
                                    void * t649 = GM_LD(void *, (((uint8_t *)t648) + 8));
                                    uint64_t t650 = GM_LD(uint64_t, ((((uint8_t *)t648) + 8) + 8));
                                    uint32_t t651 = gm_l53;
                                    if ((uintptr_t)t651 >= (uintptr_t)(t650)) gm_trap_index((uintptr_t)t651, t650, gm_srcbg7brok07hu6, 311, 13);
                                    gm_t9qkh0rsooc8d t652 = gm_l55;
                                    gm_t9qkh0rsooc8d t653 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                    gm_t9qkh0rsooc8d t654 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                    void * t655 = F.l0;
                                    uint64_t t656 = GM_LD(uint64_t, ((((uint8_t *)t655) + 48) + 8));
                                    gm_t9qkh0rsooc8d t657;
                                    GM_ST(uint8_t, ((uint8_t *)&t657 + 0), ((uint8_t)7ULL));
                                    if (!((uint64_t)(t656) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 311, 49);
                                    uint32_t t658 = (uint32_t)t656;
                                    uint64_t t659 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                                    if (!((uint64_t)(t659) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbg7brok07hu6, 311, 72);
                                    uint32_t t660 = (uint32_t)t659;
                                    gm_tv02ib90236ti t661;
                                    GM_ST(uint8_t, (uint8_t *)&t661 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t661 + 6, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t661 + 28, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t661 + 0), t657);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t661 + 1), t652);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t661 + 2), t653);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t661 + 3), t654);
                                    GM_ST(uint8_t, ((uint8_t *)&t661 + 4), ((uint8_t)1ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 8), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 12), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 16), ((uint32_t)4294967295ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 20), t658);
                                    GM_ST(uint32_t, ((uint8_t *)&t661 + 24), t660);
                                    GM_ST(int64_t, ((uint8_t *)&t661 + 32), ((int64_t)0LL));
                                    GM_ST(gm_tv02ib90236ti, (((uint8_t *)t649) + (uintptr_t)t651 * 40), t661);
                                    void * t662 = F.l0;
                                    void * t663 = (void *)(((uint8_t *)t662) + 48);
                                    gm_b16_8 t664 = gm_l54;
                                    gm_b16_8 t665 = GM_LD(gm_b16_8, ((uint8_t *)&t664));
                                    gm_b0_1 t666 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t663, t665);
                                    if (gm_unw.kind) {
                                        goto gm_ll583;
                                    }
                                }
                            }
                            goto gm_lb68;
                        }
gm_lb69:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 302, 5);
                    }
gm_lb68:;
                }
gm_lb67:;
                uint64_t t667 = gm_l52;
                uint64_t t668 = (uint64_t)((uint64_t)t667 + (uint64_t)((uint64_t)1ULL));
                gm_l52 = t668;
            }
        }
        goto gm_ls669;
gm_ll583:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb65; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb67; }
        }
        goto gm_lad;
gm_ls669:;
gm_lb65:;
    }
    {
        uint32_t t670 = gm_l15;
        uint8_t t671 = (!(t670 == ((uint32_t)4294967295ULL)));
        if (t671) {
            void * t672 = gm_l48;
            uint32_t t673 = gm_l15;
            gm_b0_1 t674 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t672, t673);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t675 = gm_l48;
        gm_b16_8 t676 = gm_l8;
        gm_b16_8 t677 = GM_LD(gm_b16_8, ((uint8_t *)&t676));
        gm_b0_1 t678 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t675, t677);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t679 = F.l0;
        void * t680 = GM_LD(void *, (((uint8_t *)t679) + 88));
        uint64_t t681 = GM_LD(uint64_t, ((((uint8_t *)t679) + 88) + 8));
        uint32_t t682 = F.l1;
        if ((uintptr_t)t682 >= (uintptr_t)(t681)) gm_trap_index((uintptr_t)t682, t681, gm_srcbg7brok07hu6, 317, 13);
        void * t683 = (void *)(((uint8_t *)t680) + (uintptr_t)t682 * 88);
        gm_l56 = t683;
        void * t684 = gm_l56;
        uint64_t t685 = gm_l2;
        gm_f_truncate_eoppkeo(t684, t685);
        void * t686 = GM_LD(void *, ((uint8_t *)&gm_l16));
        uint64_t t687 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
        void * t688 = gm_l3;
        void * t689 = GM_LD(void *, (((uint8_t *)t688) + 128));
        uint64_t t690 = GM_LD(uint64_t, ((((uint8_t *)t688) + 128) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t690)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t690, gm_srcbg7brok07hu6, 319, 21);
        uint32_t t691 = GM_LD(uint32_t, (((uint8_t *)t689) + (uintptr_t)((uint64_t)0ULL) * 4));
        if ((uintptr_t)t691 >= (uintptr_t)(t687)) gm_trap_index((uintptr_t)t691, t687, gm_srcbg7brok07hu6, 319, 14);
        uint32_t t692 = GM_LD(uint32_t, (((uint8_t *)t686) + (uintptr_t)t691 * 4));
        gm_l57 = t692;
        void * t693 = F.l0;
        void * t694 = GM_LD(void *, (((uint8_t *)t693) + 88));
        uint64_t t695 = GM_LD(uint64_t, ((((uint8_t *)t693) + 88) + 8));
        uint32_t t696 = gm_l57;
        if ((uintptr_t)t696 >= (uintptr_t)(t695)) gm_trap_index((uintptr_t)t696, t695, gm_srcbg7brok07hu6, 320, 5);
        void * t697 = (void *)((((uint8_t *)t694) + (uintptr_t)t696 * 88) + 40);
        uint32_t t698 = F.l1;
        gm_b0_1 t699 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t697, t698);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t700 = gm_l56;
        void * t701 = F.l0;
        gm_t9qkh0rsooc8d t702 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t703 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t704 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t705 = gm_l57;
        gm_t9qkh0rsooc8d t706;
        GM_ST(uint8_t, ((uint8_t *)&t706 + 0), ((uint8_t)72ULL));
        gm_tv02ib90236ti t707;
        GM_ST(uint8_t, (uint8_t *)&t707 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t707 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t707 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 0), t706);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 1), t702);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 2), t703);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 3), t704);
        GM_ST(uint8_t, ((uint8_t *)&t707 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t707 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t707 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t707 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t707 + 20), t705);
        GM_ST(uint32_t, ((uint8_t *)&t707 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t707 + 32), ((int64_t)0LL));
        uint32_t t708 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t701, &t707);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t709 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t700, t708);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t710 = gm_l3;
        gm_b16_8 t711 = GM_LD(gm_b16_8, (((uint8_t *)t710) + 128));
        gm_l58 = t711;
        gm_l59 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t713 = gm_l59;
                uint64_t t714 = GM_LD(uint64_t, (((uint8_t *)&gm_l58) + 8));
                uint8_t t715 = (t713 < t714);
                if (!t715) {
                    goto gm_lb70;
                }
                {
                    void * t716 = GM_LD(void *, ((uint8_t *)&gm_l58));
                    uint64_t t717 = GM_LD(uint64_t, (((uint8_t *)&gm_l58) + 8));
                    uint64_t t718 = gm_l59;
                    {
                        {
                            uint32_t t719 = GM_LD(uint32_t, (((uint8_t *)t716) + (uintptr_t)t718 * 4));
                            gm_l60 = t719;
                            void * t720 = F.l0;
                            void * t721 = (void *)(((uint8_t *)t720) + 128);
                            void * t722 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t723 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint32_t t724 = gm_l60;
                            if ((uintptr_t)t724 >= (uintptr_t)(t723)) gm_trap_index((uintptr_t)t724, t723, gm_srcbg7brok07hu6, 322, 37);
                            uint32_t t725 = GM_LD(uint32_t, (((uint8_t *)t722) + (uintptr_t)t724 * 4));
                            gm_b0_1 t726 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t721, t725);
                            if (gm_unw.kind) {
                                goto gm_ll712;
                            }
                            goto gm_lb73;
                        }
gm_lb74:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbg7brok07hu6, 322, 5);
                    }
gm_lb73:;
                }
gm_lb72:;
                uint64_t t727 = gm_l59;
                uint64_t t728 = (uint64_t)((uint64_t)t727 + (uint64_t)((uint64_t)1ULL));
                gm_l59 = t728;
            }
        }
        goto gm_ls729;
gm_ll712:;
        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb70; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb72; }
        }
        goto gm_lad;
gm_ls729:;
gm_lb70:;
    }
    {
        void * t730 = F.l0;
        void * t731 = (void *)(((uint8_t *)t730) + 128);
        uint32_t t732 = F.l10;
        gm_b0_1 t733 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t731, t732);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t734 = F.l10;
        F.ret = t734;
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
extern __attribute__((aligned(4))) uint32_t gm_f_value_kc6r7sa(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_worth_plv0qd8(void * a0, uint64_t a1, uint8_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_worth_plv0qd8 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* k */
    uint8_t gm_l2; /* cold */
    uint64_t gm_l3; /* size */
    void * gm_l4; /* c */
    uint64_t gm_l5; /* n */
    uint8_t gm_l6; /* hint */
    GM_STACK_CHECK_SHALLOW(&F, 358u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = gm_l1;
    if ((uintptr_t)t6 >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)t6, t5, gm_srcbg7brok07hu6, 180, 11);
    void * t7 = (void *)(((uint8_t *)t4) + (uintptr_t)t6 * 424);
    gm_l4 = t7;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 56));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 56) + 8));
    uint64_t t11 = gm_l1;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbg7brok07hu6, 181, 10);
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t9) + (uintptr_t)t11 * 8));
    gm_l5 = t12;
    void * t13 = gm_l4;
    uint8_t t14 = (uint8_t)(((((uint8_t *)t13) + 416))[1] != 0);
    if (t14) {
        uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t13) + 416));
        gm_l6 = t15;
    } else {
        void * t16 = gm_l4;
        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t16) + 418));
        uint8_t t18 = (uint8_t)!t17;
        gm_l6 = t18;
    }
    uint64_t t19 = gm_l5;
    uint8_t t20 = ((t19 == ((uint64_t)18446744073709551615ULL)));
    if (t20) {
        gm_l8 = ((uint8_t)1);
    } else {
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 136));
        uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 136) + 8));
        uint64_t t24 = gm_l1;
        if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcbg7brok07hu6, 183, 24);
        uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t22) + (uintptr_t)t24 * 1));
        gm_l8 = t25;
    }
    uint8_t t26 = gm_l8;
    if (t26) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint8_t t27 = gm_l6;
        uint8_t t28 = (uint8_t)!t27;
        gm_l7 = t28;
    }
    uint8_t t29 = gm_l7;
    if (t29) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint8_t t30 = gm_l2;
    if (t30) {
        uint64_t t31 = gm_l5;
        uint8_t t32 = (t31 <= ((uint64_t)6ULL));
        F.ret = t32;
        goto gm_fret;
    }
    uint64_t t33 = gm_l3;
    uint64_t t34 = gm_l5;
    uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
    if (o36) gm_trap("integer overflow in `+`", gm_srcbg7brok07hu6, 185, 8);
    uint64_t t37 = r35;
    uint8_t t38 = (t37 > ((uint64_t)6000ULL));
    if (t38) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t39 = gm_l4;
    uint8_t t40 = (uint8_t)(((((uint8_t *)t39) + 416))[1] != 0);
    if (t40) {
        uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t39) + 416));
        gm_l9 = t41;
    } else {
        gm_l9 = ((uint8_t)0);
    }
    uint8_t t42 = gm_l9;
    if (t42) {
        uint64_t t43 = gm_l5;
        uint8_t t44 = (t43 <= ((uint64_t)400ULL));
        F.ret = t44;
        goto gm_fret;
    }
    void * t45 = gm_l0;
    void * t46 = GM_LD(void *, (((uint8_t *)t45) + 96));
    uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t45) + 96) + 8));
    uint64_t t48 = gm_l1;
    if ((uintptr_t)t48 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t48, t47, gm_srcbg7brok07hu6, 187, 5);
    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)t46) + (uintptr_t)t48 * 8));
    uint8_t t50 = (t49 <= ((uint64_t)1024ULL));
    if (t50) {
        uint64_t t51 = gm_l5;
        uint8_t t52 = (t51 <= ((uint64_t)32ULL));
        if (t52) {
            gm_l11 = ((uint8_t)1);
        } else {
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 176));
            uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 176) + 8));
            uint64_t t56 = gm_l1;
            if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srcbg7brok07hu6, 187, 58);
            uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)t54) + (uintptr_t)t56 * 4));
            uint8_t t58 = ((t57 == ((uint32_t)1ULL)));
            if (t58) {
                uint64_t t59 = gm_l5;
                uint8_t t60 = (t59 <= ((uint64_t)250ULL));
                gm_l12 = t60;
            } else {
                gm_l12 = ((uint8_t)0);
            }
            uint8_t t61 = gm_l12;
            gm_l11 = t61;
        }
        uint8_t t62 = gm_l11;
        gm_l10 = t62;
    } else {
        gm_l10 = ((uint8_t)0);
    }
    uint8_t t63 = gm_l10;
    F.ret = t63;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
