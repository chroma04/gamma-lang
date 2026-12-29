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
typedef struct gm_csc7lc6jlkqkuq { uint64_t f0; uint64_t f1; } gm_csc7lc6jlkqkuq;
typedef struct gm_csff7attl2ehc5 { uint64_t f0; uint32_t f1; } gm_csff7attl2ehc5;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k031v9njpim_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdicmjcqqa3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kf4jqnuehk8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knjegli7s8j_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kv68sf5221h_t;
typedef struct { uint8_t a[8]; } gm_t2doi72kmmlil;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { void * f0; uint32_t f1; uint8_t p2[4]; void * f2; } gm_tfim8ting9n8a;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_csff7attl2ehc5) == 16 && _Alignof(gm_csff7attl2ehc5) == 8 && offsetof(gm_csff7attl2ehc5, f0) == 0 && offsetof(gm_csff7attl2ehc5, f1) == 8, "layout of `WithKey`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
_Static_assert(sizeof(gm_t2doi72kmmlil) == 8 && _Alignof(gm_t2doi72kmmlil) == 1 && offsetof(gm_t2doi72kmmlil, a) == 0, "layout of `[8]u8`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tn68el8d14vku f1; } gm_t4qfihdig0mro;
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_t617vr72bd7b3;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; } f1; } gm_t9rfq1ocel0om;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_b16_8 a[4]; } gm_tdmi4fk9nhqa7;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tfim8ting9n8a) == 24 && _Alignof(gm_tfim8ting9n8a) == 8 && offsetof(gm_tfim8ting9n8a, f0) == 0 && offsetof(gm_tfim8ting9n8a, f1) == 8 && offsetof(gm_tfim8ting9n8a, f2) == 16, "layout of `(fr: ^Frame, cx: u32, code: ^Code)`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; } f1; } gm_tl2g3fsjpi9op;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_b16_8 f2; uint32_t f3; gm_tl874t2atnlh3 f4; } gm_tonn1ba3fjh5g;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; } gm_tplpbqf3duvn3;
typedef struct { gm_b16_8 a[1]; } gm_tpmdr2hmdhsqr;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint8_t v1; } f1; } gm_t1ec8br9ddkav;
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t4qfihdig0mro) == 24 && _Alignof(gm_t4qfihdig0mro) == 8 && offsetof(gm_t4qfihdig0mro, f0) == 0 && offsetof(gm_t4qfihdig0mro, f1) == 8, "layout of `(fiber: u32, key: WithKey)`");
_Static_assert(sizeof(gm_t617vr72bd7b3) == 16 && _Alignof(gm_t617vr72bd7b3) == 8 && offsetof(gm_t617vr72bd7b3, f0) == 0 && offsetof(gm_t617vr72bd7b3, f1) == 8, "layout of `DirEntry`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint64_t v1; } f1; } gm_t833u93mr4iob;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tfim8ting9n8a v0; gm_tonn1ba3fjh5g v1; gm_t79rbdv4rafe5 v2; } f1; } gm_t8dl9beiqk70v;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_tbl8il92l97ut v1; } f1; } gm_t9b5r56q9jk9c;
_Static_assert(sizeof(gm_t9rfq1ocel0om) == 12 && _Alignof(gm_t9rfq1ocel0om) == 4 && offsetof(gm_t9rfq1ocel0om, f0) == 0 && offsetof(gm_t9rfq1ocel0om, f1) == 4, "layout of `Arg`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_b16_8 v1; } f1; } gm_td0ept12e7q8b;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tdmi4fk9nhqa7) == 64 && _Alignof(gm_tdmi4fk9nhqa7) == 8 && offsetof(gm_tdmi4fk9nhqa7, a) == 0, "layout of `[4]string`");
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl2g3fsjpi9op) == 24 && _Alignof(gm_tl2g3fsjpi9op) == 8 && offsetof(gm_tl2g3fsjpi9op, f0) == 0 && offsetof(gm_tl2g3fsjpi9op, f1) == 8, "layout of `FState`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_t4qfihdig0mro v1; } f1; } gm_tmr8tdh5g7uj6;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tn68el8d14vku f0; uint32_t f1; uint8_t p2[4]; gm_trqfvmjtt4sij f2; uint32_t f3; uint8_t p4[4]; gm_trqfvmjtt4sij f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_to8g4620flbcm;
_Static_assert(sizeof(gm_tonn1ba3fjh5g) == 56 && _Alignof(gm_tonn1ba3fjh5g) == 8 && offsetof(gm_tonn1ba3fjh5g, f0) == 0 && offsetof(gm_tonn1ba3fjh5g, f1) == 16 && offsetof(gm_tonn1ba3fjh5g, f2) == 24 && offsetof(gm_tonn1ba3fjh5g, f3) == 40 && offsetof(gm_tonn1ba3fjh5g, f4) == 44, "layout of `(f: []u8, fty: Ty, arg: []u8, cx: u32, span: Span)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2lqu8jsj511d v0; gm_t617vr72bd7b3 v1; gm_t66j1im9ip128 v2; gm_t2lqu8jsj511d v3; uint64_t v4; gm_t617vr72bd7b3 v5; } f1; } gm_tpekhfs32op0f;
_Static_assert(sizeof(gm_tplpbqf3duvn3) == 8 && _Alignof(gm_tplpbqf3duvn3) == 4 && offsetof(gm_tplpbqf3duvn3, f0) == 0 && offsetof(gm_tplpbqf3duvn3, f1) == 4, "layout of `WithSlot`");
_Static_assert(sizeof(gm_tpmdr2hmdhsqr) == 16 && _Alignof(gm_tpmdr2hmdhsqr) == 8 && offsetof(gm_tpmdr2hmdhsqr, a) == 0, "layout of `[1]string`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; void * v1; } f1; } gm_tqheog0s00pcc;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_t1ec8br9ddkav) == 32 && _Alignof(gm_t1ec8br9ddkav) == 8 && offsetof(gm_t1ec8br9ddkav, f0) == 0 && offsetof(gm_t1ec8br9ddkav, f1) == 8, "layout of `Flow!bool`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t833u93mr4iob) == 32 && _Alignof(gm_t833u93mr4iob) == 8 && offsetof(gm_t833u93mr4iob, f0) == 0 && offsetof(gm_t833u93mr4iob, f1) == 8, "layout of `Flow!u64`");
_Static_assert(sizeof(gm_t8dl9beiqk70v) == 64 && _Alignof(gm_t8dl9beiqk70v) == 8 && offsetof(gm_t8dl9beiqk70v, f0) == 0 && offsetof(gm_t8dl9beiqk70v, f1) == 8, "layout of `Start`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9b5r56q9jk9c) == 32 && _Alignof(gm_t9b5r56q9jk9c) == 8 && offsetof(gm_t9b5r56q9jk9c, f0) == 0 && offsetof(gm_t9b5r56q9jk9c, f1) == 8, "layout of `Flow!(frame: ^Frame, label: u32)`");
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; gm_t419mo45g7j0a v1; } f1; } gm_tcgnlqgmuvh2q;
_Static_assert(sizeof(gm_td0ept12e7q8b) == 32 && _Alignof(gm_td0ept12e7q8b) == 8 && offsetof(gm_td0ept12e7q8b, f0) == 0 && offsetof(gm_td0ept12e7q8b, f1) == 8, "layout of `Flow!string`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; } f1; } gm_tgfdnufetdnfc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tmr8tdh5g7uj6) == 32 && _Alignof(gm_tmr8tdh5g7uj6) == 8 && offsetof(gm_tmr8tdh5g7uj6, f0) == 0 && offsetof(gm_tmr8tdh5g7uj6, f1) == 8, "layout of `Flow!(fiber: u32, key: WithKey)`");
_Static_assert(sizeof(gm_to8g4620flbcm) == 128 && _Alignof(gm_to8g4620flbcm) == 8 && offsetof(gm_to8g4620flbcm, f0) == 0 && offsetof(gm_to8g4620flbcm, f1) == 16 && offsetof(gm_to8g4620flbcm, f2) == 24 && offsetof(gm_to8g4620flbcm, f3) == 64 && offsetof(gm_to8g4620flbcm, f4) == 72 && offsetof(gm_to8g4620flbcm, f5) == 112, "layout of `WithRec`");
_Static_assert(sizeof(gm_tpekhfs32op0f) == 40 && _Alignof(gm_tpekhfs32op0f) == 8 && offsetof(gm_tpekhfs32op0f, f0) == 0 && offsetof(gm_tpekhfs32op0f, f1) == 8, "layout of `MemError`");
_Static_assert(sizeof(gm_tqheog0s00pcc) == 32 && _Alignof(gm_tqheog0s00pcc) == 8 && offsetof(gm_tqheog0s00pcc, f0) == 0 && offsetof(gm_tqheog0s00pcc, f1) == 8, "layout of `Flow!^CallRec`");
_Static_assert(sizeof(gm_tcgnlqgmuvh2q) == 40 && _Alignof(gm_tcgnlqgmuvh2q) == 8 && offsetof(gm_tcgnlqgmuvh2q, f0) == 0 && offsetof(gm_tcgnlqgmuvh2q, f1) == 8, "layout of `GenSink`");
_Static_assert(sizeof(gm_tgfdnufetdnfc) == 48 && _Alignof(gm_tgfdnufetdnfc) == 8 && offsetof(gm_tgfdnufetdnfc, f0) == 0 && offsetof(gm_tgfdnufetdnfc, f1) == 8, "layout of `MemError!()`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
struct gm_fr_bit_width_0fd5f52 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_cleanup_alloc_6ctj98l {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_padgogk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_r70pji5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_2p7d2kv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_54qkesi {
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
struct gm_fr_fat_pnqciib {
    gm_frame h;
    void * ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_addr_odbbf6a {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_format_1amnh72 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_2hd15t9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3pa9rer {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_46el73v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_gen_bytes_bvo3jme {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_gen_emit_91g8h4i {
    gm_frame h;
    gm_tcgnlqgmuvh2q l3; /* sink */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_gen_fiber_nhmvpkp {
    gm_frame h;
    gm_t8dl9beiqk70v l13; /* start */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_gen_index_o6g9ar2 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_gen_up_6h27fuu {
    gm_frame h;
    gm_tqheog0s00pcc ret;
};
struct gm_fr_gen_write_1pcgnkv {
    gm_frame h;
    gm_tcgnlqgmuvh2q l3; /* sink */
    gm_trqfvmjtt4sij l22; /* out */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_get_u64_tgpb2vh {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_htv6093 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_label_dst_b5cat1e {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_local_addr_o51qq3k {
    gm_frame h;
    gm_t833u93mr4iob ret;
};
struct gm_fr_make_2ip78bj {
    gm_frame h;
    gm_tb40qn7hk0tl9 l1; /* site */
    gm_b16_8 ret;
};
struct gm_fr_mark_kpppm1j {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_ptr_of_b77b4c9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t6u2ggv {
    gm_frame h;
    gm_to8g4620flbcm l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_put_cont_vgnbja2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_ptr_188p3mm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_u64_irp77r2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rd_word_8flcq6o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j41e2v9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_release_jn5kqdi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_same_key_a5oh9pl {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_slot_d_q5v1jqa {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_tmp_8k6u9c9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unsupported_70vvk1e {
    gm_frame h;
    gm_t76123gfet73g ret;
};
struct gm_fr_up_get_n03r5d3 {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_up_put_9i85d76 {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_vm_exit_518ppgp {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_gen_qp72g0e {
    gm_frame h;
    gm_tdmi4fk9nhqa7 l6; /* fixed */
    gm_tcgnlqgmuvh2q l85; /* sink */
    gm_tcfa6l7reoosn ret;
    gm_b0_1 w0;
};
struct gm_fr_vm_sub_uskpr78 {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_with_on_t2rnhma {
    gm_frame h;
    gm_to8g4620flbcm l12; /* w */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_wr_word_npte9fs {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqkricceou4u(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_abort_all_4him68f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2);
__attribute__((aligned(4))) void gm_f_alloc_mem_0vu6kcs(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2, uint64_t a3, gm_t9qkh0rsooc8d a4, uint8_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_alloc_slice_o3rkdn6(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) void gm_f_binop_nrsq3mp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_ts6oqppjh0ba3 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7, gm_b16_8 a8);
inline __attribute__((aligned(4))) uint32_t gm_f_bit_width_0fd5f52(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tplpbqf3duvn3 gm_f_bits_field_vqua3kd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) unsigned __int128 gm_f_bits_raw_t6dqs65(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_22ue20s(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_call_value_fm9m0cc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) void gm_f_cancel_fiber_n4k6buo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2, uint32_t a3);
__attribute__((aligned(4))) void gm_f_check_stack_eei454t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_coerce_bytes_9kf3u24(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tmn7n0n9raou5 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) void gm_f_consume_u5eqint(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_contains_nugmipn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_deinit_padgogk(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_r70pji5(void * a0);
__attribute__((aligned(4))) void gm_f_drive_i7nr5mu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tn68el8d14vku a2, uint32_t a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_54qkesi(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) void gm_f_equal_e5vf82h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_fat_pnqciib(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_addr_odbbf6a(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_fn_from_addr_7a6bpqd(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1amnh72(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2hd15t9(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3pa9rer(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46el73v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_cp3hiv2(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ig8f8pl(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_format_spec_7aph60t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, void * a4);
__attribute__((aligned(4))) void gm_f_format_value_vmle7qr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, uint8_t a4);
__attribute__((aligned(4))) uint32_t gm_f_frame_handle_k12gn88(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_frame_up_ghkkuqg(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_ggsg0cj_sb9n84p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_gen_bytes_bvo3jme(void * a0, gm_t9rfq1ocel0om a1);
__attribute__((aligned(4))) void gm_f_gen_emit_91g8h4i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2, const void * a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_gen_fiber_nhmvpkp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6, gm_b16_8 a7);
inline __attribute__((aligned(4))) uint64_t gm_f_gen_index_o6g9ar2(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_gen_up_6h27fuu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3, void * a4);
__attribute__((aligned(4))) void gm_f_gen_write_1pcgnkv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2, const void * a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6, uint8_t a7, gm_b16_8 a8);
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_uint_bq8c4b7(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_init_9fuf99v(void *gm_out, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_is_default_spec_cdd8jng(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_kill_3kcavfd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_label_dst_b5cat1e(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_label_dst_in_3iu4p2p(void *gm_out, void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_at_6u81jcc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2, uint64_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_local_addr_o51qq3k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_local_alloc_qm9q4fo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_f96auc0(void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_res_085nq6f(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, uint8_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_some_tvb9ubk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_variant_bn3d74n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, uint32_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_fiber_39221jf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tn68el8d14vku a1, const void * a2, const void * a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_perform_4kn6797(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2, void * a3, uint32_t a4, gm_b16_8 a5, gm_b16_8 a6);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t6u2ggv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_put_cont_vgnbja2(void * a0, gm_b16_8 a1, uint32_t a2, uint64_t a3);
inline __attribute__((aligned(4))) void gm_f_put_ptr_188p3mm(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_put_slice_ko14loi(void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) void gm_f_put_u64_irp77r2(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
__attribute__((aligned(4))) void gm_f_put_word_tfn443i(void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_read_field_ua0742c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, uint32_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_read_string_ttuk4gr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j41e2v9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1);
__attribute__((aligned(4))) void gm_f_resolve_target_bdf5i1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, gm_te9hrk0u35rev a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) uint8_t gm_f_same_key_a5oh9pl(gm_csff7attl2ehc5 a0, gm_csff7attl2ehc5 a1);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slot_d_q5v1jqa(void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) void gm_f_store_at_ktabiji(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2, uint64_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_string_literal_337m6cd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_swap_remove_7083s0t(void *gm_out, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b16_8 gm_f_tmp_next_dalgo1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_unop_qamfooj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_b16_8 a5);
inline __attribute__((aligned(4))) void gm_f_unsupported_70vvk1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_up_get_n03r5d3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, void * a5);
__attribute__((aligned(4))) void gm_f_up_put_9i85d76(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, void * a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_variant_index_s2p6fs4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_vm_exit_518ppgp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_vm_gen_qp72g0e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3, void * a4);
__attribute__((aligned(4))) void gm_f_vm_run_j1mlbuk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void gm_f_vm_sub_uskpr78(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2);
__attribute__((aligned(4))) void gm_f_vm_with_on_t2rnhma(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, void * a3);
__attribute__((aligned(4))) void * gm_f_with_rec_2eah8tp(void * a0, gm_csff7attl2ehc5 a1);
__attribute__((aligned(4))) uint64_t gm_f_word_o2rcrhs(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2);
extern void *const gm_hdc8vom6of5j[];
extern const gm_k031v9njpim_t gm_k031v9njpim[1] __attribute__((aligned(8)));
extern const gm_kdicmjcqqa3_t gm_kdicmjcqqa3[1] __attribute__((aligned(8)));
extern const gm_kf4jqnuehk8_t gm_kf4jqnuehk8[1] __attribute__((aligned(8)));
extern const gm_knjegli7s8j_t gm_knjegli7s8j[1] __attribute__((aligned(8)));
extern const gm_kv68sf5221h_t gm_kv68sf5221h[1] __attribute__((aligned(8)));
extern const uint8_t gm_s108thc59vc7u[37];
extern const uint8_t gm_s1kvbdtols1cc[53];
extern const uint8_t gm_s1vst5t3hdg5s[41];
extern const uint8_t gm_s2ef11ime8o01[42];
extern const uint8_t gm_s3mvfcnrk9f21[48];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s5i05gtdgdefb[42];
extern const uint8_t gm_s64eu4ogr34e2[62];
extern const uint8_t gm_s76i2uidi0pjj[54];
extern const uint8_t gm_s7pgps43h1eg7[41];
extern const uint8_t gm_sar5aak6f8jpo[44];
extern const uint8_t gm_sco971hnpq7nk[49];
extern const uint8_t gm_sctncmc9osip3[47];
extern const uint8_t gm_sfqk3rro4g7t0[2];
extern const uint8_t gm_si7q8ca92ce9b[41];
extern const uint8_t gm_slnkfiltk5b43[57];
extern const uint8_t gm_sq8e4jok48g31[48];
extern const uint8_t gm_sqofr58g480ri[39];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src6hq50r4rk7e6[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srckqas99ada0fa[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcpit8mdn0781q[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ss1mi142k161m[41];
extern const gm_tmpl gm_tplav8bdvvt8rem;
extern const gm_tmpl gm_tpljbco1er3agg5;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplv05t19d54qoj;
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eqkricceou4u(const uint8_t *a, const uint8_t *b) {
    if (a[4] != b[4]) return false;
    return !a[4] || gm_eq467d5cm1d5(a, b);
}
inline __attribute__((aligned(4))) uint32_t gm_f_bit_width_0fd5f52(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bit_width_0fd5f52 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint32_t t5 = gm_f_field_bits_2ktfm1k((void *)NULL, cx, NULL, t3, t4);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_copy_from_f7j6p05 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* src */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t4 = ((t2 == t3));
        if (t4) {
        } else {
            gm_b16_8 t5;
            GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sqofr58g480ri));
            GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(38));
            { gm_buf mb = {0}; size_t ml = GM_LD(uintptr_t, ((uint8_t *)&t5) + 8); const uint8_t *mp = GM_LD(void *, ((uint8_t *)&t5)); if (ml == 16 && memcmp(mp, "assertion failed", 16) == 0) gm_buf_push(&mb, mp, ml); else { gm_buf_push(&mb, "assertion failed: ", 18); gm_buf_push(&mb, mp, ml); } gm_trap_bytes(mb.data, mb.len, gm_srcc24pnihhgkug, 24, 5); }
        }
    }
    gm_b16_8 t6 = gm_l0;
    gm_b16_8 t7 = gm_l1;
    if (GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(void *, ((uint8_t *)&t7)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) * 1);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_padgogk(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_padgogk F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)4ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)4ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_d914i5u();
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
inline __attribute__((aligned(4))) void gm_f_deinit_r70pji5(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_r70pji5 F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)1ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)1ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_ijtp9lo();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_2p7d2kv F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_54qkesi(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_54qkesi F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 128)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_fat_pnqciib(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fat_pnqciib F;
    void * gm_l0; /* regs */
    uint64_t gm_l1; /* o */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    void * t5 = (void *)(((uint8_t *)t3) + (uintptr_t)t4 * 1);
    void * t6 = t5;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fill_abmf5g5 F;
    gm_b16_8 gm_l0; /* s */
    uint8_t gm_l1; /* x */
    void * gm_l2; /* p */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = GM_LD(void *, ((uint8_t *)&gm_l0));
    gm_l2 = t7;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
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
                        void * t13 = gm_l2;
                        uint64_t t14 = gm_l5;
                        uint8_t t15 = gm_l1;
                        GM_ST(uint8_t, (((uint8_t *)t13) + (uintptr_t)t14 * 1), t15);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcc24pnihhgkug, 18, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t16 = gm_l4;
            uint64_t t17 = (uint64_t)((uint64_t)t16 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t17;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_addr_odbbf6a(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_addr_odbbf6a F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK_SHALLOW(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    uint64_t r4; bool o5 = __builtin_mul_overflow(((uint64_t)16ULL), t3, &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_src6hq50r4rk7e6, 5, 64);
    uint64_t t6 = r4;
    uint64_t r7; bool o8 = __builtin_add_overflow(((uint64_t)4096ULL), t6, &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_src6hq50r4rk7e6, 5, 52);
    uint64_t t9 = r7;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1amnh72(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_1amnh72 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2hd15t9(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_2hd15t9 F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s108thc59vc7u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(36));
    gm_b16_8 t4 = gm_f_format_ig8f8pl((void *)NULL, cx, NULL, t2, ((void *)&gm_tplv05t19d54qoj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3pa9rer(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3pa9rer F;
    gm_tbccvikg6b96e gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5i05gtdgdefb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_cp3hiv2((void *)NULL, cx, NULL, &(*(gm_tbccvikg6b96e *)((uint8_t *)a0)), ((void *)&gm_tpljbco1er3agg5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46el73v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_46el73v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slnkfiltk5b43));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(56));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplav8bdvvt8rem), t3);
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
inline __attribute__((aligned(4))) uint64_t gm_f_gen_index_o6g9ar2(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_gen_index_o6g9ar2 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    unsigned __int128 gm_l2; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 226u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l3;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_f_rd_word_8flcq6o(t4, t5);
        F.ret = t6;
        goto gm_fret;
    }
    void * t7 = gm_l0;
    gm_b16_8 t8 = gm_l1;
    unsigned __int128 t9 = gm_f_get_uint_bq8c4b7(t7, t8);
    gm_l2 = t9;
    unsigned __int128 t10 = gm_l2;
    uint64_t t11 = (uint64_t)~((uint64_t)0ULL);
    unsigned __int128 t12 = (unsigned __int128)t11;
    uint8_t t13 = (t10 > t12);
    if (t13) {
        uint64_t t14 = (uint64_t)~((uint64_t)0ULL);
        gm_l3 = t14;
    } else {
        unsigned __int128 t15 = gm_l2;
        uint64_t t16 = (uint64_t)t15;
        gm_l3 = t16;
    }
    uint64_t t17 = gm_l3;
    F.ret = t17;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_u64_tgpb2vh F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_f_rd_word_8flcq6o(t4, t5);
        gm_l2 = t6;
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        unsigned __int128 t9 = gm_f_get_uint_bq8c4b7(t7, t8);
        uint64_t t10 = (uint64_t)t9;
        gm_l2 = t10;
    }
    uint64_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_htv6093 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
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
inline __attribute__((aligned(4))) void gm_f_label_dst_b5cat1e(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_label_dst_b5cat1e F;
    void * gm_l0; /* fr */
    uint32_t gm_l1; /* label */
    void * gm_l2; /* code */
    GM_STACK_CHECK(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 16));
    uint8_t t4 = (uint8_t)(GM_LD(void *, (((uint8_t *)t3) + 48)) != 0);
    if (t4) {
        void * t5 = GM_LD(void *, (((uint8_t *)t3) + 48));
        gm_l2 = t5;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    void * t7 = gm_l2;
    uint32_t t8 = gm_l1;
    gm_f_label_dst_in_3iu4p2p((void *)&(*(gm_th2lqbo77pvsc *)gm_out), t6, t7, t8);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_local_addr_o51qq3k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3) {
    struct gm_fr_local_addr_o51qq3k F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* fr */
    uint32_t gm_l3; /* l */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK(&F, 173u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint32_t t2 = gm_l3;
    uint64_t t3 = (uint64_t)t2;
    uint64_t t4 = gm_f_us_cuv01fp(t3);
    gm_l4 = t4;
    void * t5 = gm_l2;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 64));
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 64) + 8));
    uint64_t t8 = gm_l4;
    if ((uintptr_t)t8 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t8, t7, gm_src6hq50r4rk7e6, 191, 8);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t6) + (uintptr_t)t8 * 8));
    uint8_t t10 = (!(t9 == ((uint64_t)0ULL)));
    if (t10) {
        void * t11 = gm_l2;
        void * t12 = GM_LD(void *, (((uint8_t *)t11) + 64));
        uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t11) + 64) + 8));
        uint64_t t14 = gm_l4;
        if ((uintptr_t)t14 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t14, t13, gm_src6hq50r4rk7e6, 191, 36);
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t12) + (uintptr_t)t14 * 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    void * t16 = gm_l0;
    gm_tl874t2atnlh3 t17 = gm_l1;
    void * t18 = gm_l2;
    uint32_t t19 = gm_l3;
    gm_f_local_alloc_qm9q4fo((void *)&(*(gm_t833u93mr4iob *)gm_out), (void *)NULL, cx, NULL, t16, t17, t18, t19);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_kpppm1j F;
    void * gm_l0; /* m */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 288) + 40));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 288) + 48));
    gm_t2lqu8jsj511d t6;
    GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t3);
    GM_ST(uint64_t, ((uint8_t *)&t6 + 8), t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
gm_fprop:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
}
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_of_b77b4c9 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 104));
    uint64_t t7 = gm_f_us_cuv01fp(t6);
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t4) gm_trap_slice(t8, t9, t4, gm_srcnqtpfma6qe4a, 91, 68);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    uint64_t t12 = gm_f_get_u64_tgpb2vh(t2, t11);
    F.ret = t12;
    goto gm_fret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t6u2ggv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_t6u2ggv F;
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
        gm_b16_8 t9 = gm_f_empty_slice_54qkesi();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j41e2v9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 128), ((uint8_t *)a1), 128);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 128)));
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
inline __attribute__((aligned(4))) void gm_f_put_cont_vgnbja2(void * a0, gm_b16_8 a1, uint32_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_cont_vgnbja2 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* dst */
    uint32_t gm_l2; /* fiber */
    uint64_t gm_l3; /* epoch */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint32_t t4 = gm_l2;
    uint64_t t5 = (uint64_t)t4;
    gm_f_put_word_tfn443i(t2, t3, ((uint64_t)0ULL), t5);
    void * t6 = gm_l0;
    gm_b16_8 t7 = gm_l1;
    uint64_t t8 = gm_l3;
    gm_f_put_word_tfn443i(t6, t7, ((uint64_t)1ULL), t8);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_put_ptr_188p3mm(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_ptr_188p3mm F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* addr */
    GM_STACK_CHECK_SHALLOW(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 104));
    uint64_t t7 = gm_f_us_cuv01fp(t6);
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t4) gm_trap_slice(t8, t9, t4, gm_srcnqtpfma6qe4a, 93, 67);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    uint64_t t12 = gm_l2;
    gm_f_put_u64_irp77r2(t2, t11, t12);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_put_u64_irp77r2(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_u64_irp77r2 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_l2;
        gm_f_wr_word_npte9fs(t4, t5, t6);
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        uint64_t t9 = gm_l2;
        unsigned __int128 t10 = (unsigned __int128)t9;
        gm_f_put_uint_cddin99(t7, t8, t10);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_rd_word_8flcq6o F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    uint64_t gm_l3; /* i */
    uint64_t gm_l4; /* v */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 17));
    if (t11) {
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t13 = ((t12 == ((uint64_t)8ULL)));
        if (t13) {
            void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t15, gm_srcnqtpfma6qe4a, 314, 36);
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t17 = (uint64_t)t16;
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t19, gm_srcnqtpfma6qe4a, 314, 49);
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t21 = (uint64_t)t20;
            unsigned __int128 n22 = (unsigned __int128)((uint64_t)8ULL);
            if (n22 >= 64) gm_trap_shift((uint64_t)n22, "u64", gm_srcnqtpfma6qe4a, 314, 45);
            uint64_t r23 = (uint64_t)((uint64_t)t21 << (int)n22);
            bool o24 = (uint64_t)(r23 >> (int)n22) != t21;
            if (o24) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 45);
            uint64_t t25 = r23;
            uint64_t t26 = (uint64_t)(t17 | t25);
            void * t27 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t28, gm_srcnqtpfma6qe4a, 314, 68);
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t27) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t30 = (uint64_t)t29;
            unsigned __int128 n31 = (unsigned __int128)((uint64_t)16ULL);
            if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcnqtpfma6qe4a, 314, 64);
            uint64_t r32 = (uint64_t)((uint64_t)t30 << (int)n31);
            bool o33 = (uint64_t)(r32 >> (int)n31) != t30;
            if (o33) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 64);
            uint64_t t34 = r32;
            uint64_t t35 = (uint64_t)(t26 | t34);
            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t37, gm_srcnqtpfma6qe4a, 314, 88);
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t36) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t39 = (uint64_t)t38;
            unsigned __int128 n40 = (unsigned __int128)((uint64_t)24ULL);
            if (n40 >= 64) gm_trap_shift((uint64_t)n40, "u64", gm_srcnqtpfma6qe4a, 314, 84);
            uint64_t r41 = (uint64_t)((uint64_t)t39 << (int)n40);
            bool o42 = (uint64_t)(r41 >> (int)n40) != t39;
            if (o42) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 84);
            uint64_t t43 = r41;
            uint64_t t44 = (uint64_t)(t35 | t43);
            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t46, gm_srcnqtpfma6qe4a, 314, 108);
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)((uint64_t)4ULL) * 1));
            uint64_t t48 = (uint64_t)t47;
            unsigned __int128 n49 = (unsigned __int128)((uint64_t)32ULL);
            if (n49 >= 64) gm_trap_shift((uint64_t)n49, "u64", gm_srcnqtpfma6qe4a, 314, 104);
            uint64_t r50 = (uint64_t)((uint64_t)t48 << (int)n49);
            bool o51 = (uint64_t)(r50 >> (int)n49) != t48;
            if (o51) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 104);
            uint64_t t52 = r50;
            uint64_t t53 = (uint64_t)(t44 | t52);
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t55, gm_srcnqtpfma6qe4a, 314, 128);
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t54) + (uintptr_t)((uint64_t)5ULL) * 1));
            uint64_t t57 = (uint64_t)t56;
            unsigned __int128 n58 = (unsigned __int128)((uint64_t)40ULL);
            if (n58 >= 64) gm_trap_shift((uint64_t)n58, "u64", gm_srcnqtpfma6qe4a, 314, 124);
            uint64_t r59 = (uint64_t)((uint64_t)t57 << (int)n58);
            bool o60 = (uint64_t)(r59 >> (int)n58) != t57;
            if (o60) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 124);
            uint64_t t61 = r59;
            uint64_t t62 = (uint64_t)(t53 | t61);
            void * t63 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t64, gm_srcnqtpfma6qe4a, 314, 148);
            uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)t63) + (uintptr_t)((uint64_t)6ULL) * 1));
            uint64_t t66 = (uint64_t)t65;
            unsigned __int128 n67 = (unsigned __int128)((uint64_t)48ULL);
            if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srcnqtpfma6qe4a, 314, 144);
            uint64_t r68 = (uint64_t)((uint64_t)t66 << (int)n67);
            bool o69 = (uint64_t)(r68 >> (int)n67) != t66;
            if (o69) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 144);
            uint64_t t70 = r68;
            uint64_t t71 = (uint64_t)(t62 | t70);
            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t73, gm_srcnqtpfma6qe4a, 314, 168);
            uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)7ULL) * 1));
            uint64_t t75 = (uint64_t)t74;
            unsigned __int128 n76 = (unsigned __int128)((uint64_t)56ULL);
            if (n76 >= 64) gm_trap_shift((uint64_t)n76, "u64", gm_srcnqtpfma6qe4a, 314, 164);
            uint64_t r77 = (uint64_t)((uint64_t)t75 << (int)n76);
            bool o78 = (uint64_t)(r77 >> (int)n76) != t75;
            if (o78) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 164);
            uint64_t t79 = r77;
            uint64_t t80 = (uint64_t)(t71 | t79);
            F.ret = t80;
            goto gm_fret;
        }
        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t82 = ((t81 == ((uint64_t)4ULL)));
        if (t82) {
            void * t83 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t84, gm_srcnqtpfma6qe4a, 315, 36);
            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)t83) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t86 = (uint64_t)t85;
            void * t87 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t88, gm_srcnqtpfma6qe4a, 315, 49);
            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)t87) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t90 = (uint64_t)t89;
            unsigned __int128 n91 = (unsigned __int128)((uint64_t)8ULL);
            if (n91 >= 64) gm_trap_shift((uint64_t)n91, "u64", gm_srcnqtpfma6qe4a, 315, 45);
            uint64_t r92 = (uint64_t)((uint64_t)t90 << (int)n91);
            bool o93 = (uint64_t)(r92 >> (int)n91) != t90;
            if (o93) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 315, 45);
            uint64_t t94 = r92;
            uint64_t t95 = (uint64_t)(t86 | t94);
            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t97, gm_srcnqtpfma6qe4a, 315, 68);
            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t96) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t99 = (uint64_t)t98;
            unsigned __int128 n100 = (unsigned __int128)((uint64_t)16ULL);
            if (n100 >= 64) gm_trap_shift((uint64_t)n100, "u64", gm_srcnqtpfma6qe4a, 315, 64);
            uint64_t r101 = (uint64_t)((uint64_t)t99 << (int)n100);
            bool o102 = (uint64_t)(r101 >> (int)n100) != t99;
            if (o102) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 315, 64);
            uint64_t t103 = r101;
            uint64_t t104 = (uint64_t)(t95 | t103);
            void * t105 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t106, gm_srcnqtpfma6qe4a, 315, 88);
            uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t108 = (uint64_t)t107;
            unsigned __int128 n109 = (unsigned __int128)((uint64_t)24ULL);
            if (n109 >= 64) gm_trap_shift((uint64_t)n109, "u64", gm_srcnqtpfma6qe4a, 315, 84);
            uint64_t r110 = (uint64_t)((uint64_t)t108 << (int)n109);
            bool o111 = (uint64_t)(r110 >> (int)n109) != t108;
            if (o111) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 315, 84);
            uint64_t t112 = r110;
            uint64_t t113 = (uint64_t)(t104 | t112);
            F.ret = t113;
            goto gm_fret;
        }
        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t115 = ((t114 == ((uint64_t)1ULL)));
        if (t115) {
            void * t116 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t117, gm_srcnqtpfma6qe4a, 316, 36);
            uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t116) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t119 = (uint64_t)t118;
            F.ret = t119;
            goto gm_fret;
        }
        uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t121 = ((t120 == ((uint64_t)2ULL)));
        if (t121) {
            void * t122 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t123, gm_srcnqtpfma6qe4a, 317, 36);
            uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)t122) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t125 = (uint64_t)t124;
            void * t126 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t127, gm_srcnqtpfma6qe4a, 317, 49);
            uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t129 = (uint64_t)t128;
            unsigned __int128 n130 = (unsigned __int128)((uint64_t)8ULL);
            if (n130 >= 64) gm_trap_shift((uint64_t)n130, "u64", gm_srcnqtpfma6qe4a, 317, 45);
            uint64_t r131 = (uint64_t)((uint64_t)t129 << (int)n130);
            bool o132 = (uint64_t)(r131 >> (int)n130) != t129;
            if (o132) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 317, 45);
            uint64_t t133 = r131;
            uint64_t t134 = (uint64_t)(t125 | t133);
            F.ret = t134;
            goto gm_fret;
        }
        gm_l2 = ((uint64_t)0ULL);
        uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l3 = t135;
        {
            for (;;) {
                uint64_t t136 = gm_l3;
                uint8_t t137 = (t136 > ((uint64_t)0ULL));
                if (!t137) {
                    goto gm_lb1;
                }
                {
                    uint64_t t138 = gm_l3;
                    uint64_t x141 = t138;
                    uint64_t r139 = (uint64_t)(x141 - ((uint64_t)1ULL)); bool o140 = r139 > x141;
                    if (o140) gm_trap("integer overflow in `-`", gm_srcnqtpfma6qe4a, 321, 13);
                    uint64_t t142 = r139;
                    gm_l3 = t142;
                    uint64_t t143 = gm_l2;
                    unsigned __int128 n144 = (unsigned __int128)((uint64_t)8ULL);
                    if (n144 >= 64) gm_trap_shift((uint64_t)n144, "u64", gm_srcnqtpfma6qe4a, 322, 18);
                    uint64_t r145 = (uint64_t)((uint64_t)t143 << (int)n144);
                    bool o146 = (uint64_t)(r145 >> (int)n144) != t143;
                    if (o146) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 322, 18);
                    uint64_t t147 = r145;
                    void * t148 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t150 = gm_l3;
                    if ((uintptr_t)t150 >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)t150, t149, gm_srcnqtpfma6qe4a, 322, 32);
                    uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)t148) + (uintptr_t)t150 * 1));
                    uint64_t t152 = (uint64_t)t151;
                    uint64_t t153 = (uint64_t)(t147 | t152);
                    gm_l2 = t153;
                }
gm_lb3:;
            }
        }
gm_lb1:;
        uint64_t t154 = gm_l2;
        F.ret = t154;
        goto gm_fret;
    }
    gm_l4 = ((uint64_t)0ULL);
    gm_b16_8 t155 = gm_l1;
    gm_l5 = t155;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t156 = gm_l6;
            uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t158 = (t156 < t157);
            if (!t158) {
                goto gm_lb4;
            }
            {
                void * t159 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t161 = gm_l6;
                {
                    {
                        uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)t159) + (uintptr_t)t161 * 1));
                        gm_l7 = t162;
                        uint64_t t163 = gm_l4;
                        unsigned __int128 n164 = (unsigned __int128)((uint64_t)8ULL);
                        if (n164 >= 64) gm_trap_shift((uint64_t)n164, "u64", gm_srcnqtpfma6qe4a, 327, 23);
                        uint64_t r165 = (uint64_t)((uint64_t)t163 << (int)n164);
                        bool o166 = (uint64_t)(r165 >> (int)n164) != t163;
                        if (o166) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 23);
                        uint64_t t167 = r165;
                        uint8_t t168 = gm_l7;
                        uint64_t t169 = (uint64_t)t168;
                        uint64_t t170 = (uint64_t)(t167 | t169);
                        gm_l4 = t170;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcnqtpfma6qe4a, 327, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t171 = gm_l6;
            uint64_t t172 = (uint64_t)((uint64_t)t171 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t172;
        }
    }
gm_lb4:;
    uint64_t t173 = gm_l4;
    F.ret = t173;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j41e2v9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j41e2v9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)128ULL), ((uint64_t)8ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_release_jn5kqdi F;
    void * gm_l0; /* m */
    gm_t2lqu8jsj511d gm_l1; /* mk */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t2lqu8jsj511d, a1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    GM_ST(uint64_t, ((((uint8_t *)t2) + 288) + 40), t3);
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    GM_ST(uint64_t, ((((uint8_t *)t4) + 288) + 48), t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_same_key_a5oh9pl(gm_csff7attl2ehc5 a0, gm_csff7attl2ehc5 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_same_key_a5oh9pl F;
    gm_tn68el8d14vku gm_l0; /* a */
    gm_tn68el8d14vku gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 62u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tn68el8d14vku, a0);
    gm_l1 = GM_CONV(gm_tn68el8d14vku, a1);
    uint8_t gm_l2;
    uint64_t t2 = GM_LD(uint64_t, ((uint8_t *)&gm_l0));
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    uint8_t t4 = ((t2 == t3));
    if (t4) {
        uint32_t t5 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 8));
        uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t7 = ((t5 == t6));
        gm_l2 = t7;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t8 = gm_l2;
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slot_d_q5v1jqa(void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_slot_d_q5v1jqa F;
    void * gm_l0; /* regs */
    uint32_t gm_l1; /* at */
    uint32_t gm_l2; /* d */
    uint32_t gm_l3; /* size */
    GM_STACK_CHECK_SHALLOW(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint32_t t6 = gm_l2;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t5) + (uintptr_t)t6 * 8));
    uint64_t t8 = gm_f_us_cuv01fp(t7);
    uint64_t r9; bool o10 = __builtin_add_overflow(t4, t8, &r9);
    if (o10) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 406, 77);
    uint64_t t11 = r9;
    void * t12 = gm_f_fat_pnqciib(t2, t11);
    uint32_t t13 = gm_l3;
    uint64_t t14 = ((uintptr_t)t13) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t12 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_tmp_8k6u9c9 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* n */
    void * gm_l2; /* sc */
    gm_b16_8 gm_l3; /* chunk */
    uint64_t gm_l4; /* base */
    uint64_t gm_l5; /* top */
    uint64_t gm_l6; /* size */
    gm_b16_8 gm_l7; /* b */
    GM_STACK_CHECK(&F, 524u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 288);
    gm_l2 = t3;
    void * t4 = gm_l2;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t4) + 8));
    void * t7 = gm_l2;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 40));
    if ((uintptr_t)t8 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t8, t6, gm_srcpit8mdn0781q, 394, 14);
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t5) + (uintptr_t)t8 * 16));
    gm_l3 = t9;
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t11 = (uintptr_t)t10;
    gm_l4 = t11;
    uint64_t t12 = gm_l4;
    void * t13 = gm_l2;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 48));
    uint64_t r15; bool o16 = __builtin_add_overflow(t12, t14, &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 398, 14);
    uint64_t t17 = r15;
    uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)7ULL), &r18);
    if (o19) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 398, 14);
    uint64_t t20 = r18;
    uint64_t t21 = gm_f_us_cuv01fp(((uint64_t)7ULL));
    uint64_t t22 = (uint64_t)~t21;
    uint64_t t23 = (uint64_t)(t20 & t22);
    uint64_t t24 = gm_l4;
    uint64_t x27 = t23;
    uint64_t r25 = (uint64_t)(x27 - t24); bool o26 = r25 > x27;
    if (o26) gm_trap("integer overflow in `-`", gm_srcpit8mdn0781q, 398, 12);
    uint64_t t28 = r25;
    gm_l5 = t28;
    uint64_t t29 = gm_l1;
    uint64_t t30 = gm_f_us_cuv01fp(t29);
    gm_l6 = t30;
    uint64_t t31 = gm_l1;
    uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
    if (t32) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint64_t t33 = gm_l5;
        uint64_t t34 = gm_l6;
        uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
        if (o36) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 400, 18);
        uint64_t t37 = r35;
        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t39 = (t37 > t38);
        gm_l8 = t39;
    }
    uint8_t t40 = gm_l8;
    if (t40) {
        void * t41 = gm_l0;
        uint64_t t42 = gm_l1;
        gm_b16_8 t43 = gm_f_tmp_next_dalgo1f((void *)NULL, cx, NULL, t41, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t43;
        goto gm_fret;
    }
    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t46 = gm_l5;
    uint64_t t47 = gm_l5;
    uint64_t t48 = gm_l6;
    uint64_t r49; bool o50 = __builtin_add_overflow(t47, t48, &r49);
    if (o50) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 401, 21);
    uint64_t t51 = r49;
    uint64_t t52 = (uintptr_t)t46;
    uint64_t t53 = (uintptr_t)t51;
    if (t52 > t53 || t53 > (uintptr_t)t45) gm_trap_slice(t52, t53, t45, gm_srcpit8mdn0781q, 401, 10);
    uint64_t t54 = ((uintptr_t)t51) - (uintptr_t)t46;
    gm_b16_8 t55;
    GM_ST(void *, (uint8_t *)&t55, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(t54));
    gm_l7 = t55;
    void * t56 = gm_l2;
    uint64_t t57 = gm_l5;
    uint64_t t58 = gm_l6;
    uint64_t r59; bool o60 = __builtin_add_overflow(t57, t58, &r59);
    if (o60) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 402, 14);
    uint64_t t61 = r59;
    GM_ST(uint64_t, (((uint8_t *)t56) + 48), t61);
    gm_b16_8 t62 = gm_l7;
    gm_f_fill_abmf5g5(t62, ((uint8_t)0ULL));
    gm_b16_8 t63 = gm_l7;
    F.ret = t63;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_unsupported_70vvk1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_70vvk1e F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b16_8 t6 = gm_f_format_46el73v((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t2, t3, t7);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_us_cuv01fp F;
    uint64_t gm_l0; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_vm_sub_uskpr78(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2) {
    struct gm_fr_vm_sub_uskpr78 F;
    void * gm_l0; /* m */
    gm_tbl8il92l97ut gm_l1; /* a */
    void * gm_l2; /* code */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tbl8il92l97ut t3 = gm_l1;
    void * t4 = gm_l2;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t5) + 24));
    gm_f_vm_run_j1mlbuk((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4, t6);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wr_word_npte9fs F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    uint64_t gm_l3; /* x */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint64_t gm_l7; /* x */
    uint64_t gm_l8; /* i */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 17));
    if (t11) {
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t13 = ((t12 == ((uint64_t)8ULL)));
        if (t13) {
            void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t15, gm_srcnqtpfma6qe4a, 336, 13);
            uint64_t t16 = gm_l2;
            uint8_t t17 = (uint8_t)t16;
            GM_ST(uint8_t, (((uint8_t *)t14) + (uintptr_t)((uint64_t)0ULL) * 1), t17);
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t19, gm_srcnqtpfma6qe4a, 337, 13);
            uint64_t t20 = gm_l2;
            unsigned __int128 n21 = (unsigned __int128)((uint64_t)8ULL);
            if (n21 >= 64) gm_trap_shift((uint64_t)n21, "u64", gm_srcnqtpfma6qe4a, 337, 21);
            uint64_t t22 = (uint64_t)(t20 >> (int)n21);
            uint8_t t23 = (uint8_t)t22;
            GM_ST(uint8_t, (((uint8_t *)t18) + (uintptr_t)((uint64_t)1ULL) * 1), t23);
            void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t25, gm_srcnqtpfma6qe4a, 338, 13);
            uint64_t t26 = gm_l2;
            unsigned __int128 n27 = (unsigned __int128)((uint64_t)16ULL);
            if (n27 >= 64) gm_trap_shift((uint64_t)n27, "u64", gm_srcnqtpfma6qe4a, 338, 21);
            uint64_t t28 = (uint64_t)(t26 >> (int)n27);
            uint8_t t29 = (uint8_t)t28;
            GM_ST(uint8_t, (((uint8_t *)t24) + (uintptr_t)((uint64_t)2ULL) * 1), t29);
            void * t30 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t31, gm_srcnqtpfma6qe4a, 339, 13);
            uint64_t t32 = gm_l2;
            unsigned __int128 n33 = (unsigned __int128)((uint64_t)24ULL);
            if (n33 >= 64) gm_trap_shift((uint64_t)n33, "u64", gm_srcnqtpfma6qe4a, 339, 21);
            uint64_t t34 = (uint64_t)(t32 >> (int)n33);
            uint8_t t35 = (uint8_t)t34;
            GM_ST(uint8_t, (((uint8_t *)t30) + (uintptr_t)((uint64_t)3ULL) * 1), t35);
            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t37, gm_srcnqtpfma6qe4a, 340, 13);
            uint64_t t38 = gm_l2;
            unsigned __int128 n39 = (unsigned __int128)((uint64_t)32ULL);
            if (n39 >= 64) gm_trap_shift((uint64_t)n39, "u64", gm_srcnqtpfma6qe4a, 340, 21);
            uint64_t t40 = (uint64_t)(t38 >> (int)n39);
            uint8_t t41 = (uint8_t)t40;
            GM_ST(uint8_t, (((uint8_t *)t36) + (uintptr_t)((uint64_t)4ULL) * 1), t41);
            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t43, gm_srcnqtpfma6qe4a, 341, 13);
            uint64_t t44 = gm_l2;
            unsigned __int128 n45 = (unsigned __int128)((uint64_t)40ULL);
            if (n45 >= 64) gm_trap_shift((uint64_t)n45, "u64", gm_srcnqtpfma6qe4a, 341, 21);
            uint64_t t46 = (uint64_t)(t44 >> (int)n45);
            uint8_t t47 = (uint8_t)t46;
            GM_ST(uint8_t, (((uint8_t *)t42) + (uintptr_t)((uint64_t)5ULL) * 1), t47);
            void * t48 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t49, gm_srcnqtpfma6qe4a, 342, 13);
            uint64_t t50 = gm_l2;
            unsigned __int128 n51 = (unsigned __int128)((uint64_t)48ULL);
            if (n51 >= 64) gm_trap_shift((uint64_t)n51, "u64", gm_srcnqtpfma6qe4a, 342, 21);
            uint64_t t52 = (uint64_t)(t50 >> (int)n51);
            uint8_t t53 = (uint8_t)t52;
            GM_ST(uint8_t, (((uint8_t *)t48) + (uintptr_t)((uint64_t)6ULL) * 1), t53);
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t55, gm_srcnqtpfma6qe4a, 343, 13);
            uint64_t t56 = gm_l2;
            unsigned __int128 n57 = (unsigned __int128)((uint64_t)56ULL);
            if (n57 >= 64) gm_trap_shift((uint64_t)n57, "u64", gm_srcnqtpfma6qe4a, 343, 21);
            uint64_t t58 = (uint64_t)(t56 >> (int)n57);
            uint8_t t59 = (uint8_t)t58;
            GM_ST(uint8_t, (((uint8_t *)t54) + (uintptr_t)((uint64_t)7ULL) * 1), t59);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t61 = ((t60 == ((uint64_t)1ULL)));
        if (t61) {
            void * t62 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t63, gm_srcnqtpfma6qe4a, 347, 13);
            uint64_t t64 = gm_l2;
            uint8_t t65 = (uint8_t)t64;
            GM_ST(uint8_t, (((uint8_t *)t62) + (uintptr_t)((uint64_t)0ULL) * 1), t65);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t67 = ((t66 == ((uint64_t)4ULL)));
        if (t67) {
            void * t68 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t69)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t69, gm_srcnqtpfma6qe4a, 351, 13);
            uint64_t t70 = gm_l2;
            uint8_t t71 = (uint8_t)t70;
            GM_ST(uint8_t, (((uint8_t *)t68) + (uintptr_t)((uint64_t)0ULL) * 1), t71);
            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t73, gm_srcnqtpfma6qe4a, 352, 13);
            uint64_t t74 = gm_l2;
            unsigned __int128 n75 = (unsigned __int128)((uint64_t)8ULL);
            if (n75 >= 64) gm_trap_shift((uint64_t)n75, "u64", gm_srcnqtpfma6qe4a, 352, 21);
            uint64_t t76 = (uint64_t)(t74 >> (int)n75);
            uint8_t t77 = (uint8_t)t76;
            GM_ST(uint8_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)1ULL) * 1), t77);
            void * t78 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t79)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t79, gm_srcnqtpfma6qe4a, 353, 13);
            uint64_t t80 = gm_l2;
            unsigned __int128 n81 = (unsigned __int128)((uint64_t)16ULL);
            if (n81 >= 64) gm_trap_shift((uint64_t)n81, "u64", gm_srcnqtpfma6qe4a, 353, 21);
            uint64_t t82 = (uint64_t)(t80 >> (int)n81);
            uint8_t t83 = (uint8_t)t82;
            GM_ST(uint8_t, (((uint8_t *)t78) + (uintptr_t)((uint64_t)2ULL) * 1), t83);
            void * t84 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t85, gm_srcnqtpfma6qe4a, 354, 13);
            uint64_t t86 = gm_l2;
            unsigned __int128 n87 = (unsigned __int128)((uint64_t)24ULL);
            if (n87 >= 64) gm_trap_shift((uint64_t)n87, "u64", gm_srcnqtpfma6qe4a, 354, 21);
            uint64_t t88 = (uint64_t)(t86 >> (int)n87);
            uint8_t t89 = (uint8_t)t88;
            GM_ST(uint8_t, (((uint8_t *)t84) + (uintptr_t)((uint64_t)3ULL) * 1), t89);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t91 = ((t90 == ((uint64_t)2ULL)));
        if (t91) {
            void * t92 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t93, gm_srcnqtpfma6qe4a, 358, 13);
            uint64_t t94 = gm_l2;
            uint8_t t95 = (uint8_t)t94;
            GM_ST(uint8_t, (((uint8_t *)t92) + (uintptr_t)((uint64_t)0ULL) * 1), t95);
            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t97, gm_srcnqtpfma6qe4a, 359, 13);
            uint64_t t98 = gm_l2;
            unsigned __int128 n99 = (unsigned __int128)((uint64_t)8ULL);
            if (n99 >= 64) gm_trap_shift((uint64_t)n99, "u64", gm_srcnqtpfma6qe4a, 359, 21);
            uint64_t t100 = (uint64_t)(t98 >> (int)n99);
            uint8_t t101 = (uint8_t)t100;
            GM_ST(uint8_t, (((uint8_t *)t96) + (uintptr_t)((uint64_t)1ULL) * 1), t101);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t102 = gm_l2;
        gm_l3 = t102;
        gm_l5 = ((uint64_t)0ULL);
        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l4 = t103;
        {
            for (;;) {
                uint64_t t104 = gm_l5;
                uint64_t t105 = gm_l4;
                uint8_t t106 = (t104 < t105);
                if (!t106) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t107 = gm_l5;
                            gm_l6 = t107;
                            void * t108 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t110 = gm_l6;
                            uint64_t t111 = gm_l3;
                            uint8_t t112 = (uint8_t)t111;
                            GM_ST(uint8_t, (((uint8_t *)t108) + (uintptr_t)t110 * 1), t112);
                            uint64_t t113 = gm_l3;
                            unsigned __int128 n114 = (unsigned __int128)((uint64_t)8ULL);
                            if (n114 >= 64) gm_trap_shift((uint64_t)n114, "u64", gm_srcnqtpfma6qe4a, 365, 13);
                            uint64_t t115 = (uint64_t)(t113 >> (int)n114);
                            gm_l3 = t115;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcnqtpfma6qe4a, 363, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t116 = gm_l5;
                uint64_t t117 = (uint64_t)((uint64_t)t116 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t117;
            }
        }
gm_lb1:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t118 = gm_l2;
    gm_l7 = t118;
    uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t119;
    {
        for (;;) {
            uint64_t t120 = gm_l8;
            uint8_t t121 = (t120 > ((uint64_t)0ULL));
            if (!t121) {
                goto gm_lb6;
            }
            {
                uint64_t t122 = gm_l8;
                uint64_t x125 = t122;
                uint64_t r123 = (uint64_t)(x125 - ((uint64_t)1ULL)); bool o124 = r123 > x125;
                if (o124) gm_trap("integer overflow in `-`", gm_srcnqtpfma6qe4a, 372, 9);
                uint64_t t126 = r123;
                gm_l8 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t129 = gm_l8;
                if ((uintptr_t)t129 >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)t129, t128, gm_srcnqtpfma6qe4a, 373, 9);
                uint64_t t130 = gm_l7;
                uint8_t t131 = (uint8_t)t130;
                GM_ST(uint8_t, (((uint8_t *)t127) + (uintptr_t)t129 * 1), t131);
                uint64_t t132 = gm_l7;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)8ULL);
                if (n133 >= 64) gm_trap_shift((uint64_t)n133, "u64", gm_srcnqtpfma6qe4a, 374, 9);
                uint64_t t134 = (uint64_t)(t132 >> (int)n133);
                gm_l7 = t134;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_gen_bytes_bvo3jme(void * a0, gm_t9rfq1ocel0om a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_gen_bytes_bvo3jme F;
    void * gm_l0; /* regs */
    gm_t9rfq1ocel0om gm_l1; /* a */
    uint32_t gm_l2; /* at */
    uint32_t gm_l3; /* size */
    uint32_t gm_l4; /* r */
    GM_STACK_CHECK_SHALLOW(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l5;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)1ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            gm_l2 = t7;
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)&gm_l1) + 4) + 4));
            gm_l3 = t8;
            void * t9 = gm_l0;
            uint32_t t10 = gm_l2;
            uint64_t t11 = (uint64_t)t10;
            void * t12 = gm_f_fat_pnqciib(t9, t11);
            uint32_t t13 = gm_l3;
            uint64_t t14 = ((uintptr_t)t13) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t15;
            GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t12 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
            gm_l5 = t15;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
            if (!t17) {
                goto gm_lb3;
            }
            uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            gm_l4 = t18;
            void * t19 = gm_l0;
            uint32_t t20 = gm_l4;
            uint64_t t21 = (uint64_t)t20;
            uint64_t r22; bool o23 = __builtin_mul_overflow(t21, ((uint64_t)8ULL), &r22);
            if (o23) gm_trap("integer overflow in `*`", gm_srckqas99ada0fa, 90, 26);
            uint64_t t24 = r22;
            void * t25 = gm_f_fat_pnqciib(t19, t24);
            uint64_t t26 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t27;
            GM_ST(void *, (uint8_t *)&t27, (void *)(((uint8_t *)t25 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(t26));
            gm_l5 = t27;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 88, 50);
    }
gm_lb1:;
    gm_b16_8 t28 = gm_l5;
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_gen_emit_91g8h4i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2, const void * a3, gm_b16_8 a4, gm_b16_8 a5) {
    struct gm_fr_gen_emit_91g8h4i F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* cx */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_b16_8 gm_l4; /* sv */
    gm_b16_8 gm_l5; /* data */
    uint64_t gm_l6; /* addr */
    gm_t2lqu8jsj511d gm_l7; /* mk */
    gm_b16_8 gm_l8; /* sl */
    gm_tpmdr2hmdhsqr gm_l9; /* args */
    gm_t88rcucg1b7uk gm_l10; /* sty */
    gm_tiilmfd16v3fc gm_l11; /* effect_ */
    uint32_t gm_l12; /* op */
    gm_tcfa6l7reoosn gm_l13; /* r */
    GM_STACK_CHECK(&F, 787u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t833u93mr4iob gm_l14;
    {
        void * t5 = gm_l0;
        gm_tl874t2atnlh3 t6 = gm_l2;
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t8 = (uint64_t)t7;
        gm_t9qkh0rsooc8d t9;
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)1ULL));
        gm_f_alloc_mem_0vu6kcs((void *)&gm_l14, (void *)NULL, cx, NULL, t5, t6, t8, ((uint64_t)1ULL), t9, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (t10) {
    } else {
        gm_t76123gfet73g t11 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l14) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t11);
        goto gm_fdone;
    }
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
    gm_l6 = t12;
    {
        void * t13 = gm_l0;
        void * t14 = (void *)(((uint8_t *)t13) + 112);
        uint64_t t15 = gm_l6;
        gm_b16_8 t16 = gm_l5;
        gm_tgfdnufetdnfc t17;
        gm_f_init_9fuf99v((void *)&t17, t14, t15, t16);
    }
    void * t18 = gm_l0;
    gm_t2lqu8jsj511d t19 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t18));
    gm_l7 = t19;
    void * t20 = gm_l0;
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 104));
    uint64_t r23; bool o24 = __builtin_mul_overflow(((uint64_t)2ULL), t22, &r23);
    if (o24) gm_trap("integer overflow in `*`", gm_srckqas99ada0fa, 309, 17);
    uint64_t t25 = r23;
    gm_b16_8 t26 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t20, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t26;
    void * t27 = gm_l0;
    gm_b16_8 t28 = gm_l8;
    uint64_t t29 = gm_l6;
    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t31 = (uint64_t)t30;
    gm_f_put_slice_ko14loi(t27, t28, t29, t31);
    gm_b16_8 t32 = gm_l8;
    gm_tpmdr2hmdhsqr t33;
    GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t32);
    gm_l9 = t33;
    {
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)a3) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
            if (!t35) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a3) + 8));
            gm_l10 = t36;
            void * t37 = gm_l0;
            uint32_t t38 = gm_l1;
            gm_tl874t2atnlh3 t39 = gm_l2;
            gm_b16_8 t40 = gm_l4;
            gm_t88rcucg1b7uk t41 = gm_l10;
            void * t42 = (void *)((uint8_t *)&gm_l9);
            uint64_t t43 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t44;
            GM_ST(void *, (uint8_t *)&t44, (void *)(((uint8_t *)t42 + (uintptr_t)((uint64_t)0ULL) * 16)));
            GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(t43));
            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
            gm_b16_8 t46 = gm_f_empty_slice_ijtp9lo();
            gm_f_call_value_fm9m0cc((void *)&gm_l13, (void *)NULL, cx, NULL, t37, t38, t39, t40, t41, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)a3) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)1ULL));
            if (!t48) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l11), (((uint8_t *)a3) + 8), 24);
            }
            uint32_t t49 = GM_LD(uint32_t, ((((uint8_t *)a3) + 8) + 24));
            gm_l12 = t49;
            {
                void * t50 = gm_l0;
                uint32_t t51 = gm_l1;
                gm_tl874t2atnlh3 t52 = gm_l2;
                void * t53 = (void *)((uint8_t *)&gm_l11);
                uint32_t t54 = gm_l12;
                void * t55 = (void *)((uint8_t *)&gm_l9);
                uint64_t t56 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t57;
                GM_ST(void *, (uint8_t *)&t57, (void *)(((uint8_t *)t55 + (uintptr_t)((uint64_t)0ULL) * 16)));
                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(t56));
                gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                gm_b16_8 t59 = gm_f_empty_slice_ijtp9lo();
                gm_f_perform_4kn6797((void *)&gm_l13, (void *)NULL, cx, NULL, t50, t51, t52, t53, t54, t58, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 312, 10);
    }
gm_lb1:;
    void * t60 = gm_l0;
    gm_t2lqu8jsj511d t61 = gm_l7;
    gm_f_release_jn5kqdi(t60, GM_CONV(gm_csc7lc6jlkqkuq, t61));
    void * t62 = gm_l0;
    void * t63 = (void *)(((uint8_t *)t62) + 112);
    uint64_t t64 = gm_l6;
    uint8_t t65 = gm_f_kill_3kcavfd((void *)NULL, cx, NULL, t63, t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l13), 32);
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
__attribute__((aligned(4))) void gm_f_gen_fiber_nhmvpkp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6, gm_b16_8 a7) {
    struct gm_fr_gen_fiber_nhmvpkp F;
    void * gm_l0; /* m */
    void * gm_l1; /* fr */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_b16_8 gm_l3; /* fb */
    gm_t88rcucg1b7uk gm_l4; /* fty */
    gm_b16_8 gm_l5; /* ab */
    gm_b16_8 gm_l6; /* sb */
    gm_b16_8 gm_l7; /* dst */
    gm_tbl8il92l97ut gm_l8; /* inst */
    gm_tn68el8d14vku gm_l9; /* key */
    void * gm_l10; /* w */
    gm_b16_8 gm_l11; /* f */
    gm_b16_8 gm_l12; /* arg */
    uint32_t gm_l14; /* id */
    GM_STACK_CHECK(&F, 1088u);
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
    gm_tcfa6l7reoosn gm_l15;
    void * gm_l16;
    void * gm_l17;
    void * gm_l18;
    {
        void * t2 = gm_l0;
        gm_tl874t2atnlh3 t3 = gm_l2;
        gm_b16_8 t4 = gm_l6;
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
        gm_f_check_stack_eei454t((void *)&gm_l15, (void *)NULL, cx, NULL, t2, t3, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t6) {
    } else {
        gm_t76123gfet73g t7 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l15) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t7);
        goto gm_fdone;
    }
    void * t8 = gm_l1;
    uint8_t t9 = (uint8_t)(((((uint8_t *)t8) + 176))[16] != 0);
    if (t9) {
        gm_tbl8il92l97ut t10 = GM_LD(gm_tbl8il92l97ut, (((uint8_t *)t8) + 176));
        gm_l8 = t10;
    } else {
        void * t11 = gm_l0;
        gm_tl874t2atnlh3 t12 = gm_l2;
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s2ef11ime8o01));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(41));
        gm_t76123gfet73g t14;
        gm_f_trap_qh84l9d((void *)&t14, (void *)NULL, cx, NULL, t11, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    void * t15 = GM_LD(void *, ((uint8_t *)&gm_l8));
    uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)t15));
    uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
    gm_tn68el8d14vku t18;
    GM_ST(uint32_t, (uint8_t *)&t18 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t18 + 0), t16);
    GM_ST(uint32_t, ((uint8_t *)&t18 + 8), t17);
    gm_l9 = t18;
    void * t19 = gm_l0;
    gm_tn68el8d14vku t20 = gm_l9;
    void * t21 = gm_f_with_rec_2eah8tp(t19, GM_CONV(gm_csff7attl2ehc5, t20));
    gm_l16 = t21;
    uint8_t t22 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
    if (t22) {
        void * t23 = GM_LD(void *, ((uint8_t *)&gm_l16));
        gm_l10 = t23;
    } else {
        void * t24 = gm_l0;
        gm_tl874t2atnlh3 t25 = gm_l2;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_s64eu4ogr34e2));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(61));
        gm_t76123gfet73g t27;
        gm_f_trap_qh84l9d((void *)&t27, (void *)NULL, cx, NULL, t24, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t27);
        goto gm_fdone;
    }
    {
        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t29 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, t28, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kv68sf5221h)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t29;
    }
    gm_b16_8 t30 = gm_l11;
    gm_b16_8 t31 = gm_l3;
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
    gm_f_copy_from_f7j6p05(t30, t32);
    {
        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t34 = (t33 > ((uint64_t)1ULL) ? t33 : ((uint64_t)1ULL));
        gm_b16_8 t35 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, t34, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k031v9njpim)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t35;
    }
    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l12));
    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t39 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t40 = (uintptr_t)t38;
    if (t39 > t40 || t40 > (uintptr_t)t37) gm_trap_slice(t39, t40, t37, gm_srckqas99ada0fa, 330, 5);
    uint64_t t41 = ((uintptr_t)t38) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t42;
    GM_ST(void *, (uint8_t *)&t42, (void *)(((uint8_t *)t36 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(t41));
    gm_b16_8 t43 = gm_l5;
    gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
    gm_f_copy_from_f7j6p05(t42, t44);
    {
        gm_b16_8 t45 = gm_l11;
        gm_t88rcucg1b7uk t46 = gm_l4;
        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l12));
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
        uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t50 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t51 = (uintptr_t)t49;
        if (t50 > t51 || t51 > (uintptr_t)t48) gm_trap_slice(t50, t51, t48, gm_srckqas99ada0fa, 331, 33);
        uint64_t t52 = ((uintptr_t)t49) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t53;
        GM_ST(void *, (uint8_t *)&t53, (void *)(((uint8_t *)t47 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(t52));
        void * t54 = gm_l10;
        uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)t54) + 64));
        void * t56 = gm_l10;
        gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 112));
        gm_tonn1ba3fjh5g t58;
        GM_ST(uint32_t, (uint8_t *)&t58 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t45);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t58 + 16), t46);
        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 24), t53);
        GM_ST(uint32_t, ((uint8_t *)&t58 + 40), t55);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t58 + 44), t57);
        GM_ST(uint8_t, (uint8_t *)&F.l13 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&F.l13 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&F.l13 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&F.l13 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tonn1ba3fjh5g, ((uint8_t *)&F.l13 + 8), t58);
    }
    {
        void * t59 = gm_l0;
        gm_tn68el8d14vku t60 = gm_l9;
        gm_tn68el8d14vku t61 = gm_l9;
        gm_b16_8 t62 = gm_l6;
        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
        gm_tl2g3fsjpi9op t64;
        GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t64 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t64 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t64 + 8), t61);
        uint32_t t65 = gm_f_new_fiber_39221jf((void *)NULL, cx, NULL, t59, t60, &(*(gm_t8dl9beiqk70v *)((uint8_t *)&F.l13)), &t64, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t65;
    }
    void * t66 = gm_l0;
    gm_tn68el8d14vku t67 = gm_l9;
    void * t68 = gm_f_with_rec_2eah8tp(t66, GM_CONV(gm_csff7attl2ehc5, t67));
    gm_l18 = t68;
    uint8_t t69 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l18)) != 0);
    if (t69) {
        void * t70 = GM_LD(void *, ((uint8_t *)&gm_l18));
        gm_l17 = t70;
    } else {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t71 = gm_l17;
    void * t72 = (void *)(((uint8_t *)t71) + 24);
    uint32_t t73 = gm_l14;
    gm_b0_1 t74 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t72, t73);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t75 = gm_l0;
    gm_b16_8 t76 = gm_l7;
    uint32_t t77 = gm_l14;
    gm_f_put_cont_vgnbja2(t75, t76, t77, ((uint64_t)1ULL));
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
extern __attribute__((aligned(4))) uint64_t gm_f_gen_index_o6g9ar2(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_gen_up_6h27fuu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3, void * a4) {
    struct gm_fr_gen_up_6h27fuu F;
    void * gm_l0; /* m */
    void * gm_l1; /* code */
    void * gm_l2; /* regs */
    uint32_t gm_l3; /* levels */
    void * gm_l4; /* n */
    void * gm_l5; /* e */
    GM_STACK_CHECK(&F, 314u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l6;
    gm_tqheog0s00pcc gm_l7;
    void * gm_l8;
    void * t2 = gm_l2;
    void * t3 = gm_l1;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 88));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t2) + (uintptr_t)t4 * 8));
    uint64_t t6 = gm_f_us_cuv01fp(t5);
    void * t7 = GM_INT_TO_PTR(t6);
    gm_l6 = t7;
    uint8_t t8 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
    if (t8) {
        void * t9 = GM_LD(void *, ((uint8_t *)&gm_l6));
        gm_l5 = t9;
    } else {
        void * t10 = gm_l0;
        void * t11 = gm_l4;
        gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 72));
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sco971hnpq7nk));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(48));
        gm_t76123gfet73g t14;
        gm_f_trap_qh84l9d((void *)&t14, (void *)NULL, cx, NULL, t10, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqheog0s00pcc *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqheog0s00pcc *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqheog0s00pcc *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tqheog0s00pcc *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tqheog0s00pcc *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    void * t15 = gm_l5;
    uint32_t t16 = gm_l3;
    uint32_t x19 = t16;
    uint32_t r17 = (uint32_t)(x19 - ((uint32_t)1ULL)); bool o18 = r17 > x19;
    if (o18) gm_trap("integer overflow in `-`", gm_srckqas99ada0fa, 411, 17);
    uint32_t t20 = r17;
    void * t21 = gm_f_frame_up_ghkkuqg(t15, t20);
    gm_l8 = t21;
    uint8_t t22 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
    if (t22) {
        void * t23 = GM_LD(void *, ((uint8_t *)&gm_l8));
        GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l7 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l7 + 24, 0);
        ((uint8_t *)&gm_l7)[0] = 0;
        GM_ST(void *, ((uint8_t *)&gm_l7 + 8), t23);
    } else {
        void * t24 = gm_l0;
        void * t25 = gm_l4;
        gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 72));
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sco971hnpq7nk));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(48));
        gm_t76123gfet73g t28;
        gm_f_trap_qh84l9d((void *)&t28, (void *)NULL, cx, NULL, t24, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
        ((uint8_t *)&gm_l7)[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l7 + 8), t28);
    }
    memmove(gm_out, ((uint8_t *)&gm_l7), 32);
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
__attribute__((aligned(4))) void gm_f_gen_write_1pcgnkv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2, const void * a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6, uint8_t a7, gm_b16_8 a8) {
    struct gm_fr_gen_write_1pcgnkv F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* cx */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_b16_8 gm_l4; /* pieces */
    gm_b16_8 gm_l5; /* specs */
    gm_b16_8 gm_l6; /* tys */
    uint8_t gm_l7; /* table */
    gm_b16_8 gm_l8; /* v */
    uint64_t gm_l9; /* first */
    gm_b16_8 gm_l10; /* sv */
    gm_b16_8 gm_l11; /* vals */
    gm_b16_8 gm_l12; /* ps */
    gm_b16_8 gm_l13; /* ss */
    gm_th2lqbo77pvsc gm_l14; /* index */
    uint64_t gm_l15; /* k */
    void * gm_l16; /* t */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    uint64_t gm_l20; /* j */
    gm_b16_8 gm_l21; /* ix */
    uint8_t gm_l23; /* custom */
    gm_tl572d7579hns gm_l24; /* r */
    gm_b16_8 gm_l25; /* msg */
    GM_STACK_CHECK(&F, 1743u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_l8 = a8;
    uint8_t gm_l26;
    uint8_t gm_l27;
    gm_tcfa6l7reoosn gm_l28;
    uint8_t gm_l29;
    gm_tcfa6l7reoosn gm_l30;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)a3) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)0ULL));
            if (!t14) {
                goto gm_lb2;
            }
            gm_l26 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l26 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 272, 23);
    }
gm_lb1:;
    uint8_t t15 = gm_l26;
    if (t15) {
        gm_l9 = ((uint64_t)1ULL);
    } else {
        gm_l9 = ((uint64_t)0ULL);
    }
    uint64_t t16 = gm_l9;
    uint8_t t17 = ((t16 == ((uint64_t)1ULL)));
    if (t17) {
        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l8));
        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t19, gm_srckqas99ada0fa, 273, 33);
        gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)t18) + (uintptr_t)((uint64_t)0ULL) * 16));
        gm_l10 = t20;
    } else {
        gm_b16_8 t21 = gm_f_empty_slice_ijtp9lo();
        gm_l10 = t21;
    }
    void * t22 = GM_LD(void *, ((uint8_t *)&gm_l8));
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
    uint64_t t24 = gm_l9;
    uint64_t t25 = gm_l9;
    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint64_t r27; bool o28 = __builtin_add_overflow(t25, t26, &r27);
    if (o28) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 274, 22);
    uint64_t t29 = r27;
    uint64_t t30 = (uintptr_t)t24;
    uint64_t t31 = (uintptr_t)t29;
    if (t30 > t31 || t31 > (uintptr_t)t23) gm_trap_slice(t30, t31, t23, gm_srckqas99ada0fa, 274, 13);
    uint64_t t32 = ((uintptr_t)t29) - (uintptr_t)t24;
    gm_b16_8 t33;
    GM_ST(void *, (uint8_t *)&t33, (void *)(((uint8_t *)t22 + (uintptr_t)t24 * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(t32));
    gm_l11 = t33;
    gm_b16_8 t34 = gm_l4;
    gm_l12 = t34;
    gm_b16_8 t35 = gm_l5;
    gm_l13 = t35;
    {
        memset(&gm_l14, 0, sizeof gm_l14);
    }
    uint8_t t36 = gm_l7;
    if (t36) {
        void * t37 = gm_l0;
        void * t38 = GM_LD(void *, ((uint8_t *)&gm_l8));
        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        uint64_t t40 = gm_l9;
        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint64_t r42; bool o43 = __builtin_add_overflow(t40, t41, &r42);
        if (o43) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 279, 26);
        uint64_t t44 = r42;
        if ((uintptr_t)t44 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t44, t39, gm_srckqas99ada0fa, 279, 24);
        gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t38) + (uintptr_t)t44 * 16));
        gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
        uint64_t t47 = gm_f_rd_word_8flcq6o(t37, t46);
        gm_l15 = t47;
        uint64_t t48 = gm_l15;
        uint8_t t49 = ((t48 == ((uint64_t)0ULL)));
        if (t49) {
            gm_l27 = ((uint8_t)1);
        } else {
            uint64_t t50 = gm_l15;
            void * t51 = gm_l0;
            uint64_t t52 = GM_LD(uint64_t, ((((uint8_t *)t51) + 1296) + 8));
            uint64_t t53 = (uint64_t)t52;
            uint8_t t54 = (t50 > t53);
            gm_l27 = t54;
        }
        uint8_t t55 = gm_l27;
        if (t55) {
            void * t56 = gm_l0;
            gm_tl874t2atnlh3 t57 = gm_l2;
            gm_b16_8 t58;
            GM_ST(void *, (uint8_t *)&t58, (void *)(gm_sctncmc9osip3));
            GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(46));
            gm_t76123gfet73g t59;
            gm_f_trap_qh84l9d((void *)&t59, (void *)NULL, cx, NULL, t56, t57, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t59);
            goto gm_fdone;
        }
        void * t60 = gm_l0;
        void * t61 = GM_LD(void *, (((uint8_t *)t60) + 1296));
        uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t60) + 1296) + 8));
        uint64_t t63 = gm_l15;
        uint64_t t64 = gm_f_us_cuv01fp(t63);
        uint64_t x67 = t64;
        uint64_t r65 = (uint64_t)(x67 - ((uint64_t)1ULL)); bool o66 = r65 > x67;
        if (o66) gm_trap("integer overflow in `-`", gm_srckqas99ada0fa, 281, 26);
        uint64_t t68 = r65;
        if ((uintptr_t)t68 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t68, t62, gm_srckqas99ada0fa, 281, 14);
        void * t69 = GM_LD(void *, (((uint8_t *)t61) + (uintptr_t)t68 * 8));
        gm_l16 = t69;
        void * t70 = gm_l16;
        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)t70));
        gm_l12 = t71;
        void * t72 = gm_l16;
        gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)t72) + 16));
        gm_l13 = t73;
        void * t74 = gm_l16;
        gm_b16_8 t75 = GM_LD(gm_b16_8, (((uint8_t *)t74) + 32));
        GM_ST(uint8_t, (uint8_t *)&gm_l14 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l14 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l14 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l14), t75);
        ((uint8_t *)&gm_l14)[16] = 1;
    }
    gm_l18 = ((uint64_t)0ULL);
    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
    gm_l17 = t76;
    {
        for (;;) {
            uint64_t t78 = gm_l18;
            uint64_t t79 = gm_l17;
            uint8_t t80 = (t78 < t79);
            if (!t80) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t83 = gm_l18;
                        gm_l19 = t83;
                        {
                            void * t85 = GM_LD(void *, ((uint8_t *)&gm_l12));
                            uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint64_t t87 = gm_l19;
                            uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t85) + (uintptr_t)t87 * 16) + 8));
                            uint8_t t89 = (t88 > ((uint64_t)0ULL));
                            if (t89) {
                                {
                                    void * t90 = gm_l0;
                                    uint32_t t91 = gm_l1;
                                    gm_tl874t2atnlh3 t92 = gm_l2;
                                    gm_b16_8 t93 = gm_l10;
                                    gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
                                    void * t95 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint64_t t97 = gm_l19;
                                    gm_b16_8 t98 = GM_LD(gm_b16_8, (((uint8_t *)t95) + (uintptr_t)t97 * 16));
                                    gm_tcgnlqgmuvh2q t99 = GM_LD(gm_tcgnlqgmuvh2q, ((uint8_t *)a3));
                                    gm_f_gen_emit_91g8h4i((void *)&gm_l28, (void *)NULL, cx, NULL, t90, t91, t92, &t99, t94, t98);
                                    if (gm_unw.kind) {
                                        goto gm_ll82;
                                    }
                                }
                                uint8_t t100 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
                                if (t100) {
                                } else {
                                    gm_t76123gfet73g t101 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l28) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t101);
                                    goto gm_fdone;
                                }
                            }
                            uint64_t t102 = gm_l19;
                            gm_l20 = t102;
                            {
                                {
                                    uint8_t t103 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                                    if (!t103) {
                                        goto gm_lb11;
                                    }
                                    gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                                    gm_l21 = t104;
                                    uint64_t t105 = gm_l19;
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint8_t t107 = (t105 >= t106);
                                    if (t107) {
                                        goto gm_lb6;
                                    }
                                    void * t108 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                    uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                    uint64_t t110 = gm_l19;
                                    if ((uintptr_t)t110 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t110, t109, gm_srckqas99ada0fa, 291, 23);
                                    uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)t108) + (uintptr_t)t110 * 4));
                                    uint64_t t112 = (uint64_t)t111;
                                    gm_l20 = t112;
                                    goto gm_lb10;
                                }
gm_lb11:;
                                uint64_t t113 = gm_l19;
                                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                uint8_t t115 = (t113 >= t114);
                                if (t115) {
                                    goto gm_lb6;
                                }
                            }
gm_lb10:;
                            gm_trqfvmjtt4sij t116;
                            gm_f_list_uvfu1k1((void *)&t116, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll82;
                            }
                            F.l22 = t116;
                            uint64_t t117 = gm_l19;
                            uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t119 = (t117 < t118);
                            if (t119) {
                                void * t120 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t122 = gm_l19;
                                void * t123 = (void *)(((uint8_t *)t120) + (uintptr_t)t122 * 24);
                                uint8_t t124 = gm_f_is_default_spec_cdd8jng(t123);
                                uint8_t t125 = (uint8_t)!t124;
                                gm_l29 = t125;
                            } else {
                                gm_l29 = ((uint8_t)0);
                            }
                            uint8_t t126 = gm_l29;
                            gm_l23 = t126;
                            uint8_t t127 = gm_l23;
                            if (t127) {
                                void * t128 = gm_l0;
                                void * t129 = (void *)((uint8_t *)&F.l22);
                                void * t130 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint64_t t132 = gm_l20;
                                if ((uintptr_t)t132 >= (uintptr_t)(t131)) gm_trap_index((uintptr_t)t132, t131, gm_srckqas99ada0fa, 298, 47);
                                gm_t88rcucg1b7uk t133 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t130) + (uintptr_t)t132 * 4));
                                void * t134 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                uint64_t t136 = gm_l20;
                                if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srckqas99ada0fa, 298, 55);
                                gm_b16_8 t137 = GM_LD(gm_b16_8, (((uint8_t *)t134) + (uintptr_t)t136 * 16));
                                void * t138 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t140 = gm_l19;
                                if ((uintptr_t)t140 >= (uintptr_t)(t139)) gm_trap_index((uintptr_t)t140, t139, gm_srckqas99ada0fa, 298, 65);
                                void * t141 = (void *)(((uint8_t *)t138) + (uintptr_t)t140 * 24);
                                gm_f_format_spec_7aph60t((void *)&gm_l24, (void *)NULL, cx, NULL, t128, t129, t133, t137, t141);
                                if (gm_unw.kind) {
                                    goto gm_ld84_1;
                                }
                            } else {
                                void * t142 = gm_l0;
                                void * t143 = (void *)((uint8_t *)&F.l22);
                                void * t144 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint64_t t146 = gm_l20;
                                if ((uintptr_t)t146 >= (uintptr_t)(t145)) gm_trap_index((uintptr_t)t146, t145, gm_srckqas99ada0fa, 298, 98);
                                gm_t88rcucg1b7uk t147 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t144) + (uintptr_t)t146 * 4));
                                void * t148 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                uint64_t t150 = gm_l20;
                                if ((uintptr_t)t150 >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)t150, t149, gm_srckqas99ada0fa, 298, 106);
                                gm_b16_8 t151 = GM_LD(gm_b16_8, (((uint8_t *)t148) + (uintptr_t)t150 * 16));
                                gm_f_format_value_vmle7qr((void *)&gm_l24, (void *)NULL, cx, NULL, t142, t143, t147, t151, ((uint8_t)1));
                                if (gm_unw.kind) {
                                    goto gm_ld84_1;
                                }
                            }
                            uint8_t t152 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
                            if (t152) {
                            } else {
                                gm_b16_8 t153 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 8));
                                gm_l25 = t153;
                                {
                                    void * t154 = gm_l0;
                                    gm_tl874t2atnlh3 t155 = gm_l2;
                                    gm_b16_8 t156 = gm_l25;
                                    gm_t76123gfet73g t157;
                                    gm_f_trap_qh84l9d((void *)&t157, (void *)NULL, cx, NULL, t154, t155, t156);
                                    if (gm_unw.kind) {
                                        goto gm_ld84_1;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                    ((uint8_t *)&F.ret)[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t157);
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                    goto gm_ld84_1;
                                }
                            }
                            uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                            uint8_t t159 = (t158 > ((uint64_t)0ULL));
                            if (t159) {
                                {
                                    void * t160 = gm_l0;
                                    uint32_t t161 = gm_l1;
                                    gm_tl874t2atnlh3 t162 = gm_l2;
                                    gm_b16_8 t163 = gm_l10;
                                    gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&t163));
                                    gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
                                    gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&t165));
                                    gm_tcgnlqgmuvh2q t167 = GM_LD(gm_tcgnlqgmuvh2q, ((uint8_t *)a3));
                                    gm_f_gen_emit_91g8h4i((void *)&gm_l30, (void *)NULL, cx, NULL, t160, t161, t162, &t167, t164, t166);
                                    if (gm_unw.kind) {
                                        goto gm_ld84_1;
                                    }
                                }
                                uint8_t t168 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                if (t168) {
                                } else {
                                    gm_t76123gfet73g t169 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l30) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                    ((uint8_t *)&F.ret)[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t169);
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                    goto gm_ld84_1;
                                }
                            }
                        }
                        {
                            void * t171 = (void *)((uint8_t *)&F.l22);
                            gm_f_deinit_r70pji5(t171);
                        }
                        goto gm_ls172;
gm_ld84_1:;
                        {
                            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                            void * t174 = (void *)((uint8_t *)&F.l22);
                            gm_f_deinit_r70pji5(t174);
                            gm_unw = gm_saved;
                        }
                        goto gm_ll82;
gm_ls172:;
gm_lb9:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 286, 5);
                }
                goto gm_ls175;
gm_ll82:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741830) {
                gm_unw.kind = GM_NONE; goto gm_lb7; }
                goto gm_ll81;
gm_ls175:;
gm_lb7:;
            }
            goto gm_ls176;
gm_ll81:;
            if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741829) {
            gm_unw.kind = GM_NONE; goto gm_lb6; }
            goto gm_ll77;
gm_ls176:;
gm_lb6:;
            uint64_t t177 = gm_l18;
            uint64_t t178 = (uint64_t)((uint64_t)t177 + (uint64_t)((uint64_t)1ULL));
            gm_l18 = t178;
        }
    }
    goto gm_ls179;
gm_ll77:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741827) {
    gm_unw.kind = GM_NONE; goto gm_lb4; }
    goto gm_lad;
gm_ls179:;
gm_lb4:;
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_slot_d_q5v1jqa(void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) void gm_f_up_get_n03r5d3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, void * a5) {
    struct gm_fr_up_get_n03r5d3 F;
    void * gm_l0; /* m */
    void * gm_l1; /* up */
    uint32_t gm_l2; /* l */
    uint32_t gm_l3; /* rel */
    gm_b16_8 gm_l4; /* dst */
    void * gm_l5; /* n */
    uint64_t gm_l6; /* i */
    uint64_t gm_l7; /* o */
    uint64_t gm_l8; /* addr */
    GM_STACK_CHECK(&F, 605u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t833u93mr4iob gm_l9;
    gm_tcfa6l7reoosn gm_l10;
    uint32_t t4 = gm_l2;
    uint64_t t5 = (uint64_t)t4;
    gm_l6 = t5;
    {
        {
            void * t6 = gm_l1;
            void * t7 = GM_LD(void *, (((uint8_t *)t6) + 64));
            uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t6) + 64) + 8));
            uint64_t t9 = gm_l6;
            if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srckqas99ada0fa, 417, 8);
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t7) + (uintptr_t)t9 * 8));
            uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l1;
            void * t13 = GM_LD(void *, (((uint8_t *)t12) + 16));
            void * t14 = GM_LD(void *, (((uint8_t *)t13) + 112));
            uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 112) + 8));
            uint64_t t16 = gm_l6;
            if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srckqas99ada0fa, 417, 31);
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
            uint8_t t18 = (uint8_t)!t17;
            if (!t18) {
                goto gm_lb2;
            }
            void * t19 = gm_l1;
            void * t20 = GM_LD(void *, (((uint8_t *)t19) + 16));
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 64));
            uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 64) + 8));
            uint64_t t23 = gm_l6;
            if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srckqas99ada0fa, 418, 17);
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t21) + (uintptr_t)t23 * 8));
            uint64_t t25 = gm_f_us_cuv01fp(t24);
            uint32_t t26 = gm_l3;
            uint64_t t27 = (uint64_t)t26;
            uint64_t r28; bool o29 = __builtin_add_overflow(t25, t27, &r28);
            if (o29) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 418, 14);
            uint64_t t30 = r28;
            gm_l7 = t30;
            gm_b16_8 t31 = gm_l4;
            void * t32 = gm_l1;
            void * t33 = GM_LD(void *, (((uint8_t *)t32) + 48));
            uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t32) + 48) + 8));
            uint64_t t35 = gm_l7;
            uint64_t t36 = gm_l7;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t r38; bool o39 = __builtin_add_overflow(t36, t37, &r38);
            if (o39) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 419, 35);
            uint64_t t40 = r38;
            uint64_t t41 = (uintptr_t)t35;
            uint64_t t42 = (uintptr_t)t40;
            if (t41 > t42 || t42 > (uintptr_t)t34) gm_trap_slice(t41, t42, t34, gm_srckqas99ada0fa, 419, 23);
            uint64_t t43 = ((uintptr_t)t40) - (uintptr_t)t35;
            gm_b16_8 t44;
            GM_ST(void *, (uint8_t *)&t44, (void *)(((uint8_t *)t33 + (uintptr_t)t35 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(t43));
            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
            gm_f_copy_from_f7j6p05(t31, t45);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t46 = gm_l0;
        void * t47 = gm_l5;
        gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t47) + 72));
        void * t49 = gm_l1;
        uint32_t t50 = gm_l2;
        gm_f_local_addr_o51qq3k((void *)&gm_l9, (void *)NULL, cx, NULL, t46, t48, t49, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t51 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t51) {
    } else {
        gm_t76123gfet73g t52 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l9) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t52);
        goto gm_fdone;
    }
    uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
    gm_l8 = t53;
    {
        void * t54 = gm_l0;
        void * t55 = gm_l5;
        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 72));
        uint64_t t57 = gm_l8;
        uint32_t t58 = gm_l3;
        uint64_t t59 = (uint64_t)t58;
        uint64_t r60; bool o61 = __builtin_add_overflow(t57, t59, &r60);
        if (o61) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 423, 27);
        uint64_t t62 = r60;
        gm_b16_8 t63 = gm_l4;
        gm_f_load_at_6u81jcc((void *)&gm_l10, (void *)NULL, cx, NULL, t54, t56, t62, ((uint64_t)1ULL), t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t64 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t64) {
    } else {
        gm_t76123gfet73g t65 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l10) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t65);
        goto gm_fdone;
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_up_put_9i85d76(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, void * a5) {
    struct gm_fr_up_put_9i85d76 F;
    void * gm_l0; /* m */
    void * gm_l1; /* up */
    uint32_t gm_l2; /* l */
    uint32_t gm_l3; /* rel */
    gm_b16_8 gm_l4; /* data */
    void * gm_l5; /* n */
    uint64_t gm_l6; /* i */
    uint64_t gm_l7; /* o */
    uint64_t gm_l8; /* addr */
    GM_STACK_CHECK(&F, 589u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t833u93mr4iob gm_l9;
    gm_tcfa6l7reoosn gm_l10;
    uint32_t t4 = gm_l2;
    uint64_t t5 = (uint64_t)t4;
    gm_l6 = t5;
    {
        {
            void * t6 = gm_l1;
            void * t7 = GM_LD(void *, (((uint8_t *)t6) + 64));
            uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t6) + 64) + 8));
            uint64_t t9 = gm_l6;
            if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srckqas99ada0fa, 429, 8);
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t7) + (uintptr_t)t9 * 8));
            uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l1;
            void * t13 = GM_LD(void *, (((uint8_t *)t12) + 16));
            void * t14 = GM_LD(void *, (((uint8_t *)t13) + 112));
            uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 112) + 8));
            uint64_t t16 = gm_l6;
            if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srckqas99ada0fa, 429, 31);
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
            uint8_t t18 = (uint8_t)!t17;
            if (!t18) {
                goto gm_lb2;
            }
            void * t19 = gm_l1;
            void * t20 = GM_LD(void *, (((uint8_t *)t19) + 16));
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 64));
            uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 64) + 8));
            uint64_t t23 = gm_l6;
            if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srckqas99ada0fa, 430, 17);
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t21) + (uintptr_t)t23 * 8));
            uint64_t t25 = gm_f_us_cuv01fp(t24);
            uint32_t t26 = gm_l3;
            uint64_t t27 = (uint64_t)t26;
            uint64_t r28; bool o29 = __builtin_add_overflow(t25, t27, &r28);
            if (o29) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 430, 14);
            uint64_t t30 = r28;
            gm_l7 = t30;
            void * t31 = gm_l1;
            void * t32 = GM_LD(void *, (((uint8_t *)t31) + 48));
            uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t31) + 48) + 8));
            uint64_t t34 = gm_l7;
            uint64_t t35 = gm_l7;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t r37; bool o38 = __builtin_add_overflow(t35, t36, &r37);
            if (o38) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 431, 21);
            uint64_t t39 = r37;
            uint64_t t40 = (uintptr_t)t34;
            uint64_t t41 = (uintptr_t)t39;
            if (t40 > t41 || t41 > (uintptr_t)t33) gm_trap_slice(t40, t41, t33, gm_srckqas99ada0fa, 431, 9);
            uint64_t t42 = ((uintptr_t)t39) - (uintptr_t)t34;
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(((uint8_t *)t32 + (uintptr_t)t34 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(t42));
            gm_b16_8 t44 = gm_l4;
            gm_f_copy_from_f7j6p05(t43, t44);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t45 = gm_l0;
        void * t46 = gm_l5;
        gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t46) + 72));
        void * t48 = gm_l1;
        uint32_t t49 = gm_l2;
        gm_f_local_addr_o51qq3k((void *)&gm_l9, (void *)NULL, cx, NULL, t45, t47, t48, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t50) {
    } else {
        gm_t76123gfet73g t51 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l9) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t51);
        goto gm_fdone;
    }
    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
    gm_l8 = t52;
    {
        void * t53 = gm_l0;
        void * t54 = gm_l5;
        gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 72));
        uint64_t t56 = gm_l8;
        uint32_t t57 = gm_l3;
        uint64_t t58 = (uint64_t)t57;
        uint64_t r59; bool o60 = __builtin_add_overflow(t56, t58, &r59);
        if (o60) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 435, 28);
        uint64_t t61 = r59;
        gm_b16_8 t62 = gm_l4;
        gm_f_store_at_ktabiji((void *)&gm_l10, (void *)NULL, cx, NULL, t53, t55, t61, ((uint64_t)1ULL), t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t63 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t63) {
    } else {
        gm_t76123gfet73g t64 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l10) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t64);
        goto gm_fdone;
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_vm_exit_518ppgp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, void * a3) {
    struct gm_fr_vm_exit_518ppgp F;
    void * gm_l0; /* m */
    gm_tbl8il92l97ut gm_l1; /* a */
    void * gm_l2; /* regs */
    void * gm_l3; /* x */
    gm_te9hrk0u35rev gm_l4; /* target */
    gm_tbl8il92l97ut gm_l5; /* t */
    gm_t9rfq1ocel0om gm_l6; /* v */
    gm_b16_8 gm_l7; /* d */
    gm_b16_8 gm_l8; /* b */
    uint64_t gm_l9; /* k */
    gm_te9hrk0u35rev gm_l10; /* target */
    gm_tbl8il92l97ut gm_l11; /* t */
    uint32_t gm_l12; /* levels */
    void * gm_l13; /* target */
    gm_t9rfq1ocel0om gm_l14; /* v */
    gm_b16_8 gm_l15; /* b */
    uint64_t gm_l16; /* k */
    uint64_t gm_l17; /* o */
    uint8_t gm_l18; /* is_err */
    GM_STACK_CHECK(&F, 1555u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tcfa6l7reoosn gm_l19;
    gm_t9b5r56q9jk9c gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    gm_t9b5r56q9jk9c gm_l22;
    void * gm_l23;
    void * t12 = gm_l3;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)0ULL));
            if (!t14) {
                goto gm_lb2;
            }
            gm_te9hrk0u35rev t15 = GM_LD(gm_te9hrk0u35rev, (((uint8_t *)t12) + 4));
            gm_l4 = t15;
            {
                void * t16 = gm_l0;
                gm_tbl8il92l97ut t17 = gm_l1;
                gm_te9hrk0u35rev t18 = gm_l4;
                void * t19 = gm_l3;
                gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 36));
                gm_f_resolve_target_bdf5i1e((void *)&gm_l20, (void *)NULL, cx, NULL, t16, t17, t18, t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
            if (t21) {
            } else {
                gm_t76123gfet73g t22 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l20) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t22);
                goto gm_fdone;
            }
            gm_tbl8il92l97ut t23 = GM_LD(gm_tbl8il92l97ut, (((uint8_t *)&gm_l20) + 8));
            gm_l5 = t23;
            {
                {
                    void * t24 = gm_l3;
                    uint8_t t25 = (uint8_t)(((((uint8_t *)t24) + 16))[12] != 0);
                    if (!t25) {
                        goto gm_lb4;
                    }
                    gm_t9rfq1ocel0om t26 = GM_LD(gm_t9rfq1ocel0om, (((uint8_t *)t24) + 16));
                    gm_l6 = t26;
                    void * t27 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
                    gm_f_label_dst_b5cat1e((void *)&gm_l21, t27, t28);
                    uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
                    if (t29) {
                        gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                        gm_l7 = t30;
                    } else {
                        void * t31 = gm_l0;
                        void * t32 = gm_l3;
                        gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t32) + 36));
                        gm_b16_8 t34;
                        GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s1kvbdtols1cc));
                        GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(52));
                        gm_t76123gfet73g t35;
                        gm_f_trap_qh84l9d((void *)&t35, (void *)NULL, cx, NULL, t31, t33, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t35);
                        goto gm_fdone;
                    }
                    void * t36 = gm_l2;
                    gm_t9rfq1ocel0om t37 = gm_l6;
                    gm_b16_8 t38 = gm_f_gen_bytes_bvo3jme(t36, t37);
                    gm_l8 = t38;
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t41 = (t39 < t40 ? t39 : t40);
                    gm_l9 = t41;
                    void * t42 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t44 = gm_l9;
                    uint64_t t45 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t46 = (uintptr_t)t44;
                    if (t45 > t46 || t46 > (uintptr_t)t43) gm_trap_slice(t45, t46, t43, gm_srckqas99ada0fa, 347, 17);
                    uint64_t t47 = ((uintptr_t)t44) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t48;
                    GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t42 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
                    void * t49 = GM_LD(void *, ((uint8_t *)&gm_l8));
                    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint64_t t51 = gm_l9;
                    uint64_t t52 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t53 = (uintptr_t)t51;
                    if (t52 > t53 || t53 > (uintptr_t)t50) gm_trap_slice(t52, t53, t50, gm_srckqas99ada0fa, 347, 35);
                    uint64_t t54 = ((uintptr_t)t51) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t55;
                    GM_ST(void *, (uint8_t *)&t55, (void *)(((uint8_t *)t49 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(t54));
                    gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                    gm_f_copy_from_f7j6p05(t48, t56);
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                void * t57 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t58 = GM_LD(uint64_t, ((uint8_t *)t57));
                uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
                gm_tn68el8d14vku t60;
                GM_ST(uint32_t, (uint8_t *)&t60 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t60 + 0), t58);
                GM_ST(uint32_t, ((uint8_t *)&t60 + 8), t59);
                gm_t76123gfet73g t61;
                GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t61 + 8), t60);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 4, 0);
                ((uint8_t *)&gm_l19)[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l19 + 8), t61);
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)1ULL));
            if (!t63) {
                goto gm_lb5;
            }
            gm_te9hrk0u35rev t64 = GM_LD(gm_te9hrk0u35rev, (((uint8_t *)t12) + 4));
            gm_l10 = t64;
            gm_te9hrk0u35rev t65 = gm_l10;
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&t65) + 0));
            uint8_t t67 = (uint8_t)((t66 == ((uint8_t)1ULL)));
            gm_te9hrk0u35rev t68;
            GM_ST(uint8_t, (uint8_t *)&t68 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t68 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t68 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t68 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)1ULL));
            if (t67) {
                void * t69 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t70 = GM_LD(uint64_t, ((uint8_t *)t69));
                gm_tf5srh4mp4b3i t71;
                GM_ST(uint8_t, (uint8_t *)&t71 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t71 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t71 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t71 + 0), t70);
                GM_ST(uint8_t, ((uint8_t *)&t71 + 8), ((uint8_t)0));
                gm_t76123gfet73g t72;
                GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)2ULL));
                GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t72 + 8), t71);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t72);
                goto gm_fdone;
            }
            {
                void * t73 = gm_l0;
                gm_tbl8il92l97ut t74 = gm_l1;
                gm_te9hrk0u35rev t75 = gm_l10;
                void * t76 = gm_l3;
                gm_tl874t2atnlh3 t77 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t76) + 36));
                gm_f_resolve_target_bdf5i1e((void *)&gm_l22, (void *)NULL, cx, NULL, t73, t74, t75, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t78 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
            if (t78) {
            } else {
                gm_t76123gfet73g t79 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l22) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t79);
                goto gm_fdone;
            }
            gm_tbl8il92l97ut t80 = GM_LD(gm_tbl8il92l97ut, (((uint8_t *)&gm_l22) + 8));
            gm_l11 = t80;
            {
                void * t81 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t82 = GM_LD(uint64_t, ((uint8_t *)t81));
                uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)&gm_l11) + 8));
                gm_tn68el8d14vku t84;
                GM_ST(uint32_t, (uint8_t *)&t84 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t84 + 0), t82);
                GM_ST(uint32_t, ((uint8_t *)&t84 + 8), t83);
                gm_t76123gfet73g t85;
                GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t85 + 8), t84);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 4, 0);
                ((uint8_t *)&gm_l19)[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l19 + 8), t85);
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
            uint8_t t87 = (uint8_t)(t86 == ((uint8_t)2ULL));
            if (!t87) {
                goto gm_lb6;
            }
            uint32_t t88 = GM_LD(uint32_t, (((uint8_t *)t12) + 4));
            gm_l12 = t88;
            void * t89 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint32_t t90 = gm_l12;
            void * t91 = gm_f_frame_up_ghkkuqg(t89, t90);
            gm_l23 = t91;
            uint8_t t92 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l23)) != 0);
            if (t92) {
                void * t93 = GM_LD(void *, ((uint8_t *)&gm_l23));
                gm_l13 = t93;
            } else {
                void * t94 = gm_l0;
                void * t95 = gm_l3;
                gm_tl874t2atnlh3 t96 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t95) + 36));
                gm_b16_8 t97;
                GM_ST(void *, (uint8_t *)&t97, (void *)(gm_sar5aak6f8jpo));
                GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(43));
                gm_t76123gfet73g t98;
                gm_f_trap_qh84l9d((void *)&t98, (void *)NULL, cx, NULL, t94, t96, t97);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t98);
                goto gm_fdone;
            }
            {
                {
                    void * t99 = gm_l3;
                    uint8_t t100 = (uint8_t)(((((uint8_t *)t99) + 16))[12] != 0);
                    if (!t100) {
                        goto gm_lb8;
                    }
                    gm_t9rfq1ocel0om t101 = GM_LD(gm_t9rfq1ocel0om, (((uint8_t *)t99) + 16));
                    gm_l14 = t101;
                    void * t102 = gm_l2;
                    gm_t9rfq1ocel0om t103 = gm_l14;
                    gm_b16_8 t104 = gm_f_gen_bytes_bvo3jme(t102, t103);
                    gm_l15 = t104;
                    uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    void * t106 = gm_l13;
                    uint64_t t107 = GM_LD(uint64_t, ((((uint8_t *)t106) + 24) + 8));
                    uint64_t t108 = (t105 < t107 ? t105 : t107);
                    gm_l16 = t108;
                    void * t109 = gm_l13;
                    void * t110 = GM_LD(void *, (((uint8_t *)t109) + 24));
                    uint64_t t111 = GM_LD(uint64_t, ((((uint8_t *)t109) + 24) + 8));
                    uint64_t t112 = gm_l16;
                    uint64_t t113 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t114 = (uintptr_t)t112;
                    if (t113 > t114 || t114 > (uintptr_t)t111) gm_trap_slice(t113, t114, t111, gm_srckqas99ada0fa, 365, 17);
                    uint64_t t115 = ((uintptr_t)t112) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t116;
                    GM_ST(void *, (uint8_t *)&t116, (void *)(((uint8_t *)t110 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(t115));
                    void * t117 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint64_t t119 = gm_l16;
                    uint64_t t120 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t121 = (uintptr_t)t119;
                    if (t120 > t121 || t121 > (uintptr_t)t118) gm_trap_slice(t120, t121, t118, gm_srckqas99ada0fa, 365, 44);
                    uint64_t t122 = ((uintptr_t)t119) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t123;
                    GM_ST(void *, (uint8_t *)&t123, (void *)(((uint8_t *)t117 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(t122));
                    gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                    gm_f_copy_from_f7j6p05(t116, t124);
                    goto gm_lb7;
                }
gm_lb8:;
            }
gm_lb7:;
            {
                {
                    void * t125 = gm_l13;
                    void * t126 = GM_LD(void *, (((uint8_t *)t125) + 16));
                    uint8_t t127 = (uint8_t)(((((uint8_t *)t126) + 24))[8] != 0);
                    if (!t127) {
                        goto gm_lb10;
                    }
                    uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)t126) + 24));
                    gm_l17 = t128;
                    void * t129 = gm_l13;
                    void * t130 = GM_LD(void *, (((uint8_t *)t129) + 24));
                    uint64_t t131 = GM_LD(uint64_t, ((((uint8_t *)t129) + 24) + 8));
                    uint64_t t132 = gm_l17;
                    uint64_t t133 = gm_f_us_cuv01fp(t132);
                    if ((uintptr_t)t133 >= (uintptr_t)(t131)) gm_trap_index((uintptr_t)t133, t131, gm_srckqas99ada0fa, 367, 55);
                    uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)t130) + (uintptr_t)t133 * 1));
                    uint8_t t135 = (!(t134 == ((uint8_t)0ULL)));
                    gm_l18 = t135;
                    goto gm_lb9;
                }
gm_lb10:;
                gm_l18 = ((uint8_t)0);
            }
gm_lb9:;
            {
                void * t136 = gm_l13;
                uint64_t t137 = GM_LD(uint64_t, ((uint8_t *)t136));
                uint8_t t138 = gm_l18;
                gm_tf5srh4mp4b3i t139;
                GM_ST(uint8_t, (uint8_t *)&t139 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t139 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t139 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t139 + 0), t137);
                GM_ST(uint8_t, ((uint8_t *)&t139 + 8), t138);
                gm_t76123gfet73g t140;
                GM_ST(uint8_t, (uint8_t *)&t140 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t140 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t140 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)2ULL));
                GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t140 + 8), t139);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 4, 0);
                ((uint8_t *)&gm_l19)[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l19 + 8), t140);
            }
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 340, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l19), 32);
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
__attribute__((aligned(4))) void gm_f_vm_gen_qp72g0e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3, void * a4) {
    struct gm_fr_vm_gen_qp72g0e F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* cx */
    void * gm_l2; /* fr */
    void * gm_l3; /* regs */
    void * gm_l4; /* g */
    gm_t2lqu8jsj511d gm_l5; /* mk */
    gm_b16_8 gm_l7; /* many */
    gm_b16_8 gm_l8; /* v */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* k */
    uint64_t gm_l12; /* n */
    gm_t2doi72kmmlil gm_l13; /* b */
    uint32_t gm_l14; /* at */
    gm_b16_8 gm_l15; /* d */
    gm_tl874t2atnlh3 gm_l16; /* span */
    gm_ts6oqppjh0ba3 gm_l17; /* op */
    gm_t88rcucg1b7uk gm_l18; /* lt */
    gm_t88rcucg1b7uk gm_l19; /* rt */
    gm_t9qkh0rsooc8d gm_l20; /* op */
    gm_t88rcucg1b7uk gm_l21; /* t */
    uint8_t gm_l22; /* negated */
    gm_t88rcucg1b7uk gm_l23; /* t */
    uint8_t gm_l24; /* x */
    uint8_t gm_l25; /* negated */
    gm_t88rcucg1b7uk gm_l26; /* et */
    gm_t88rcucg1b7uk gm_l27; /* ct */
    uint8_t gm_l28; /* x */
    gm_tmn7n0n9raou5 gm_l29; /* kind */
    gm_t88rcucg1b7uk gm_l30; /* from */
    uint8_t gm_l31; /* to_fn */
    uint8_t gm_l32; /* from_fn */
    uint64_t gm_l33; /* addr */
    gm_b16_8 gm_l34; /* offs */
    gm_t88rcucg1b7uk gm_l35; /* u */
    unsigned __int128 gm_l36; /* acc */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* i */
    gm_tplpbqf3duvn3 gm_l40; /* bf */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* i */
    uint64_t gm_l44; /* o */
    uint32_t gm_l45; /* index */
    gm_t88rcucg1b7uk gm_l46; /* t */
    uint32_t gm_l47; /* index */
    gm_tplpbqf3duvn3 gm_l48; /* bf */
    gm_t88rcucg1b7uk gm_l49; /* u */
    uint64_t gm_l50; /* k */
    unsigned __int128 gm_l51; /* whole */
    uint32_t gm_l52; /* w */
    unsigned __int128 gm_l53; /* mask */
    unsigned __int128 gm_l54; /* raw */
    uint64_t gm_l55; /* count */
    uint64_t gm_l56; /* k */
    uint64_t gm_l57; /* j */
    uint8_t gm_l58; /* x */
    gm_b16_8 gm_l59; /* bytes */
    uint8_t gm_l60; /* c */
    uint64_t gm_l61; /* addr */
    gm_t9qkh0rsooc8d gm_l62; /* kind */
    uint32_t gm_l63; /* variant */
    uint8_t gm_l64; /* inclusive */
    uint64_t gm_l65; /* esz */
    uint64_t gm_l66; /* lo */
    uint64_t gm_l67; /* hi */
    uint8_t gm_l68; /* inclusive */
    uint8_t gm_l69; /* has_len */
    uint64_t gm_l70; /* lo */
    uint64_t gm_l71; /* hi */
    gm_tf5srh4mp4b3i gm_l72; /* len */
    uint8_t gm_l73; /* bad */
    uint64_t gm_l74; /* l */
    uint64_t gm_l75; /* l */
    gm_b16_8 gm_l76; /* text */
    uint64_t gm_l77; /* i */
    uint64_t gm_l78; /* len */
    uint32_t gm_l79; /* variant */
    gm_t88rcucg1b7uk gm_l80; /* t */
    gm_t9805qtonbsag gm_l81; /* x */
    gm_b16_8 gm_l82; /* s */
    gm_b16_8 gm_l83; /* msg */
    gm_b16_8 gm_l84; /* what */
    gm_b16_8 gm_l86; /* pieces */
    gm_b16_8 gm_l87; /* specs */
    gm_b16_8 gm_l88; /* tys */
    uint8_t gm_l89; /* table */
    uint32_t gm_l90; /* f */
    void * gm_l91; /* f */
    gm_t88rcucg1b7uk gm_l92; /* fty */
    void * gm_l93; /* f */
    void * gm_l94; /* f */
    gm_t4qfihdig0mro gm_l95; /* c */
    gm_b16_8 gm_l96; /* saved */
    void * gm_l97; /* f */
    gm_t4qfihdig0mro gm_l98; /* c */
    uint32_t gm_l99; /* r */
    GM_STACK_CHECK(&F, 9560u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_b16_8 gm_l100;
    gm_tcfa6l7reoosn gm_l101;
    gm_tcfa6l7reoosn gm_l102;
    gm_t1ec8br9ddkav gm_l103;
    uint8_t gm_l104;
    gm_t1ec8br9ddkav gm_l105;
    uint8_t gm_l106;
    gm_tlehlk3mrhb8h gm_l107;
    gm_tlehlk3mrhb8h gm_l108;
    uint8_t gm_l109;
    gm_t9805qtonbsag gm_l110;
    gm_tcfa6l7reoosn gm_l111;
    gm_tkn42u7na3t81 gm_l112;
    gm_tkn42u7na3t81 gm_l113;
    unsigned __int128 gm_l114;
    gm_t833u93mr4iob gm_l115;
    gm_b16_8 gm_l116;
    gm_b16_8 gm_l117;
    uint8_t gm_l118;
    gm_td0ept12e7q8b gm_l119;
    gm_tcfa6l7reoosn gm_l120;
    gm_tcfa6l7reoosn gm_l121;
    gm_tmr8tdh5g7uj6 gm_l122;
    gm_tmr8tdh5g7uj6 gm_l123;
    gm_tcfa6l7reoosn gm_l124;
    {
        {
            {
                void * t99 = gm_l0;
                gm_t2lqu8jsj511d t100 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t99));
                gm_l5 = t100;
                gm_b16_8 t101 = gm_f_empty_slice_ijtp9lo();
                gm_tdmi4fk9nhqa7 t102;
                for (size_t i103 = 0; i103 < 4; i103++) GM_ST(gm_b16_8, (uint8_t *)&t102 + i103 * 16, t101);
                F.l6 = t102;
                gm_b16_8 t104 = gm_f_empty_slice_2p7d2kv();
                gm_l7 = t104;
                void * t105 = gm_l4;
                uint64_t t106 = GM_LD(uint64_t, ((((uint8_t *)t105) + 104) + 8));
                uint8_t t107 = (t106 > ((uint64_t)4ULL));
                if (t107) {
                    void * t108 = gm_l4;
                    uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t108) + 104) + 8));
                    gm_b16_8 t110 = gm_f_empty_slice_ijtp9lo();
                    gm_b16_8 t111 = gm_f_make_fill_f96auc0((void *)NULL, cx, NULL, t109, t110, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kdicmjcqqa3)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t111;
                }
                void * t112 = gm_l4;
                uint64_t t113 = GM_LD(uint64_t, ((((uint8_t *)t112) + 104) + 8));
                uint8_t t114 = (t113 > ((uint64_t)4ULL));
                if (t114) {
                    gm_b16_8 t115 = gm_l7;
                    gm_l8 = t115;
                } else {
                    void * t116 = (void *)((uint8_t *)&F.l6);
                    void * t117 = gm_l4;
                    uint64_t t118 = GM_LD(uint64_t, ((((uint8_t *)t117) + 104) + 8));
                    uint64_t t119 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t120 = (uintptr_t)t118;
                    if (t119 > t120 || t120 > (uintptr_t)((uint64_t)4ULL)) gm_trap_slice(t119, t120, ((uint64_t)4ULL), gm_srckqas99ada0fa, 108, 48);
                    uint64_t t121 = ((uintptr_t)t118) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t122;
                    GM_ST(void *, (uint8_t *)&t122, (void *)(((uint8_t *)t116 + (uintptr_t)((uint64_t)0ULL) * 16)));
                    GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(t121));
                    gm_l8 = t122;
                }
                gm_l10 = ((uint64_t)0ULL);
                void * t123 = gm_l4;
                uint64_t t124 = GM_LD(uint64_t, ((((uint8_t *)t123) + 104) + 8));
                gm_l9 = t124;
                {
                    {
                        uint64_t t125 = gm_l10;
                        uint64_t t126 = gm_l9;
                        uint8_t t127 = (t125 < t126);
                        if (!t127) {
                            goto gm_lb87;
                        }
                        uint64_t t128 = (uint64_t)((uint64_t)t126 - (uint64_t)((uint64_t)1ULL));
                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint8_t t130 = (t128 < t129);
                        if (!t130) {
                            goto gm_lb87;
                        }
                        for (;;) {
                            uint64_t t131 = gm_l10;
                            uint64_t t132 = gm_l9;
                            uint8_t t133 = (t131 < t132);
                            if (!t133) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    {
                                        uint64_t t134 = gm_l10;
                                        gm_l11 = t134;
                                        void * t135 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                        uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint64_t t137 = gm_l11;
                                        void * t138 = gm_l3;
                                        void * t139 = gm_l4;
                                        void * t140 = GM_LD(void *, (((uint8_t *)t139) + 104));
                                        uint64_t t141 = GM_LD(uint64_t, ((((uint8_t *)t139) + 104) + 8));
                                        uint64_t t142 = gm_l11;
                                        if ((uintptr_t)t142 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t142, t141, gm_srckqas99ada0fa, 109, 53);
                                        gm_t9rfq1ocel0om t143 = GM_LD(gm_t9rfq1ocel0om, (((uint8_t *)t140) + (uintptr_t)t142 * 12));
                                        gm_b16_8 t144 = gm_f_gen_bytes_bvo3jme(t138, t143);
                                        GM_ST(gm_b16_8, (((uint8_t *)t135) + (uintptr_t)t137 * 16), t144);
                                        goto gm_lb89;
                                    }
gm_lb90:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 109, 5);
                                }
gm_lb89:;
                            }
gm_lb88:;
                            uint64_t t145 = gm_l10;
                            uint64_t t146 = (uint64_t)((uint64_t)t145 + (uint64_t)((uint64_t)1ULL));
                            gm_l10 = t146;
                        }
                    }
gm_lb87:;
                    for (;;) {
                        uint64_t t147 = gm_l10;
                        uint64_t t148 = gm_l9;
                        uint8_t t149 = (t147 < t148);
                        if (!t149) {
                            goto gm_lb3;
                        }
                        {
                            {
                                {
                                    uint64_t t150 = gm_l10;
                                    gm_l11 = t150;
                                    void * t151 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t153 = gm_l11;
                                    if ((uintptr_t)t153 >= (uintptr_t)(t152)) gm_trap_index((uintptr_t)t153, t152, gm_srckqas99ada0fa, 109, 30);
                                    void * t154 = gm_l3;
                                    void * t155 = gm_l4;
                                    void * t156 = GM_LD(void *, (((uint8_t *)t155) + 104));
                                    uint64_t t157 = GM_LD(uint64_t, ((((uint8_t *)t155) + 104) + 8));
                                    uint64_t t158 = gm_l11;
                                    if ((uintptr_t)t158 >= (uintptr_t)(t157)) gm_trap_index((uintptr_t)t158, t157, gm_srckqas99ada0fa, 109, 53);
                                    gm_t9rfq1ocel0om t159 = GM_LD(gm_t9rfq1ocel0om, (((uint8_t *)t156) + (uintptr_t)t158 * 12));
                                    gm_b16_8 t160 = gm_f_gen_bytes_bvo3jme(t154, t159);
                                    GM_ST(gm_b16_8, (((uint8_t *)t151) + (uintptr_t)t153 * 16), t160);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 109, 5);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint64_t t161 = gm_l10;
                        uint64_t t162 = (uint64_t)((uint64_t)t161 + (uint64_t)((uint64_t)1ULL));
                        gm_l10 = t162;
                    }
                }
gm_lb3:;
            }
            {
                void * t163 = gm_l0;
                void * t164 = gm_l4;
                gm_t88rcucg1b7uk t165 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t164) + 128));
                uint64_t t166 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t163, t165);
                if (gm_unw.kind) {
                    goto gm_ld98_1;
                }
                gm_l12 = t166;
                gm_t2doi72kmmlil t167;
                GM_ST(uint8_t, ((uint8_t *)&t167 + 0), ((uint8_t)0ULL));
                GM_ST(uint8_t, ((uint8_t *)&t167 + 1), ((uint8_t)0ULL));
                GM_ST(uint8_t, ((uint8_t *)&t167 + 2), ((uint8_t)0ULL));
                GM_ST(uint8_t, ((uint8_t *)&t167 + 3), ((uint8_t)0ULL));
                GM_ST(uint8_t, ((uint8_t *)&t167 + 4), ((uint8_t)0ULL));
                GM_ST(uint8_t, ((uint8_t *)&t167 + 5), ((uint8_t)0ULL));
                GM_ST(uint8_t, ((uint8_t *)&t167 + 6), ((uint8_t)0ULL));
                GM_ST(uint8_t, ((uint8_t *)&t167 + 7), ((uint8_t)0ULL));
                gm_l13 = t167;
                void * t168 = gm_l4;
                {
                    {
                        uint8_t t169 = GM_LD(uint8_t, ((((uint8_t *)t168) + 120) + 0));
                        uint8_t t170 = (uint8_t)(t169 == ((uint8_t)1ULL));
                        if (!t170) {
                            goto gm_lb9;
                        }
                        void * t171 = (void *)((uint8_t *)&gm_l13);
                        uint64_t t172 = gm_l12;
                        uint64_t t173 = (t172 < ((uint64_t)8ULL) ? t172 : ((uint64_t)8ULL));
                        uint64_t t174 = gm_f_us_cuv01fp(t173);
                        uint64_t t175 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t176 = (uintptr_t)t174;
                        if (t175 > t176 || t176 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t175, t176, ((uint64_t)8ULL), gm_srckqas99ada0fa, 113, 20);
                        uint64_t t177 = ((uintptr_t)t174) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t178;
                        GM_ST(void *, (uint8_t *)&t178, (void *)(((uint8_t *)t171 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t178 + 8, (uintptr_t)(t177));
                        gm_l15 = t178;
                        goto gm_lb8;
                    }
gm_lb9:;
                    {
                        uint8_t t179 = GM_LD(uint8_t, ((((uint8_t *)t168) + 120) + 0));
                        uint8_t t180 = (uint8_t)(t179 == ((uint8_t)2ULL));
                        if (!t180) {
                            goto gm_lb10;
                        }
                        uint32_t t181 = GM_LD(uint32_t, ((((uint8_t *)t168) + 120) + 4));
                        gm_l14 = t181;
                        void * t182 = gm_l3;
                        uint32_t t183 = gm_l14;
                        uint64_t t184 = (uint64_t)t183;
                        void * t185 = gm_f_fat_pnqciib(t182, t184);
                        uint64_t t186 = gm_l12;
                        uint64_t t187 = gm_f_us_cuv01fp(t186);
                        uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t189;
                        GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t185 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                        gm_l15 = t189;
                        goto gm_lb8;
                    }
gm_lb10:;
                    {
                        uint64_t t190 = gm_l12;
                        uint8_t t191 = (t190 <= ((uint64_t)8ULL));
                        if (t191) {
                            void * t192 = (void *)((uint8_t *)&gm_l13);
                            uint64_t t193 = gm_l12;
                            uint64_t t194 = gm_f_us_cuv01fp(t193);
                            uint64_t t195 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t196 = (uintptr_t)t194;
                            if (t195 > t196 || t196 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t195, t196, ((uint64_t)8ULL), gm_srckqas99ada0fa, 115, 27);
                            uint64_t t197 = ((uintptr_t)t194) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t198;
                            GM_ST(void *, (uint8_t *)&t198, (void *)(((uint8_t *)t192 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t198 + 8, (uintptr_t)(t197));
                            gm_l100 = t198;
                        } else {
                            void * t199 = gm_l0;
                            uint64_t t200 = gm_l12;
                            gm_b16_8 t201 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t199, t200);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            gm_l100 = t201;
                        }
                        gm_b16_8 t202 = gm_l100;
                        gm_l15 = t202;
                        goto gm_lb8;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 112, 15);
                }
gm_lb8:;
                void * t203 = gm_l4;
                gm_tl874t2atnlh3 t204 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t203) + 132));
                gm_l16 = t204;
                void * t205 = gm_l4;
                {
                    {
                        {
                            uint8_t t206 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t207 = (uint8_t)(t206 == ((uint8_t)0ULL));
                            if (!t207) {
                                goto gm_lb13;
                            }
                            gm_ts6oqppjh0ba3 t208 = GM_LD(gm_ts6oqppjh0ba3, (((uint8_t *)t205) + 8));
                            gm_l17 = t208;
                            gm_t88rcucg1b7uk t209 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t205) + 8) + 4));
                            gm_l18 = t209;
                            gm_t88rcucg1b7uk t210 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t205) + 8) + 8));
                            gm_l19 = t210;
                            void * t211 = gm_l0;
                            gm_tl874t2atnlh3 t212 = gm_l16;
                            gm_ts6oqppjh0ba3 t213 = gm_l17;
                            gm_t88rcucg1b7uk t214 = gm_l18;
                            gm_t88rcucg1b7uk t215 = gm_l19;
                            void * t216 = gm_l4;
                            gm_t88rcucg1b7uk t217 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t216) + 128));
                            void * t218 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t219)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t219, gm_srckqas99ada0fa, 119, 65);
                            gm_b16_8 t220 = GM_LD(gm_b16_8, (((uint8_t *)t218) + (uintptr_t)((uint64_t)0ULL) * 16));
                            void * t221 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t222)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t222, gm_srckqas99ada0fa, 119, 71);
                            gm_b16_8 t223 = GM_LD(gm_b16_8, (((uint8_t *)t221) + (uintptr_t)((uint64_t)1ULL) * 16));
                            gm_b16_8 t224 = gm_l15;
                            gm_f_binop_nrsq3mp((void *)&gm_l101, (void *)NULL, cx, NULL, t211, t212, t213, t214, t215, t217, t220, t223, t224);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            uint8_t t225 = (uint8_t)!((((uint8_t *)&gm_l101))[0] != 0);
                            if (t225) {
                            } else {
                                gm_t76123gfet73g t226 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l101) + 8));
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t226);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t227 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t228 = (uint8_t)(t227 == ((uint8_t)1ULL));
                            if (!t228) {
                                goto gm_lb14;
                            }
                            gm_t9qkh0rsooc8d t229 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t205) + 8));
                            gm_l20 = t229;
                            gm_t88rcucg1b7uk t230 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t205) + 8) + 4));
                            gm_l21 = t230;
                            void * t231 = gm_l0;
                            gm_tl874t2atnlh3 t232 = gm_l16;
                            gm_t9qkh0rsooc8d t233 = gm_l20;
                            gm_t88rcucg1b7uk t234 = gm_l21;
                            void * t235 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t236)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t236, gm_srckqas99ada0fa, 120, 47);
                            gm_b16_8 t237 = GM_LD(gm_b16_8, (((uint8_t *)t235) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&t237));
                            gm_b16_8 t239 = gm_l15;
                            gm_f_unop_qamfooj((void *)&gm_l102, (void *)NULL, cx, NULL, t231, t232, t233, t234, t238, t239);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            uint8_t t240 = (uint8_t)!((((uint8_t *)&gm_l102))[0] != 0);
                            if (t240) {
                            } else {
                                gm_t76123gfet73g t241 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l102) + 8));
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t241);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            goto gm_lb12;
                        }
gm_lb14:;
                        {
                            uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t243 = (uint8_t)(t242 == ((uint8_t)2ULL));
                            if (!t243) {
                                goto gm_lb15;
                            }
                            uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)t205) + 8));
                            gm_l22 = t244;
                            gm_t88rcucg1b7uk t245 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t205) + 8) + 4));
                            gm_l23 = t245;
                            void * t246 = gm_l0;
                            gm_tl874t2atnlh3 t247 = gm_l16;
                            gm_t88rcucg1b7uk t248 = gm_l23;
                            void * t249 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t250)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t250, gm_srckqas99ada0fa, 122, 39);
                            gm_b16_8 t251 = GM_LD(gm_b16_8, (((uint8_t *)t249) + (uintptr_t)((uint64_t)0ULL) * 16));
                            void * t252 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t253, gm_srckqas99ada0fa, 122, 45);
                            gm_b16_8 t254 = GM_LD(gm_b16_8, (((uint8_t *)t252) + (uintptr_t)((uint64_t)1ULL) * 16));
                            gm_f_equal_e5vf82h((void *)&gm_l103, (void *)NULL, cx, NULL, t246, t247, t248, t251, t254);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            uint8_t t255 = (uint8_t)!((((uint8_t *)&gm_l103))[0] != 0);
                            if (t255) {
                            } else {
                                gm_t76123gfet73g t256 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l103) + 8));
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t256);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            uint8_t t257 = GM_LD(uint8_t, (((uint8_t *)&gm_l103) + 8));
                            gm_l24 = t257;
                            void * t258 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t259)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t259, gm_srckqas99ada0fa, 123, 13);
                            uint8_t t260 = gm_l24;
                            uint8_t t261 = gm_l22;
                            uint8_t t262 = (!(t260 == t261));
                            if (t262) {
                                gm_l104 = ((uint8_t)1ULL);
                            } else {
                                gm_l104 = ((uint8_t)0ULL);
                            }
                            uint8_t t263 = gm_l104;
                            GM_ST(uint8_t, (((uint8_t *)t258) + (uintptr_t)((uint64_t)0ULL) * 1), t263);
                            goto gm_lb12;
                        }
gm_lb15:;
                    }
                    {
                        {
                            uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t265 = (uint8_t)(t264 == ((uint8_t)3ULL));
                            if (!t265) {
                                goto gm_lb16;
                            }
                            uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)t205) + 8));
                            gm_l25 = t266;
                            gm_t88rcucg1b7uk t267 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t205) + 8) + 4));
                            gm_l26 = t267;
                            gm_t88rcucg1b7uk t268 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t205) + 8) + 8));
                            gm_l27 = t268;
                            void * t269 = gm_l0;
                            gm_tl874t2atnlh3 t270 = gm_l16;
                            gm_t88rcucg1b7uk t271 = gm_l26;
                            void * t272 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t273 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t273)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t273, gm_srckqas99ada0fa, 126, 43);
                            gm_b16_8 t274 = GM_LD(gm_b16_8, (((uint8_t *)t272) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_t88rcucg1b7uk t275 = gm_l27;
                            void * t276 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t277 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t277)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t277, gm_srckqas99ada0fa, 126, 53);
                            gm_b16_8 t278 = GM_LD(gm_b16_8, (((uint8_t *)t276) + (uintptr_t)((uint64_t)1ULL) * 16));
                            gm_f_contains_nugmipn((void *)&gm_l105, (void *)NULL, cx, NULL, t269, t270, t271, t274, t275, t278);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            uint8_t t279 = (uint8_t)!((((uint8_t *)&gm_l105))[0] != 0);
                            if (t279) {
                            } else {
                                gm_t76123gfet73g t280 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l105) + 8));
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t280);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            uint8_t t281 = GM_LD(uint8_t, (((uint8_t *)&gm_l105) + 8));
                            gm_l28 = t281;
                            void * t282 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t283)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t283, gm_srckqas99ada0fa, 127, 13);
                            uint8_t t284 = gm_l28;
                            uint8_t t285 = gm_l25;
                            uint8_t t286 = (!(t284 == t285));
                            if (t286) {
                                gm_l106 = ((uint8_t)1ULL);
                            } else {
                                gm_l106 = ((uint8_t)0ULL);
                            }
                            uint8_t t287 = gm_l106;
                            GM_ST(uint8_t, (((uint8_t *)t282) + (uintptr_t)((uint64_t)0ULL) * 1), t287);
                            goto gm_lb12;
                        }
gm_lb16:;
                        {
                            uint8_t t288 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t289 = (uint8_t)(t288 == ((uint8_t)4ULL));
                            if (!t289) {
                                goto gm_lb17;
                            }
                            gm_tmn7n0n9raou5 t290 = GM_LD(gm_tmn7n0n9raou5, (((uint8_t *)t205) + 8));
                            gm_l29 = t290;
                            gm_t88rcucg1b7uk t291 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t205) + 8) + 8));
                            gm_l30 = t291;
                            {
                                {
                                    uint8_t t292 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                    uint8_t t293 = (uint8_t)(t292 == ((uint8_t)8ULL));
                                    if (!t293) {
                                        goto gm_lb19;
                                    }
                                    {
                                        void * t294 = gm_l0;
                                        gm_tl874t2atnlh3 t295 = gm_l16;
                                        gm_b16_8 t296;
                                        GM_ST(void *, (uint8_t *)&t296, (void *)(gm_s76i2uidi0pjj));
                                        GM_ST(uintptr_t, (uint8_t *)&t296 + 8, (uintptr_t)(53));
                                        gm_t76123gfet73g t297;
                                        gm_f_trap_qh84l9d((void *)&t297, (void *)NULL, cx, NULL, t294, t295, t296);
                                        if (gm_unw.kind) {
                                            goto gm_ld98_1;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                        ((uint8_t *)&F.ret)[0] = 1;
                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t297);
                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                        goto gm_ld98_1;
                                    }
                                }
gm_lb19:;
                                {
                                    uint8_t t298 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                    uint8_t t299 = (uint8_t)(t298 == ((uint8_t)12ULL));
                                    if (!t299) {
                                        goto gm_lb20;
                                    }
                                    {
                                        void * t300 = gm_l0;
                                        void * t301 = gm_l4;
                                        gm_t88rcucg1b7uk t302 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t301) + 128));
                                        gm_f_kind_htv6093((void *)&gm_l107, t300, GM_CONV(gm_csguankko4lmhd, t302));
                                    }
                                    {
                                        {
                                            uint8_t t303 = GM_LD(uint8_t, (((uint8_t *)&gm_l107) + 0));
                                            uint8_t t304 = (uint8_t)(t303 == ((uint8_t)15ULL));
                                            if (!t304) {
                                                goto gm_lb22;
                                            }
                                            gm_l31 = ((uint8_t)1);
                                            goto gm_lb21;
                                        }
gm_lb22:;
                                        {
                                            gm_l31 = ((uint8_t)0);
                                            goto gm_lb21;
                                        }
gm_lb23:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 132, 26);
                                    }
gm_lb21:;
                                    {
                                        void * t305 = gm_l0;
                                        gm_t88rcucg1b7uk t306 = gm_l30;
                                        gm_f_kind_htv6093((void *)&gm_l108, t305, GM_CONV(gm_csguankko4lmhd, t306));
                                    }
                                    {
                                        {
                                            uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)&gm_l108) + 0));
                                            uint8_t t308 = (uint8_t)(t307 == ((uint8_t)15ULL));
                                            if (!t308) {
                                                goto gm_lb25;
                                            }
                                            gm_l32 = ((uint8_t)1);
                                            goto gm_lb24;
                                        }
gm_lb25:;
                                        {
                                            gm_l32 = ((uint8_t)0);
                                            goto gm_lb24;
                                        }
gm_lb26:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 133, 28);
                                    }
gm_lb24:;
                                    {
                                        {
                                            uint8_t t309 = gm_l31;
                                            if (!t309) {
                                                goto gm_lb28;
                                            }
                                            uint8_t t310 = gm_l32;
                                            uint8_t t311 = (uint8_t)!t310;
                                            if (!t311) {
                                                goto gm_lb28;
                                            }
                                            void * t312 = gm_l0;
                                            void * t313 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t314)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t314, gm_srckqas99ada0fa, 135, 38);
                                            gm_b16_8 t315 = GM_LD(gm_b16_8, (((uint8_t *)t313) + (uintptr_t)((uint64_t)0ULL) * 16));
                                            gm_b16_8 t316 = GM_LD(gm_b16_8, ((uint8_t *)&t315));
                                            uint64_t t317 = gm_f_ptr_of_b77b4c9(t312, t316);
                                            gm_l33 = t317;
                                            void * t318 = gm_l0;
                                            uint64_t t319 = gm_l33;
                                            gm_t9805qtonbsag t320 = gm_f_fn_from_addr_7a6bpqd(t318, t319);
                                            gm_l110 = t320;
                                            {
                                                {
                                                    uint8_t t321 = (uint8_t)((((uint8_t *)&gm_l110))[4] != 0);
                                                    if (t321) {
                                                        goto gm_lb30;
                                                    }
                                                    gm_l109 = ((uint8_t)1);
                                                    goto gm_lb29;
                                                }
gm_lb30:;
                                                {
                                                    gm_l109 = ((uint8_t)0);
                                                    goto gm_lb29;
                                                }
gm_lb31:;
                                                gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 136, 24);
                                            }
gm_lb29:;
                                            uint8_t t322 = gm_l109;
                                            if (t322) {
                                                void * t323 = gm_l0;
                                                gm_tl874t2atnlh3 t324 = gm_l16;
                                                gm_b16_8 t325;
                                                GM_ST(void *, (uint8_t *)&t325, (void *)(gm_ss1mi142k161m));
                                                GM_ST(uintptr_t, (uint8_t *)&t325 + 8, (uintptr_t)(40));
                                                gm_t76123gfet73g t326;
                                                gm_f_trap_qh84l9d((void *)&t326, (void *)NULL, cx, NULL, t323, t324, t325);
                                                if (gm_unw.kind) {
                                                    goto gm_ld98_1;
                                                }
                                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                                ((uint8_t *)&F.ret)[0] = 1;
                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t326);
                                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                                goto gm_ld98_1;
                                            }
                                            void * t327 = gm_l0;
                                            gm_b16_8 t328 = gm_l15;
                                            uint64_t t329 = gm_l33;
                                            gm_f_put_word_tfn443i(t327, t328, ((uint64_t)0ULL), t329);
                                            void * t330 = gm_l0;
                                            gm_b16_8 t331 = gm_l15;
                                            gm_f_put_word_tfn443i(t330, t331, ((uint64_t)1ULL), ((uint64_t)0ULL));
                                            void * t332 = gm_l0;
                                            gm_b16_8 t333 = gm_l15;
                                            uint32_t t334 = gm_l1;
                                            uint64_t t335 = (uint64_t)t334;
                                            gm_f_put_word_tfn443i(t332, t333, ((uint64_t)2ULL), t335);
                                            goto gm_lb27;
                                        }
gm_lb28:;
                                        {
                                            {
                                                uint8_t t336 = gm_l31;
                                                uint8_t t337 = (uint8_t)!t336;
                                                if (!t337) {
                                                    goto gm_lb33;
                                                }
                                                uint8_t t338 = gm_l32;
                                                if (!t338) {
                                                    goto gm_lb33;
                                                }
                                                void * t339 = gm_l0;
                                                gm_b16_8 t340 = gm_l15;
                                                void * t341 = gm_l0;
                                                void * t342 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t343)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t343, gm_srckqas99ada0fa, 141, 41);
                                                gm_b16_8 t344 = GM_LD(gm_b16_8, (((uint8_t *)t342) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                gm_b16_8 t345 = GM_LD(gm_b16_8, ((uint8_t *)&t344));
                                                uint64_t t346 = gm_f_word_o2rcrhs(t341, t345, ((uint64_t)0ULL));
                                                gm_f_put_ptr_188p3mm(t339, t340, t346);
                                                goto gm_lb32;
                                            }
gm_lb33:;
                                            gm_b16_8 t347 = gm_l15;
                                            void * t348 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t349 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t349)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t349, gm_srckqas99ada0fa, 143, 33);
                                            void * t350 = GM_LD(void *, (((uint8_t *)t348) + (uintptr_t)((uint64_t)0ULL) * 16));
                                            uint64_t t351 = GM_LD(uint64_t, ((((uint8_t *)t348) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                            uint64_t t352 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            uint64_t t353 = (uintptr_t)((uint64_t)0ULL);
                                            uint64_t t354 = (uintptr_t)t352;
                                            if (t353 > t354 || t354 > (uintptr_t)t351) gm_trap_slice(t353, t354, t351, gm_srckqas99ada0fa, 143, 33);
                                            uint64_t t355 = ((uintptr_t)t352) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t356;
                                            GM_ST(void *, (uint8_t *)&t356, (void *)(((uint8_t *)t350 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t356 + 8, (uintptr_t)(t355));
                                            gm_b16_8 t357 = GM_LD(gm_b16_8, ((uint8_t *)&t356));
                                            gm_f_copy_from_f7j6p05(t347, t357);
                                        }
gm_lb32:;
                                    }
gm_lb27:;
                                    goto gm_lb18;
                                }
gm_lb20:;
                                {
                                    {
                                        {
                                            uint8_t t358 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                            uint8_t t359 = (uint8_t)(t358 == ((uint8_t)9ULL));
                                            if (!t359) {
                                                goto gm_lb36;
                                            }
                                            goto gm_lb35;
                                        }
gm_lb36:;
                                        {
                                            uint8_t t360 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                            uint8_t t361 = (uint8_t)(t360 == ((uint8_t)11ULL));
                                            if (!t361) {
                                                goto gm_lb37;
                                            }
                                            goto gm_lb35;
                                        }
gm_lb37:;
                                        {
                                            uint8_t t362 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                            uint8_t t363 = (uint8_t)(t362 == ((uint8_t)13ULL));
                                            if (!t363) {
                                                goto gm_lb38;
                                            }
                                            goto gm_lb35;
                                        }
gm_lb38:;
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_b16_8 t364 = gm_l15;
                                    void * t365 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t366 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t366)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t366, gm_srckqas99ada0fa, 146, 69);
                                    void * t367 = GM_LD(void *, (((uint8_t *)t365) + (uintptr_t)((uint64_t)0ULL) * 16));
                                    uint64_t t368 = GM_LD(uint64_t, ((((uint8_t *)t365) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                    uint64_t t369 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint64_t t370 = (uintptr_t)((uint64_t)0ULL);
                                    uint64_t t371 = (uintptr_t)t369;
                                    if (t370 > t371 || t371 > (uintptr_t)t368) gm_trap_slice(t370, t371, t368, gm_srckqas99ada0fa, 146, 69);
                                    uint64_t t372 = ((uintptr_t)t369) - (uintptr_t)((uint64_t)0ULL);
                                    gm_b16_8 t373;
                                    GM_ST(void *, (uint8_t *)&t373, (void *)(((uint8_t *)t367 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t373 + 8, (uintptr_t)(t372));
                                    gm_b16_8 t374 = GM_LD(gm_b16_8, ((uint8_t *)&t373));
                                    gm_f_copy_from_f7j6p05(t364, t374);
                                    goto gm_lb18;
                                }
gm_lb34:;
                                {
                                    void * t375 = gm_l0;
                                    gm_tl874t2atnlh3 t376 = gm_l16;
                                    gm_tmn7n0n9raou5 t377 = gm_l29;
                                    gm_t88rcucg1b7uk t378 = gm_l30;
                                    void * t379 = gm_l4;
                                    gm_t88rcucg1b7uk t380 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t379) + 128));
                                    void * t381 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t382 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t382)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t382, gm_srckqas99ada0fa, 147, 61);
                                    gm_b16_8 t383 = GM_LD(gm_b16_8, (((uint8_t *)t381) + (uintptr_t)((uint64_t)0ULL) * 16));
                                    gm_b16_8 t384 = gm_l15;
                                    gm_f_coerce_bytes_9kf3u24((void *)&gm_l111, (void *)NULL, cx, NULL, t375, t376, t377, t378, t380, t383, t384);
                                    if (gm_unw.kind) {
                                        goto gm_ld98_1;
                                    }
                                    uint8_t t385 = (uint8_t)!((((uint8_t *)&gm_l111))[0] != 0);
                                    if (t385) {
                                    } else {
                                        gm_t76123gfet73g t386 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l111) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                        ((uint8_t *)&F.ret)[0] = 1;
                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t386);
                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                        goto gm_ld98_1;
                                    }
                                    goto gm_lb18;
                                }
gm_lb39:;
                                gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 129, 32);
                            }
gm_lb18:;
                            goto gm_lb12;
                        }
gm_lb17:;
                    }
                    {
                        {
                            uint8_t t387 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t388 = (uint8_t)(t387 == ((uint8_t)5ULL));
                            if (!t388) {
                                goto gm_lb40;
                            }
                            gm_b16_8 t389 = GM_LD(gm_b16_8, (((uint8_t *)t205) + 8));
                            gm_l34 = t389;
                            {
                                {
                                    void * t390 = gm_l0;
                                    void * t391 = gm_l4;
                                    gm_t88rcucg1b7uk t392 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t391) + 128));
                                    gm_tkn42u7na3t81 t393 = gm_f_bits_struct_ty_22ue20s(t390, GM_CONV(gm_csguankko4lmhd, t392));
                                    gm_l112 = t393;
                                    uint8_t t394 = (uint8_t)((((uint8_t *)&gm_l112))[4] != 0);
                                    if (!t394) {
                                        goto gm_lb42;
                                    }
                                    gm_t88rcucg1b7uk t395 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l112));
                                    gm_l35 = t395;
                                    gm_l36 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                    gm_l38 = ((uint64_t)0ULL);
                                    uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    gm_l37 = t396;
                                    {
                                        for (;;) {
                                            uint64_t t397 = gm_l38;
                                            uint64_t t398 = gm_l37;
                                            uint8_t t399 = (t397 < t398);
                                            if (!t399) {
                                                goto gm_lb43;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t400 = gm_l38;
                                                        gm_l39 = t400;
                                                        void * t401 = gm_l0;
                                                        void * t402 = gm_l4;
                                                        gm_t88rcucg1b7uk t403 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t402) + 128));
                                                        uint64_t t404 = gm_l39;
                                                        if (!((uint64_t)(t404) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckqas99ada0fa, 153, 46);
                                                        uint32_t t405 = (uint32_t)t404;
                                                        gm_tplpbqf3duvn3 t406 = gm_f_bits_field_vqua3kd((void *)NULL, cx, NULL, t401, t403, t405);
                                                        if (gm_unw.kind) {
                                                            goto gm_ld98_1;
                                                        }
                                                        gm_l40 = t406;
                                                        unsigned __int128 t407 = gm_l36;
                                                        void * t408 = gm_l0;
                                                        gm_t88rcucg1b7uk t409 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                                                        void * t410 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                        uint64_t t411 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                        uint64_t t412 = gm_l39;
                                                        gm_b16_8 t413 = GM_LD(gm_b16_8, (((uint8_t *)t410) + (uintptr_t)t412 * 16));
                                                        gm_b16_8 t414 = GM_LD(gm_b16_8, ((uint8_t *)&t413));
                                                        unsigned __int128 t415 = gm_f_bits_raw_t6dqs65((void *)NULL, cx, NULL, t408, t409, t414);
                                                        if (gm_unw.kind) {
                                                            goto gm_ld98_1;
                                                        }
                                                        uint32_t t416 = GM_LD(uint32_t, ((uint8_t *)&gm_l40));
                                                        unsigned __int128 t417 = (unsigned __int128)t416;
                                                        unsigned __int128 n418 = (unsigned __int128)t417;
                                                        if (n418 >= 128) gm_trap_shift((uint64_t)n418, "u128", gm_srckqas99ada0fa, 154, 28);
                                                        unsigned __int128 r419 = (unsigned __int128)((unsigned __int128)t415 << (int)n418);
                                                        bool o420 = (unsigned __int128)(r419 >> (int)n418) != t415;
                                                        if (o420) gm_trap("integer overflow in `<<`", gm_srckqas99ada0fa, 154, 28);
                                                        unsigned __int128 t421 = r419;
                                                        unsigned __int128 t422 = (unsigned __int128)(t407 | t421);
                                                        gm_l36 = t422;
                                                        goto gm_lb46;
                                                    }
gm_lb47:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 152, 17);
                                                }
gm_lb46:;
                                            }
gm_lb45:;
                                            uint64_t t423 = gm_l38;
                                            uint64_t t424 = (uint64_t)((uint64_t)t423 + (uint64_t)((uint64_t)1ULL));
                                            gm_l38 = t424;
                                        }
                                    }
gm_lb43:;
                                    void * t425 = gm_l0;
                                    void * t426 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                    uint64_t t427 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    void * t428 = gm_l0;
                                    gm_t88rcucg1b7uk t429 = gm_l35;
                                    uint64_t t430 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t428, t429);
                                    if (gm_unw.kind) {
                                        goto gm_ld98_1;
                                    }
                                    uint64_t t431 = gm_f_us_cuv01fp(t430);
                                    uint64_t t432 = (uintptr_t)((uint64_t)0ULL);
                                    uint64_t t433 = (uintptr_t)t431;
                                    if (t432 > t433 || t433 > (uintptr_t)t427) gm_trap_slice(t432, t433, t427, gm_srckqas99ada0fa, 156, 28);
                                    uint64_t t434 = ((uintptr_t)t431) - (uintptr_t)((uint64_t)0ULL);
                                    gm_b16_8 t435;
                                    GM_ST(void *, (uint8_t *)&t435, (void *)(((uint8_t *)t426 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t435 + 8, (uintptr_t)(t434));
                                    unsigned __int128 t436 = gm_l36;
                                    gm_f_put_uint_cddin99(t425, t435, t436);
                                    goto gm_lb41;
                                }
gm_lb42:;
                                gm_l42 = ((uint64_t)0ULL);
                                uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                gm_l41 = t437;
                                {
                                    {
                                        uint64_t t438 = gm_l42;
                                        uint64_t t439 = gm_l41;
                                        uint8_t t440 = (t438 < t439);
                                        if (!t440) {
                                            goto gm_lb92;
                                        }
                                        uint64_t t441 = (uint64_t)((uint64_t)t439 - (uint64_t)((uint64_t)1ULL));
                                        uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                        uint8_t t443 = (t441 < t442);
                                        if (!t443) {
                                            goto gm_lb92;
                                        }
                                        for (;;) {
                                            uint64_t t444 = gm_l42;
                                            uint64_t t445 = gm_l41;
                                            uint8_t t446 = (t444 < t445);
                                            if (!t446) {
                                                goto gm_lb48;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t447 = gm_l42;
                                                        gm_l43 = t447;
                                                        void * t448 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                                        uint64_t t449 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                        uint64_t t450 = gm_l43;
                                                        uint64_t t451 = GM_LD(uint64_t, (((uint8_t *)t448) + (uintptr_t)t450 * 8));
                                                        uint64_t t452 = gm_f_us_cuv01fp(t451);
                                                        gm_l44 = t452;
                                                        void * t453 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                        uint64_t t454 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint64_t t455 = gm_l44;
                                                        uint64_t t456 = gm_l44;
                                                        void * t457 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                        uint64_t t458 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                        uint64_t t459 = gm_l43;
                                                        uint64_t t460 = GM_LD(uint64_t, ((((uint8_t *)t457) + (uintptr_t)t459 * 16) + 8));
                                                        uint64_t r461; bool o462 = __builtin_add_overflow(t456, t460, &r461);
                                                        if (o462) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 160, 26);
                                                        uint64_t t463 = r461;
                                                        uint64_t t464 = (uintptr_t)t455;
                                                        uint64_t t465 = (uintptr_t)t463;
                                                        if (t464 > t465 || t465 > (uintptr_t)t454) gm_trap_slice(t464, t465, t454, gm_srckqas99ada0fa, 160, 21);
                                                        uint64_t t466 = ((uintptr_t)t463) - (uintptr_t)t455;
                                                        gm_b16_8 t467;
                                                        GM_ST(void *, (uint8_t *)&t467, (void *)(((uint8_t *)t453 + (uintptr_t)t455 * 1)));
                                                        GM_ST(uintptr_t, (uint8_t *)&t467 + 8, (uintptr_t)(t466));
                                                        void * t468 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                        uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                        uint64_t t470 = gm_l43;
                                                        gm_b16_8 t471 = GM_LD(gm_b16_8, (((uint8_t *)t468) + (uintptr_t)t470 * 16));
                                                        gm_b16_8 t472 = GM_LD(gm_b16_8, ((uint8_t *)&t471));
                                                        gm_f_copy_from_f7j6p05(t467, t472);
                                                        goto gm_lb94;
                                                    }
gm_lb95:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 158, 17);
                                                }
gm_lb94:;
                                            }
gm_lb93:;
                                            uint64_t t473 = gm_l42;
                                            uint64_t t474 = (uint64_t)((uint64_t)t473 + (uint64_t)((uint64_t)1ULL));
                                            gm_l42 = t474;
                                        }
                                    }
gm_lb92:;
                                    for (;;) {
                                        uint64_t t475 = gm_l42;
                                        uint64_t t476 = gm_l41;
                                        uint8_t t477 = (t475 < t476);
                                        if (!t477) {
                                            goto gm_lb48;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t478 = gm_l42;
                                                    gm_l43 = t478;
                                                    void * t479 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                                    uint64_t t480 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                    uint64_t t481 = gm_l43;
                                                    if ((uintptr_t)t481 >= (uintptr_t)(t480)) gm_trap_index((uintptr_t)t481, t480, gm_srckqas99ada0fa, 159, 29);
                                                    uint64_t t482 = GM_LD(uint64_t, (((uint8_t *)t479) + (uintptr_t)t481 * 8));
                                                    uint64_t t483 = gm_f_us_cuv01fp(t482);
                                                    gm_l44 = t483;
                                                    void * t484 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                    uint64_t t485 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                    uint64_t t486 = gm_l44;
                                                    uint64_t t487 = gm_l44;
                                                    void * t488 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                    uint64_t t489 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                    uint64_t t490 = gm_l43;
                                                    uint64_t t491 = GM_LD(uint64_t, ((((uint8_t *)t488) + (uintptr_t)t490 * 16) + 8));
                                                    uint64_t r492; bool o493 = __builtin_add_overflow(t487, t491, &r492);
                                                    if (o493) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 160, 26);
                                                    uint64_t t494 = r492;
                                                    uint64_t t495 = (uintptr_t)t486;
                                                    uint64_t t496 = (uintptr_t)t494;
                                                    if (t495 > t496 || t496 > (uintptr_t)t485) gm_trap_slice(t495, t496, t485, gm_srckqas99ada0fa, 160, 21);
                                                    uint64_t t497 = ((uintptr_t)t494) - (uintptr_t)t486;
                                                    gm_b16_8 t498;
                                                    GM_ST(void *, (uint8_t *)&t498, (void *)(((uint8_t *)t484 + (uintptr_t)t486 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t498 + 8, (uintptr_t)(t497));
                                                    void * t499 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                    uint64_t t500 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                    uint64_t t501 = gm_l43;
                                                    gm_b16_8 t502 = GM_LD(gm_b16_8, (((uint8_t *)t499) + (uintptr_t)t501 * 16));
                                                    gm_b16_8 t503 = GM_LD(gm_b16_8, ((uint8_t *)&t502));
                                                    gm_f_copy_from_f7j6p05(t498, t503);
                                                    goto gm_lb51;
                                                }
gm_lb52:;
                                                gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 158, 17);
                                            }
gm_lb51:;
                                        }
gm_lb50:;
                                        uint64_t t504 = gm_l42;
                                        uint64_t t505 = (uint64_t)((uint64_t)t504 + (uint64_t)((uint64_t)1ULL));
                                        gm_l42 = t505;
                                    }
                                }
gm_lb48:;
                            }
gm_lb41:;
                            goto gm_lb12;
                        }
gm_lb40:;
                    }
                    {
                        {
                            uint8_t t506 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t507 = (uint8_t)(t506 == ((uint8_t)6ULL));
                            if (!t507) {
                                goto gm_lb53;
                            }
                            uint32_t t508 = GM_LD(uint32_t, (((uint8_t *)t205) + 8));
                            gm_l45 = t508;
                            gm_t88rcucg1b7uk t509 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t205) + 8) + 4));
                            gm_l46 = t509;
                            void * t510 = gm_l0;
                            gm_t88rcucg1b7uk t511 = gm_l46;
                            void * t512 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t513 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t513)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t513, gm_srckqas99ada0fa, 164, 47);
                            gm_b16_8 t514 = GM_LD(gm_b16_8, (((uint8_t *)t512) + (uintptr_t)((uint64_t)0ULL) * 16));
                            uint32_t t515 = gm_l45;
                            gm_b16_8 t516 = gm_l15;
                            gm_b0_1 t517 = gm_f_read_field_ua0742c((void *)NULL, cx, NULL, t510, t511, t514, t515, t516);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            goto gm_lb12;
                        }
gm_lb53:;
                        {
                            uint8_t t518 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t519 = (uint8_t)(t518 == ((uint8_t)7ULL));
                            if (!t519) {
                                goto gm_lb54;
                            }
                            uint32_t t520 = GM_LD(uint32_t, (((uint8_t *)t205) + 8));
                            gm_l47 = t520;
                            gm_b16_8 t521 = gm_l15;
                            void * t522 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t523 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t523)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t523, gm_srckqas99ada0fa, 166, 25);
                            void * t524 = GM_LD(void *, (((uint8_t *)t522) + (uintptr_t)((uint64_t)0ULL) * 16));
                            uint64_t t525 = GM_LD(uint64_t, ((((uint8_t *)t522) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                            uint64_t t526 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t527 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t528 = (uintptr_t)t526;
                            if (t527 > t528 || t528 > (uintptr_t)t525) gm_trap_slice(t527, t528, t525, gm_srckqas99ada0fa, 166, 25);
                            uint64_t t529 = ((uintptr_t)t526) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t530;
                            GM_ST(void *, (uint8_t *)&t530, (void *)(((uint8_t *)t524 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t530 + 8, (uintptr_t)(t529));
                            gm_b16_8 t531 = GM_LD(gm_b16_8, ((uint8_t *)&t530));
                            gm_f_copy_from_f7j6p05(t521, t531);
                            void * t532 = gm_l0;
                            void * t533 = gm_l4;
                            gm_t88rcucg1b7uk t534 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t533) + 128));
                            uint32_t t535 = gm_l47;
                            gm_tplpbqf3duvn3 t536 = gm_f_bits_field_vqua3kd((void *)NULL, cx, NULL, t532, t534, t535);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            gm_l48 = t536;
                            void * t537 = gm_l0;
                            void * t538 = gm_l4;
                            gm_t88rcucg1b7uk t539 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t538) + 128));
                            gm_tkn42u7na3t81 t540 = gm_f_bits_struct_ty_22ue20s(t537, GM_CONV(gm_csguankko4lmhd, t539));
                            gm_l113 = t540;
                            uint8_t t541 = (uint8_t)((((uint8_t *)&gm_l113))[4] != 0);
                            if (t541) {
                                gm_t88rcucg1b7uk t542 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l113));
                                gm_l49 = t542;
                            } else {
                                void * t543 = gm_l4;
                                gm_t88rcucg1b7uk t544 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t543) + 128));
                                gm_l49 = t544;
                            }
                            void * t545 = gm_l0;
                            gm_t88rcucg1b7uk t546 = gm_l49;
                            uint64_t t547 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t545, t546);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            uint64_t t548 = gm_f_us_cuv01fp(t547);
                            gm_l50 = t548;
                            void * t549 = gm_l0;
                            void * t550 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t551 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t552 = gm_l50;
                            uint64_t t553 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t554 = (uintptr_t)t552;
                            if (t553 > t554 || t554 > (uintptr_t)t551) gm_trap_slice(t553, t554, t551, gm_srckqas99ada0fa, 170, 33);
                            uint64_t t555 = ((uintptr_t)t552) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t556;
                            GM_ST(void *, (uint8_t *)&t556, (void *)(((uint8_t *)t550 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t556 + 8, (uintptr_t)(t555));
                            gm_b16_8 t557 = GM_LD(gm_b16_8, ((uint8_t *)&t556));
                            unsigned __int128 t558 = gm_f_get_uint_bq8c4b7(t549, t557);
                            gm_l51 = t558;
                            void * t559 = gm_l0;
                            gm_t88rcucg1b7uk t560 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l48) + 4));
                            uint32_t t561 = gm_f_bit_width_0fd5f52((void *)NULL, cx, NULL, t559, t560);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            gm_l52 = t561;
                            uint32_t t562 = gm_l52;
                            uint8_t t563 = (t562 >= ((uint32_t)128ULL));
                            if (t563) {
                                unsigned __int128 t564 = (unsigned __int128)~((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                gm_l114 = t564;
                            } else {
                                uint32_t t565 = gm_l52;
                                unsigned __int128 t566 = (unsigned __int128)t565;
                                unsigned __int128 n567 = (unsigned __int128)t566;
                                if (n567 >= 128) gm_trap_shift((uint64_t)n567, "u128", gm_srckqas99ada0fa, 172, 52);
                                unsigned __int128 r568 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n567);
                                bool o569 = (unsigned __int128)(r568 >> (int)n567) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                if (o569) gm_trap("integer overflow in `<<`", gm_srckqas99ada0fa, 172, 52);
                                unsigned __int128 t570 = r568;
                                unsigned __int128 x573 = t570;
                                unsigned __int128 r571 = (unsigned __int128)(x573 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o572 = r571 > x573;
                                if (o572) gm_trap("integer overflow in `-`", gm_srckqas99ada0fa, 172, 51);
                                unsigned __int128 t574 = r571;
                                gm_l114 = t574;
                            }
                            unsigned __int128 t575 = gm_l114;
                            uint32_t t576 = GM_LD(uint32_t, ((uint8_t *)&gm_l48));
                            unsigned __int128 t577 = (unsigned __int128)t576;
                            unsigned __int128 n578 = (unsigned __int128)t577;
                            if (n578 >= 128) gm_trap_shift((uint64_t)n578, "u128", gm_srckqas99ada0fa, 172, 21);
                            unsigned __int128 r579 = (unsigned __int128)((unsigned __int128)t575 << (int)n578);
                            bool o580 = (unsigned __int128)(r579 >> (int)n578) != t575;
                            if (o580) gm_trap("integer overflow in `<<`", gm_srckqas99ada0fa, 172, 21);
                            unsigned __int128 t581 = r579;
                            gm_l53 = t581;
                            void * t582 = gm_l0;
                            gm_t88rcucg1b7uk t583 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l48) + 4));
                            void * t584 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t585 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t585)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t585, gm_srckqas99ada0fa, 173, 38);
                            gm_b16_8 t586 = GM_LD(gm_b16_8, (((uint8_t *)t584) + (uintptr_t)((uint64_t)1ULL) * 16));
                            gm_b16_8 t587 = GM_LD(gm_b16_8, ((uint8_t *)&t586));
                            unsigned __int128 t588 = gm_f_bits_raw_t6dqs65((void *)NULL, cx, NULL, t582, t583, t587);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            gm_l54 = t588;
                            void * t589 = gm_l0;
                            void * t590 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t591 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t592 = gm_l50;
                            uint64_t t593 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t594 = (uintptr_t)t592;
                            if (t593 > t594 || t594 > (uintptr_t)t591) gm_trap_slice(t593, t594, t591, gm_srckqas99ada0fa, 174, 24);
                            uint64_t t595 = ((uintptr_t)t592) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t596;
                            GM_ST(void *, (uint8_t *)&t596, (void *)(((uint8_t *)t590 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t596 + 8, (uintptr_t)(t595));
                            unsigned __int128 t597 = gm_l51;
                            unsigned __int128 t598 = gm_l53;
                            unsigned __int128 t599 = (unsigned __int128)~t598;
                            unsigned __int128 t600 = (unsigned __int128)(t597 & t599);
                            unsigned __int128 t601 = gm_l54;
                            uint32_t t602 = GM_LD(uint32_t, ((uint8_t *)&gm_l48));
                            unsigned __int128 t603 = (unsigned __int128)t602;
                            unsigned __int128 n604 = (unsigned __int128)t603;
                            if (n604 >= 128) gm_trap_shift((uint64_t)n604, "u128", gm_srckqas99ada0fa, 174, 53);
                            unsigned __int128 r605 = (unsigned __int128)((unsigned __int128)t601 << (int)n604);
                            bool o606 = (unsigned __int128)(r605 >> (int)n604) != t601;
                            if (o606) gm_trap("integer overflow in `<<`", gm_srckqas99ada0fa, 174, 53);
                            unsigned __int128 t607 = r605;
                            unsigned __int128 t608 = gm_l53;
                            unsigned __int128 t609 = (unsigned __int128)(t607 & t608);
                            unsigned __int128 t610 = (unsigned __int128)(t600 | t609);
                            gm_f_put_uint_cddin99(t589, t596, t610);
                            goto gm_lb12;
                        }
gm_lb54:;
                    }
                    {
                        {
                            uint8_t t611 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t612 = (uint8_t)(t611 == ((uint8_t)8ULL));
                            if (!t612) {
                                goto gm_lb55;
                            }
                            uint64_t t613 = GM_LD(uint64_t, (((uint8_t *)t205) + 8));
                            gm_l55 = t613;
                            uint64_t t614 = gm_l55;
                            uint8_t t615 = (t614 > ((uint64_t)0ULL));
                            if (t615) {
                                uint64_t t616 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t617 = gm_l55;
                                uint64_t t618 = gm_f_us_cuv01fp(t617);
                                if (t618 == 0) gm_trap("division by zero", gm_srckqas99ada0fa, 177, 18);
                                uint64_t t619 = (uint64_t)(t616 / t618);
                                gm_l56 = t619;
                                uint64_t t620 = gm_l56;
                                uint8_t t621 = (t620 > ((uint64_t)0ULL));
                                if (t621) {
                                    gm_l57 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t622 = gm_l57;
                                            uint64_t t623 = gm_l56;
                                            uint64_t r624; bool o625 = __builtin_add_overflow(t622, t623, &r624);
                                            if (o625) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 180, 23);
                                            uint64_t t626 = r624;
                                            uint64_t t627 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            uint8_t t628 = (t626 <= t627);
                                            if (!t628) {
                                                goto gm_lb56;
                                            }
                                            {
                                                void * t629 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                uint64_t t630 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                uint64_t t631 = gm_l57;
                                                uint64_t t632 = gm_l57;
                                                uint64_t t633 = gm_l56;
                                                uint64_t r634; bool o635 = __builtin_add_overflow(t632, t633, &r634);
                                                if (o635) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 181, 26);
                                                uint64_t t636 = r634;
                                                uint64_t t637 = (uintptr_t)t631;
                                                uint64_t t638 = (uintptr_t)t636;
                                                if (t637 > t638 || t638 > (uintptr_t)t630) gm_trap_slice(t637, t638, t630, gm_srckqas99ada0fa, 181, 21);
                                                uint64_t t639 = ((uintptr_t)t636) - (uintptr_t)t631;
                                                gm_b16_8 t640;
                                                GM_ST(void *, (uint8_t *)&t640, (void *)(((uint8_t *)t629 + (uintptr_t)t631 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t640 + 8, (uintptr_t)(t639));
                                                void * t641 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                uint64_t t642 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t642)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t642, gm_srckqas99ada0fa, 181, 43);
                                                void * t643 = GM_LD(void *, (((uint8_t *)t641) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                uint64_t t644 = GM_LD(uint64_t, ((((uint8_t *)t641) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                uint64_t t645 = gm_l56;
                                                uint64_t t646 = (uintptr_t)((uint64_t)0ULL);
                                                uint64_t t647 = (uintptr_t)t645;
                                                if (t646 > t647 || t647 > (uintptr_t)t644) gm_trap_slice(t646, t647, t644, gm_srckqas99ada0fa, 181, 43);
                                                uint64_t t648 = ((uintptr_t)t645) - (uintptr_t)((uint64_t)0ULL);
                                                gm_b16_8 t649;
                                                GM_ST(void *, (uint8_t *)&t649, (void *)(((uint8_t *)t643 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t649 + 8, (uintptr_t)(t648));
                                                gm_b16_8 t650 = GM_LD(gm_b16_8, ((uint8_t *)&t649));
                                                gm_f_copy_from_f7j6p05(t640, t650);
                                                uint64_t t651 = gm_l57;
                                                uint64_t t652 = gm_l56;
                                                uint64_t r653; bool o654 = __builtin_add_overflow(t651, t652, &r653);
                                                if (o654) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 182, 21);
                                                uint64_t t655 = r653;
                                                gm_l57 = t655;
                                            }
gm_lb58:;
                                        }
                                    }
gm_lb56:;
                                }
                            }
                            goto gm_lb12;
                        }
gm_lb55:;
                        {
                            uint8_t t656 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t657 = (uint8_t)(t656 == ((uint8_t)9ULL));
                            if (!t657) {
                                goto gm_lb59;
                            }
                            uint8_t t658 = GM_LD(uint8_t, (((uint8_t *)t205) + 8));
                            gm_l58 = t658;
                            gm_b16_8 t659 = gm_l15;
                            uint8_t t660 = gm_l58;
                            gm_f_fill_abmf5g5(t659, t660);
                            goto gm_lb12;
                        }
gm_lb59:;
                        {
                            uint8_t t661 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t662 = (uint8_t)(t661 == ((uint8_t)10ULL));
                            if (!t662) {
                                goto gm_lb60;
                            }
                            gm_b16_8 t663 = GM_LD(gm_b16_8, (((uint8_t *)t205) + 8));
                            gm_l59 = t663;
                            uint8_t t664 = GM_LD(uint8_t, ((((uint8_t *)t205) + 8) + 16));
                            gm_l60 = t664;
                            void * t665 = gm_l0;
                            gm_tl874t2atnlh3 t666 = gm_l16;
                            gm_b16_8 t667 = gm_l59;
                            uint8_t t668 = gm_l60;
                            gm_f_string_literal_337m6cd((void *)&gm_l115, (void *)NULL, cx, NULL, t665, t666, t667, t668);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            uint8_t t669 = (uint8_t)!((((uint8_t *)&gm_l115))[0] != 0);
                            if (t669) {
                            } else {
                                gm_t76123gfet73g t670 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l115) + 8));
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t670);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            uint64_t t671 = GM_LD(uint64_t, (((uint8_t *)&gm_l115) + 8));
                            gm_l61 = t671;
                            uint8_t t672 = gm_l60;
                            if (t672) {
                                void * t673 = gm_l0;
                                gm_b16_8 t674 = gm_l15;
                                uint64_t t675 = gm_l61;
                                gm_f_put_ptr_188p3mm(t673, t674, t675);
                            } else {
                                void * t676 = gm_l0;
                                gm_b16_8 t677 = gm_l15;
                                uint64_t t678 = gm_l61;
                                uint64_t t679 = GM_LD(uint64_t, (((uint8_t *)&gm_l59) + 8));
                                uint64_t t680 = (uint64_t)t679;
                                gm_f_put_slice_ko14loi(t676, t677, t678, t680);
                            }
                            goto gm_lb12;
                        }
gm_lb60:;
                    }
                    {
                        {
                            uint8_t t681 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t682 = (uint8_t)(t681 == ((uint8_t)11ULL));
                            if (!t682) {
                                goto gm_lb61;
                            }
                            gm_t9qkh0rsooc8d t683 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t205) + 8));
                            gm_l62 = t683;
                            {
                                {
                                    uint8_t t684 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                                    uint8_t t685 = (uint8_t)(t684 == ((uint8_t)0ULL));
                                    if (!t685) {
                                        goto gm_lb63;
                                    }
                                    gm_b16_8 t686 = gm_l15;
                                    gm_f_fill_abmf5g5(t686, ((uint8_t)0ULL));
                                    goto gm_lb62;
                                }
gm_lb63:;
                                {
                                    uint8_t t687 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                                    uint8_t t688 = (uint8_t)(t687 == ((uint8_t)1ULL));
                                    if (!t688) {
                                        goto gm_lb64;
                                    }
                                    void * t689 = gm_l0;
                                    void * t690 = gm_l4;
                                    gm_t88rcucg1b7uk t691 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t690) + 128));
                                    gm_b16_8 t692 = gm_l15;
                                    void * t693 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t694 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t694)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t694, gm_srckqas99ada0fa, 193, 43);
                                    gm_b16_8 t695 = GM_LD(gm_b16_8, (((uint8_t *)t693) + (uintptr_t)((uint64_t)0ULL) * 16));
                                    gm_b16_8 t696 = GM_LD(gm_b16_8, ((uint8_t *)&t695));
                                    gm_b0_1 t697 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t689, t691, t692, t696);
                                    if (gm_unw.kind) {
                                        goto gm_ld98_1;
                                    }
                                    goto gm_lb62;
                                }
gm_lb64:;
                                {
                                    uint8_t t698 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                                    uint8_t t699 = (uint8_t)(t698 == ((uint8_t)2ULL));
                                    if (!t699) {
                                        goto gm_lb65;
                                    }
                                    void * t700 = gm_l0;
                                    void * t701 = gm_l4;
                                    gm_t88rcucg1b7uk t702 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t701) + 128));
                                    gm_b16_8 t703 = gm_l15;
                                    uint64_t t704 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint8_t t705 = (t704 > ((uint64_t)0ULL));
                                    if (t705) {
                                        void * t706 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                        uint64_t t707 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        gm_b16_8 t708 = GM_LD(gm_b16_8, (((uint8_t *)t706) + (uintptr_t)((uint64_t)0ULL) * 16));
                                        gm_b16_8 t709 = GM_LD(gm_b16_8, ((uint8_t *)&t708));
                                        gm_l116 = t709;
                                    } else {
                                        gm_b16_8 t710 = gm_f_empty_slice_ijtp9lo();
                                        gm_b16_8 t711 = GM_LD(gm_b16_8, ((uint8_t *)&t710));
                                        gm_l116 = t711;
                                    }
                                    gm_b16_8 t712 = gm_l116;
                                    gm_b0_1 t713 = gm_f_make_res_085nq6f((void *)NULL, cx, NULL, t700, t702, t703, ((uint8_t)0), t712);
                                    if (gm_unw.kind) {
                                        goto gm_ld98_1;
                                    }
                                    goto gm_lb62;
                                }
gm_lb65:;
                                {
                                    uint8_t t714 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                                    uint8_t t715 = (uint8_t)(t714 == ((uint8_t)3ULL));
                                    if (!t715) {
                                        goto gm_lb66;
                                    }
                                    void * t716 = gm_l0;
                                    void * t717 = gm_l4;
                                    gm_t88rcucg1b7uk t718 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t717) + 128));
                                    gm_b16_8 t719 = gm_l15;
                                    void * t720 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t721 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t721)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t721, gm_srckqas99ada0fa, 195, 47);
                                    gm_b16_8 t722 = GM_LD(gm_b16_8, (((uint8_t *)t720) + (uintptr_t)((uint64_t)0ULL) * 16));
                                    gm_b16_8 t723 = GM_LD(gm_b16_8, ((uint8_t *)&t722));
                                    gm_b0_1 t724 = gm_f_make_res_085nq6f((void *)NULL, cx, NULL, t716, t718, t719, ((uint8_t)1), t723);
                                    if (gm_unw.kind) {
                                        goto gm_ld98_1;
                                    }
                                    goto gm_lb62;
                                }
gm_lb66:;
                                gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 191, 24);
                            }
gm_lb62:;
                            goto gm_lb12;
                        }
gm_lb61:;
                        {
                            uint8_t t725 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t726 = (uint8_t)(t725 == ((uint8_t)12ULL));
                            if (!t726) {
                                goto gm_lb67;
                            }
                            uint32_t t727 = GM_LD(uint32_t, (((uint8_t *)t205) + 8));
                            gm_l63 = t727;
                            void * t728 = gm_l0;
                            void * t729 = gm_l4;
                            gm_t88rcucg1b7uk t730 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t729) + 128));
                            gm_b16_8 t731 = gm_l15;
                            uint32_t t732 = gm_l63;
                            uint64_t t733 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint8_t t734 = (t733 > ((uint64_t)0ULL));
                            if (t734) {
                                void * t735 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t736 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                gm_b16_8 t737 = GM_LD(gm_b16_8, (((uint8_t *)t735) + (uintptr_t)((uint64_t)0ULL) * 16));
                                gm_b16_8 t738 = GM_LD(gm_b16_8, ((uint8_t *)&t737));
                                gm_l117 = t738;
                            } else {
                                gm_b16_8 t739 = gm_f_empty_slice_ijtp9lo();
                                gm_b16_8 t740 = GM_LD(gm_b16_8, ((uint8_t *)&t739));
                                gm_l117 = t740;
                            }
                            gm_b16_8 t741 = gm_l117;
                            gm_b0_1 t742 = gm_f_make_variant_bn3d74n((void *)NULL, cx, NULL, t728, t730, t731, t732, t741);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            goto gm_lb12;
                        }
gm_lb67:;
                    }
                    {
                        {
                            uint8_t t743 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t744 = (uint8_t)(t743 == ((uint8_t)13ULL));
                            if (!t744) {
                                goto gm_lb68;
                            }
                            uint8_t t745 = GM_LD(uint8_t, (((uint8_t *)t205) + 8));
                            gm_l64 = t745;
                            uint64_t t746 = GM_LD(uint64_t, ((((uint8_t *)t205) + 8) + 8));
                            gm_l65 = t746;
                            void * t747 = gm_l0;
                            void * t748 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t749 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t749)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t749, gm_srckqas99ada0fa, 199, 32);
                            gm_b16_8 t750 = GM_LD(gm_b16_8, (((uint8_t *)t748) + (uintptr_t)((uint64_t)1ULL) * 16));
                            gm_b16_8 t751 = GM_LD(gm_b16_8, ((uint8_t *)&t750));
                            uint64_t t752 = gm_f_gen_index_o6g9ar2(t747, t751);
                            gm_l66 = t752;
                            void * t753 = gm_l0;
                            void * t754 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t755 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t755)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t755, gm_srckqas99ada0fa, 200, 32);
                            gm_b16_8 t756 = GM_LD(gm_b16_8, (((uint8_t *)t754) + (uintptr_t)((uint64_t)2ULL) * 16));
                            gm_b16_8 t757 = GM_LD(gm_b16_8, ((uint8_t *)&t756));
                            uint64_t t758 = gm_f_gen_index_o6g9ar2(t753, t757);
                            gm_l67 = t758;
                            uint8_t t759 = gm_l64;
                            if (t759) {
                                uint64_t t760 = gm_l67;
                                uint64_t r761; bool o762 = __builtin_add_overflow(t760, ((uint64_t)1ULL), &r761);
                                uint64_t t763 = o762 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r761;
                                gm_l67 = t763;
                            }
                            void * t764 = gm_l0;
                            gm_b16_8 t765 = gm_l15;
                            void * t766 = gm_l0;
                            void * t767 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t768 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t768)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t768, gm_srckqas99ada0fa, 202, 37);
                            gm_b16_8 t769 = GM_LD(gm_b16_8, (((uint8_t *)t767) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_b16_8 t770 = GM_LD(gm_b16_8, ((uint8_t *)&t769));
                            uint64_t t771 = gm_f_ptr_of_b77b4c9(t766, t770);
                            uint64_t t772 = gm_l66;
                            uint64_t t773 = gm_l65;
                            uint64_t t774 = (uint64_t)((uint64_t)t772 * (uint64_t)t773);
                            uint64_t t775 = (uint64_t)((uint64_t)t771 + (uint64_t)t774);
                            uint64_t t776 = gm_l67;
                            uint64_t t777 = gm_l66;
                            uint64_t t778 = (uint64_t)((uint64_t)t776 - (uint64_t)t777);
                            gm_f_put_slice_ko14loi(t764, t765, t775, t778);
                            goto gm_lb12;
                        }
gm_lb68:;
                        {
                            uint8_t t779 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t780 = (uint8_t)(t779 == ((uint8_t)14ULL));
                            if (!t780) {
                                goto gm_lb69;
                            }
                            uint8_t t781 = GM_LD(uint8_t, (((uint8_t *)t205) + 8));
                            gm_l68 = t781;
                            uint8_t t782 = GM_LD(uint8_t, ((((uint8_t *)t205) + 8) + 1));
                            gm_l69 = t782;
                            void * t783 = gm_l0;
                            void * t784 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t785 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t785)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t785, gm_srckqas99ada0fa, 205, 32);
                            gm_b16_8 t786 = GM_LD(gm_b16_8, (((uint8_t *)t784) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_b16_8 t787 = GM_LD(gm_b16_8, ((uint8_t *)&t786));
                            uint64_t t788 = gm_f_gen_index_o6g9ar2(t783, t787);
                            gm_l70 = t788;
                            void * t789 = gm_l0;
                            void * t790 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t791 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t791)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t791, gm_srckqas99ada0fa, 206, 32);
                            gm_b16_8 t792 = GM_LD(gm_b16_8, (((uint8_t *)t790) + (uintptr_t)((uint64_t)1ULL) * 16));
                            gm_b16_8 t793 = GM_LD(gm_b16_8, ((uint8_t *)&t792));
                            uint64_t t794 = gm_f_gen_index_o6g9ar2(t789, t793);
                            gm_l71 = t794;
                            uint8_t t795 = gm_l68;
                            if (t795) {
                                uint64_t t796 = gm_l71;
                                uint64_t r797; bool o798 = __builtin_add_overflow(t796, ((uint64_t)1ULL), &r797);
                                uint64_t t799 = o798 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r797;
                                gm_l71 = t799;
                            }
                            uint8_t t800 = gm_l69;
                            if (t800) {
                                void * t801 = gm_l0;
                                void * t802 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t803 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t803)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t803, gm_srckqas99ada0fa, 208, 52);
                                gm_b16_8 t804 = GM_LD(gm_b16_8, (((uint8_t *)t802) + (uintptr_t)((uint64_t)2ULL) * 16));
                                gm_b16_8 t805 = GM_LD(gm_b16_8, ((uint8_t *)&t804));
                                uint64_t t806 = gm_f_gen_index_o6g9ar2(t801, t805);
                                gm_tf5srh4mp4b3i t807;
                                GM_ST(uint8_t, (uint8_t *)&t807 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t807 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t807 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t807), t806);
                                ((uint8_t *)&t807)[8] = 1;
                                gm_l72 = t807;
                            } else {
                                gm_tf5srh4mp4b3i t808;
                                memset(&t808, 0, sizeof t808);
                                gm_l72 = t808;
                            }
                            uint64_t t809 = gm_l70;
                            uint64_t t810 = gm_l71;
                            uint8_t t811 = (t809 > t810);
                            gm_l73 = t811;
                            {
                                {
                                    uint8_t t812 = (uint8_t)((((uint8_t *)&gm_l72))[8] != 0);
                                    if (!t812) {
                                        goto gm_lb71;
                                    }
                                    uint64_t t813 = GM_LD(uint64_t, ((uint8_t *)&gm_l72));
                                    gm_l74 = t813;
                                    uint64_t t814 = gm_l71;
                                    uint64_t t815 = gm_l74;
                                    uint8_t t816 = (t814 > t815);
                                    if (!t816) {
                                        goto gm_lb71;
                                    }
                                    gm_l73 = ((uint8_t)1);
                                    goto gm_lb70;
                                }
gm_lb71:;
                            }
gm_lb70:;
                            uint8_t t817 = gm_l73;
                            if (t817) {
                                {
                                    {
                                        uint8_t t818 = (uint8_t)((((uint8_t *)&gm_l72))[8] != 0);
                                        if (!t818) {
                                            goto gm_lb73;
                                        }
                                        uint64_t t819 = GM_LD(uint64_t, ((uint8_t *)&gm_l72));
                                        gm_l75 = t819;
                                        uint64_t t820 = gm_l75;
                                        gm_t4ce0jd3tdro4 t821;
                                        GM_ST(uint64_t, ((uint8_t *)&t821 + 0), t820);
                                        gm_b16_8 t822 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t821);
                                        if (gm_unw.kind) {
                                            goto gm_ld98_1;
                                        }
                                        gm_b16_8 t823 = GM_LD(gm_b16_8, ((uint8_t *)&t822));
                                        gm_l76 = t823;
                                        goto gm_lb72;
                                    }
gm_lb73:;
                                    gm_b16_8 t824;
                                    GM_ST(void *, (uint8_t *)&t824, (void *)(gm_sfqk3rro4g7t0));
                                    GM_ST(uintptr_t, (uint8_t *)&t824 + 8, (uintptr_t)(1));
                                    gm_l76 = t824;
                                }
gm_lb72:;
                                {
                                    void * t825 = gm_l0;
                                    gm_tl874t2atnlh3 t826 = gm_l16;
                                    uint64_t t827 = gm_l70;
                                    uint64_t t828 = gm_l71;
                                    gm_b16_8 t829 = gm_l76;
                                    gm_tbccvikg6b96e t830;
                                    GM_ST(uint64_t, ((uint8_t *)&t830 + 0), t827);
                                    GM_ST(uint64_t, ((uint8_t *)&t830 + 8), t828);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t830 + 16), t829);
                                    gm_b16_8 t831 = gm_f_format_3pa9rer((void *)NULL, cx, NULL, &t830);
                                    if (gm_unw.kind) {
                                        goto gm_ld98_1;
                                    }
                                    gm_b16_8 t832 = GM_LD(gm_b16_8, ((uint8_t *)&t831));
                                    gm_t76123gfet73g t833;
                                    gm_f_trap_qh84l9d((void *)&t833, (void *)NULL, cx, NULL, t825, t826, t832);
                                    if (gm_unw.kind) {
                                        goto gm_ld98_1;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                    ((uint8_t *)&F.ret)[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t833);
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                    goto gm_ld98_1;
                                }
                            }
                            goto gm_lb12;
                        }
gm_lb69:;
                    }
                    {
                        {
                            uint8_t t834 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t835 = (uint8_t)(t834 == ((uint8_t)15ULL));
                            if (!t835) {
                                goto gm_lb74;
                            }
                            void * t836 = gm_l0;
                            void * t837 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t838 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t838)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t838, gm_srckqas99ada0fa, 217, 31);
                            gm_b16_8 t839 = GM_LD(gm_b16_8, (((uint8_t *)t837) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_b16_8 t840 = GM_LD(gm_b16_8, ((uint8_t *)&t839));
                            uint64_t t841 = gm_f_gen_index_o6g9ar2(t836, t840);
                            gm_l77 = t841;
                            void * t842 = gm_l0;
                            void * t843 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t844 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t844)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t844, gm_srckqas99ada0fa, 218, 33);
                            gm_b16_8 t845 = GM_LD(gm_b16_8, (((uint8_t *)t843) + (uintptr_t)((uint64_t)1ULL) * 16));
                            gm_b16_8 t846 = GM_LD(gm_b16_8, ((uint8_t *)&t845));
                            uint64_t t847 = gm_f_gen_index_o6g9ar2(t842, t846);
                            gm_l78 = t847;
                            uint64_t t848 = gm_l77;
                            uint64_t t849 = gm_l78;
                            uint8_t t850 = (t848 >= t849);
                            if (t850) {
                                void * t851 = gm_l0;
                                gm_tl874t2atnlh3 t852 = gm_l16;
                                uint64_t t853 = gm_l77;
                                uint64_t t854 = gm_l78;
                                gm_t2lqu8jsj511d t855;
                                GM_ST(uint64_t, ((uint8_t *)&t855 + 0), t853);
                                GM_ST(uint64_t, ((uint8_t *)&t855 + 8), t854);
                                gm_b16_8 t856 = gm_f_format_2hd15t9((void *)NULL, cx, NULL, t855);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                                gm_b16_8 t857 = GM_LD(gm_b16_8, ((uint8_t *)&t856));
                                gm_t76123gfet73g t858;
                                gm_f_trap_qh84l9d((void *)&t858, (void *)NULL, cx, NULL, t851, t852, t857);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t858);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            goto gm_lb12;
                        }
gm_lb74:;
                        {
                            uint8_t t859 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t860 = (uint8_t)(t859 == ((uint8_t)16ULL));
                            if (!t860) {
                                goto gm_lb75;
                            }
                            uint32_t t861 = GM_LD(uint32_t, (((uint8_t *)t205) + 8));
                            gm_l79 = t861;
                            gm_t88rcucg1b7uk t862 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t205) + 8) + 4));
                            gm_l80 = t862;
                            void * t863 = gm_l0;
                            gm_t88rcucg1b7uk t864 = gm_l80;
                            void * t865 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t866 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t866)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t866, gm_srckqas99ada0fa, 222, 37);
                            gm_b16_8 t867 = GM_LD(gm_b16_8, (((uint8_t *)t865) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_b16_8 t868 = GM_LD(gm_b16_8, ((uint8_t *)&t867));
                            gm_t9805qtonbsag t869 = gm_f_variant_index_s2p6fs4((void *)NULL, cx, NULL, t863, t864, t868);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            gm_l81 = t869;
                            void * t870 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t871 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t871)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t871, gm_srckqas99ada0fa, 223, 13);
                            gm_t9805qtonbsag t872 = gm_l81;
                            uint32_t t873 = gm_l79;
                            gm_t9805qtonbsag t874;
                            GM_ST(uint8_t, (uint8_t *)&t874 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t874 + 6, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t874), t873);
                            ((uint8_t *)&t874)[4] = 1;
                            uint8_t t875 = (gm_eqkricceou4u(((uint8_t *)&t872), ((uint8_t *)&t874)));
                            if (t875) {
                                gm_l118 = ((uint8_t)1ULL);
                            } else {
                                gm_l118 = ((uint8_t)0ULL);
                            }
                            uint8_t t876 = gm_l118;
                            GM_ST(uint8_t, (((uint8_t *)t870) + (uintptr_t)((uint64_t)0ULL) * 1), t876);
                            goto gm_lb12;
                        }
gm_lb75:;
                    }
                    {
                        {
                            uint8_t t877 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t878 = (uint8_t)(t877 == ((uint8_t)17ULL));
                            if (!t878) {
                                goto gm_lb76;
                            }
                            {
                                void * t879 = gm_l0;
                                gm_tl874t2atnlh3 t880 = gm_l16;
                                void * t881 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t882 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t882)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t882, gm_srckqas99ada0fa, 226, 42);
                                gm_b16_8 t883 = GM_LD(gm_b16_8, (((uint8_t *)t881) + (uintptr_t)((uint64_t)0ULL) * 16));
                                gm_b16_8 t884 = GM_LD(gm_b16_8, ((uint8_t *)&t883));
                                gm_f_read_string_ttuk4gr((void *)&gm_l119, (void *)NULL, cx, NULL, t879, t880, t884);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                            }
                            uint8_t t885 = (uint8_t)!((((uint8_t *)&gm_l119))[0] != 0);
                            if (t885) {
                            } else {
                                gm_t76123gfet73g t886 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l119) + 8));
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t886);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            gm_b16_8 t887 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l119) + 8));
                            gm_l82 = t887;
                            {
                                void * t888 = gm_l0;
                                gm_tl874t2atnlh3 t889 = gm_l16;
                                gm_b16_8 t890 = gm_l82;
                                gm_t76123gfet73g t891;
                                gm_f_trap_qh84l9d((void *)&t891, (void *)NULL, cx, NULL, t888, t889, t890);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t891);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                        }
gm_lb76:;
                        {
                            uint8_t t892 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t893 = (uint8_t)(t892 == ((uint8_t)18ULL));
                            if (!t893) {
                                goto gm_lb77;
                            }
                            gm_b16_8 t894 = GM_LD(gm_b16_8, (((uint8_t *)t205) + 8));
                            gm_l83 = t894;
                            {
                                void * t895 = gm_l0;
                                gm_tl874t2atnlh3 t896 = gm_l16;
                                gm_b16_8 t897 = gm_l83;
                                gm_t76123gfet73g t898;
                                gm_f_trap_qh84l9d((void *)&t898, (void *)NULL, cx, NULL, t895, t896, t897);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t898);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                        }
gm_lb77:;
                        {
                            uint8_t t899 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t900 = (uint8_t)(t899 == ((uint8_t)19ULL));
                            if (!t900) {
                                goto gm_lb78;
                            }
                            gm_b16_8 t901 = GM_LD(gm_b16_8, (((uint8_t *)t205) + 8));
                            gm_l84 = t901;
                            {
                                void * t902 = gm_l0;
                                gm_tl874t2atnlh3 t903 = gm_l16;
                                gm_b16_8 t904 = gm_l84;
                                gm_t76123gfet73g t905;
                                gm_f_unsupported_70vvk1e((void *)&t905, (void *)NULL, cx, NULL, t902, t903, t904);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t905);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                        }
gm_lb78:;
                        {
                            uint8_t t906 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t907 = (uint8_t)(t906 == ((uint8_t)20ULL));
                            if (!t907) {
                                goto gm_lb79;
                            }
                            {
                                memmove(((uint8_t *)&F.l85), (((uint8_t *)t205) + 8), 40);
                            }
                            gm_b16_8 t908 = GM_LD(gm_b16_8, ((((uint8_t *)t205) + 8) + 40));
                            gm_l86 = t908;
                            gm_b16_8 t909 = GM_LD(gm_b16_8, ((((uint8_t *)t205) + 8) + 56));
                            gm_l87 = t909;
                            gm_b16_8 t910 = GM_LD(gm_b16_8, ((((uint8_t *)t205) + 8) + 72));
                            gm_l88 = t910;
                            uint8_t t911 = GM_LD(uint8_t, ((((uint8_t *)t205) + 8) + 88));
                            gm_l89 = t911;
                            {
                                void * t912 = gm_l0;
                                uint32_t t913 = gm_l1;
                                gm_tl874t2atnlh3 t914 = gm_l16;
                                gm_b16_8 t915 = gm_l86;
                                gm_b16_8 t916 = gm_l87;
                                gm_b16_8 t917 = gm_l88;
                                uint8_t t918 = gm_l89;
                                gm_b16_8 t919 = gm_l8;
                                gm_tcgnlqgmuvh2q t920 = GM_LD(gm_tcgnlqgmuvh2q, ((uint8_t *)&F.l85));
                                gm_f_gen_write_1pcgnkv((void *)&gm_l120, (void *)NULL, cx, NULL, t912, t913, t914, &t920, t915, t916, t917, t918, t919);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                            }
                            uint8_t t921 = (uint8_t)!((((uint8_t *)&gm_l120))[0] != 0);
                            if (t921) {
                            } else {
                                gm_t76123gfet73g t922 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l120) + 8));
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t922);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            goto gm_lb12;
                        }
gm_lb79:;
                    }
                    {
                        {
                            uint8_t t923 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t924 = (uint8_t)(t923 == ((uint8_t)21ULL));
                            if (!t924) {
                                goto gm_lb80;
                            }
                            uint32_t t925 = GM_LD(uint32_t, (((uint8_t *)t205) + 8));
                            gm_l90 = t925;
                            void * t926 = gm_l0;
                            gm_b16_8 t927 = gm_l15;
                            void * t928 = gm_l0;
                            uint32_t t929 = gm_l90;
                            uint64_t t930 = gm_f_fn_addr_odbbf6a(t928, t929);
                            gm_f_put_word_tfn443i(t926, t927, ((uint64_t)0ULL), t930);
                            void * t931 = gm_l0;
                            gm_b16_8 t932 = gm_l15;
                            gm_f_put_word_tfn443i(t931, t932, ((uint64_t)1ULL), ((uint64_t)0ULL));
                            void * t933 = gm_l0;
                            gm_b16_8 t934 = gm_l15;
                            uint32_t t935 = gm_l1;
                            uint64_t t936 = (uint64_t)t935;
                            gm_f_put_word_tfn443i(t933, t934, ((uint64_t)2ULL), t936);
                            goto gm_lb12;
                        }
gm_lb80:;
                        {
                            uint8_t t937 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t938 = (uint8_t)(t937 == ((uint8_t)22ULL));
                            if (!t938) {
                                goto gm_lb81;
                            }
                            uint8_t t939 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                            if (t939) {
                                void * t940 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                gm_l91 = t940;
                            } else {
                                void * t941 = gm_l0;
                                gm_tl874t2atnlh3 t942 = gm_l16;
                                gm_b16_8 t943;
                                GM_ST(void *, (uint8_t *)&t943, (void *)(gm_sq8e4jok48g31));
                                GM_ST(uintptr_t, (uint8_t *)&t943 + 8, (uintptr_t)(47));
                                gm_t76123gfet73g t944;
                                gm_f_trap_qh84l9d((void *)&t944, (void *)NULL, cx, NULL, t941, t942, t943);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t944);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            void * t945 = gm_l0;
                            gm_b16_8 t946 = gm_l15;
                            void * t947 = gm_l0;
                            void * t948 = gm_l91;
                            uint32_t t949 = gm_f_frame_handle_k12gn88((void *)NULL, cx, NULL, t947, t948);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            uint64_t t950 = (uint64_t)t949;
                            gm_f_put_word_tfn443i(t945, t946, ((uint64_t)0ULL), t950);
                            void * t951 = gm_l0;
                            gm_b16_8 t952 = gm_l15;
                            uint32_t t953 = gm_l1;
                            uint64_t t954 = (uint64_t)t953;
                            gm_f_put_word_tfn443i(t951, t952, ((uint64_t)1ULL), t954);
                            goto gm_lb12;
                        }
gm_lb81:;
                        {
                            uint8_t t955 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t956 = (uint8_t)(t955 == ((uint8_t)23ULL));
                            if (!t956) {
                                goto gm_lb82;
                            }
                            gm_t88rcucg1b7uk t957 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t205) + 8));
                            gm_l92 = t957;
                            uint8_t t958 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                            if (t958) {
                                void * t959 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                gm_l93 = t959;
                            } else {
                                void * t960 = gm_l0;
                                gm_tl874t2atnlh3 t961 = gm_l16;
                                gm_b16_8 t962;
                                GM_ST(void *, (uint8_t *)&t962, (void *)(gm_s1vst5t3hdg5s));
                                GM_ST(uintptr_t, (uint8_t *)&t962 + 8, (uintptr_t)(40));
                                gm_t76123gfet73g t963;
                                gm_f_trap_qh84l9d((void *)&t963, (void *)NULL, cx, NULL, t960, t961, t962);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t963);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            void * t964 = gm_l0;
                            void * t965 = gm_l93;
                            gm_tl874t2atnlh3 t966 = gm_l16;
                            void * t967 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t968 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t968)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t968, gm_srckqas99ada0fa, 244, 38);
                            gm_b16_8 t969 = GM_LD(gm_b16_8, (((uint8_t *)t967) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_t88rcucg1b7uk t970 = gm_l92;
                            void * t971 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t972 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t972)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t972, gm_srckqas99ada0fa, 244, 49);
                            gm_b16_8 t973 = GM_LD(gm_b16_8, (((uint8_t *)t971) + (uintptr_t)((uint64_t)1ULL) * 16));
                            void * t974 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t975 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t975)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t975, gm_srckqas99ada0fa, 244, 55);
                            gm_b16_8 t976 = GM_LD(gm_b16_8, (((uint8_t *)t974) + (uintptr_t)((uint64_t)2ULL) * 16));
                            gm_b16_8 t977 = gm_l15;
                            gm_f_gen_fiber_nhmvpkp((void *)&gm_l121, (void *)NULL, cx, NULL, t964, t965, t966, t969, t970, t973, t976, t977);
                            if (gm_unw.kind) {
                                goto gm_ld98_1;
                            }
                            uint8_t t978 = (uint8_t)!((((uint8_t *)&gm_l121))[0] != 0);
                            if (t978) {
                            } else {
                                gm_t76123gfet73g t979 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l121) + 8));
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t979);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            goto gm_lb12;
                        }
gm_lb82:;
                    }
                    {
                        {
                            uint8_t t980 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t981 = (uint8_t)(t980 == ((uint8_t)24ULL));
                            if (!t981) {
                                goto gm_lb83;
                            }
                            uint8_t t982 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                            if (t982) {
                                void * t983 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                gm_l94 = t983;
                            } else {
                                void * t984 = gm_l0;
                                gm_tl874t2atnlh3 t985 = gm_l16;
                                gm_b16_8 t986;
                                GM_ST(void *, (uint8_t *)&t986, (void *)(gm_s7pgps43h1eg7));
                                GM_ST(uintptr_t, (uint8_t *)&t986 + 8, (uintptr_t)(40));
                                gm_t76123gfet73g t987;
                                gm_f_trap_qh84l9d((void *)&t987, (void *)NULL, cx, NULL, t984, t985, t986);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t987);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            {
                                void * t988 = gm_l0;
                                gm_tl874t2atnlh3 t989 = gm_l16;
                                void * t990 = gm_l94;
                                void * t991 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t992 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t992)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t992, gm_srckqas99ada0fa, 248, 41);
                                gm_b16_8 t993 = GM_LD(gm_b16_8, (((uint8_t *)t991) + (uintptr_t)((uint64_t)0ULL) * 16));
                                gm_b16_8 t994 = GM_LD(gm_b16_8, ((uint8_t *)&t993));
                                gm_f_consume_u5eqint((void *)&gm_l122, (void *)NULL, cx, NULL, t988, t989, t990, t994);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                            }
                            uint8_t t995 = (uint8_t)!((((uint8_t *)&gm_l122))[0] != 0);
                            if (t995) {
                            } else {
                                gm_t76123gfet73g t996 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l122) + 8));
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t996);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            {
                                memmove(((uint8_t *)&gm_l95), (((uint8_t *)&gm_l122) + 8), 24);
                            }
                            gm_b16_8 t997 = gm_f_empty_slice_ijtp9lo();
                            gm_l96 = t997;
                            void * t998 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t999 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t999)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t999, gm_srckqas99ada0fa, 250, 16);
                            uint64_t t1000 = GM_LD(uint64_t, ((((uint8_t *)t998) + (uintptr_t)((uint64_t)1ULL) * 16) + 8));
                            uint8_t t1001 = (t1000 > ((uint64_t)0ULL));
                            if (t1001) {
                                void * t1002 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t1003 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1003)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1003, gm_srckqas99ada0fa, 251, 34);
                                uint64_t t1004 = GM_LD(uint64_t, ((((uint8_t *)t1002) + (uintptr_t)((uint64_t)1ULL) * 16) + 8));
                                gm_b16_8 t1005 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, t1004, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kf4jqnuehk8)));
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                                gm_l96 = t1005;
                                gm_b16_8 t1006 = gm_l96;
                                void * t1007 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t1008 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1008)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1008, gm_srckqas99ada0fa, 252, 33);
                                gm_b16_8 t1009 = GM_LD(gm_b16_8, (((uint8_t *)t1007) + (uintptr_t)((uint64_t)1ULL) * 16));
                                gm_b16_8 t1010 = GM_LD(gm_b16_8, ((uint8_t *)&t1009));
                                gm_f_copy_from_f7j6p05(t1006, t1010);
                            }
                            void * t1011 = gm_l0;
                            gm_b16_8 t1012 = gm_l96;
                            GM_ST(gm_b16_8, ((((uint8_t *)t1011) + 1024) + 144), t1012);
                            void * t1013 = gm_l0;
                            gm_t2lqu8jsj511d t1014 = gm_l5;
                            gm_f_release_jn5kqdi(t1013, GM_CONV(gm_csc7lc6jlkqkuq, t1014));
                            {
                                uint32_t t1015 = GM_LD(uint32_t, ((uint8_t *)&gm_l95));
                                gm_t76123gfet73g t1016;
                                GM_ST(uint8_t, (uint8_t *)&t1016 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1016 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1016 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1016 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1016 + 16, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1016 + 0), ((uint8_t)5ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t1016 + 8), t1015);
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t1016);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                        }
gm_lb83:;
                    }
                    {
                        {
                            uint8_t t1017 = GM_LD(uint8_t, (((uint8_t *)t205) + 0));
                            uint8_t t1018 = (uint8_t)(t1017 == ((uint8_t)25ULL));
                            if (!t1018) {
                                goto gm_lb84;
                            }
                            uint8_t t1019 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                            if (t1019) {
                                void * t1020 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                gm_l97 = t1020;
                            } else {
                                void * t1021 = gm_l0;
                                gm_tl874t2atnlh3 t1022 = gm_l16;
                                gm_b16_8 t1023;
                                GM_ST(void *, (uint8_t *)&t1023, (void *)(gm_si7q8ca92ce9b));
                                GM_ST(uintptr_t, (uint8_t *)&t1023 + 8, (uintptr_t)(40));
                                gm_t76123gfet73g t1024;
                                gm_f_trap_qh84l9d((void *)&t1024, (void *)NULL, cx, NULL, t1021, t1022, t1023);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t1024);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            {
                                void * t1025 = gm_l0;
                                gm_tl874t2atnlh3 t1026 = gm_l16;
                                void * t1027 = gm_l97;
                                void * t1028 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t1029 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t1029)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t1029, gm_srckqas99ada0fa, 260, 41);
                                gm_b16_8 t1030 = GM_LD(gm_b16_8, (((uint8_t *)t1028) + (uintptr_t)((uint64_t)0ULL) * 16));
                                gm_b16_8 t1031 = GM_LD(gm_b16_8, ((uint8_t *)&t1030));
                                gm_f_consume_u5eqint((void *)&gm_l123, (void *)NULL, cx, NULL, t1025, t1026, t1027, t1031);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                            }
                            uint8_t t1032 = (uint8_t)!((((uint8_t *)&gm_l123))[0] != 0);
                            if (t1032) {
                            } else {
                                gm_t76123gfet73g t1033 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l123) + 8));
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t1033);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            {
                                memmove(((uint8_t *)&gm_l98), (((uint8_t *)&gm_l123) + 8), 24);
                            }
                            void * t1034 = gm_l0;
                            gm_t2lqu8jsj511d t1035 = gm_l5;
                            gm_f_release_jn5kqdi(t1034, GM_CONV(gm_csc7lc6jlkqkuq, t1035));
                            {
                                void * t1036 = gm_l0;
                                gm_tl874t2atnlh3 t1037 = gm_l16;
                                gm_tn68el8d14vku t1038 = GM_LD(gm_tn68el8d14vku, (((uint8_t *)&gm_l98) + 8));
                                uint32_t t1039 = GM_LD(uint32_t, ((uint8_t *)&gm_l98));
                                gm_f_cancel_fiber_n4k6buo((void *)&gm_l124, (void *)NULL, cx, NULL, t1036, t1037, t1038, t1039);
                                if (gm_unw.kind) {
                                    goto gm_ld98_1;
                                }
                            }
                            uint8_t t1040 = (uint8_t)!((((uint8_t *)&gm_l124))[0] != 0);
                            if (t1040) {
                            } else {
                                gm_t76123gfet73g t1041 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l124) + 8));
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t1041);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                            {
                                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.ret + 24, 0);
                                ((uint8_t *)&F.ret)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld98_1;
                            }
                        }
gm_lb84:;
                        gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 118, 5);
                    }
                }
gm_lb12:;
            }
            {
                void * t1042 = gm_l0;
                gm_t2lqu8jsj511d t1043 = gm_l5;
                gm_f_release_jn5kqdi(t1042, GM_CONV(gm_csc7lc6jlkqkuq, t1043));
                {
                    {
                        void * t1044 = gm_l4;
                        uint8_t t1045 = GM_LD(uint8_t, ((((uint8_t *)t1044) + 120) + 0));
                        uint8_t t1046 = (uint8_t)(t1045 == ((uint8_t)1ULL));
                        if (!t1046) {
                            goto gm_lb86;
                        }
                        uint32_t t1047 = GM_LD(uint32_t, ((((uint8_t *)t1044) + 120) + 4));
                        gm_l99 = t1047;
                        void * t1048 = gm_l3;
                        uint32_t t1049 = gm_l99;
                        void * t1050 = gm_l0;
                        gm_b16_8 t1051 = gm_l15;
                        gm_b16_8 t1052 = GM_LD(gm_b16_8, ((uint8_t *)&t1051));
                        uint64_t t1053 = gm_f_rd_word_8flcq6o(t1050, t1052);
                        GM_ST(uint64_t, (((uint8_t *)t1048) + (uintptr_t)t1049 * 8), t1053);
                        goto gm_lb85;
                    }
gm_lb86:;
                }
gm_lb85:;
            }
        }
        {
            {
                gm_t2cmv53p8kr8d t1056 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lt1054;
                }
                gm_t2cmv53p8kr8d t1057 = t1056;
                gm_node wn1058 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t1057, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
                uint64_t t1061 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t1062 = (t1061 > ((uint64_t)0ULL));
                if (t1062) {
                    gm_b16_8 t1063 = gm_l7;
                    gm_b16_8 t1064 = GM_LD(gm_b16_8, ((uint8_t *)&t1063));
                    gm_b0_1 t1065 = gm_f_free_ggsg0cj_sb9n84p((void *)NULL, (&wn1058), NULL, t1064, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_knjegli7s8j)));
                }
            }
gm_lb1055:;
we1059:;
            goto gm_ls1066;
gm_lt1054:;
            gm_trap("an exit left a deferred statement (§8.8)", gm_srckqas99ada0fa, 107, 11);
gm_ls1066:;
        }
        goto gm_ls1067;
gm_ld98_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            {
                gm_t2cmv53p8kr8d t1070 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lt1068;
                }
                gm_t2cmv53p8kr8d t1071 = t1070;
                gm_node wn1072 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t1071, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
                uint64_t t1075 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t1076 = (t1075 > ((uint64_t)0ULL));
                if (t1076) {
                    gm_b16_8 t1077 = gm_l7;
                    gm_b16_8 t1078 = GM_LD(gm_b16_8, ((uint8_t *)&t1077));
                    gm_b0_1 t1079 = gm_f_free_ggsg0cj_sb9n84p((void *)NULL, (&wn1072), NULL, t1078, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_knjegli7s8j)));
                }
            }
gm_lb1069:;
we1073:;
            goto gm_ls1080;
gm_lt1068:;
            gm_trap("an exit left a deferred statement (§8.8)", gm_srckqas99ada0fa, 107, 11);
gm_ls1080:;
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls1067:;
gm_lb1:;
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
extern __attribute__((aligned(4))) void gm_f_vm_sub_uskpr78(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2);
__attribute__((aligned(4))) void gm_f_vm_with_on_t2rnhma(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, void * a3) {
    struct gm_fr_vm_with_on_t2rnhma F;
    void * gm_l0; /* m */
    gm_tbl8il92l97ut gm_l1; /* a */
    void * gm_l2; /* regs */
    void * gm_l3; /* x */
    void * gm_l4; /* fr */
    gm_b16_8 gm_l5; /* stack */
    gm_tn68el8d14vku gm_l6; /* key */
    uint32_t gm_l7; /* first */
    gm_tcfa6l7reoosn gm_l8; /* r */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    gm_t76123gfet73g gm_l13; /* f */
    uint64_t gm_l14; /* frame */
    uint32_t gm_l15; /* label */
    GM_STACK_CHECK(&F, 1439u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tcfa6l7reoosn gm_l16;
    uint8_t gm_l17;
    void * gm_l18;
    void * t12 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l4 = t12;
    void * t13 = gm_l2;
    void * t14 = gm_l3;
    gm_t9rfq1ocel0om t15 = GM_LD(gm_t9rfq1ocel0om, ((uint8_t *)t14));
    gm_b16_8 t16 = gm_f_gen_bytes_bvo3jme(t13, t15);
    gm_l5 = t16;
    {
        void * t17 = gm_l0;
        void * t18 = gm_l3;
        gm_tl874t2atnlh3 t19 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t18) + 28));
        gm_b16_8 t20 = gm_l5;
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
        gm_f_check_stack_eei454t((void *)&gm_l16, (void *)NULL, cx, NULL, t17, t19, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t22 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
    if (t22) {
    } else {
        gm_t76123gfet73g t23 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l16) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t23);
        goto gm_fdone;
    }
    void * t24 = gm_l4;
    uint64_t t25 = GM_LD(uint64_t, ((uint8_t *)t24));
    void * t26 = gm_l3;
    uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)t26) + 24));
    gm_tn68el8d14vku t28;
    GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t28 + 0), t25);
    GM_ST(uint32_t, ((uint8_t *)&t28 + 8), t27);
    gm_l6 = t28;
    void * t29 = gm_l0;
    gm_tn68el8d14vku t30 = gm_l6;
    void * t31 = gm_f_with_rec_2eah8tp(t29, GM_CONV(gm_csff7attl2ehc5, t30));
    gm_l18 = t31;
    {
        {
            uint8_t t32 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l18)) != 0);
            if (t32) {
                goto gm_lb2;
            }
            gm_l17 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l17 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 380, 8);
    }
gm_lb1:;
    uint8_t t33 = gm_l17;
    if (t33) {
        void * t34 = gm_l0;
        void * t35 = gm_l3;
        gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t35) + 28));
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s3mvfcnrk9f21));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(47));
        gm_t76123gfet73g t38;
        gm_f_trap_qh84l9d((void *)&t38, (void *)NULL, cx, NULL, t34, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t38);
        goto gm_fdone;
    }
    {
        void * t39 = gm_l0;
        void * t40 = (void *)((((uint8_t *)t39) + 1024) + 48);
        gm_tn68el8d14vku t41 = gm_l6;
        void * t42 = gm_l0;
        uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)t42) + 1024));
        gm_trqfvmjtt4sij t44;
        gm_f_list_go2qg0b((void *)&t44, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
        gm_trqfvmjtt4sij t46;
        gm_f_list_go2qg0b((void *)&t46, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t47 = gm_l3;
        gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t47) + 28));
        gm_to8g4620flbcm t49;
        GM_ST(uint32_t, (uint8_t *)&t49 + 20, 0);
        GM_ST(uint32_t, (uint8_t *)&t49 + 68, 0);
        GM_ST(uint32_t, (uint8_t *)&t49 + 124, 0);
        GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t49 + 0), t41);
        GM_ST(uint32_t, ((uint8_t *)&t49 + 16), t43);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t49 + 24), t44);
        GM_ST(uint32_t, ((uint8_t *)&t49 + 64), t45);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t49 + 72), t46);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t49 + 112), t48);
        gm_b0_1 t50 = gm_f_push_t6u2ggv((void *)NULL, cx, NULL, t40, &t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t51 = gm_l0;
        gm_tn68el8d14vku t52 = gm_l6;
        void * t53 = gm_l4;
        uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
        void * t55 = gm_l3;
        void * t56 = GM_LD(void *, (((uint8_t *)t55) + 16));
        gm_tfim8ting9n8a t57;
        GM_ST(uint32_t, (uint8_t *)&t57 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t57 + 0), t53);
        GM_ST(uint32_t, ((uint8_t *)&t57 + 8), t54);
        GM_ST(void *, ((uint8_t *)&t57 + 16), t56);
        gm_b16_8 t58 = gm_l5;
        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
        gm_t8dl9beiqk70v t60;
        memset(&t60, 0, sizeof t60);
        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tfim8ting9n8a, ((uint8_t *)&t60 + 8), t57);
        gm_tl2g3fsjpi9op t61;
        GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)0ULL));
        uint32_t t62 = gm_f_new_fiber_39221jf((void *)NULL, cx, NULL, t51, t52, &t60, &t61, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t62;
    }
    {
        void * t63 = gm_l0;
        void * t64 = gm_l3;
        gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t64) + 28));
        gm_tn68el8d14vku t66 = gm_l6;
        uint32_t t67 = gm_l7;
        gm_f_drive_i7nr5mu((void *)&gm_l8, (void *)NULL, cx, NULL, t63, t65, t66, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t68 = gm_l0;
    void * t69 = gm_l3;
    gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t69) + 28));
    gm_tn68el8d14vku t71 = gm_l6;
    gm_b0_1 t72 = gm_f_abort_all_4him68f((void *)NULL, cx, NULL, t68, t70, t71);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = ((uint64_t)0ULL);
    void * t73 = gm_l0;
    uint64_t t74 = GM_LD(uint64_t, (((((uint8_t *)t73) + 1024) + 48) + 8));
    gm_l9 = t74;
    {
        for (;;) {
            uint64_t t75 = gm_l10;
            uint64_t t76 = gm_l9;
            uint8_t t77 = (t75 < t76);
            if (!t77) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t78 = gm_l10;
                        gm_l11 = t78;
                        void * t79 = gm_l0;
                        void * t80 = GM_LD(void *, ((((uint8_t *)t79) + 1024) + 48));
                        uint64_t t81 = GM_LD(uint64_t, (((((uint8_t *)t79) + 1024) + 48) + 8));
                        uint64_t t82 = gm_l11;
                        if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srckqas99ada0fa, 387, 21);
                        gm_tn68el8d14vku t83 = GM_LD(gm_tn68el8d14vku, (((uint8_t *)t80) + (uintptr_t)t82 * 128));
                        gm_tn68el8d14vku t84 = gm_l6;
                        uint8_t t85 = gm_f_same_key_a5oh9pl(GM_CONV(gm_csff7attl2ehc5, t83), GM_CONV(gm_csff7attl2ehc5, t84));
                        if (t85) {
                            void * t86 = gm_l0;
                            void * t87 = (void *)((((uint8_t *)t86) + 1024) + 48);
                            uint64_t t88 = gm_l11;
                            gm_to8g4620flbcm t89;
                            gm_f_swap_remove_7083s0t((void *)&t89, t87, t88);
                            F.l12 = t89;
                            void * t90 = (void *)(((uint8_t *)&F.l12) + 24);
                            gm_f_deinit_padgogk(t90);
                            void * t91 = (void *)(((uint8_t *)&F.l12) + 72);
                            gm_f_deinit_padgogk(t91);
                            goto gm_lb4;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srckqas99ada0fa, 386, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t92 = gm_l10;
            uint64_t t93 = (uint64_t)((uint64_t)t92 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t93;
        }
    }
gm_lb4:;
    uint8_t t94 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t94) {
    } else {
        {
            memmove(((uint8_t *)&gm_l13), (((uint8_t *)&gm_l8) + 8), 24);
        }
        {
            {
                uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                uint8_t t96 = (uint8_t)(t95 == ((uint8_t)0ULL));
                if (!t96) {
                    goto gm_lb10;
                }
                uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                gm_l14 = t97;
                uint32_t t98 = GM_LD(uint32_t, ((((uint8_t *)&gm_l13) + 8) + 8));
                gm_l15 = t98;
                uint64_t t99 = gm_l14;
                void * t100 = gm_l4;
                uint64_t t101 = GM_LD(uint64_t, ((uint8_t *)t100));
                uint8_t t102 = ((t99 == t101));
                if (!t102) {
                    goto gm_lb10;
                }
                uint32_t t103 = gm_l15;
                void * t104 = gm_l3;
                uint32_t t105 = GM_LD(uint32_t, (((uint8_t *)t104) + 24));
                uint8_t t106 = ((t103 == t105));
                if (!t106) {
                    goto gm_lb10;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
gm_lb10:;
        }
gm_lb9:;
        {
            gm_t76123gfet73g t107 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&gm_l13));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t107);
            goto gm_fdone;
        }
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
