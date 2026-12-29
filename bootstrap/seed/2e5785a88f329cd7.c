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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k283tqf07ju_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kc9q2mqq4r9_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdtfsvat7kf_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ke3mhat7da8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kr6tj9ir4o1_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksnt7req9vi_t;
typedef struct { int32_t f0; } gm_t19enj90vg8bd;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; int32_t f1; uint8_t pe[4]; } gm_t43v1gep754th;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint8_t a[40]; } gm_t6kvj62qe5fp2;
typedef struct { uint8_t a[32]; } gm_t7mlrlibdq1ja;
typedef struct { int64_t a[3]; } gm_t7vno1ieejig6;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { float f0; } gm_tdqbns26udv5e;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t a[131]; } gm_tfbi275tn5ccf;
typedef struct { double f0; } gm_tidu2er0d7h95;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { int64_t f0; int32_t f1; uint8_t pe[4]; } gm_tnur0m5k1ttis;
typedef struct { __int128 f0; } gm_tpl3q6e8s9qo1;
typedef struct { unsigned __int128 f0; } gm_tsn2omssg6cpf;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
_Static_assert(sizeof(gm_t19enj90vg8bd) == 4 && _Alignof(gm_t19enj90vg8bd) == 4 && offsetof(gm_t19enj90vg8bd, f0) == 0, "layout of `(i32,)`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t43v1gep754th) == 16 && _Alignof(gm_t43v1gep754th) == 8 && offsetof(gm_t43v1gep754th, f0) == 0 && offsetof(gm_t43v1gep754th, f1) == 8, "layout of `(n: usize, exp: i32)`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_t617vr72bd7b3;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t6kvj62qe5fp2) == 40 && _Alignof(gm_t6kvj62qe5fp2) == 1 && offsetof(gm_t6kvj62qe5fp2, a) == 0, "layout of `[40]u8`");
_Static_assert(sizeof(gm_t7mlrlibdq1ja) == 32 && _Alignof(gm_t7mlrlibdq1ja) == 1 && offsetof(gm_t7mlrlibdq1ja, a) == 0, "layout of `[32]u8`");
_Static_assert(sizeof(gm_t7vno1ieejig6) == 24 && _Alignof(gm_t7vno1ieejig6) == 8 && offsetof(gm_t7vno1ieejig6, a) == 0, "layout of `[3]i64`");
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tdqbns26udv5e) == 4 && _Alignof(gm_tdqbns26udv5e) == 4 && offsetof(gm_tdqbns26udv5e, f0) == 0, "layout of `(f32,)`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tfbi275tn5ccf) == 131 && _Alignof(gm_tfbi275tn5ccf) == 1 && offsetof(gm_tfbi275tn5ccf, a) == 0, "layout of `[131]u8`");
typedef struct { gm_ttovhfee8mf28 f0; uint8_t f1; uint8_t pe[3]; } gm_tg5lql6itufk7;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tidu2er0d7h95) == 8 && _Alignof(gm_tidu2er0d7h95) == 8 && offsetof(gm_tidu2er0d7h95, f0) == 0, "layout of `(f64,)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tnur0m5k1ttis) == 16 && _Alignof(gm_tnur0m5k1ttis) == 8 && offsetof(gm_tnur0m5k1ttis, f0) == 0 && offsetof(gm_tnur0m5k1ttis, f1) == 8, "layout of `(i64, i32)`");
_Static_assert(sizeof(gm_tpl3q6e8s9qo1) == 16 && _Alignof(gm_tpl3q6e8s9qo1) == 16 && offsetof(gm_tpl3q6e8s9qo1, f0) == 0, "layout of `(i128,)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tsn2omssg6cpf) == 16 && _Alignof(gm_tsn2omssg6cpf) == 16 && offsetof(gm_tsn2omssg6cpf, f0) == 0, "layout of `(u128,)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t4ce0jd3tdro4 v0; } f1; } gm_ttiiv5vhiuvvr;
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t617vr72bd7b3) == 16 && _Alignof(gm_t617vr72bd7b3) == 8 && offsetof(gm_t617vr72bd7b3, f0) == 0 && offsetof(gm_t617vr72bd7b3, f1) == 8, "layout of `DirEntry`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint64_t f0; gm_t0mglksrkfa5e f1; } gm_t8ta482bl6be0;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tg5lql6itufk7) == 12 && _Alignof(gm_tg5lql6itufk7) == 4 && offsetof(gm_tg5lql6itufk7, f0) == 0 && offsetof(gm_tg5lql6itufk7, f1) == 8, "layout of `?(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2lqu8jsj511d v0; gm_t617vr72bd7b3 v1; gm_t66j1im9ip128 v2; gm_t2lqu8jsj511d v3; uint64_t v4; gm_t617vr72bd7b3 v5; } f1; } gm_tpekhfs32op0f;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttiiv5vhiuvvr v0; double v1; } f1; } gm_tspt3vn9ljcnd;
_Static_assert(sizeof(gm_ttiiv5vhiuvvr) == 16 && _Alignof(gm_ttiiv5vhiuvvr) == 8 && offsetof(gm_ttiiv5vhiuvvr, f0) == 0 && offsetof(gm_ttiiv5vhiuvvr, f1) == 8, "layout of `ParseError`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8ta482bl6be0) == 48 && _Alignof(gm_t8ta482bl6be0) == 8 && offsetof(gm_t8ta482bl6be0, f0) == 0 && offsetof(gm_t8ta482bl6be0, f1) == 8, "layout of `(usize, FieldDef)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; gm_b16_8 v1; } f1; } gm_t934k1j7u70ct;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tpekhfs32op0f) == 40 && _Alignof(gm_tpekhfs32op0f) == 8 && offsetof(gm_tpekhfs32op0f, f0) == 0 && offsetof(gm_tpekhfs32op0f, f1) == 8, "layout of `MemError`");
_Static_assert(sizeof(gm_tspt3vn9ljcnd) == 24 && _Alignof(gm_tspt3vn9ljcnd) == 8 && offsetof(gm_tspt3vn9ljcnd, f0) == 0 && offsetof(gm_tspt3vn9ljcnd, f1) == 8, "layout of `ParseError!f64`");
_Static_assert(sizeof(gm_t934k1j7u70ct) == 48 && _Alignof(gm_t934k1j7u70ct) == 8 && offsetof(gm_t934k1j7u70ct, f0) == 0 && offsetof(gm_t934k1j7u70ct, f1) == 8, "layout of `MemError![]u8`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
struct gm_fr_aligned_q6sor4h {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dec_395otau {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_deinit_r70pji5 {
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
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fixed_buf_len_gor7a4d {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fmt_adt_p6448k2 {
    gm_frame h;
    gm_tpautr4br7h3l l5; /* def */
    gm_t0mglksrkfa5e l10; /* f */
    gm_tl572d7579hns ret;
};
struct gm_fr_fmt_float_1ivmudg {
    gm_frame h;
    gm_t6kvj62qe5fp2 l3; /* dig */
    gm_b0_1 ret;
};
struct gm_fr_fmt_float_bits_9d6f5r5 {
    gm_frame h;
    double ret;
};
struct gm_fr_fmt_float_spec_glt99ob {
    gm_frame h;
    gm_t6kvj62qe5fp2 l9; /* dig */
    gm_b0_1 ret;
};
struct gm_fr_fmt_int_svhqra7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fmt_pad_ev4lnnu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fmt_pow2_1p38akk {
    gm_frame h;
    double ret;
};
struct gm_fr_fmt_quote_f7sotri {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fmt_seq_c3i8abi {
    gm_frame h;
    gm_tl572d7579hns ret;
};
struct gm_fr_fmt_shortest16_cln2heq {
    gm_frame h;
    gm_t43v1gep754th ret;
};
struct gm_fr_fmt_shortest_2l54as9 {
    gm_frame h;
    gm_t43v1gep754th ret;
};
struct gm_fr_fmt_spec_seq_nvfskd1 {
    gm_frame h;
    gm_tl572d7579hns ret;
};
struct gm_fr_fmt_split_exp_0kapfov {
    gm_frame h;
    gm_t43v1gep754th ret;
};
struct gm_fr_fmt_valid_utf8_9mug7al {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_format_13oum9l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_eucvbnh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h8e7ps1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_odb8fco {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_spec_7aph60t {
    gm_frame h;
    gm_tpekhfs32op0f l11; /* e */
    gm_trqfvmjtt4sij l12; /* body */
    gm_tfbi275tn5ccf l19; /* buf */
    gm_trqfvmjtt4sij l24; /* head */
    gm_tl572d7579hns ret;
};
struct gm_fr_format_value_vmle7qr {
    gm_frame h;
    gm_tpekhfs32op0f l11; /* e */
    gm_tl572d7579hns ret;
};
struct gm_fr_get_int_pg7p4gc {
    gm_frame h;
    unsigned __int128 ret;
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
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mark_kpppm1j {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_offsets_qpt7c30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_payload_offset_la0c8ft {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_ptr_of_b77b4c9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rd_word_8flcq6o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_read_u6r4vns {
    gm_frame h;
    gm_t934k1j7u70ct ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_release_jn5kqdi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sci_buf_len_tedn1r4 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_tmp_8k6u9c9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_qalkbv1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_write_1599ben {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_cnos3th {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_fsqql49 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_jkg06fo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_jvie1fn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_kvqtui9 {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void * gm_f_adt_of_8k5vqud(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_22ue20s(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dec_395otau(int64_t a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_deinit_r70pji5(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_fault_u31b92l(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_field_bytes_bhivr4s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, uint32_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fixed_buf_len_gor7a4d(uint32_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_fixed_rppim5r(double a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_fmt_adt_p6448k2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_float_1ivmudg(void *env, gm_node *cx, gm_node *inst, void * a0, double a1, uint16_t a2);
__attribute__((aligned(4))) double gm_f_fmt_float_bits_9d6f5r5(void * a0, uint16_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_float_spec_glt99ob(void *env, gm_node *cx, gm_node *inst, void * a0, double a1, uint16_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_int_svhqra7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_pad_ev4lnnu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint32_t a3, uint8_t a4, gm_t9qkh0rsooc8d a5, uint8_t a6, uint8_t a7);
inline __attribute__((aligned(4))) double gm_f_fmt_pow2_1p38akk(int32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_quote_f7sotri(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_fmt_seq_c3i8abi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, gm_b16_8 a4, uint64_t a5);
__attribute__((aligned(4))) gm_t43v1gep754th gm_f_fmt_shortest16_cln2heq(void *env, gm_node *cx, gm_node *inst, double a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t43v1gep754th gm_f_fmt_shortest_2l54as9(void *env, gm_node *cx, gm_node *inst, double a0, uint16_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_fmt_spec_seq_nvfskd1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, uint64_t a4, void * a5);
__attribute__((aligned(4))) gm_t43v1gep754th gm_f_fmt_split_exp_0kapfov(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_fmt_valid_utf8_9mug7al(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_13oum9l(void *env, gm_node *cx, gm_node *inst, gm_tnur0m5k1ttis a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_3fbeiu9(void *env, gm_node *cx, gm_node *inst, gm_tnur0m5k1ttis a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_4mujj14(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6dvr333(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eucvbnh(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h8e7ps1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_odb8fco(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_format_spec_7aph60t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, void * a4);
__attribute__((aligned(4))) void gm_f_format_value_vmle7qr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, uint8_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_rkuh2rm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_get_int_pg7p4gc(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_uint_bq8c4b7(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tg5lql6itufk7 gm_f_int_info_ulcevdv(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_invalid_tag_text_f3l5hi7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_kind_k6vulah(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_jpvm0kc(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_mem_message_e0go901(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) unsigned __int128 gm_f_num_ext_348kmbu(uint8_t a0, uint32_t a1, unsigned __int128 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_qpt7c30(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_opt_payload_1pbnobb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_opt_present_lb4i2ip(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_parse_float_17hgksa(void *gm_out, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint64_t gm_f_payload_offset_la0c8ft(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_radix_with_e6f5j99(int64_t a0, uint32_t a1, uint8_t a2, uint8_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_radix_with_qaamfpk(unsigned __int128 a0, uint32_t a1, uint8_t a2, uint8_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_read_field_ua0742c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, uint32_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1);
__attribute__((aligned(4))) uint8_t gm_f_res_is_err_8jbgndp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_res_payload_pb2hcmh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_sci_buf_len_tedn1r4(uint32_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_sci_oikoiqs(double a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_slice_parts_1se5hu4(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b16_8 gm_f_tmp_next_dalgo1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_variant_index_s2p6fs4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1599ben(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tsn2omssg6cpf a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cnos3th(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tpl3q6e8s9qo1 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_dnr2f82(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tpl3q6e8s9qo1 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fsqql49(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hqo1u7h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jkg06fo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t19enj90vg8bd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jvie1fn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_k2pnevr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t19enj90vg8bd a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kvqtui9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_mmjltmi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tsn2omssg6cpf a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
extern const gm_k283tqf07ju_t gm_k283tqf07ju[1] __attribute__((aligned(8)));
extern const gm_kc9q2mqq4r9_t gm_kc9q2mqq4r9[1] __attribute__((aligned(8)));
extern const gm_kdtfsvat7kf_t gm_kdtfsvat7kf[1] __attribute__((aligned(8)));
extern const gm_ke3mhat7da8_t gm_ke3mhat7da8[1] __attribute__((aligned(8)));
extern const gm_kr6tj9ir4o1_t gm_kr6tj9ir4o1[1] __attribute__((aligned(8)));
extern const gm_ksnt7req9vi_t gm_ksnt7req9vi[1] __attribute__((aligned(8)));
extern const uint8_t gm_s22g482qk7a40[3];
extern const uint8_t gm_s2v5amvfkfoll[3];
extern const uint8_t gm_s3erfe82rop7u[5];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s6gt8b7hsisgu[3];
extern const uint8_t gm_s70bck1t85qpv[9];
extern const uint8_t gm_s7cvig9qav6l5[3];
extern const uint8_t gm_s9cb6j5ok7bdk[3];
extern const uint8_t gm_s9lclteeapkg2[3];
extern const uint8_t gm_sc6st5mdtp49u[16];
extern const uint8_t gm_scf7jg05jni41[5];
extern const uint8_t gm_schmp66oj2del[6];
extern const uint8_t gm_scs3asa1395s7[6];
extern const uint8_t gm_sdc2n4tsqs8nn[4];
extern const uint8_t gm_sdk5n6a42f7nl[3];
extern const uint8_t gm_segch6a5dme9u[5];
extern const uint8_t gm_sehko5bb96s6p[5];
extern const uint8_t gm_seng063nd6hio[4];
extern const uint8_t gm_sfa86erpod86s[4];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sicgmpca63jln[2];
extern const uint8_t gm_sjq55q61p743j[3];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_smee1janbl2t9[3];
extern const uint8_t gm_sns75reqq32d2[4];
extern const uint8_t gm_so4mj8r7k5aek[3];
extern const uint8_t gm_sogehh8t1m7tn[6];
extern const uint8_t gm_sqp26euqk4rkd[16];
extern const uint8_t gm_squedv51820an[5];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcfde9lsgge1ld[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcomg9rbqk7eqo[];
extern const char gm_srcpit8mdn0781q[];
extern const char gm_srcq7ohh8h77bn7[];
extern const char gm_srcrgc9bkquf6nr[];
extern const gm_tmpl gm_tpl1gtefnja08ps;
extern const gm_tmpl gm_tpl2dia2gbnfh9l;
extern const gm_tmpl gm_tplfoosl93e8k5t;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplk83cf3bpuiqb;
extern const gm_tmpl gm_tplmrpf5m9qkka0;
extern const gm_tmpl gm_tplodl7i2apj0bs;
extern const gm_tmpl gm_tplvl1jqbb33ag2;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_aligned_q6sor4h F;
    uint64_t gm_l0; /* addr */
    uint64_t gm_l1; /* align */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    uint8_t t3 = (t2 <= ((uint64_t)1ULL));
    if (t3) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    uint64_t t4 = gm_l1;
    uint64_t t5 = gm_l1;
    uint64_t x8 = t5;
    uint64_t r6 = (uint64_t)(x8 - ((uint64_t)1ULL)); bool o7 = r6 > x8;
    if (o7) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 200, 17);
    uint64_t t9 = r6;
    uint64_t t10 = (uint64_t)(t4 & t9);
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        uint64_t t12 = gm_l0;
        uint64_t t13 = gm_l1;
        uint64_t x16 = t13;
        uint64_t r14 = (uint64_t)(x16 - ((uint64_t)1ULL)); bool o15 = r14 > x16;
        if (o15) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 200, 50);
        uint64_t t17 = r14;
        uint64_t t18 = (uint64_t)(t12 & t17);
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        F.ret = t19;
        goto gm_fret;
    }
    uint64_t t20 = gm_l0;
    uint64_t t21 = gm_l1;
    if (t21 == 0) gm_trap("division by zero", gm_srcq7ohh8h77bn7, 201, 5);
    uint64_t t22 = (uint64_t)(t20 % t21);
    uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
    F.ret = t23;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dec_395otau(int64_t a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dec_395otau F;
    int64_t gm_l0; /* x */
    gm_b16_8 gm_l1; /* buf */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_radix_with_e6f5j99(t2, ((uint32_t)10ULL), ((uint8_t)0), ((uint8_t)0), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fixed_buf_len_gor7a4d(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fixed_buf_len_gor7a4d F;
    uint32_t gm_l0; /* decimals */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    uint64_t r4; bool o5 = __builtin_add_overflow(t3, ((uint64_t)312ULL), &r4);
    if (o5) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 213, 52);
    uint64_t t6 = r4;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) double gm_f_fmt_pow2_1p38akk(int32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fmt_pow2_1p38akk F;
    int32_t gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int32_t t2 = gm_l0;
    int32_t r3; bool o4 = __builtin_add_overflow(t2, ((int32_t)1023LL), &r3);
    if (o4) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 192, 36);
    int32_t t5 = r3;
    uint64_t t6 = (uint64_t)t5;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)52ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_srcfde9lsgge1ld, 192, 35);
    uint64_t r8 = (uint64_t)((uint64_t)t6 << (int)n7);
    bool o9 = (uint64_t)(r8 >> (int)n7) != t6;
    if (o9) gm_trap("integer overflow in `<<`", gm_srcfde9lsgge1ld, 192, 35);
    uint64_t t10 = r8;
    double t11;
    memset(&t11, 0, sizeof t11); memcpy(&t11, ((uint8_t *)&t10), sizeof t11 < 8 ? sizeof t11 : 8);
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_13oum9l(void *env, gm_node *cx, gm_node *inst, gm_tnur0m5k1ttis a0) {
    struct gm_fr_format_13oum9l F;
    gm_tnur0m5k1ttis gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnur0m5k1ttis t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scs3asa1395s7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_3fbeiu9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmrpf5m9qkka0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eucvbnh(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0) {
    struct gm_fr_format_eucvbnh F;
    gm_tidu2er0d7h95 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tidu2er0d7h95 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scf7jg05jni41));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_6dvr333((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2dia2gbnfh9l), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h8e7ps1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h8e7ps1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc6st5mdtp49u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvl1jqbb33ag2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_odb8fco(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0) {
    struct gm_fr_format_odb8fco F;
    gm_tdqbns26udv5e gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdqbns26udv5e t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scf7jg05jni41));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_4mujj14((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2dia2gbnfh9l), t3);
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
inline __attribute__((aligned(4))) unsigned __int128 gm_f_get_int_pg7p4gc(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_int_pg7p4gc F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* b */
    unsigned __int128 gm_l3; /* v */
    gm_ttovhfee8mf28 gm_l4; /* info */
    GM_STACK_CHECK_SHALLOW(&F, 222u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = a2;
    gm_tg5lql6itufk7 gm_l5;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l2;
    unsigned __int128 t4 = gm_f_get_uint_bq8c4b7(t2, t3);
    gm_l3 = t4;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_tg5lql6itufk7 t7 = gm_f_int_info_ulcevdv(t5, GM_CONV(gm_csguankko4lmhd, t6));
    gm_l5 = t7;
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
    if (t8) {
        gm_ttovhfee8mf28 t9 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l5));
        gm_l4 = t9;
    } else {
        unsigned __int128 t10 = gm_l3;
        F.ret = t10;
        goto gm_fret;
    }
    uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    unsigned __int128 t13 = gm_l3;
    unsigned __int128 t14 = gm_f_num_ext_348kmbu(t11, t12, t13);
    F.ret = t14;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_qpt7c30(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_offsets_qpt7c30 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 16));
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
inline __attribute__((aligned(4))) uint64_t gm_f_payload_offset_la0c8ft(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_payload_offset_la0c8ft F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* offs */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t6 = (t5 > ((uint64_t)1ULL));
    if (t6) {
        void * t7 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + (uintptr_t)((uint64_t)1ULL) * 8));
        gm_l3 = t9;
    } else {
        gm_l3 = ((uint64_t)0ULL);
    }
    uint64_t t10 = gm_l3;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_read_u6r4vns F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint64_t gm_l3; /* align */
    void * gm_l4; /* p */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l5;
    {
        {
            uint64_t t6 = gm_l2;
            uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = gm_l3;
            uint8_t t9 = (t8 <= ((uint64_t)1ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = gm_f_empty_slice_ijtp9lo();
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t10);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    uint64_t t11 = gm_l1;
    uint64_t t12 = gm_l3;
    uint8_t t13 = gm_f_aligned_q6sor4h(t11, t12);
    if (t13) {
        {
            {
                void * t14 = gm_l0;
                uint64_t t15 = gm_l1;
                uint64_t t16 = gm_l2;
                void * t17 = gm_f_view_qalkbv1(t14, t15, t16, ((uint8_t)0));
                gm_l5 = t17;
                uint8_t t18 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                if (!t18) {
                    goto gm_lb4;
                }
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_l4 = t19;
                void * t20 = gm_l4;
                uint64_t t21 = gm_l2;
                uint64_t t22 = gm_f_us_cuv01fp(t21);
                uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t24);
                goto gm_fdone;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t25 = gm_l0;
        uint64_t t26 = gm_l1;
        uint64_t t27 = gm_l2;
        uint64_t t28 = gm_l3;
        gm_tpekhfs32op0f t29;
        gm_f_fault_u31b92l((void *)&t29, t25, t26, t27, t28, ((uint8_t)0));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 1;
        GM_ST(gm_tpekhfs32op0f, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t29);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) uint64_t gm_f_sci_buf_len_tedn1r4(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sci_buf_len_tedn1r4 F;
    uint32_t gm_l0; /* digits */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    uint64_t r4; bool o5 = __builtin_add_overflow(t3, ((uint64_t)8ULL), &r4);
    if (o5) gm_trap("integer overflow in `+`", gm_srcomg9rbqk7eqo, 217, 48);
    uint64_t t6 = r4;
    F.ret = t6;
    goto gm_fret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_view_qalkbv1 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint8_t gm_l3; /* write */
    uint64_t gm_l4; /* p */
    void * gm_l5; /* pg */
    void * gm_l6; /* ss */
    uint64_t gm_l7; /* rel */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* s */
    uint64_t gm_l10; /* off */
    GM_STACK_CHECK_SHALLOW(&F, 514u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 40));
    uint64_t t5 = (uint64_t)((uint64_t)t2 - (uint64_t)t4);
    unsigned __int128 n6 = (unsigned __int128)((uint64_t)12ULL);
    if (n6 >= 64) gm_trap_shift((uint64_t)n6, "u64", gm_srcq7ohh8h77bn7, 209, 10);
    uint64_t t7 = (uint64_t)(t5 >> (int)n6);
    gm_l4 = t7;
    uint64_t t8 = gm_l4;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    uint64_t t11 = (uint64_t)t10;
    uint8_t t12 = (t8 >= t11);
    if (t12) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    uint64_t t15 = gm_l4;
    uint64_t t16 = gm_f_us_cuv01fp(t15);
    void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 32);
    gm_l5 = t17;
    void * t18 = gm_l5;
    uint8_t t19 = (uint8_t)(GM_LD(void *, ((uint8_t *)t18)) != 0);
    if (t19) {
        void * t20 = GM_LD(void *, ((uint8_t *)t18));
        gm_l6 = t20;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    void * t22 = gm_l5;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
    uint64_t x26 = t21;
    uint64_t r24 = (uint64_t)(x26 - t23); bool o25 = r24 > x26;
    if (o25) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 213, 12);
    uint64_t t27 = r24;
    gm_l7 = t27;
    uint64_t t28 = gm_l7;
    void * t29 = gm_l5;
    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 16));
    unsigned __int128 n31 = (unsigned __int128)t30;
    if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcq7ohh8h77bn7, 214, 10);
    uint64_t t32 = (uint64_t)(t28 >> (int)n31);
    gm_l8 = t32;
    void * t33 = gm_l6;
    uint64_t t34 = gm_l8;
    uint64_t t35 = gm_f_us_cuv01fp(t34);
    void * t36 = (void *)(((uint8_t *)t33) + (uintptr_t)t35 * 24);
    gm_l9 = t36;
    uint64_t t37 = gm_l7;
    uint64_t t38 = gm_l8;
    void * t39 = gm_l5;
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
    unsigned __int128 n41 = (unsigned __int128)t40;
    if (n41 >= 64) gm_trap_shift((uint64_t)n41, "u64", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t r42 = (uint64_t)((uint64_t)t38 << (int)n41);
    bool o43 = (uint64_t)(r42 >> (int)n41) != t38;
    if (o43) gm_trap("integer overflow in `<<`", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t t44 = r42;
    uint64_t x47 = t37;
    uint64_t r45 = (uint64_t)(x47 - t44); bool o46 = r45 > x47;
    if (o46) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 216, 12);
    uint64_t t48 = r45;
    gm_l10 = t48;
    void * t49 = gm_l9;
    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t49) + 17));
    uint8_t t51 = (uint8_t)!t50;
    if (t51) {
        gm_l13 = ((uint8_t)1);
    } else {
        uint64_t t52 = gm_l2;
        void * t53 = gm_l9;
        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
        uint8_t t55 = (t52 > t54);
        gm_l13 = t55;
    }
    uint8_t t56 = gm_l13;
    if (t56) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint64_t t57 = gm_l10;
        void * t58 = gm_l9;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t58) + 8));
        uint64_t t60 = gm_l2;
        uint64_t x63 = t59;
        uint64_t r61 = (uint64_t)(x63 - t60); bool o62 = r61 > x63;
        if (o62) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 217, 44);
        uint64_t t64 = r61;
        uint8_t t65 = (t57 > t64);
        gm_l12 = t65;
    }
    uint8_t t66 = gm_l12;
    if (t66) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint8_t t67 = gm_l3;
        if (t67) {
            void * t68 = gm_l9;
            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t68) + 18));
            uint8_t t70 = (uint8_t)!t69;
            gm_l14 = t70;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t71 = gm_l14;
        gm_l11 = t71;
    }
    uint8_t t72 = gm_l11;
    if (t72) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t73 = gm_l9;
    void * t74 = GM_LD(void *, ((uint8_t *)t73));
    uint64_t t75 = gm_l10;
    uint64_t t76 = gm_f_us_cuv01fp(t75);
    void * t77 = (void *)(((uint8_t *)t74) + (uintptr_t)t76 * 1);
    void * t78 = t77;
    F.ret = t78;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1599ben(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tsn2omssg6cpf a1) {
    struct gm_fr_write_1599ben F;
    void * gm_l0; /* l */
    gm_tsn2omssg6cpf gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tsn2omssg6cpf t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(2));
    gm_b0_1 t5 = gm_f_write_mmjltmi((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplk34ojqiaho84), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cnos3th(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tpl3q6e8s9qo1 a1) {
    struct gm_fr_write_cnos3th F;
    void * gm_l0; /* l */
    gm_tpl3q6e8s9qo1 gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tpl3q6e8s9qo1 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(2));
    gm_b0_1 t5 = gm_f_write_dnr2f82((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplk34ojqiaho84), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fsqql49(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_fsqql49 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s70bck1t85qpv));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_write_uqn5uk3((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl1gtefnja08ps), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jkg06fo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t19enj90vg8bd a1) {
    struct gm_fr_write_jkg06fo F;
    void * gm_l0; /* l */
    gm_t19enj90vg8bd gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t19enj90vg8bd t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_seng063nd6hio));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_k2pnevr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplk83cf3bpuiqb), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jvie1fn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_jvie1fn F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s3erfe82rop7u));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplodl7i2apj0bs), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kvqtui9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_kvqtui9 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_schmp66oj2del));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplfoosl93e8k5t), t4);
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
__attribute__((aligned(4))) void gm_f_fmt_adt_p6448k2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_fmt_adt_p6448k2 F;
    void * gm_l0; /* m */
    void * gm_l1; /* out */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    void * gm_l4; /* a */
    uint8_t gm_l6; /* first */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    gm_t2lqu8jsj511d gm_l11; /* mk */
    gm_b16_8 gm_l12; /* fb */
    gm_tl572d7579hns gm_l13; /* r */
    gm_t88rcucg1b7uk gm_l14; /* tag */
    gm_b16_8 gm_l15; /* variants */
    uint32_t gm_l16; /* v */
    gm_t88rcucg1b7uk gm_l17; /* pt */
    uint64_t gm_l18; /* off */
    gm_b16_8 gm_l19; /* pb */
    gm_b16_8 gm_l20; /* elems */
    gm_b16_8 gm_l21; /* names */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    gm_t88rcucg1b7uk gm_l25; /* et */
    GM_STACK_CHECK(&F, 2061u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l26;
    gm_tl572d7579hns gm_l27;
    gm_t8ta482bl6be0 gm_l28;
    uint8_t gm_l29;
    gm_tkn42u7na3t81 gm_l30;
    gm_t9805qtonbsag gm_l31;
    gm_tlehlk3mrhb8h gm_l32;
    gm_tlcm4lvu3g1a8 gm_l33;
    gm_tl572d7579hns gm_l34;
    gm_tl572d7579hns gm_l35;
    {
        void * t23 = gm_l0;
        gm_t88rcucg1b7uk t24 = gm_l2;
        void * t25 = gm_f_adt_of_8k5vqud(t23, GM_CONV(gm_csguankko4lmhd, t24));
        gm_l26 = t25;
        uint8_t t26 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l26)) != 0);
        if (t26) {
            void * t27 = GM_LD(void *, ((uint8_t *)&gm_l26));
            gm_l4 = t27;
        } else {
            void * t28 = gm_l0;
            void * t29 = GM_LD(void *, (((uint8_t *)t28) + 8));
            gm_t88rcucg1b7uk t30 = gm_l2;
            gm_b16_8 t31 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t29, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t32;
            GM_ST(gm_b16_8, ((uint8_t *)&t32 + 0), t31);
            gm_b16_8 t33 = gm_f_format_h8e7ps1((void *)NULL, cx, NULL, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t34);
            goto gm_fdone;
        }
        void * t35 = gm_l4;
        {
            {
                {
                    uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t35) + 24) + 0));
                    uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                    if (!t37) {
                        goto gm_lb2;
                    }
                    {
                        memmove(((uint8_t *)&F.l5), ((((uint8_t *)t35) + 24) + 8), 48);
                    }
                    void * t38 = gm_l1;
                    void * t39 = gm_l4;
                    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)t39));
                    gm_b0_1 t41 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t38, t40);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t42 = gm_l1;
                    gm_b0_1 t43 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t42, ((uint8_t)40ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l6 = ((uint8_t)1);
                    gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
                    gm_l7 = t45;
                    gm_l8 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t46 = gm_l8;
                            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint8_t t48 = (t46 < t47);
                            if (!t48) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    uint64_t t49 = gm_l8;
                                    void * t50 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t52 = gm_l8;
                                    gm_t0mglksrkfa5e t53 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t50) + (uintptr_t)t52 * 40));
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l28 + 0), t49);
                                    GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l28 + 8), t53);
                                }
                                {
                                    {
                                        uint64_t t54 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                                        gm_l9 = t54;
                                        {
                                            memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l28) + 8), 40);
                                        }
                                        gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                        gm_b16_8 t56;
                                        GM_ST(void *, (uint8_t *)&t56, (void *)(gm_sfdbfrv46lihd));
                                        GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(1));
                                        uint8_t t57 = (gm_eq0iqiubfm7e(((uint8_t *)&t55), ((uint8_t *)&t56)));
                                        if (t57) {
                                            goto gm_lb5;
                                        }
                                        uint8_t t58 = gm_l6;
                                        uint8_t t59 = (uint8_t)!t58;
                                        if (t59) {
                                            void * t60 = gm_l1;
                                            gm_b16_8 t61;
                                            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sg5gdnrith2i6));
                                            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(2));
                                            gm_b0_1 t62 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t60, t61);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        gm_l6 = ((uint8_t)0);
                                        void * t63 = gm_l1;
                                        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                        gm_b0_1 t65 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t63, t64);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t66 = gm_l1;
                                        gm_b16_8 t67;
                                        GM_ST(void *, (uint8_t *)&t67, (void *)(gm_slgmqgkioa4u6));
                                        GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(2));
                                        gm_b0_1 t68 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t66, t67);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t69 = gm_l0;
                                        gm_t2lqu8jsj511d t70 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t69));
                                        gm_l11 = t70;
                                        gm_b16_8 t71 = gm_f_empty_slice_ijtp9lo();
                                        gm_l12 = t71;
                                        void * t72 = gm_l0;
                                        gm_t88rcucg1b7uk t73 = gm_l2;
                                        gm_tkn42u7na3t81 t74 = gm_f_bits_struct_ty_22ue20s(t72, GM_CONV(gm_csguankko4lmhd, t73));
                                        gm_l30 = t74;
                                        {
                                            {
                                                uint8_t t75 = (uint8_t)((((uint8_t *)&gm_l30))[4] != 0);
                                                if (t75) {
                                                    goto gm_lb9;
                                                }
                                                gm_l29 = ((uint8_t)0);
                                                goto gm_lb8;
                                            }
gm_lb9:;
                                            {
                                                gm_l29 = ((uint8_t)1);
                                                goto gm_lb8;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 75, 20);
                                        }
gm_lb8:;
                                        uint8_t t76 = gm_l29;
                                        if (t76) {
                                            void * t77 = gm_l0;
                                            void * t78 = gm_l0;
                                            gm_t88rcucg1b7uk t79 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                            uint64_t t80 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t78, t79);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t81 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t77, t80);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l12 = t81;
                                            void * t82 = gm_l0;
                                            gm_t88rcucg1b7uk t83 = gm_l2;
                                            gm_b16_8 t84 = gm_l3;
                                            uint64_t t85 = gm_l9;
                                            if (!((uint64_t)(t85) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 77, 40);
                                            uint32_t t86 = (uint32_t)t85;
                                            gm_b16_8 t87 = gm_l12;
                                            gm_b0_1 t88 = gm_f_read_field_ua0742c((void *)NULL, cx, NULL, t82, t83, t84, t86, t87);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        } else {
                                            void * t89 = gm_l0;
                                            gm_t88rcucg1b7uk t90 = gm_l2;
                                            gm_b16_8 t91 = gm_l3;
                                            uint64_t t92 = gm_l9;
                                            if (!((uint64_t)(t92) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 79, 46);
                                            uint32_t t93 = (uint32_t)t92;
                                            gm_b16_8 t94 = gm_f_field_bytes_bhivr4s((void *)NULL, cx, NULL, t89, t90, t91, t93);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l12 = t94;
                                        }
                                        {
                                            void * t95 = gm_l0;
                                            void * t96 = gm_l1;
                                            gm_t88rcucg1b7uk t97 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                            gm_b16_8 t98 = gm_l12;
                                            gm_f_format_value_vmle7qr((void *)&gm_l13, (void *)NULL, cx, NULL, t95, t96, t97, t98, ((uint8_t)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t99 = gm_l0;
                                        gm_t2lqu8jsj511d t100 = gm_l11;
                                        gm_f_release_jn5kqdi(t99, GM_CONV(gm_csc7lc6jlkqkuq, t100));
                                        uint8_t t101 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                                        if (t101) {
                                        } else {
                                            gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l13) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t102);
                                            goto gm_fdone;
                                        }
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 67, 13);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t103 = gm_l8;
                            uint64_t t104 = (uint64_t)((uint64_t)t103 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t104;
                        }
                    }
gm_lb3:;
                    void * t105 = gm_l1;
                    gm_b0_1 t106 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t105, ((uint8_t)41ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l27 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l27 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l27 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l27 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l27 + 16, 0);
                        ((uint8_t *)&gm_l27)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l27 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t107 = GM_LD(uint8_t, ((((uint8_t *)t35) + 24) + 0));
                    uint8_t t108 = (uint8_t)(t107 == ((uint8_t)1ULL));
                    if (!t108) {
                        goto gm_lb11;
                    }
                    gm_t88rcucg1b7uk t109 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t35) + 24) + 8));
                    gm_l14 = t109;
                    gm_b16_8 t110 = GM_LD(gm_b16_8, (((((uint8_t *)t35) + 24) + 8) + 8));
                    gm_l15 = t110;
                    void * t111 = gm_l0;
                    gm_t88rcucg1b7uk t112 = gm_l2;
                    gm_b16_8 t113 = gm_l3;
                    gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&t113));
                    gm_t9805qtonbsag t115 = gm_f_variant_index_s2p6fs4((void *)NULL, cx, NULL, t111, t112, t114);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l31 = t115;
                    uint8_t t116 = (uint8_t)((((uint8_t *)&gm_l31))[4] != 0);
                    if (t116) {
                        uint32_t t117 = GM_LD(uint32_t, ((uint8_t *)&gm_l31));
                        gm_l16 = t117;
                    } else {
                        void * t118 = gm_l0;
                        gm_t88rcucg1b7uk t119 = gm_l2;
                        gm_t88rcucg1b7uk t120 = gm_l14;
                        gm_b16_8 t121 = gm_l3;
                        gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&t121));
                        gm_b16_8 t123 = gm_f_invalid_tag_text_f3l5hi7((void *)NULL, cx, NULL, t118, t119, t120, t122);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t123);
                        goto gm_fdone;
                    }
                    void * t124 = gm_l1;
                    gm_b0_1 t125 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t124, ((uint8_t)46ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t126 = gm_l1;
                    void * t127 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint32_t t129 = gm_l16;
                    uint64_t t130 = (uint64_t)t129;
                    uint64_t t131 = gm_f_us_cuv01fp(t130);
                    if ((uintptr_t)t131 >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)t131, t128, gm_srcfde9lsgge1ld, 90, 24);
                    gm_b16_8 t132 = GM_LD(gm_b16_8, (((uint8_t *)t127) + (uintptr_t)t131 * 72));
                    gm_b0_1 t133 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t126, t132);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            void * t134 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint32_t t136 = gm_l16;
                            uint64_t t137 = (uint64_t)t136;
                            uint64_t t138 = gm_f_us_cuv01fp(t137);
                            if ((uintptr_t)t138 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t138, t135, gm_srcfde9lsgge1ld, 91, 22);
                            uint8_t t139 = (uint8_t)((((((uint8_t *)t134) + (uintptr_t)t138 * 72) + 16))[4] != 0);
                            if (!t139) {
                                goto gm_lb13;
                            }
                            gm_t88rcucg1b7uk t140 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t134) + (uintptr_t)t138 * 72) + 16));
                            gm_l17 = t140;
                            void * t141 = gm_l0;
                            gm_t88rcucg1b7uk t142 = gm_l2;
                            uint64_t t143 = gm_f_payload_offset_la0c8ft((void *)NULL, cx, NULL, t141, t142);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t144 = gm_f_us_cuv01fp(t143);
                            gm_l18 = t144;
                            void * t145 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t147 = gm_l18;
                            uint64_t t148 = gm_l18;
                            void * t149 = gm_l0;
                            gm_t88rcucg1b7uk t150 = gm_l17;
                            uint64_t t151 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t149, t150);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t152 = gm_f_us_cuv01fp(t151);
                            uint64_t r153; bool o154 = __builtin_add_overflow(t148, t152, &r153);
                            if (o154) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 93, 30);
                            uint64_t t155 = r153;
                            uint64_t t156 = (uintptr_t)t147;
                            uint64_t t157 = (uintptr_t)t155;
                            if (t156 > t157 || t157 > (uintptr_t)t146) gm_trap_slice(t156, t157, t146, gm_srcfde9lsgge1ld, 93, 23);
                            uint64_t t158 = ((uintptr_t)t155) - (uintptr_t)t147;
                            gm_b16_8 t159;
                            GM_ST(void *, (uint8_t *)&t159, (void *)(((uint8_t *)t145 + (uintptr_t)t147 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(t158));
                            gm_l19 = t159;
                            void * t160 = gm_l1;
                            gm_b0_1 t161 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t160, ((uint8_t)40ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    void * t162 = gm_l0;
                                    gm_t88rcucg1b7uk t163 = gm_l17;
                                    gm_f_kind_htv6093((void *)&gm_l32, t162, GM_CONV(gm_csguankko4lmhd, t163));
                                    uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                                    uint8_t t165 = (uint8_t)(t164 == ((uint8_t)12ULL));
                                    if (!t165) {
                                        goto gm_lb15;
                                    }
                                    gm_b16_8 t166 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l32) + 8));
                                    gm_l20 = t166;
                                    gm_b16_8 t167 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l32) + 8) + 16));
                                    gm_l21 = t167;
                                    gm_b16_8 t168 = gm_l20;
                                    gm_l22 = t168;
                                    gm_l23 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t169 = gm_l23;
                                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                            uint8_t t171 = (t169 < t170);
                                            if (!t171) {
                                                goto gm_lb16;
                                            }
                                            {
                                                uint64_t t172 = gm_l23;
                                                void * t173 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                uint64_t t175 = gm_l23;
                                                gm_t88rcucg1b7uk t176 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t173) + (uintptr_t)t175 * 4));
                                                gm_tlcm4lvu3g1a8 t177;
                                                GM_ST(uint32_t, (uint8_t *)&t177 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t177 + 0), t172);
                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t177 + 8), t176);
                                                gm_l33 = t177;
                                                {
                                                    {
                                                        uint64_t t178 = GM_LD(uint64_t, ((uint8_t *)&gm_l33));
                                                        gm_l24 = t178;
                                                        gm_t88rcucg1b7uk t179 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l33) + 8));
                                                        gm_l25 = t179;
                                                        uint64_t t180 = gm_l24;
                                                        uint8_t t181 = (t180 > ((uint64_t)0ULL));
                                                        if (t181) {
                                                            void * t182 = gm_l1;
                                                            gm_b16_8 t183;
                                                            GM_ST(void *, (uint8_t *)&t183, (void *)(gm_sg5gdnrith2i6));
                                                            GM_ST(uintptr_t, (uint8_t *)&t183 + 8, (uintptr_t)(2));
                                                            gm_b0_1 t184 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t182, t183);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                                        uint8_t t186 = (t185 > ((uint64_t)0ULL));
                                                        if (t186) {
                                                            void * t187 = gm_l1;
                                                            void * t188 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                                            uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                                            uint64_t t190 = gm_l24;
                                                            if ((uintptr_t)t190 >= (uintptr_t)(t189)) gm_trap_index((uintptr_t)t190, t189, gm_srcfde9lsgge1ld, 99, 40);
                                                            gm_b16_8 t191 = GM_LD(gm_b16_8, (((uint8_t *)t188) + (uintptr_t)t190 * 16));
                                                            gm_b0_1 t192 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t187, t191);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            void * t193 = gm_l1;
                                                            gm_b16_8 t194;
                                                            GM_ST(void *, (uint8_t *)&t194, (void *)(gm_slgmqgkioa4u6));
                                                            GM_ST(uintptr_t, (uint8_t *)&t194 + 8, (uintptr_t)(2));
                                                            gm_b0_1 t195 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t193, t194);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        void * t196 = gm_l0;
                                                        void * t197 = gm_l1;
                                                        gm_t88rcucg1b7uk t198 = gm_l25;
                                                        void * t199 = gm_l0;
                                                        gm_t88rcucg1b7uk t200 = gm_l17;
                                                        gm_b16_8 t201 = gm_l19;
                                                        uint64_t t202 = gm_l24;
                                                        if (!((uint64_t)(t202) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 102, 76);
                                                        uint32_t t203 = (uint32_t)t202;
                                                        gm_b16_8 t204 = gm_f_field_bytes_bhivr4s((void *)NULL, cx, NULL, t199, t200, t201, t203);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_f_format_value_vmle7qr((void *)&gm_l34, (void *)NULL, cx, NULL, t196, t197, t198, t204, ((uint8_t)0));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t205 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
                                                        if (t205) {
                                                        } else {
                                                            gm_b16_8 t206 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l34) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t206);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb19;
                                                    }
gm_lb20:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 96, 21);
                                                }
gm_lb19:;
                                            }
gm_lb18:;
                                            uint64_t t207 = gm_l23;
                                            uint64_t t208 = (uint64_t)((uint64_t)t207 + (uint64_t)((uint64_t)1ULL));
                                            gm_l23 = t208;
                                        }
                                    }
gm_lb16:;
                                    goto gm_lb14;
                                }
gm_lb15:;
                                void * t209 = gm_l0;
                                void * t210 = gm_l1;
                                gm_t88rcucg1b7uk t211 = gm_l17;
                                gm_b16_8 t212 = gm_l19;
                                gm_f_format_value_vmle7qr((void *)&gm_l35, (void *)NULL, cx, NULL, t209, t210, t211, t212, ((uint8_t)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t213 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
                                if (t213) {
                                } else {
                                    gm_b16_8 t214 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l35) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t214);
                                    goto gm_fdone;
                                }
                            }
gm_lb14:;
                            void * t215 = gm_l1;
                            gm_b0_1 t216 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t215, ((uint8_t)41ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                    }
gm_lb12:;
                    GM_ST(uint8_t, (uint8_t *)&gm_l27 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l27 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l27 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l27 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l27 + 16, 0);
                    ((uint8_t *)&gm_l27)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l27 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb11:;
            }
            {
                {
                    uint8_t t217 = GM_LD(uint8_t, ((((uint8_t *)t35) + 24) + 0));
                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)2ULL));
                    if (!t218) {
                        goto gm_lb21;
                    }
                    void * t219 = gm_l1;
                    void * t220 = gm_l4;
                    gm_b16_8 t221 = GM_LD(gm_b16_8, ((uint8_t *)t220));
                    gm_tnpifv20irnph t222;
                    GM_ST(gm_b16_8, ((uint8_t *)&t222 + 0), t221);
                    gm_b0_1 t223 = gm_f_write_jvie1fn((void *)NULL, cx, NULL, t219, t222);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l27 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l27 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l27 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l27 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l27 + 16, 0);
                    ((uint8_t *)&gm_l27)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l27 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb21:;
                gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 62, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l27), 24);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_float_1ivmudg(void *env, gm_node *cx, gm_node *inst, void * a0, double a1, uint16_t a2) {
    struct gm_fr_fmt_float_1ivmudg F;
    void * gm_l0; /* out */
    double gm_l1; /* x */
    uint16_t gm_l2; /* bits */
    gm_t43v1gep754th gm_l4; /* sh */
    uint64_t gm_l5; /* n */
    int32_t gm_l6; /* exp */
    uint64_t gm_l7; /* int_len */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    GM_STACK_CHECK(&F, 1094u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l12;
    gm_b16_8 gm_l13;
    double t14 = gm_l1;
    uint8_t t15 = (uint8_t)__builtin_isnan(t14);
    if (t15) {
        void * t16 = gm_l0;
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sfa86erpod86s));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(3));
        gm_b0_1 t18 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    double t19 = gm_l1;
    uint8_t t20 = (uint8_t)__builtin_isinf(t19);
    if (t20) {
        void * t21 = gm_l0;
        double t22 = gm_l1;
        uint8_t t23 = (t22 < ((double)0e0));
        if (t23) {
            gm_b16_8 t24;
            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_segch6a5dme9u));
            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(4));
            gm_l12 = t24;
        } else {
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sns75reqq32d2));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(3));
            gm_l12 = t25;
        }
        gm_b16_8 t26 = gm_l12;
        gm_b0_1 t27 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t21, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    double t28 = gm_l1;
    uint8_t t29 = ((t28 == ((double)0e0)));
    if (t29) {
        void * t30 = gm_l0;
        double t31 = gm_l1;
        uint8_t t32 = (uint8_t)(__builtin_signbit(t31) != 0);
        if (t32) {
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s9lclteeapkg2));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(2));
            gm_l13 = t33;
        } else {
            gm_b16_8 t34;
            GM_ST(void *, (uint8_t *)&t34, (void *)(gm_sicgmpca63jln));
            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(1));
            gm_l13 = t34;
        }
        gm_b16_8 t35 = gm_l13;
        gm_b0_1 t36 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t30, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    double t37 = gm_l1;
    uint8_t t38 = (t37 < ((double)0e0));
    if (t38) {
        void * t39 = gm_l0;
        gm_b0_1 t40 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t39, ((uint8_t)45ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t6kvj62qe5fp2 t41;
    for (size_t i42 = 0; i42 < 40; i42++) GM_ST(uint8_t, (uint8_t *)&t41 + i42 * 1, ((uint8_t)0ULL));
    F.l3 = t41;
    double t43 = gm_l1;
    double t44 = (t43 < 0 || ((t43) == 0 && __builtin_signbit(t43))) ? -t43 : t43;
    uint16_t t45 = gm_l2;
    void * t46 = (void *)((uint8_t *)&F.l3);
    uint64_t t47 = ((uintptr_t)((uint64_t)40ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t48;
    GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t46 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
    gm_t43v1gep754th t49 = gm_f_fmt_shortest_2l54as9((void *)NULL, cx, NULL, t44, t45, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t49;
    uint64_t t50 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
    gm_l5 = t50;
    int32_t t51 = GM_LD(int32_t, (((uint8_t *)&gm_l4) + 8));
    gm_l6 = t51;
    {
        {
            int32_t t52 = gm_l6;
            uint8_t t53 = (t52 >= ((int32_t)-6LL));
            if (!t53) {
                goto gm_lb2;
            }
            int32_t t54 = gm_l6;
            uint8_t t55 = (t54 <= ((int32_t)20LL));
            if (!t55) {
                goto gm_lb2;
            }
            int32_t t56 = gm_l6;
            uint8_t t57 = (t56 >= ((int32_t)0LL));
            if (t57) {
                int32_t t58 = gm_l6;
                if (!((int64_t)(t58) >= 0)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 308, 24);
                uint64_t t59 = (uint64_t)t58;
                uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
                if (o61) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 308, 24);
                uint64_t t62 = r60;
                gm_l7 = t62;
                uint64_t t63 = gm_l5;
                uint64_t t64 = gm_l7;
                uint8_t t65 = (t63 <= t64);
                if (t65) {
                    void * t66 = gm_l0;
                    void * t67 = (void *)((uint8_t *)&F.l3);
                    uint64_t t68 = gm_l5;
                    uint64_t t69 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t70 = (uintptr_t)t68;
                    if (t69 > t70 || t70 > (uintptr_t)((uint64_t)40ULL)) gm_trap_slice(t69, t70, ((uint64_t)40ULL), gm_srcfde9lsgge1ld, 310, 28);
                    uint64_t t71 = ((uintptr_t)t68) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t72;
                    GM_ST(void *, (uint8_t *)&t72, (void *)(((uint8_t *)t67 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(t71));
                    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                    gm_b0_1 t74 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t66, t73);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l9 = ((uint64_t)0ULL);
                    uint64_t t75 = gm_l7;
                    uint64_t t76 = gm_l5;
                    uint64_t x79 = t75;
                    uint64_t r77 = (uint64_t)(x79 - t76); bool o78 = r77 > x79;
                    if (o78) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 311, 29);
                    uint64_t t80 = r77;
                    gm_l8 = t80;
                    {
                        for (;;) {
                            uint64_t t81 = gm_l9;
                            uint64_t t82 = gm_l8;
                            uint8_t t83 = (t81 < t82);
                            if (!t83) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    {
                                        void * t84 = gm_l0;
                                        gm_b0_1 t85 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t84, ((uint8_t)48ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 311, 17);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t86 = gm_l9;
                            uint64_t t87 = (uint64_t)((uint64_t)t86 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t87;
                        }
                    }
gm_lb3:;
                } else {
                    void * t88 = gm_l0;
                    void * t89 = (void *)((uint8_t *)&F.l3);
                    uint64_t t90 = gm_l7;
                    uint64_t t91 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t92 = (uintptr_t)t90;
                    if (t91 > t92 || t92 > (uintptr_t)((uint64_t)40ULL)) gm_trap_slice(t91, t92, ((uint64_t)40ULL), gm_srcfde9lsgge1ld, 313, 28);
                    uint64_t t93 = ((uintptr_t)t90) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t94;
                    GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t89 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                    gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&t94));
                    gm_b0_1 t96 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t88, t95);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t97 = gm_l0;
                    gm_b0_1 t98 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t97, ((uint8_t)46ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t99 = gm_l0;
                    void * t100 = (void *)((uint8_t *)&F.l3);
                    uint64_t t101 = gm_l7;
                    uint64_t t102 = gm_l5;
                    uint64_t t103 = (uintptr_t)t101;
                    uint64_t t104 = (uintptr_t)t102;
                    if (t103 > t104 || t104 > (uintptr_t)((uint64_t)40ULL)) gm_trap_slice(t103, t104, ((uint64_t)40ULL), gm_srcfde9lsgge1ld, 315, 28);
                    uint64_t t105 = ((uintptr_t)t102) - (uintptr_t)t101;
                    gm_b16_8 t106;
                    GM_ST(void *, (uint8_t *)&t106, (void *)(((uint8_t *)t100 + (uintptr_t)t101 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t106 + 8, (uintptr_t)(t105));
                    gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                    gm_b0_1 t108 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t99, t107);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            } else {
                void * t109 = gm_l0;
                gm_b16_8 t110;
                GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sjq55q61p743j));
                GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(2));
                gm_b0_1 t111 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t109, t110);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = ((uint64_t)0ULL);
                int32_t t112 = gm_l6;
                int32_t r113; bool o114 = __builtin_sub_overflow(((int32_t)0LL), t112, &r113);
                if (o114) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 319, 26);
                int32_t t115 = r113;
                int32_t r116; bool o117 = __builtin_sub_overflow(t115, ((int32_t)1LL), &r116);
                if (o117) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 319, 26);
                int32_t t118 = r116;
                if (!((int64_t)(t118) >= 0)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 319, 25);
                uint64_t t119 = (uint64_t)t118;
                gm_l10 = t119;
                {
                    for (;;) {
                        uint64_t t120 = gm_l11;
                        uint64_t t121 = gm_l10;
                        uint8_t t122 = (t120 < t121);
                        if (!t122) {
                            goto gm_lb8;
                        }
                        {
                            {
                                {
                                    void * t123 = gm_l0;
                                    gm_b0_1 t124 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t123, ((uint8_t)48ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 319, 13);
                            }
gm_lb11:;
                        }
gm_lb10:;
                        uint64_t t125 = gm_l11;
                        uint64_t t126 = (uint64_t)((uint64_t)t125 + (uint64_t)((uint64_t)1ULL));
                        gm_l11 = t126;
                    }
                }
gm_lb8:;
                void * t127 = gm_l0;
                void * t128 = (void *)((uint8_t *)&F.l3);
                uint64_t t129 = gm_l5;
                uint64_t t130 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t131 = (uintptr_t)t129;
                if (t130 > t131 || t131 > (uintptr_t)((uint64_t)40ULL)) gm_trap_slice(t130, t131, ((uint64_t)40ULL), gm_srcfde9lsgge1ld, 320, 24);
                uint64_t t132 = ((uintptr_t)t129) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t133;
                GM_ST(void *, (uint8_t *)&t133, (void *)(((uint8_t *)t128 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(t132));
                gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&t133));
                gm_b0_1 t135 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t127, t134);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t136 = gm_l0;
        uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + (uintptr_t)((uint64_t)0ULL) * 1));
        gm_b0_1 t138 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t136, t137);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t139 = gm_l5;
        uint8_t t140 = (t139 > ((uint64_t)1ULL));
        if (t140) {
            void * t141 = gm_l0;
            gm_b0_1 t142 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t141, ((uint8_t)46ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t143 = gm_l0;
            void * t144 = (void *)((uint8_t *)&F.l3);
            uint64_t t145 = gm_l5;
            uint64_t t146 = (uintptr_t)((uint64_t)1ULL);
            uint64_t t147 = (uintptr_t)t145;
            if (t146 > t147 || t147 > (uintptr_t)((uint64_t)40ULL)) gm_trap_slice(t146, t147, ((uint64_t)40ULL), gm_srcfde9lsgge1ld, 326, 24);
            uint64_t t148 = ((uintptr_t)t145) - (uintptr_t)((uint64_t)1ULL);
            gm_b16_8 t149;
            GM_ST(void *, (uint8_t *)&t149, (void *)(((uint8_t *)t144 + (uintptr_t)((uint64_t)1ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(t148));
            gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&t149));
            gm_b0_1 t151 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t143, t150);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t152 = gm_l0;
        int32_t t153 = gm_l6;
        gm_t19enj90vg8bd t154;
        GM_ST(int32_t, ((uint8_t *)&t154 + 0), t153);
        gm_b0_1 t155 = gm_f_write_jkg06fo((void *)NULL, cx, NULL, t152, t154);
        if (gm_unw.kind) {
            goto gm_lad;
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
__attribute__((aligned(4))) double gm_f_fmt_float_bits_9d6f5r5(void * a0, uint16_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fmt_float_bits_9d6f5r5 F;
    void * gm_l0; /* m */
    uint16_t gm_l1; /* bits */
    gm_b16_8 gm_l2; /* b */
    unsigned __int128 gm_l3; /* raw */
    uint16_t gm_l4; /* h */
    uint8_t gm_l5; /* neg */
    int32_t gm_l6; /* e */
    uint16_t gm_l7; /* man */
    double gm_l8; /* mag */
    GM_STACK_CHECK_SHALLOW(&F, 446u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t gm_l9;
    double gm_l10;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l2;
    unsigned __int128 t4 = gm_f_get_uint_bq8c4b7(t2, t3);
    gm_l3 = t4;
    uint16_t t5 = gm_l1;
    uint8_t t6 = ((t5 == ((uint16_t)64ULL)));
    if (t6) {
        unsigned __int128 t7 = gm_l3;
        uint64_t t8 = (uint64_t)t7;
        double t9;
        memset(&t9, 0, sizeof t9); memcpy(&t9, ((uint8_t *)&t8), sizeof t9 < 8 ? sizeof t9 : 8);
        F.ret = t9;
        goto gm_fret;
    }
    uint16_t t10 = gm_l1;
    uint8_t t11 = ((t10 == ((uint16_t)32ULL)));
    if (t11) {
        unsigned __int128 t12 = gm_l3;
        uint32_t t13 = (uint32_t)t12;
        float t14;
        memset(&t14, 0, sizeof t14); memcpy(&t14, ((uint8_t *)&t13), sizeof t14 < 4 ? sizeof t14 : 4);
        double t15 = (double)((double)t14);
        F.ret = t15;
        goto gm_fret;
    }
    unsigned __int128 t16 = gm_l3;
    uint16_t t17 = (uint16_t)t16;
    gm_l4 = t17;
    uint16_t t18 = gm_l4;
    uint16_t t19 = (uint16_t)(t18 & ((uint16_t)32768ULL));
    uint8_t t20 = (!(t19 == ((uint16_t)0ULL)));
    gm_l5 = t20;
    uint16_t t21 = gm_l4;
    unsigned __int128 n22 = (unsigned __int128)((uint64_t)10ULL);
    if (n22 >= 16) gm_trap_shift((uint64_t)n22, "u16", gm_srcfde9lsgge1ld, 201, 15);
    uint16_t t23 = (uint16_t)(t21 >> (int)n22);
    uint16_t t24 = (uint16_t)(t23 & ((uint16_t)31ULL));
    int32_t t25 = (int32_t)t24;
    gm_l6 = t25;
    uint16_t t26 = gm_l4;
    uint16_t t27 = (uint16_t)(t26 & ((uint16_t)1023ULL));
    gm_l7 = t27;
    int32_t t28 = gm_l6;
    uint8_t t29 = ((t28 == ((int32_t)31LL)));
    if (t29) {
        uint16_t t30 = gm_l4;
        uint64_t t31 = (uint64_t)t30;
        uint64_t t32 = (uint64_t)(t31 & ((uint64_t)32768ULL));
        unsigned __int128 n33 = (unsigned __int128)((uint64_t)48ULL);
        if (n33 >= 64) gm_trap_shift((uint64_t)n33, "u64", gm_srcfde9lsgge1ld, 205, 18);
        uint64_t r34 = (uint64_t)((uint64_t)t32 << (int)n33);
        bool o35 = (uint64_t)(r34 >> (int)n33) != t32;
        if (o35) gm_trap("integer overflow in `<<`", gm_srcfde9lsgge1ld, 205, 18);
        uint64_t t36 = r34;
        uint64_t t37 = (uint64_t)(t36 | ((uint64_t)9218868437227405312ULL));
        uint16_t t38 = gm_l7;
        uint8_t t39 = ((t38 == ((uint16_t)0ULL)));
        if (t39) {
            gm_l9 = ((uint64_t)0ULL);
        } else {
            uint16_t t40 = gm_l7;
            uint64_t t41 = (uint64_t)t40;
            unsigned __int128 n42 = (unsigned __int128)((uint64_t)42ULL);
            if (n42 >= 64) gm_trap_shift((uint64_t)n42, "u64", gm_srcfde9lsgge1ld, 205, 122);
            uint64_t r43 = (uint64_t)((uint64_t)t41 << (int)n42);
            bool o44 = (uint64_t)(r43 >> (int)n42) != t41;
            if (o44) gm_trap("integer overflow in `<<`", gm_srcfde9lsgge1ld, 205, 122);
            uint64_t t45 = r43;
            uint64_t t46 = (uint64_t)(((uint64_t)2251799813685248ULL) | t45);
            gm_l9 = t46;
        }
        uint64_t t47 = gm_l9;
        uint64_t t48 = (uint64_t)(t37 | t47);
        double t49;
        memset(&t49, 0, sizeof t49); memcpy(&t49, ((uint8_t *)&t48), sizeof t49 < 8 ? sizeof t49 : 8);
        F.ret = t49;
        goto gm_fret;
    }
    int32_t t50 = gm_l6;
    uint8_t t51 = ((t50 == ((int32_t)0LL)));
    if (t51) {
        uint16_t t52 = gm_l7;
        double t53 = (double)(t52);
        double t54 = gm_f_fmt_pow2_1p38akk(((int32_t)-24LL));
        double t55 = (t53 * t54);
        gm_l8 = t55;
    } else {
        uint16_t t56 = gm_l7;
        uint16_t r57; bool o58 = __builtin_add_overflow(((uint16_t)1024ULL), t56, &r57);
        if (o58) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 207, 63);
        uint16_t t59 = r57;
        double t60 = (double)(t59);
        int32_t t61 = gm_l6;
        int32_t r62; bool o63 = __builtin_sub_overflow(t61, ((int32_t)25LL), &r62);
        if (o63) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 207, 86);
        int32_t t64 = r62;
        double t65 = gm_f_fmt_pow2_1p38akk(t64);
        double t66 = (t60 * t65);
        gm_l8 = t66;
    }
    uint8_t t67 = gm_l5;
    if (t67) {
        double t68 = gm_l8;
        uint64_t t69;
        memset(&t69, 0, sizeof t69); memcpy(&t69, ((uint8_t *)&t68), sizeof t69 < 8 ? sizeof t69 : 8);
        uint64_t t70 = (uint64_t)(t69 | ((uint64_t)9223372036854775808ULL));
        double t71;
        memset(&t71, 0, sizeof t71); memcpy(&t71, ((uint8_t *)&t70), sizeof t71 < 8 ? sizeof t71 : 8);
        gm_l10 = t71;
    } else {
        double t72 = gm_l8;
        gm_l10 = t72;
    }
    double t73 = gm_l10;
    F.ret = t73;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_float_spec_glt99ob(void *env, gm_node *cx, gm_node *inst, void * a0, double a1, uint16_t a2, void * a3) {
    struct gm_fr_fmt_float_spec_glt99ob F;
    void * gm_l0; /* body */
    double gm_l1; /* a */
    uint16_t gm_l2; /* bits */
    void * gm_l3; /* spec */
    uint32_t gm_l4; /* p */
    gm_b16_8 gm_l5; /* buf */
    gm_b16_8 gm_l6; /* text */
    uint64_t gm_l7; /* e */
    int32_t gm_l8; /* ex */
    gm_t43v1gep754th gm_l10; /* sh */
    uint32_t gm_l11; /* p */
    gm_b16_8 gm_l12; /* buf */
    GM_STACK_CHECK(&F, 905u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t43v1gep754th gm_l13;
    void * t9 = gm_l3;
    gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t9) + 20));
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&t10) + 0));
    uint8_t t12 = (uint8_t)((t11 == ((uint8_t)5ULL)));
    gm_t9qkh0rsooc8d t13;
    GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)5ULL));
    if (t12) {
        {
            {
                void * t14 = gm_l3;
                uint8_t t15 = (uint8_t)(((((uint8_t *)t14) + 12))[4] != 0);
                if (!t15) {
                    goto gm_lb2;
                }
                uint32_t t16 = GM_LD(uint32_t, (((uint8_t *)t14) + 12));
                gm_l4 = t16;
                {
                    uint32_t t17 = gm_l4;
                    uint64_t t18 = gm_f_sci_buf_len_tedn1r4(t17);
                    gm_b16_8 t19 = gm_f_make_fill_jpvm0kc((void *)NULL, cx, NULL, t18, ((uint8_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ke3mhat7da8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l5 = t19;
                }
                double t20 = gm_l1;
                uint32_t t21 = gm_l4;
                gm_b16_8 t22 = gm_l5;
                gm_b16_8 t23 = gm_f_sci_oikoiqs(t20, t21, t22);
                gm_l6 = t23;
                gm_l7 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        void * t24 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t26 = gm_l7;
                        if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srcfde9lsgge1ld, 436, 19);
                        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)t24) + (uintptr_t)t26 * 1));
                        uint8_t t28 = (!(t27 == ((uint8_t)101ULL)));
                        if (!t28) {
                            goto gm_lb3;
                        }
                        {
                            uint64_t t29 = gm_l7;
                            uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                            if (o31) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 436, 40);
                            uint64_t t32 = r30;
                            gm_l7 = t32;
                        }
gm_lb5:;
                    }
                }
gm_lb3:;
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t35 = gm_l7;
                uint64_t t36 = (uintptr_t)t35;
                uint64_t t37 = (uintptr_t)t34;
                if (t36 > t37 || t37 > (uintptr_t)t34) gm_trap_slice(t36, t37, t34, gm_srcfde9lsgge1ld, 437, 33);
                uint64_t t38 = ((uintptr_t)t34) - (uintptr_t)t35;
                gm_b16_8 t39;
                GM_ST(void *, (uint8_t *)&t39, (void *)(((uint8_t *)t33 + (uintptr_t)t35 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(t38));
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t42 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(((uint8_t *)t40 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(t42));
                gm_t43v1gep754th t44 = gm_f_fmt_split_exp_0kapfov(t39, t43);
                gm_l13 = t44;
                int32_t t45 = GM_LD(int32_t, (((uint8_t *)&gm_l13) + 8));
                gm_l8 = t45;
                void * t46 = gm_l0;
                void * t47 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t49 = gm_l7;
                uint64_t t50 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t51 = (uintptr_t)t49;
                if (t50 > t51 || t51 > (uintptr_t)t48) gm_trap_slice(t50, t51, t48, gm_srcfde9lsgge1ld, 438, 25);
                uint64_t t52 = ((uintptr_t)t49) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t53;
                GM_ST(void *, (uint8_t *)&t53, (void *)(((uint8_t *)t47 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(t52));
                gm_b0_1 t54 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t46, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t55 = gm_l0;
                int32_t t56 = gm_l8;
                gm_t19enj90vg8bd t57;
                GM_ST(int32_t, ((uint8_t *)&t57 + 0), t56);
                gm_b0_1 t58 = gm_f_write_jkg06fo((void *)NULL, cx, NULL, t55, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    gm_b16_8 t59 = gm_l5;
                    gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&t59));
                    gm_b0_1 t61 = gm_f_free_rkuh2rm((void *)NULL, cx, NULL, t60, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kc9q2mqq4r9)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb1;
            }
gm_lb2:;
            double t62 = gm_l1;
            uint8_t t63 = ((t62 == ((double)0e0)));
            if (t63) {
                void * t64 = gm_l0;
                gm_b16_8 t65;
                GM_ST(void *, (uint8_t *)&t65, (void *)(gm_sdc2n4tsqs8nn));
                GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(3));
                gm_b0_1 t66 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t64, t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                gm_t6kvj62qe5fp2 t67;
                for (size_t i68 = 0; i68 < 40; i68++) GM_ST(uint8_t, (uint8_t *)&t67 + i68 * 1, ((uint8_t)0ULL));
                F.l9 = t67;
                double t69 = gm_l1;
                uint16_t t70 = gm_l2;
                void * t71 = (void *)((uint8_t *)&F.l9);
                uint64_t t72 = ((uintptr_t)((uint64_t)40ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t73;
                GM_ST(void *, (uint8_t *)&t73, (void *)(((uint8_t *)t71 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(t72));
                gm_t43v1gep754th t74 = gm_f_fmt_shortest_2l54as9((void *)NULL, cx, NULL, t69, t70, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t74;
                void * t75 = gm_l0;
                uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + (uintptr_t)((uint64_t)0ULL) * 1));
                gm_b0_1 t77 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t75, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t78 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                uint8_t t79 = (t78 > ((uint64_t)1ULL));
                if (t79) {
                    void * t80 = gm_l0;
                    gm_b0_1 t81 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t80, ((uint8_t)46ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t82 = gm_l0;
                    void * t83 = (void *)((uint8_t *)&F.l9);
                    uint64_t t84 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                    uint64_t t85 = (uintptr_t)((uint64_t)1ULL);
                    uint64_t t86 = (uintptr_t)t84;
                    if (t85 > t86 || t86 > (uintptr_t)((uint64_t)40ULL)) gm_trap_slice(t85, t86, ((uint64_t)40ULL), gm_srcfde9lsgge1ld, 449, 29);
                    uint64_t t87 = ((uintptr_t)t84) - (uintptr_t)((uint64_t)1ULL);
                    gm_b16_8 t88;
                    GM_ST(void *, (uint8_t *)&t88, (void *)(((uint8_t *)t83 + (uintptr_t)((uint64_t)1ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(t87));
                    gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                    gm_b0_1 t90 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t82, t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t91 = gm_l0;
                int32_t t92 = GM_LD(int32_t, (((uint8_t *)&gm_l10) + 8));
                gm_t19enj90vg8bd t93;
                GM_ST(int32_t, ((uint8_t *)&t93 + 0), t92);
                gm_b0_1 t94 = gm_f_write_jkg06fo((void *)NULL, cx, NULL, t91, t93);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
gm_lb1:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            void * t95 = gm_l3;
            uint8_t t96 = (uint8_t)(((((uint8_t *)t95) + 12))[4] != 0);
            if (!t96) {
                goto gm_lb7;
            }
            uint32_t t97 = GM_LD(uint32_t, (((uint8_t *)t95) + 12));
            gm_l11 = t97;
            {
                uint32_t t98 = gm_l11;
                uint64_t t99 = gm_f_fixed_buf_len_gor7a4d(t98);
                gm_b16_8 t100 = gm_f_make_fill_jpvm0kc((void *)NULL, cx, NULL, t99, ((uint8_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k283tqf07ju)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t100;
            }
            void * t101 = gm_l0;
            double t102 = gm_l1;
            uint32_t t103 = gm_l11;
            gm_b16_8 t104 = gm_l12;
            gm_b16_8 t105 = gm_f_fixed_rppim5r(t102, t103, t104);
            gm_b0_1 t106 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t101, t105);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_b16_8 t107 = gm_l12;
                gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
                gm_b0_1 t109 = gm_f_free_rkuh2rm((void *)NULL, cx, NULL, t108, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kr6tj9ir4o1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb7:;
    }
gm_lb6:;
    void * t110 = gm_l0;
    double t111 = gm_l1;
    uint16_t t112 = gm_l2;
    gm_b0_1 t113 = gm_f_fmt_float_1ivmudg((void *)NULL, cx, NULL, t110, t111, t112);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fmt_int_svhqra7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_fmt_int_svhqra7 F;
    void * gm_l0; /* m */
    void * gm_l1; /* out */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    unsigned __int128 gm_l4; /* v */
    gm_ttovhfee8mf28 gm_l5; /* info */
    GM_STACK_CHECK(&F, 262u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tg5lql6itufk7 gm_l6;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_b16_8 t4 = gm_l3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    unsigned __int128 t6 = gm_f_get_int_pg7p4gc(t2, GM_CONV(gm_csguankko4lmhd, t3), t5);
    gm_l4 = t6;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l2;
    gm_tg5lql6itufk7 t9 = gm_f_int_info_ulcevdv(t7, GM_CONV(gm_csguankko4lmhd, t8));
    gm_l6 = t9;
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t10) {
        gm_ttovhfee8mf28 t11 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l6));
        gm_l5 = t11;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
    if (t12) {
        void * t13 = gm_l1;
        unsigned __int128 t14 = gm_l4;
        __int128 t15;
        memset(&t15, 0, sizeof t15); memcpy(&t15, ((uint8_t *)&t14), sizeof t15 < 16 ? sizeof t15 : 16);
        gm_tpl3q6e8s9qo1 t16;
        GM_ST(__int128, ((uint8_t *)&t16 + 0), t15);
        gm_b0_1 t17 = gm_f_write_cnos3th((void *)NULL, cx, NULL, t13, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t18 = gm_l1;
        unsigned __int128 t19 = gm_l4;
        gm_tsn2omssg6cpf t20;
        GM_ST(unsigned __int128, ((uint8_t *)&t20 + 0), t19);
        gm_b0_1 t21 = gm_f_write_1599ben((void *)NULL, cx, NULL, t18, t20);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_pad_ev4lnnu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint32_t a3, uint8_t a4, gm_t9qkh0rsooc8d a5, uint8_t a6, uint8_t a7) {
    struct gm_fr_fmt_pad_ev4lnnu F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* head */
    gm_b16_8 gm_l2; /* body */
    uint32_t gm_l3; /* width */
    uint8_t gm_l4; /* fill */
    gm_t9qkh0rsooc8d gm_l5; /* align */
    uint8_t gm_l6; /* zero */
    uint8_t gm_l7; /* number */
    uint64_t gm_l8; /* len */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint8_t gm_l11; /* c */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint8_t gm_l14; /* c */
    uint64_t gm_l15; /* gap */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* before */
    uint64_t gm_l19; /* after */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    GM_STACK_CHECK(&F, 748u);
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
    gm_l8 = ((uint64_t)0ULL);
    gm_b16_8 t32 = gm_l1;
    gm_l9 = t32;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t33 = gm_l10;
            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t35 = (t33 < t34);
            if (!t35) {
                goto gm_lb1;
            }
            {
                void * t36 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t38 = gm_l10;
                {
                    {
                        uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t36) + (uintptr_t)t38 * 1));
                        gm_l11 = t39;
                        uint8_t t40 = gm_l11;
                        uint8_t t41 = (uint8_t)(t40 & ((uint8_t)192ULL));
                        uint8_t t42 = (!(t41 == ((uint8_t)128ULL)));
                        if (t42) {
                            uint64_t t43 = gm_l8;
                            uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
                            if (o45) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 468, 47);
                            uint64_t t46 = r44;
                            gm_l8 = t46;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 468, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l10;
            uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t48;
        }
    }
gm_lb1:;
    gm_b16_8 t49 = gm_l2;
    gm_l12 = t49;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t50 = gm_l13;
            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t52 = (t50 < t51);
            if (!t52) {
                goto gm_lb6;
            }
            {
                void * t53 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t55 = gm_l13;
                {
                    {
                        uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t53) + (uintptr_t)t55 * 1));
                        gm_l14 = t56;
                        uint8_t t57 = gm_l14;
                        uint8_t t58 = (uint8_t)(t57 & ((uint8_t)192ULL));
                        uint8_t t59 = (!(t58 == ((uint8_t)128ULL)));
                        if (t59) {
                            uint64_t t60 = gm_l8;
                            uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)1ULL), &r61);
                            if (o62) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 469, 47);
                            uint64_t t63 = r61;
                            gm_l8 = t63;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 469, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t64 = gm_l13;
            uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
            gm_l13 = t65;
        }
    }
gm_lb6:;
    uint32_t t66 = gm_l3;
    uint64_t t67 = (uint64_t)t66;
    uint64_t t68 = gm_l8;
    uint8_t t69 = (t67 > t68);
    if (t69) {
        uint32_t t70 = gm_l3;
        uint64_t t71 = (uint64_t)t70;
        uint64_t t72 = gm_l8;
        uint64_t x75 = t71;
        uint64_t r73 = (uint64_t)(x75 - t72); bool o74 = r73 > x75;
        if (o74) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 470, 37);
        uint64_t t76 = r73;
        gm_l15 = t76;
    } else {
        gm_l15 = ((uint64_t)0ULL);
    }
    uint8_t t77 = gm_l6;
    if (t77) {
        void * t78 = gm_l0;
        gm_b16_8 t79 = gm_l1;
        gm_b0_1 t80 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t78, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = ((uint64_t)0ULL);
        uint64_t t81 = gm_l15;
        gm_l16 = t81;
        {
            for (;;) {
                uint64_t t82 = gm_l17;
                uint64_t t83 = gm_l16;
                uint8_t t84 = (t82 < t83);
                if (!t84) {
                    goto gm_lb11;
                }
                {
                    {
                        {
                            void * t85 = gm_l0;
                            gm_b0_1 t86 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t85, ((uint8_t)48ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 473, 9);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t87 = gm_l17;
                uint64_t t88 = (uint64_t)((uint64_t)t87 + (uint64_t)((uint64_t)1ULL));
                gm_l17 = t88;
            }
        }
gm_lb11:;
        void * t89 = gm_l0;
        gm_b16_8 t90 = gm_l2;
        gm_b0_1 t91 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t89, t90);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_l18 = ((uint64_t)0ULL);
    gm_l19 = ((uint64_t)0ULL);
    {
        {
            uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t93 = (uint8_t)(t92 == ((uint8_t)1ULL));
            if (!t93) {
                goto gm_lb17;
            }
            uint64_t t94 = gm_l15;
            gm_l19 = t94;
            goto gm_lb16;
        }
gm_lb17:;
        {
            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)2ULL));
            if (!t96) {
                goto gm_lb18;
            }
            uint64_t t97 = gm_l15;
            gm_l18 = t97;
            goto gm_lb16;
        }
gm_lb18:;
        {
            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)3ULL));
            if (!t99) {
                goto gm_lb19;
            }
            uint64_t t100 = gm_l15;
            if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcfde9lsgge1ld, 483, 22);
            uint64_t t101 = (uint64_t)(t100 / ((uint64_t)2ULL));
            gm_l18 = t101;
            uint64_t t102 = gm_l15;
            uint64_t t103 = gm_l15;
            if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcfde9lsgge1ld, 484, 27);
            uint64_t t104 = (uint64_t)(t103 / ((uint64_t)2ULL));
            uint64_t x107 = t102;
            uint64_t r105 = (uint64_t)(x107 - t104); bool o106 = r105 > x107;
            if (o106) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 484, 21);
            uint64_t t108 = r105;
            gm_l19 = t108;
            goto gm_lb16;
        }
gm_lb19:;
        {
            uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)0ULL));
            if (!t110) {
                goto gm_lb20;
            }
            uint8_t t111 = gm_l7;
            if (t111) {
                uint64_t t112 = gm_l15;
                gm_l18 = t112;
            } else {
                uint64_t t113 = gm_l15;
                gm_l19 = t113;
            }
            goto gm_lb16;
        }
gm_lb20:;
        gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 479, 5);
    }
gm_lb16:;
    gm_l21 = ((uint64_t)0ULL);
    uint64_t t114 = gm_l18;
    gm_l20 = t114;
    {
        for (;;) {
            uint64_t t115 = gm_l21;
            uint64_t t116 = gm_l20;
            uint8_t t117 = (t115 < t116);
            if (!t117) {
                goto gm_lb21;
            }
            {
                {
                    {
                        void * t118 = gm_l0;
                        uint8_t t119 = gm_l4;
                        gm_b0_1 t120 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t118, t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb24;
                    }
gm_lb25:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 490, 5);
                }
gm_lb24:;
            }
gm_lb23:;
            uint64_t t121 = gm_l21;
            uint64_t t122 = (uint64_t)((uint64_t)t121 + (uint64_t)((uint64_t)1ULL));
            gm_l21 = t122;
        }
    }
gm_lb21:;
    void * t123 = gm_l0;
    gm_b16_8 t124 = gm_l1;
    gm_b0_1 t125 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t123, t124);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t126 = gm_l0;
    gm_b16_8 t127 = gm_l2;
    gm_b0_1 t128 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t126, t127);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l23 = ((uint64_t)0ULL);
    uint64_t t129 = gm_l19;
    gm_l22 = t129;
    {
        for (;;) {
            uint64_t t130 = gm_l23;
            uint64_t t131 = gm_l22;
            uint8_t t132 = (t130 < t131);
            if (!t132) {
                goto gm_lb26;
            }
            {
                {
                    {
                        void * t133 = gm_l0;
                        uint8_t t134 = gm_l4;
                        gm_b0_1 t135 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t133, t134);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb29;
                    }
gm_lb30:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 493, 5);
                }
gm_lb29:;
            }
gm_lb28:;
            uint64_t t136 = gm_l23;
            uint64_t t137 = (uint64_t)((uint64_t)t136 + (uint64_t)((uint64_t)1ULL));
            gm_l23 = t137;
        }
    }
gm_lb26:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) double gm_f_fmt_pow2_1p38akk(int32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_quote_f7sotri(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fmt_quote_f7sotri F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* bytes */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* c */
    uint64_t gm_l4; /* n */
    GM_STACK_CHECK(&F, 637u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l5;
    uint64_t gm_l6;
    void * t15 = gm_l0;
    gm_b0_1 t16 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t15, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l2;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t22 = gm_l2;
                uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t22 * 1));
                gm_l3 = t23;
                uint64_t t24 = gm_l2;
                uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
                if (o26) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 130, 9);
                uint64_t t27 = r25;
                gm_l2 = t27;
                uint8_t t28 = gm_l3;
                uint8_t t29 = ((t28 == ((uint8_t)34ULL)));
                if (t29) {
                    void * t30 = gm_l0;
                    gm_b16_8 t31;
                    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_smee1janbl2t9));
                    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(2));
                    gm_b0_1 t32 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t30, t31);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    uint8_t t33 = gm_l3;
                    uint8_t t34 = ((t33 == ((uint8_t)92ULL)));
                    if (t34) {
                        void * t35 = gm_l0;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_s3p8gug7bvl1p));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(2));
                        gm_b0_1 t37 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t35, t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        uint8_t t38 = gm_l3;
                        uint8_t t39 = ((t38 == ((uint8_t)10ULL)));
                        if (t39) {
                            void * t40 = gm_l0;
                            gm_b16_8 t41;
                            GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s6gt8b7hsisgu));
                            GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(2));
                            gm_b0_1 t42 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t40, t41);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            uint8_t t43 = gm_l3;
                            uint8_t t44 = ((t43 == ((uint8_t)13ULL)));
                            if (t44) {
                                void * t45 = gm_l0;
                                gm_b16_8 t46;
                                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s9cb6j5ok7bdk));
                                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(2));
                                gm_b0_1 t47 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t45, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                uint8_t t48 = gm_l3;
                                uint8_t t49 = ((t48 == ((uint8_t)9ULL)));
                                if (t49) {
                                    void * t50 = gm_l0;
                                    gm_b16_8 t51;
                                    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s22g482qk7a40));
                                    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(2));
                                    gm_b0_1 t52 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t50, t51);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                } else {
                                    uint8_t t53 = gm_l3;
                                    uint8_t t54 = ((t53 == ((uint8_t)0ULL)));
                                    if (t54) {
                                        void * t55 = gm_l0;
                                        gm_b16_8 t56;
                                        GM_ST(void *, (uint8_t *)&t56, (void *)(gm_s2v5amvfkfoll));
                                        GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(2));
                                        gm_b0_1 t57 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t55, t56);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    } else {
                                        {
                                            {
                                                uint8_t t58 = gm_l3;
                                                uint8_t t59 = (t58 >= ((uint8_t)32ULL));
                                                if (!t59) {
                                                    goto gm_lb5;
                                                }
                                                uint8_t t60 = gm_l3;
                                                uint8_t t61 = (t60 <= ((uint8_t)126ULL));
                                                if (!t61) {
                                                    goto gm_lb5;
                                                }
                                                void * t62 = gm_l0;
                                                uint8_t t63 = gm_l3;
                                                gm_b0_1 t64 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t62, t63);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb4;
                                            }
gm_lb5:;
                                            {
                                                {
                                                    uint8_t t65 = gm_l3;
                                                    uint8_t t66 = (t65 >= ((uint8_t)194ULL));
                                                    if (!t66) {
                                                        goto gm_lb7;
                                                    }
                                                    uint8_t t67 = gm_l3;
                                                    uint8_t t68 = (t67 <= ((uint8_t)223ULL));
                                                    if (!t68) {
                                                        goto gm_lb7;
                                                    }
                                                    gm_l4 = ((uint64_t)2ULL);
                                                    goto gm_lb6;
                                                }
gm_lb7:;
                                                {
                                                    {
                                                        uint8_t t69 = gm_l3;
                                                        uint8_t t70 = (t69 >= ((uint8_t)224ULL));
                                                        if (!t70) {
                                                            goto gm_lb9;
                                                        }
                                                        uint8_t t71 = gm_l3;
                                                        uint8_t t72 = (t71 <= ((uint8_t)239ULL));
                                                        if (!t72) {
                                                            goto gm_lb9;
                                                        }
                                                        gm_l5 = ((uint64_t)3ULL);
                                                        goto gm_lb8;
                                                    }
gm_lb9:;
                                                    {
                                                        {
                                                            uint8_t t73 = gm_l3;
                                                            uint8_t t74 = (t73 >= ((uint8_t)240ULL));
                                                            if (!t74) {
                                                                goto gm_lb11;
                                                            }
                                                            uint8_t t75 = gm_l3;
                                                            uint8_t t76 = (t75 <= ((uint8_t)244ULL));
                                                            if (!t76) {
                                                                goto gm_lb11;
                                                            }
                                                            gm_l6 = ((uint64_t)4ULL);
                                                            goto gm_lb10;
                                                        }
gm_lb11:;
                                                        gm_l6 = ((uint64_t)0ULL);
                                                    }
gm_lb10:;
                                                    uint64_t t77 = gm_l6;
                                                    gm_l5 = t77;
                                                }
gm_lb8:;
                                                uint64_t t78 = gm_l5;
                                                gm_l4 = t78;
                                            }
gm_lb6:;
                                            {
                                                {
                                                    uint64_t t79 = gm_l4;
                                                    uint8_t t80 = (t79 > ((uint64_t)0ULL));
                                                    if (!t80) {
                                                        goto gm_lb13;
                                                    }
                                                    uint64_t t81 = gm_l2;
                                                    uint64_t x84 = t81;
                                                    uint64_t r82 = (uint64_t)(x84 - ((uint64_t)1ULL)); bool o83 = r82 > x84;
                                                    if (o83) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 147, 26);
                                                    uint64_t t85 = r82;
                                                    uint64_t t86 = gm_l4;
                                                    uint64_t r87; bool o88 = __builtin_add_overflow(t85, t86, &r87);
                                                    if (o88) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 147, 26);
                                                    uint64_t t89 = r87;
                                                    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint8_t t91 = (t89 <= t90);
                                                    if (!t91) {
                                                        goto gm_lb13;
                                                    }
                                                    void * t92 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t94 = gm_l2;
                                                    uint64_t x97 = t94;
                                                    uint64_t r95 = (uint64_t)(x97 - ((uint64_t)1ULL)); bool o96 = r95 > x97;
                                                    if (o96) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 147, 74);
                                                    uint64_t t98 = r95;
                                                    uint64_t t99 = gm_l2;
                                                    uint64_t x102 = t99;
                                                    uint64_t r100 = (uint64_t)(x102 - ((uint64_t)1ULL)); bool o101 = r100 > x102;
                                                    if (o101) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 147, 81);
                                                    uint64_t t103 = r100;
                                                    uint64_t t104 = gm_l4;
                                                    uint64_t r105; bool o106 = __builtin_add_overflow(t103, t104, &r105);
                                                    if (o106) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 147, 81);
                                                    uint64_t t107 = r105;
                                                    uint64_t t108 = (uintptr_t)t98;
                                                    uint64_t t109 = (uintptr_t)t107;
                                                    if (t108 > t109 || t109 > (uintptr_t)t93) gm_trap_slice(t108, t109, t93, gm_srcfde9lsgge1ld, 147, 68);
                                                    uint64_t t110 = ((uintptr_t)t107) - (uintptr_t)t98;
                                                    gm_b16_8 t111;
                                                    GM_ST(void *, (uint8_t *)&t111, (void *)(((uint8_t *)t92 + (uintptr_t)t98 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(t110));
                                                    uint8_t t112 = gm_f_fmt_valid_utf8_9mug7al(t111);
                                                    if (!t112) {
                                                        goto gm_lb13;
                                                    }
                                                    void * t113 = gm_l0;
                                                    void * t114 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t116 = gm_l2;
                                                    uint64_t x119 = t116;
                                                    uint64_t r117 = (uint64_t)(x119 - ((uint64_t)1ULL)); bool o118 = r117 > x119;
                                                    if (o118) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 148, 34);
                                                    uint64_t t120 = r117;
                                                    uint64_t t121 = gm_l2;
                                                    uint64_t x124 = t121;
                                                    uint64_t r122 = (uint64_t)(x124 - ((uint64_t)1ULL)); bool o123 = r122 > x124;
                                                    if (o123) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 148, 41);
                                                    uint64_t t125 = r122;
                                                    uint64_t t126 = gm_l4;
                                                    uint64_t r127; bool o128 = __builtin_add_overflow(t125, t126, &r127);
                                                    if (o128) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 148, 41);
                                                    uint64_t t129 = r127;
                                                    uint64_t t130 = (uintptr_t)t120;
                                                    uint64_t t131 = (uintptr_t)t129;
                                                    if (t130 > t131 || t131 > (uintptr_t)t115) gm_trap_slice(t130, t131, t115, gm_srcfde9lsgge1ld, 148, 28);
                                                    uint64_t t132 = ((uintptr_t)t129) - (uintptr_t)t120;
                                                    gm_b16_8 t133;
                                                    GM_ST(void *, (uint8_t *)&t133, (void *)(((uint8_t *)t114 + (uintptr_t)t120 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(t132));
                                                    gm_b0_1 t134 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t113, t133);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint64_t t135 = gm_l2;
                                                    uint64_t t136 = gm_l4;
                                                    uint64_t x139 = t136;
                                                    uint64_t r137 = (uint64_t)(x139 - ((uint64_t)1ULL)); bool o138 = r137 > x139;
                                                    if (o138) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 149, 22);
                                                    uint64_t t140 = r137;
                                                    uint64_t r141; bool o142 = __builtin_add_overflow(t135, t140, &r141);
                                                    if (o142) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 149, 17);
                                                    uint64_t t143 = r141;
                                                    gm_l2 = t143;
                                                    goto gm_lb12;
                                                }
gm_lb13:;
                                                void * t144 = gm_l0;
                                                uint8_t t145 = gm_l3;
                                                gm_t9qkh0rsooc8d t146;
                                                GM_ST(uint8_t, ((uint8_t *)&t146 + 0), t145);
                                                gm_b0_1 t147 = gm_f_write_fsqql49((void *)NULL, cx, NULL, t144, t146);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
gm_lb12:;
                                        }
gm_lb4:;
                                    }
                                }
                            }
                        }
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t148 = gm_l0;
    gm_b0_1 t149 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t148, ((uint8_t)34ULL));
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
inline __attribute__((aligned(4))) void gm_f_fmt_seq_c3i8abi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, gm_b16_8 a4, uint64_t a5) {
    struct gm_fr_fmt_seq_c3i8abi F;
    void * gm_l0; /* m */
    void * gm_l1; /* out */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    uint64_t gm_l3; /* esz */
    gm_b16_8 gm_l4; /* data */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    GM_STACK_CHECK(&F, 347u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tl572d7579hns gm_l9;
    void * t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t7, ((uint8_t)91ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t9 = gm_l5;
    gm_l6 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l7;
            uint64_t t11 = gm_l6;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t13 = gm_l7;
                        gm_l8 = t13;
                        uint64_t t14 = gm_l8;
                        uint8_t t15 = (t14 > ((uint64_t)0ULL));
                        if (t15) {
                            void * t16 = gm_l1;
                            gm_b16_8 t17;
                            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(2));
                            gm_b0_1 t18 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t16, t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t19 = gm_l0;
                        void * t20 = gm_l1;
                        gm_t88rcucg1b7uk t21 = gm_l2;
                        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t24 = gm_l8;
                        uint64_t t25 = gm_l3;
                        uint64_t r26; bool o27 = __builtin_mul_overflow(t24, t25, &r26);
                        if (o27) gm_trap("integer overflow in `*`", gm_srcfde9lsgge1ld, 119, 45);
                        uint64_t t28 = r26;
                        uint64_t t29 = gm_l8;
                        uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                        if (o31) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 119, 55);
                        uint64_t t32 = r30;
                        uint64_t t33 = gm_l3;
                        uint64_t r34; bool o35 = __builtin_mul_overflow(t32, t33, &r34);
                        if (o35) gm_trap("integer overflow in `*`", gm_srcfde9lsgge1ld, 119, 54);
                        uint64_t t36 = r34;
                        uint64_t t37 = (uintptr_t)t28;
                        uint64_t t38 = (uintptr_t)t36;
                        if (t37 > t38 || t38 > (uintptr_t)t23) gm_trap_slice(t37, t38, t23, gm_srcfde9lsgge1ld, 119, 40);
                        uint64_t t39 = ((uintptr_t)t36) - (uintptr_t)t28;
                        gm_b16_8 t40;
                        GM_ST(void *, (uint8_t *)&t40, (void *)(((uint8_t *)t22 + (uintptr_t)t28 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(t39));
                        gm_f_format_value_vmle7qr((void *)&gm_l9, (void *)NULL, cx, NULL, t19, t20, t21, t40, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                        if (t41) {
                        } else {
                            gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t42);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 117, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l7;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t44;
        }
    }
gm_lb1:;
    void * t45 = gm_l1;
    gm_b0_1 t46 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t45, ((uint8_t)93ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) gm_t43v1gep754th gm_f_fmt_shortest16_cln2heq(void *env, gm_node *cx, gm_node *inst, double a0, gm_b16_8 a1) {
    struct gm_fr_fmt_shortest16_cln2heq F;
    double gm_l0; /* x */
    gm_b16_8 gm_l1; /* dig */
    uint64_t gm_l2; /* h */
    int32_t gm_l3; /* be */
    uint8_t gm_l4; /* low */
    int32_t gm_l5; /* q */
    double gm_l6; /* c */
    uint32_t gm_l7; /* cu */
    double gm_l8; /* ulp */
    double gm_l9; /* hi */
    double gm_l10; /* lo */
    uint8_t gm_l11; /* incl */
    gm_t7mlrlibdq1ja gm_l12; /* buf */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint8_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* digits */
    gm_b16_8 gm_l17; /* text */
    gm_t43v1gep754th gm_l18; /* sp */
    int64_t gm_l19; /* d */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* k */
    int32_t gm_l23; /* e10 */
    gm_t7vno1ieejig6 gm_l24; /* <tmp> */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    int64_t gm_l27; /* delta */
    int64_t gm_l28; /* cand */
    gm_b16_8 gm_l29; /* s */
    gm_ttiiv5vhiuvvr gm_l30; /* _ */
    double gm_l31; /* v */
    uint8_t gm_l32; /* ok */
    gm_b16_8 gm_l33; /* nb */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint64_t gm_l36; /* k */
    GM_STACK_CHECK(&F, 1843u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tspt3vn9ljcnd gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    {
        double t34 = gm_l0;
        uint64_t t35;
        memset(&t35, 0, sizeof t35); memcpy(&t35, ((uint8_t *)&t34), sizeof t35 < 8 ? sizeof t35 : 8);
        gm_l2 = t35;
        uint64_t t36 = gm_l2;
        unsigned __int128 n37 = (unsigned __int128)((uint64_t)52ULL);
        if (n37 >= 64) gm_trap_shift((uint64_t)n37, "u64", gm_srcfde9lsgge1ld, 251, 13);
        uint64_t t38 = (uint64_t)(t36 >> (int)n37);
        uint64_t t39 = (uint64_t)(t38 & ((uint64_t)2047ULL));
        int32_t t40 = (int32_t)t39;
        int32_t r41; bool o42 = __builtin_sub_overflow(t40, ((int32_t)1023LL), &r41);
        if (o42) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 251, 11);
        int32_t t43 = r41;
        gm_l3 = t43;
        int32_t t44 = gm_l3;
        uint8_t t45 = (t44 < ((int32_t)-14LL));
        gm_l4 = t45;
        uint8_t t46 = gm_l4;
        if (t46) {
            gm_l5 = ((int32_t)-24LL);
        } else {
            int32_t t47 = gm_l3;
            int32_t r48; bool o49 = __builtin_sub_overflow(t47, ((int32_t)10LL), &r48);
            if (o49) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 253, 33);
            int32_t t50 = r48;
            gm_l5 = t50;
        }
        double t51 = gm_l0;
        int32_t t52 = gm_l5;
        double t53 = gm_f_fmt_pow2_1p38akk(t52);
        double t54 = (t51 / t53);
        gm_l6 = t54;
        double t55 = gm_l6;
        double t56 = (double)t55;
        double t57 = GM_TRUNC(t56);
        if (!(__builtin_isfinite(t57) && t57 >= 0e0 && t57 < 4.294967296e9)) gm_trap("float to integer conversion out of range", gm_srcfde9lsgge1ld, 255, 11);
        uint32_t t58 = (uint32_t)t57;
        gm_l7 = t58;
        int32_t t59 = gm_l5;
        double t60 = gm_f_fmt_pow2_1p38akk(t59);
        gm_l8 = t60;
        double t61 = gm_l0;
        double t62 = gm_l8;
        double t63 = (t62 / ((double)2e0));
        double t64 = (t61 + t63);
        gm_l9 = t64;
        {
            {
                uint32_t t65 = gm_l7;
                uint8_t t66 = ((t65 == ((uint32_t)1024ULL)));
                if (!t66) {
                    goto gm_lb2;
                }
                int32_t t67 = gm_l5;
                uint8_t t68 = (t67 > ((int32_t)-24LL));
                if (!t68) {
                    goto gm_lb2;
                }
                double t69 = gm_l0;
                double t70 = gm_l8;
                double t71 = (t70 / ((double)4e0));
                double t72 = (t69 - t71);
                gm_l10 = t72;
                goto gm_lb1;
            }
gm_lb2:;
            double t73 = gm_l0;
            double t74 = gm_l8;
            double t75 = (t74 / ((double)2e0));
            double t76 = (t73 - t75);
            gm_l10 = t76;
        }
gm_lb1:;
        uint32_t t77 = gm_l7;
        uint32_t t78 = (uint32_t)(t77 & ((uint32_t)1ULL));
        uint8_t t79 = ((t78 == ((uint32_t)0ULL)));
        gm_l11 = t79;
        gm_t7mlrlibdq1ja t80;
        for (size_t i81 = 0; i81 < 32; i81++) GM_ST(uint8_t, (uint8_t *)&t80 + i81 * 1, ((uint8_t)0ULL));
        gm_l12 = t80;
        gm_l14 = ((uint64_t)1ULL);
        gm_l13 = ((uint64_t)17ULL);
        uint64_t t82 = gm_l14;
        uint64_t t83 = gm_l13;
        uint8_t t84 = (t82 <= t83);
        gm_l15 = t84;
    }
    {
        {
            for (;;) {
                uint8_t t85 = gm_l15;
                if (!t85) {
                    goto gm_lb3;
                }
                {
                    {
                        {
                            uint64_t t86 = gm_l14;
                            gm_l16 = t86;
                            double t87 = gm_l0;
                            uint64_t t88 = gm_l16;
                            uint64_t x91 = t88;
                            uint64_t r89 = (uint64_t)(x91 - ((uint64_t)1ULL)); bool o90 = r89 > x91;
                            if (o90) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 262, 32);
                            uint64_t t92 = r89;
                            if (!((uint64_t)(t92) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 262, 31);
                            uint32_t t93 = (uint32_t)t92;
                            void * t94 = (void *)((uint8_t *)&gm_l12);
                            uint64_t t95 = ((uintptr_t)((uint64_t)32ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t96;
                            GM_ST(void *, (uint8_t *)&t96, (void *)(((uint8_t *)t94 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(t95));
                            gm_b16_8 t97 = gm_f_sci_oikoiqs(t87, t93, t96);
                            gm_l17 = t97;
                            gm_b16_8 t98 = gm_l17;
                            gm_b16_8 t99 = gm_l1;
                            gm_t43v1gep754th t100 = gm_f_fmt_split_exp_0kapfov(t98, t99);
                            gm_l18 = t100;
                            gm_l19 = ((int64_t)0LL);
                            gm_l21 = ((uint64_t)0ULL);
                            uint64_t t101 = GM_LD(uint64_t, ((uint8_t *)&gm_l18));
                            gm_l20 = t101;
                            {
                                {
                                    uint64_t t102 = gm_l21;
                                    uint64_t t103 = gm_l20;
                                    uint8_t t104 = (t102 < t103);
                                    if (!t104) {
                                        goto gm_lb23;
                                    }
                                    uint64_t t105 = (uint64_t)((uint64_t)t103 - (uint64_t)((uint64_t)1ULL));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint8_t t107 = (t105 < t106);
                                    if (!t107) {
                                        goto gm_lb23;
                                    }
                                    for (;;) {
                                        uint64_t t108 = gm_l21;
                                        uint64_t t109 = gm_l20;
                                        uint8_t t110 = (t108 < t109);
                                        if (!t110) {
                                            goto gm_lb8;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t111 = gm_l21;
                                                    gm_l22 = t111;
                                                    int64_t t112 = gm_l19;
                                                    int64_t r113; bool o114 = __builtin_mul_overflow(t112, ((int64_t)10LL), &r113);
                                                    if (o114) gm_trap("integer overflow in `*`", gm_srcfde9lsgge1ld, 265, 32);
                                                    int64_t t115 = r113;
                                                    void * t116 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t118 = gm_l22;
                                                    uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)t116) + (uintptr_t)t118 * 1));
                                                    uint8_t x122 = t119;
                                                    uint8_t r120 = (uint8_t)(x122 - ((uint8_t)48ULL)); bool o121 = r120 > x122;
                                                    if (o121) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 265, 45);
                                                    uint8_t t123 = r120;
                                                    int64_t t124 = (int64_t)t123;
                                                    int64_t r125; bool o126 = __builtin_add_overflow(t115, t124, &r125);
                                                    if (o126) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 265, 32);
                                                    int64_t t127 = r125;
                                                    gm_l19 = t127;
                                                    goto gm_lb25;
                                                }
gm_lb26:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 265, 9);
                                            }
gm_lb25:;
                                        }
gm_lb24:;
                                        uint64_t t128 = gm_l21;
                                        uint64_t t129 = (uint64_t)((uint64_t)t128 + (uint64_t)((uint64_t)1ULL));
                                        gm_l21 = t129;
                                    }
                                }
gm_lb23:;
                                for (;;) {
                                    uint64_t t130 = gm_l21;
                                    uint64_t t131 = gm_l20;
                                    uint8_t t132 = (t130 < t131);
                                    if (!t132) {
                                        goto gm_lb8;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t133 = gm_l21;
                                                gm_l22 = t133;
                                                int64_t t134 = gm_l19;
                                                int64_t r135; bool o136 = __builtin_mul_overflow(t134, ((int64_t)10LL), &r135);
                                                if (o136) gm_trap("integer overflow in `*`", gm_srcfde9lsgge1ld, 265, 32);
                                                int64_t t137 = r135;
                                                void * t138 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                uint64_t t140 = gm_l22;
                                                if ((uintptr_t)t140 >= (uintptr_t)(t139)) gm_trap_index((uintptr_t)t140, t139, gm_srcfde9lsgge1ld, 265, 45);
                                                uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)t138) + (uintptr_t)t140 * 1));
                                                uint8_t x144 = t141;
                                                uint8_t r142 = (uint8_t)(x144 - ((uint8_t)48ULL)); bool o143 = r142 > x144;
                                                if (o143) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 265, 45);
                                                uint8_t t145 = r142;
                                                int64_t t146 = (int64_t)t145;
                                                int64_t r147; bool o148 = __builtin_add_overflow(t137, t146, &r147);
                                                if (o148) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 265, 32);
                                                int64_t t149 = r147;
                                                gm_l19 = t149;
                                                goto gm_lb11;
                                            }
gm_lb12:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 265, 9);
                                        }
gm_lb11:;
                                    }
gm_lb10:;
                                    uint64_t t150 = gm_l21;
                                    uint64_t t151 = (uint64_t)((uint64_t)t150 + (uint64_t)((uint64_t)1ULL));
                                    gm_l21 = t151;
                                }
                            }
gm_lb8:;
                            int32_t t152 = GM_LD(int32_t, (((uint8_t *)&gm_l18) + 8));
                            uint64_t t153 = gm_l16;
                            uint64_t x156 = t153;
                            uint64_t r154 = (uint64_t)(x156 - ((uint64_t)1ULL)); bool o155 = r154 > x156;
                            if (o155) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 266, 26);
                            uint64_t t157 = r154;
                            if (!((uint64_t)(t157) <= 2147483647ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 266, 25);
                            int32_t t158 = (int32_t)t157;
                            int32_t r159; bool o160 = __builtin_sub_overflow(t152, t158, &r159);
                            if (o160) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 266, 16);
                            int32_t t161 = r159;
                            gm_l23 = t161;
                            gm_t7vno1ieejig6 t162;
                            GM_ST(int64_t, ((uint8_t *)&t162 + 0), ((int64_t)0LL));
                            GM_ST(int64_t, ((uint8_t *)&t162 + 8), ((int64_t)-1LL));
                            GM_ST(int64_t, ((uint8_t *)&t162 + 16), ((int64_t)1LL));
                            gm_l24 = t162;
                            void * t163 = (void *)((uint8_t *)&gm_l24);
                            uint64_t t164 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t165;
                            GM_ST(void *, (uint8_t *)&t165, (void *)(((uint8_t *)t163 + (uintptr_t)((uint64_t)0ULL) * 8)));
                            GM_ST(uintptr_t, (uint8_t *)&t165 + 8, (uintptr_t)(t164));
                            gm_l25 = t165;
                            gm_l26 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t166 = gm_l26;
                                    uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                    uint8_t t168 = (t166 < t167);
                                    if (!t168) {
                                        goto gm_lb13;
                                    }
                                    {
                                        void * t169 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                        uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                        uint64_t t171 = gm_l26;
                                        {
                                            {
                                                int64_t t172 = GM_LD(int64_t, (((uint8_t *)t169) + (uintptr_t)t171 * 8));
                                                gm_l27 = t172;
                                                int64_t t173 = gm_l19;
                                                int64_t t174 = gm_l27;
                                                int64_t r175; bool o176 = __builtin_add_overflow(t173, t174, &r175);
                                                if (o176) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 270, 21);
                                                int64_t t177 = r175;
                                                gm_l28 = t177;
                                                int64_t t178 = gm_l28;
                                                uint8_t t179 = (t178 <= ((int64_t)0LL));
                                                if (t179) {
                                                    goto gm_lb15;
                                                }
                                                int64_t t180 = gm_l28;
                                                int32_t t181 = gm_l23;
                                                gm_tnur0m5k1ttis t182;
                                                GM_ST(uint32_t, (uint8_t *)&t182 + 12, 0);
                                                GM_ST(int64_t, ((uint8_t *)&t182 + 0), t180);
                                                GM_ST(int32_t, ((uint8_t *)&t182 + 8), t181);
                                                gm_b16_8 t183 = gm_f_format_13oum9l((void *)NULL, cx, NULL, t182);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l29 = t183;
                                                {
                                                    gm_b16_8 t184 = gm_l29;
                                                    gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&t184));
                                                    gm_f_parse_float_17hgksa((void *)&gm_l37, t185);
                                                }
                                                uint8_t t186 = (uint8_t)!((((uint8_t *)&gm_l37))[0] != 0);
                                                if (t186) {
                                                    double t187 = GM_LD(double, (((uint8_t *)&gm_l37) + 8));
                                                    gm_l31 = t187;
                                                } else {
                                                    gm_ttiiv5vhiuvvr t188 = GM_LD(gm_ttiiv5vhiuvvr, (((uint8_t *)&gm_l37) + 8));
                                                    gm_l30 = t188;
                                                    double t189 = gm_l0;
                                                    gm_l31 = t189;
                                                }
                                                {
                                                    gm_b16_8 t190 = gm_l29;
                                                    gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                                                    gm_b0_1 t192 = gm_f_free_rkuh2rm((void *)NULL, cx, NULL, t191, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kdtfsvat7kf)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint8_t t193 = gm_l11;
                                                if (t193) {
                                                    double t194 = gm_l31;
                                                    double t195 = gm_l10;
                                                    uint8_t t196 = (t194 >= t195);
                                                    if (t196) {
                                                        double t197 = gm_l31;
                                                        double t198 = gm_l9;
                                                        uint8_t t199 = (t197 <= t198);
                                                        gm_l38 = t199;
                                                    } else {
                                                        gm_l38 = ((uint8_t)0);
                                                    }
                                                    uint8_t t200 = gm_l38;
                                                    gm_l32 = t200;
                                                } else {
                                                    double t201 = gm_l31;
                                                    double t202 = gm_l10;
                                                    uint8_t t203 = (t201 > t202);
                                                    if (t203) {
                                                        double t204 = gm_l31;
                                                        double t205 = gm_l9;
                                                        uint8_t t206 = (t204 < t205);
                                                        gm_l39 = t206;
                                                    } else {
                                                        gm_l39 = ((uint8_t)0);
                                                    }
                                                    uint8_t t207 = gm_l39;
                                                    gm_l32 = t207;
                                                }
                                                uint8_t t208 = gm_l32;
                                                if (t208) {
                                                    int64_t t209 = gm_l28;
                                                    void * t210 = (void *)((uint8_t *)&gm_l12);
                                                    uint64_t t211 = ((uintptr_t)((uint64_t)32ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                    gm_b16_8 t212;
                                                    GM_ST(void *, (uint8_t *)&t212, (void *)(((uint8_t *)t210 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(t211));
                                                    gm_b16_8 t213 = gm_f_dec_395otau(t209, t212);
                                                    gm_l33 = t213;
                                                    gm_l35 = ((uint64_t)0ULL);
                                                    uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                    gm_l34 = t214;
                                                    {
                                                        {
                                                            uint64_t t215 = gm_l35;
                                                            uint64_t t216 = gm_l34;
                                                            uint8_t t217 = (t215 < t216);
                                                            if (!t217) {
                                                                goto gm_lb28;
                                                            }
                                                            uint64_t t218 = (uint64_t)((uint64_t)t216 - (uint64_t)((uint64_t)1ULL));
                                                            uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                            uint8_t t220 = (t218 < t219);
                                                            if (!t220) {
                                                                goto gm_lb28;
                                                            }
                                                            for (;;) {
                                                                uint64_t t221 = gm_l35;
                                                                uint64_t t222 = gm_l34;
                                                                uint8_t t223 = (t221 < t222);
                                                                if (!t223) {
                                                                    goto gm_lb18;
                                                                }
                                                                {
                                                                    {
                                                                        {
                                                                            uint64_t t224 = gm_l35;
                                                                            gm_l36 = t224;
                                                                            void * t225 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                                            uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                                            uint64_t t227 = gm_l36;
                                                                            void * t228 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                                            uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                            uint64_t t230 = gm_l36;
                                                                            uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)t228) + (uintptr_t)t230 * 1));
                                                                            GM_ST(uint8_t, (((uint8_t *)t225) + (uintptr_t)t227 * 1), t231);
                                                                            goto gm_lb30;
                                                                        }
gm_lb31:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 278, 17);
                                                                    }
gm_lb30:;
                                                                }
gm_lb29:;
                                                                uint64_t t232 = gm_l35;
                                                                uint64_t t233 = (uint64_t)((uint64_t)t232 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l35 = t233;
                                                            }
                                                        }
gm_lb28:;
                                                        for (;;) {
                                                            uint64_t t234 = gm_l35;
                                                            uint64_t t235 = gm_l34;
                                                            uint8_t t236 = (t234 < t235);
                                                            if (!t236) {
                                                                goto gm_lb18;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint64_t t237 = gm_l35;
                                                                        gm_l36 = t237;
                                                                        void * t238 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                                        uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                                        uint64_t t240 = gm_l36;
                                                                        if ((uintptr_t)t240 >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)t240, t239, gm_srcfde9lsgge1ld, 278, 38);
                                                                        void * t241 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                                        uint64_t t242 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                        uint64_t t243 = gm_l36;
                                                                        uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)t241) + (uintptr_t)t243 * 1));
                                                                        GM_ST(uint8_t, (((uint8_t *)t238) + (uintptr_t)t240 * 1), t244);
                                                                        goto gm_lb21;
                                                                    }
gm_lb22:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 278, 17);
                                                                }
gm_lb21:;
                                                            }
gm_lb20:;
                                                            uint64_t t245 = gm_l35;
                                                            uint64_t t246 = (uint64_t)((uint64_t)t245 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l35 = t246;
                                                        }
                                                    }
gm_lb18:;
                                                    uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                    int32_t t248 = gm_l23;
                                                    uint64_t t249 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                    if (!((uint64_t)(t249) <= 2147483647ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 279, 47);
                                                    int32_t t250 = (int32_t)t249;
                                                    int32_t r251; bool o252 = __builtin_add_overflow(t248, t250, &r251);
                                                    if (o252) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 279, 41);
                                                    int32_t t253 = r251;
                                                    int32_t r254; bool o255 = __builtin_sub_overflow(t253, ((int32_t)1LL), &r254);
                                                    if (o255) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 279, 41);
                                                    int32_t t256 = r254;
                                                    gm_t43v1gep754th t257;
                                                    GM_ST(uint32_t, (uint8_t *)&t257 + 12, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&t257 + 0), t247);
                                                    GM_ST(int32_t, ((uint8_t *)&t257 + 8), t256);
                                                    F.ret = t257;
                                                    goto gm_fret;
                                                }
                                                goto gm_lb16;
                                            }
gm_lb17:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 269, 9);
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    uint64_t t258 = gm_l26;
                                    uint64_t t259 = (uint64_t)((uint64_t)t258 + (uint64_t)((uint64_t)1ULL));
                                    gm_l26 = t259;
                                }
                            }
gm_lb13:;
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 261, 5);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t260 = gm_l14;
                uint64_t t261 = gm_l13;
                uint8_t t262 = ((t260 == t261));
                if (t262) {
                    gm_l15 = ((uint8_t)0);
                } else {
                    uint64_t t263 = gm_l14;
                    uint64_t t264 = (uint64_t)((uint64_t)t263 + (uint64_t)((uint64_t)1ULL));
                    gm_l14 = t264;
                }
            }
        }
gm_lb3:;
    }
    {
        gm_t43v1gep754th t265;
        GM_ST(uint32_t, (uint8_t *)&t265 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t265 + 0), ((uint64_t)0ULL));
        GM_ST(int32_t, ((uint8_t *)&t265 + 8), ((int32_t)0LL));
        F.ret = t265;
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
inline __attribute__((aligned(4))) gm_t43v1gep754th gm_f_fmt_shortest_2l54as9(void *env, gm_node *cx, gm_node *inst, double a0, uint16_t a1, gm_b16_8 a2) {
    struct gm_fr_fmt_shortest_2l54as9 F;
    double gm_l0; /* x */
    uint16_t gm_l1; /* bits */
    gm_b16_8 gm_l2; /* dig */
    gm_b16_8 gm_l3; /* text */
    gm_t43v1gep754th gm_l4; /* r */
    GM_STACK_CHECK(&F, 312u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint16_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint16_t)16ULL)));
    if (t3) {
        double t4 = gm_l0;
        gm_b16_8 t5 = gm_l2;
        gm_t43v1gep754th t6 = gm_f_fmt_shortest16_cln2heq((void *)NULL, cx, NULL, t4, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t6;
        goto gm_fret;
    }
    uint16_t t7 = gm_l1;
    uint8_t t8 = ((t7 == ((uint16_t)32ULL)));
    if (t8) {
        double t9 = gm_l0;
        float t10 = (float)((double)t9);
        gm_tdqbns26udv5e t11;
        GM_ST(float, ((uint8_t *)&t11 + 0), t10);
        gm_b16_8 t12 = gm_f_format_odb8fco((void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t12;
    } else {
        double t13 = gm_l0;
        gm_tidu2er0d7h95 t14;
        GM_ST(double, ((uint8_t *)&t14 + 0), t13);
        gm_b16_8 t15 = gm_f_format_eucvbnh((void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t15;
    }
    gm_b16_8 t16 = gm_l3;
    gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
    gm_b16_8 t18 = gm_l2;
    gm_t43v1gep754th t19 = gm_f_fmt_split_exp_0kapfov(t17, t18);
    gm_l4 = t19;
    gm_b16_8 t20 = gm_l3;
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
    gm_b0_1 t22 = gm_f_free_rkuh2rm((void *)NULL, cx, NULL, t21, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ksnt7req9vi)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t43v1gep754th t23 = gm_l4;
    F.ret = t23;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_fmt_spec_seq_nvfskd1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, uint64_t a4, void * a5) {
    struct gm_fr_fmt_spec_seq_nvfskd1 F;
    void * gm_l0; /* m */
    void * gm_l1; /* out */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    gm_b16_8 gm_l3; /* data */
    uint64_t gm_l4; /* n */
    void * gm_l5; /* spec */
    uint64_t gm_l6; /* esz */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    GM_STACK_CHECK(&F, 391u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tl572d7579hns gm_l10;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l2;
    uint64_t t9 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t10 = gm_f_us_cuv01fp(t9);
    gm_l6 = t10;
    void * t11 = gm_l1;
    gm_b0_1 t12 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t11, ((uint8_t)91ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = ((uint64_t)0ULL);
    uint64_t t13 = gm_l4;
    gm_l7 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l8;
            uint64_t t15 = gm_l7;
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t17 = gm_l8;
                        gm_l9 = t17;
                        uint64_t t18 = gm_l9;
                        uint8_t t19 = (t18 > ((uint64_t)0ULL));
                        if (t19) {
                            void * t20 = gm_l1;
                            gm_b16_8 t21;
                            GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(2));
                            gm_b0_1 t22 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t20, t21);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t23 = gm_l0;
                        void * t24 = gm_l1;
                        gm_t88rcucg1b7uk t25 = gm_l2;
                        void * t26 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t28 = gm_l9;
                        uint64_t t29 = gm_l6;
                        uint64_t r30; bool o31 = __builtin_mul_overflow(t28, t29, &r30);
                        if (o31) gm_trap("integer overflow in `*`", gm_srcfde9lsgge1ld, 423, 44);
                        uint64_t t32 = r30;
                        uint64_t t33 = gm_l9;
                        uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                        if (o35) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 423, 54);
                        uint64_t t36 = r34;
                        uint64_t t37 = gm_l6;
                        uint64_t r38; bool o39 = __builtin_mul_overflow(t36, t37, &r38);
                        if (o39) gm_trap("integer overflow in `*`", gm_srcfde9lsgge1ld, 423, 53);
                        uint64_t t40 = r38;
                        uint64_t t41 = (uintptr_t)t32;
                        uint64_t t42 = (uintptr_t)t40;
                        if (t41 > t42 || t42 > (uintptr_t)t27) gm_trap_slice(t41, t42, t27, gm_srcfde9lsgge1ld, 423, 39);
                        uint64_t t43 = ((uintptr_t)t40) - (uintptr_t)t32;
                        gm_b16_8 t44;
                        GM_ST(void *, (uint8_t *)&t44, (void *)(((uint8_t *)t26 + (uintptr_t)t32 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(t43));
                        void * t45 = gm_l5;
                        gm_f_format_spec_7aph60t((void *)&gm_l10, (void *)NULL, cx, NULL, t23, t24, t25, t44, t45);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t46 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                        if (t46) {
                        } else {
                            gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t47);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 421, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t48 = gm_l8;
            uint64_t t49 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t49;
        }
    }
gm_lb1:;
    void * t50 = gm_l1;
    gm_b0_1 t51 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t50, ((uint8_t)93ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) gm_t43v1gep754th gm_f_fmt_split_exp_0kapfov(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fmt_split_exp_0kapfov F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* dig */
    uint64_t gm_l2; /* n */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* neg */
    int32_t gm_l5; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 503u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l6;
    uint8_t gm_l7;
    int32_t gm_l8;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            void * t13 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t15 = gm_l3;
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)t15 * 1));
            uint8_t t17 = (!(t16 == ((uint8_t)101ULL)));
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t20 = gm_l3;
                uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                uint8_t t22 = (!(t21 == ((uint8_t)46ULL)));
                if (t22) {
                    void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t25 = gm_l2;
                    if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcfde9lsgge1ld, 219, 13);
                    void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t28 = gm_l3;
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)t28 * 1));
                    GM_ST(uint8_t, (((uint8_t *)t23) + (uintptr_t)t25 * 1), t29);
                    uint64_t t30 = gm_l2;
                    uint64_t r31; bool o32 = __builtin_add_overflow(t30, ((uint64_t)1ULL), &r31);
                    if (o32) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 220, 13);
                    uint64_t t33 = r31;
                    gm_l2 = t33;
                }
                uint64_t t34 = gm_l3;
                uint64_t r35; bool o36 = __builtin_add_overflow(t34, ((uint64_t)1ULL), &r35);
                if (o36) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 222, 9);
                uint64_t t37 = r35;
                gm_l3 = t37;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t38 = gm_l3;
    uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
    if (o40) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 224, 5);
    uint64_t t41 = r39;
    gm_l3 = t41;
    uint64_t t42 = gm_l3;
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t44 = (t42 < t43);
    if (t44) {
        void * t45 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t47 = gm_l3;
        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)t47 * 1));
        uint8_t t49 = ((t48 == ((uint8_t)45ULL)));
        gm_l6 = t49;
    } else {
        gm_l6 = ((uint8_t)0);
    }
    uint8_t t50 = gm_l6;
    gm_l4 = t50;
    {
        {
            uint64_t t51 = gm_l3;
            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t53 = (t51 < t52);
            if (!t53) {
                goto gm_lb5;
            }
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t56 = gm_l3;
            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)t54) + (uintptr_t)t56 * 1));
            uint8_t t58 = ((t57 == ((uint8_t)45ULL)));
            if (t58) {
                gm_l7 = ((uint8_t)1);
            } else {
                void * t59 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t61 = gm_l3;
                uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)t59) + (uintptr_t)t61 * 1));
                uint8_t t63 = ((t62 == ((uint8_t)43ULL)));
                gm_l7 = t63;
            }
            uint8_t t64 = gm_l7;
            if (!t64) {
                goto gm_lb5;
            }
            uint64_t t65 = gm_l3;
            uint64_t r66; bool o67 = __builtin_add_overflow(t65, ((uint64_t)1ULL), &r66);
            if (o67) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 226, 62);
            uint64_t t68 = r66;
            gm_l3 = t68;
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    gm_l5 = ((int32_t)0LL);
    {
        for (;;) {
            uint64_t t69 = gm_l3;
            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t71 = (t69 < t70);
            if (!t71) {
                goto gm_lb6;
            }
            {
                int32_t t72 = gm_l5;
                int32_t r73; bool o74 = __builtin_mul_overflow(t72, ((int32_t)10LL), &r73);
                if (o74) gm_trap("integer overflow in `*`", gm_srcfde9lsgge1ld, 229, 13);
                int32_t t75 = r73;
                void * t76 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t78 = gm_l3;
                uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)t76) + (uintptr_t)t78 * 1));
                uint8_t x82 = t79;
                uint8_t r80 = (uint8_t)(x82 - ((uint8_t)48ULL)); bool o81 = r80 > x82;
                if (o81) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 229, 26);
                uint8_t t83 = r80;
                int32_t t84 = (int32_t)t83;
                int32_t r85; bool o86 = __builtin_add_overflow(t75, t84, &r85);
                if (o86) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 229, 13);
                int32_t t87 = r85;
                gm_l5 = t87;
                uint64_t t88 = gm_l3;
                uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
                if (o90) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 230, 9);
                uint64_t t91 = r89;
                gm_l3 = t91;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    uint64_t t92 = gm_l2;
    uint8_t t93 = gm_l4;
    if (t93) {
        int32_t t94 = gm_l5;
        int32_t r95; bool o96 = __builtin_sub_overflow(((int32_t)0LL), t94, &r95);
        if (o96) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 232, 27);
        int32_t t97 = r95;
        gm_l8 = t97;
    } else {
        int32_t t98 = gm_l5;
        gm_l8 = t98;
    }
    int32_t t99 = gm_l8;
    gm_t43v1gep754th t100;
    GM_ST(uint32_t, (uint8_t *)&t100 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t100 + 0), t92);
    GM_ST(int32_t, ((uint8_t *)&t100 + 8), t99);
    F.ret = t100;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fmt_valid_utf8_9mug7al(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fmt_valid_utf8_9mug7al F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* k */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 234u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = ((uint64_t)1ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l1 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l2;
            uint64_t t9 = gm_l1;
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t11 = gm_l2;
                        gm_l3 = t11;
                        void * t12 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t14 = gm_l3;
                        uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t12) + (uintptr_t)t14 * 1));
                        uint8_t t16 = (uint8_t)(t15 & ((uint8_t)192ULL));
                        uint8_t t17 = (!(t16 == ((uint8_t)128ULL)));
                        if (t17) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 161, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t18 = gm_l2;
            uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t19;
        }
    }
gm_lb1:;
    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t21, gm_srcfde9lsgge1ld, 164, 10);
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)((uint64_t)0ULL) * 1));
    gm_l4 = t22;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t24 = ((t23 == ((uint64_t)3ULL)));
    if (t24) {
        uint8_t t25 = gm_l4;
        uint8_t t26 = ((t25 == ((uint8_t)224ULL)));
        if (t26) {
            void * t27 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t28, gm_srcfde9lsgge1ld, 166, 31);
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t27) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint8_t t30 = (t29 >= ((uint8_t)160ULL));
            F.ret = t30;
            goto gm_fret;
        }
        uint8_t t31 = gm_l4;
        uint8_t t32 = ((t31 == ((uint8_t)237ULL)));
        if (t32) {
            void * t33 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t34, gm_srcfde9lsgge1ld, 167, 31);
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint8_t t36 = (t35 < ((uint8_t)160ULL));
            F.ret = t36;
            goto gm_fret;
        }
    }
    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t38 = ((t37 == ((uint64_t)4ULL)));
    if (t38) {
        uint8_t t39 = gm_l4;
        uint8_t t40 = ((t39 == ((uint8_t)240ULL)));
        if (t40) {
            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t42, gm_srcfde9lsgge1ld, 170, 31);
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)t41) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint8_t t44 = (t43 >= ((uint8_t)144ULL));
            F.ret = t44;
            goto gm_fret;
        }
        uint8_t t45 = gm_l4;
        uint8_t t46 = ((t45 == ((uint8_t)244ULL)));
        if (t46) {
            void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t48)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t48, gm_srcfde9lsgge1ld, 171, 31);
            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)t47) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint8_t t50 = (t49 < ((uint8_t)144ULL));
            F.ret = t50;
            goto gm_fret;
        }
    }
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_format_spec_7aph60t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, void * a4) {
    struct gm_fr_format_spec_7aph60t F;
    void * gm_l0; /* m */
    void * gm_l1; /* out */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    void * gm_l4; /* spec */
    uint64_t gm_l5; /* len */
    gm_t88rcucg1b7uk gm_l6; /* elem */
    gm_t88rcucg1b7uk gm_l7; /* elem */
    gm_t2lqu8jsj511d gm_l8; /* sp */
    uint64_t gm_l9; /* total */
    gm_b16_8 gm_l10; /* data */
    uint8_t gm_l13; /* neg */
    uint8_t gm_l14; /* finite */
    uint8_t gm_l15; /* number */
    unsigned __int128 gm_l16; /* v */
    gm_ttovhfee8mf28 gm_l17; /* info */
    unsigned __int128 gm_l18; /* mag */
    gm_b16_8 gm_l20; /* s */
    uint16_t gm_l21; /* bits */
    double gm_l22; /* x */
    double gm_l23; /* a */
    GM_STACK_CHECK(&F, 2493u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tl572d7579hns gm_l25;
    gm_tlehlk3mrhb8h gm_l26;
    gm_tf5srh4mp4b3i gm_l27;
    gm_b16_8 gm_l28;
    gm_t934k1j7u70ct gm_l29;
    gm_tlehlk3mrhb8h gm_l30;
    gm_tg5lql6itufk7 gm_l31;
    uint8_t gm_l32;
    uint8_t gm_l33;
    gm_tl572d7579hns gm_l34;
    gm_b16_8 gm_l35;
    gm_tl572d7579hns gm_l36;
    {
        {
            {
                void * t33 = gm_l4;
                gm_t9qkh0rsooc8d t34 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t33) + 20));
                uint8_t t35 = gm_f_is_integer_kind_k6vulah(t34);
                if (t35) {
                    void * t36 = gm_l0;
                    gm_t88rcucg1b7uk t37 = gm_l2;
                    gm_f_kind_htv6093((void *)&gm_l26, t36, GM_CONV(gm_csguankko4lmhd, t37));
                    {
                        {
                            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)11ULL));
                            if (!t39) {
                                goto gm_lb3;
                            }
                            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                            gm_l5 = t40;
                            gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l26) + 8) + 8));
                            gm_l6 = t41;
                            void * t42 = gm_l0;
                            void * t43 = GM_LD(void *, (((uint8_t *)t42) + 8));
                            void * t44 = (void *)(((uint8_t *)t43) + 8);
                            gm_t88rcucg1b7uk t45 = gm_l6;
                            uint8_t t46 = gm_f_is_integer_8d4f9ek(t44, GM_CONV(gm_csguankko4lmhd, t45));
                            if (t46) {
                                void * t47 = gm_l0;
                                void * t48 = gm_l1;
                                gm_t88rcucg1b7uk t49 = gm_l6;
                                gm_b16_8 t50 = gm_l3;
                                uint64_t t51 = gm_l5;
                                uint64_t t52 = gm_f_us_cuv01fp(t51);
                                void * t53 = gm_l4;
                                gm_f_fmt_spec_seq_nvfskd1((void *)&(*(gm_tl572d7579hns *)gm_out), (void *)NULL, cx, NULL, t47, t48, t49, t50, t52, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                            goto gm_lb2;
                        }
gm_lb3:;
                        {
                            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)10ULL));
                            if (!t55) {
                                goto gm_lb4;
                            }
                            gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l26) + 8) + 4));
                            gm_l7 = t56;
                            void * t57 = gm_l0;
                            void * t58 = GM_LD(void *, (((uint8_t *)t57) + 8));
                            void * t59 = (void *)(((uint8_t *)t58) + 8);
                            gm_t88rcucg1b7uk t60 = gm_l7;
                            uint8_t t61 = gm_f_is_integer_8d4f9ek(t59, GM_CONV(gm_csguankko4lmhd, t60));
                            if (t61) {
                                void * t62 = gm_l0;
                                gm_b16_8 t63 = gm_l3;
                                gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                                gm_t2lqu8jsj511d t65 = gm_f_slice_parts_1se5hu4(t62, t64);
                                gm_l8 = t65;
                                uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                void * t67 = gm_l0;
                                gm_t88rcucg1b7uk t68 = gm_l7;
                                uint64_t t69 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t67, t68);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t r70; bool o71 = __builtin_mul_overflow(t66, t69, &r70);
                                gm_tf5srh4mp4b3i t72;
                                if (o71) {
                                gm_tf5srh4mp4b3i t73;
                                memset(&t73, 0, sizeof t73);
                                    t72 = t73;
                                } else {
                                uint64_t t74 = r70;
                                gm_tf5srh4mp4b3i t75;
                                GM_ST(uint8_t, (uint8_t *)&t75 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t75 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t75 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t75), t74);
                                ((uint8_t *)&t75)[8] = 1;
                                    t72 = t75;
                                }
                                gm_l27 = t72;
                                uint8_t t76 = (uint8_t)((((uint8_t *)&gm_l27))[8] != 0);
                                if (t76) {
                                    uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                                    gm_l9 = t77;
                                } else {
                                    gm_b16_8 t78;
                                    GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sqp26euqk4rkd));
                                    GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(15));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t78);
                                    goto gm_fdone;
                                }
                                gm_b16_8 t79 = gm_f_empty_slice_ijtp9lo();
                                gm_l10 = t79;
                                uint64_t t80 = gm_l9;
                                uint8_t t81 = (t80 > ((uint64_t)0ULL));
                                if (t81) {
                                    void * t82 = gm_l0;
                                    void * t83 = (void *)(((uint8_t *)t82) + 112);
                                    uint64_t t84 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                                    uint64_t t85 = gm_l9;
                                    gm_f_read_u6r4vns((void *)&gm_l29, t83, t84, t85, ((uint64_t)1ULL));
                                    uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                                    if (t86) {
                                        gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                                        gm_l28 = t87;
                                    } else {
                                        {
                                            memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l29) + 8), 40);
                                        }
                                        {
                                            gm_b16_8 t88 = gm_f_mem_message_e0go901((void *)NULL, cx, NULL, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l11)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t88);
                                            goto gm_fdone;
                                        }
                                    }
                                    gm_b16_8 t89 = gm_l28;
                                    gm_l10 = t89;
                                }
                                void * t90 = gm_l0;
                                void * t91 = gm_l1;
                                gm_t88rcucg1b7uk t92 = gm_l7;
                                gm_b16_8 t93 = gm_l10;
                                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t95 = gm_f_us_cuv01fp(t94);
                                void * t96 = gm_l4;
                                gm_f_fmt_spec_seq_nvfskd1((void *)&(*(gm_tl572d7579hns *)gm_out), (void *)NULL, cx, NULL, t90, t91, t92, t93, t95, t96);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                            goto gm_lb2;
                        }
gm_lb4:;
                        {
                            goto gm_lb2;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 341, 9);
                    }
gm_lb2:;
                }
            }
            {
                gm_trqfvmjtt4sij t97;
                gm_f_list_uvfu1k1((void *)&t97, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t97;
                gm_l13 = ((uint8_t)0);
                gm_l14 = ((uint8_t)1);
                gm_l15 = ((uint8_t)1);
                void * t98 = gm_l0;
                gm_t88rcucg1b7uk t99 = gm_l2;
                gm_f_kind_htv6093((void *)&gm_l30, t98, GM_CONV(gm_csguankko4lmhd, t99));
                {
                    {
                        {
                            {
                                uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                                uint8_t t101 = (uint8_t)(t100 == ((uint8_t)0ULL));
                                if (!t101) {
                                    goto gm_lb9;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                                uint8_t t103 = (uint8_t)(t102 == ((uint8_t)1ULL));
                                if (!t103) {
                                    goto gm_lb10;
                                }
                                goto gm_lb8;
                            }
gm_lb10:;
                            {
                                uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                                uint8_t t105 = (uint8_t)(t104 == ((uint8_t)2ULL));
                                if (!t105) {
                                    goto gm_lb11;
                                }
                                goto gm_lb8;
                            }
gm_lb11:;
                            goto gm_lb7;
                        }
gm_lb8:;
                        void * t106 = gm_l0;
                        gm_t88rcucg1b7uk t107 = gm_l2;
                        gm_b16_8 t108 = gm_l3;
                        gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
                        unsigned __int128 t110 = gm_f_get_int_pg7p4gc(t106, GM_CONV(gm_csguankko4lmhd, t107), t109);
                        gm_l16 = t110;
                        void * t111 = gm_l0;
                        gm_t88rcucg1b7uk t112 = gm_l2;
                        gm_tg5lql6itufk7 t113 = gm_f_int_info_ulcevdv(t111, GM_CONV(gm_csguankko4lmhd, t112));
                        gm_l31 = t113;
                        uint8_t t114 = (uint8_t)((((uint8_t *)&gm_l31))[8] != 0);
                        if (t114) {
                            gm_ttovhfee8mf28 t115 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l31));
                            gm_l17 = t115;
                        } else {
                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                            ((uint8_t *)&F.ret)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld32_1;
                        }
                        uint8_t t116 = GM_LD(uint8_t, ((uint8_t *)&gm_l17));
                        if (t116) {
                            unsigned __int128 t117 = gm_l16;
                            __int128 t118;
                            memset(&t118, 0, sizeof t118); memcpy(&t118, ((uint8_t *)&t117), sizeof t118 < 16 ? sizeof t118 : 16);
                            uint8_t t119 = (t118 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                            gm_l32 = t119;
                        } else {
                            gm_l32 = ((uint8_t)0);
                        }
                        uint8_t t120 = gm_l32;
                        gm_l13 = t120;
                        uint8_t t121 = gm_l13;
                        if (t121) {
                            unsigned __int128 t122 = gm_l16;
                            unsigned __int128 t123 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t122);
                            gm_l18 = t123;
                        } else {
                            unsigned __int128 t124 = gm_l16;
                            gm_l18 = t124;
                        }
                        gm_tfbi275tn5ccf t125;
                        for (size_t i126 = 0; i126 < 131; i126++) GM_ST(uint8_t, (uint8_t *)&t125 + i126 * 1, ((uint8_t)0ULL));
                        F.l19 = t125;
                        void * t127 = gm_l4;
                        {
                            {
                                uint8_t t128 = GM_LD(uint8_t, ((((uint8_t *)t127) + 20) + 0));
                                uint8_t t129 = (uint8_t)(t128 == ((uint8_t)1ULL));
                                if (!t129) {
                                    goto gm_lb13;
                                }
                                unsigned __int128 t130 = gm_l18;
                                void * t131 = (void *)((uint8_t *)&F.l19);
                                uint64_t t132 = ((uintptr_t)((uint64_t)131ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t133;
                                GM_ST(void *, (uint8_t *)&t133, (void *)(((uint8_t *)t131 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(t132));
                                gm_b16_8 t134 = gm_f_radix_with_qaamfpk(t130, ((uint32_t)16ULL), ((uint8_t)0), ((uint8_t)0), t133);
                                gm_l20 = t134;
                                goto gm_lb12;
                            }
gm_lb13:;
                            {
                                uint8_t t135 = GM_LD(uint8_t, ((((uint8_t *)t127) + 20) + 0));
                                uint8_t t136 = (uint8_t)(t135 == ((uint8_t)2ULL));
                                if (!t136) {
                                    goto gm_lb14;
                                }
                                unsigned __int128 t137 = gm_l18;
                                void * t138 = (void *)((uint8_t *)&F.l19);
                                uint64_t t139 = ((uintptr_t)((uint64_t)131ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t140;
                                GM_ST(void *, (uint8_t *)&t140, (void *)(((uint8_t *)t138 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(t139));
                                gm_b16_8 t141 = gm_f_radix_with_qaamfpk(t137, ((uint32_t)16ULL), ((uint8_t)1), ((uint8_t)0), t140);
                                gm_l20 = t141;
                                goto gm_lb12;
                            }
gm_lb14:;
                            {
                                uint8_t t142 = GM_LD(uint8_t, ((((uint8_t *)t127) + 20) + 0));
                                uint8_t t143 = (uint8_t)(t142 == ((uint8_t)3ULL));
                                if (!t143) {
                                    goto gm_lb15;
                                }
                                unsigned __int128 t144 = gm_l18;
                                void * t145 = (void *)((uint8_t *)&F.l19);
                                uint64_t t146 = ((uintptr_t)((uint64_t)131ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t147;
                                GM_ST(void *, (uint8_t *)&t147, (void *)(((uint8_t *)t145 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(t146));
                                gm_b16_8 t148 = gm_f_radix_with_qaamfpk(t144, ((uint32_t)8ULL), ((uint8_t)0), ((uint8_t)0), t147);
                                gm_l20 = t148;
                                goto gm_lb12;
                            }
gm_lb15:;
                            {
                                uint8_t t149 = GM_LD(uint8_t, ((((uint8_t *)t127) + 20) + 0));
                                uint8_t t150 = (uint8_t)(t149 == ((uint8_t)4ULL));
                                if (!t150) {
                                    goto gm_lb16;
                                }
                                unsigned __int128 t151 = gm_l18;
                                void * t152 = (void *)((uint8_t *)&F.l19);
                                uint64_t t153 = ((uintptr_t)((uint64_t)131ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t154;
                                GM_ST(void *, (uint8_t *)&t154, (void *)(((uint8_t *)t152 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t154 + 8, (uintptr_t)(t153));
                                gm_b16_8 t155 = gm_f_radix_with_qaamfpk(t151, ((uint32_t)2ULL), ((uint8_t)0), ((uint8_t)0), t154);
                                gm_l20 = t155;
                                goto gm_lb12;
                            }
gm_lb16:;
                            {
                                unsigned __int128 t156 = gm_l18;
                                void * t157 = (void *)((uint8_t *)&F.l19);
                                uint64_t t158 = ((uintptr_t)((uint64_t)131ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t159;
                                GM_ST(void *, (uint8_t *)&t159, (void *)(((uint8_t *)t157 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(t158));
                                gm_b16_8 t160 = gm_f_radix_with_qaamfpk(t156, ((uint32_t)10ULL), ((uint8_t)0), ((uint8_t)0), t159);
                                gm_l20 = t160;
                                goto gm_lb12;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 367, 18);
                        }
gm_lb12:;
                        void * t161 = (void *)((uint8_t *)&F.l12);
                        gm_b16_8 t162 = gm_l20;
                        gm_b0_1 t163 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t161, t162);
                        if (gm_unw.kind) {
                            goto gm_ld32_1;
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                        uint8_t t165 = (uint8_t)(t164 == ((uint8_t)3ULL));
                        if (!t165) {
                            goto gm_lb18;
                        }
                        uint16_t t166 = GM_LD(uint16_t, (((uint8_t *)&gm_l30) + 8));
                        gm_l21 = t166;
                        void * t167 = gm_l0;
                        uint16_t t168 = gm_l21;
                        gm_b16_8 t169 = gm_l3;
                        gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&t169));
                        double t171 = gm_f_fmt_float_bits_9d6f5r5(t167, t168, t170);
                        gm_l22 = t171;
                        double t172 = gm_l22;
                        uint8_t t173 = (uint8_t)__builtin_isfinite(t172);
                        gm_l14 = t173;
                        double t174 = gm_l22;
                        uint8_t t175 = (uint8_t)(__builtin_signbit(t174) != 0);
                        if (t175) {
                            double t176 = gm_l22;
                            uint8_t t177 = (uint8_t)__builtin_isnan(t176);
                            uint8_t t178 = (uint8_t)!t177;
                            gm_l33 = t178;
                        } else {
                            gm_l33 = ((uint8_t)0);
                        }
                        uint8_t t179 = gm_l33;
                        gm_l13 = t179;
                        double t180 = gm_l22;
                        double t181 = (t180 < 0 || ((t180) == 0 && __builtin_signbit(t180))) ? -t180 : t180;
                        gm_l23 = t181;
                        double t182 = gm_l22;
                        uint8_t t183 = (uint8_t)__builtin_isnan(t182);
                        if (t183) {
                            void * t184 = (void *)((uint8_t *)&F.l12);
                            gm_b16_8 t185;
                            GM_ST(void *, (uint8_t *)&t185, (void *)(gm_sfa86erpod86s));
                            GM_ST(uintptr_t, (uint8_t *)&t185 + 8, (uintptr_t)(3));
                            gm_b0_1 t186 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t184, t185);
                            if (gm_unw.kind) {
                                goto gm_ld32_1;
                            }
                        } else {
                            uint8_t t187 = gm_l14;
                            uint8_t t188 = (uint8_t)!t187;
                            if (t188) {
                                void * t189 = (void *)((uint8_t *)&F.l12);
                                gm_b16_8 t190;
                                GM_ST(void *, (uint8_t *)&t190, (void *)(gm_sns75reqq32d2));
                                GM_ST(uintptr_t, (uint8_t *)&t190 + 8, (uintptr_t)(3));
                                gm_b0_1 t191 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t189, t190);
                                if (gm_unw.kind) {
                                    goto gm_ld32_1;
                                }
                            } else {
                                void * t192 = (void *)((uint8_t *)&F.l12);
                                double t193 = gm_l23;
                                uint16_t t194 = gm_l21;
                                void * t195 = gm_l4;
                                gm_b0_1 t196 = gm_f_fmt_float_spec_glt99ob((void *)NULL, cx, NULL, t192, t193, t194, t195);
                                if (gm_unw.kind) {
                                    goto gm_ld32_1;
                                }
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb18:;
                    {
                        gm_l15 = ((uint8_t)0);
                        {
                            void * t197 = gm_l0;
                            void * t198 = (void *)((uint8_t *)&F.l12);
                            gm_t88rcucg1b7uk t199 = gm_l2;
                            gm_b16_8 t200 = gm_l3;
                            void * t201 = gm_l4;
                            gm_t9qkh0rsooc8d t202 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t201) + 20));
                            uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&t202) + 0));
                            uint8_t t204 = (uint8_t)(!(t203 == ((uint8_t)6ULL)));
                            gm_t9qkh0rsooc8d t205;
                            GM_ST(uint8_t, ((uint8_t *)&t205 + 0), ((uint8_t)6ULL));
                            gm_f_format_value_vmle7qr((void *)&gm_l34, (void *)NULL, cx, NULL, t197, t198, t199, t200, t204);
                            if (gm_unw.kind) {
                                goto gm_ld32_1;
                            }
                        }
                        uint8_t t206 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
                        if (t206) {
                        } else {
                            gm_b16_8 t207 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l34) + 8));
                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t207);
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld32_1;
                        }
                        void * t208 = gm_l1;
                        gm_b16_8 t209;
                        GM_ST(void *, (uint8_t *)&t209, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t209 + 8, (uintptr_t)(0));
                        gm_b16_8 t210 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                        gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&t210));
                        void * t212 = gm_l4;
                        uint32_t t213 = GM_LD(uint32_t, (((uint8_t *)t212) + 8));
                        void * t214 = gm_l4;
                        uint8_t t215 = GM_LD(uint8_t, ((uint8_t *)t214));
                        void * t216 = gm_l4;
                        gm_t9qkh0rsooc8d t217 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t216) + 1));
                        void * t218 = gm_l4;
                        uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)t218) + 4));
                        gm_b0_1 t220 = gm_f_fmt_pad_ev4lnnu((void *)NULL, cx, NULL, t208, t209, t211, t213, t215, t217, t219, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_ld32_1;
                        }
                        {
                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                            ((uint8_t *)&F.ret)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld32_1;
                        }
                    }
gm_lb19:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 360, 5);
                }
gm_lb6:;
            }
            {
                gm_trqfvmjtt4sij t221;
                gm_f_list_uvfu1k1((void *)&t221, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld32_1;
                }
                F.l24 = t221;
                uint8_t t222 = gm_l13;
                if (t222) {
                    void * t223 = (void *)((uint8_t *)&F.l24);
                    gm_b0_1 t224 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t223, ((uint8_t)45ULL));
                    if (gm_unw.kind) {
                        goto gm_ld32_2;
                    }
                } else {
                    {
                        {
                            void * t225 = gm_l4;
                            uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)t225) + 2));
                            if (!t226) {
                                goto gm_lb21;
                            }
                            gm_b16_8 t227 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                            gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&t227));
                            gm_b16_8 t229;
                            GM_ST(void *, (uint8_t *)&t229, (void *)(gm_sfa86erpod86s));
                            GM_ST(uintptr_t, (uint8_t *)&t229 + 8, (uintptr_t)(3));
                            uint8_t t230 = (gm_eq0iqiubfm7e(((uint8_t *)&t228), ((uint8_t *)&t229)));
                            uint8_t t231 = (uint8_t)!t230;
                            if (!t231) {
                                goto gm_lb21;
                            }
                            void * t232 = (void *)((uint8_t *)&F.l24);
                            gm_b0_1 t233 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t232, ((uint8_t)43ULL));
                            if (gm_unw.kind) {
                                goto gm_ld32_2;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                    }
gm_lb20:;
                }
                void * t234 = gm_l4;
                uint8_t t235 = GM_LD(uint8_t, (((uint8_t *)t234) + 3));
                if (t235) {
                    void * t236 = (void *)((uint8_t *)&F.l24);
                    void * t237 = gm_l4;
                    {
                        {
                            {
                                {
                                    uint8_t t238 = GM_LD(uint8_t, ((((uint8_t *)t237) + 20) + 0));
                                    uint8_t t239 = (uint8_t)(t238 == ((uint8_t)1ULL));
                                    if (!t239) {
                                        goto gm_lb25;
                                    }
                                    goto gm_lb24;
                                }
gm_lb25:;
                                {
                                    uint8_t t240 = GM_LD(uint8_t, ((((uint8_t *)t237) + 20) + 0));
                                    uint8_t t241 = (uint8_t)(t240 == ((uint8_t)2ULL));
                                    if (!t241) {
                                        goto gm_lb26;
                                    }
                                    goto gm_lb24;
                                }
gm_lb26:;
                                goto gm_lb23;
                            }
gm_lb24:;
                            gm_b16_8 t242;
                            GM_ST(void *, (uint8_t *)&t242, (void *)(gm_sdk5n6a42f7nl));
                            GM_ST(uintptr_t, (uint8_t *)&t242 + 8, (uintptr_t)(2));
                            gm_l35 = t242;
                            goto gm_lb22;
                        }
gm_lb23:;
                        {
                            uint8_t t243 = GM_LD(uint8_t, ((((uint8_t *)t237) + 20) + 0));
                            uint8_t t244 = (uint8_t)(t243 == ((uint8_t)3ULL));
                            if (!t244) {
                                goto gm_lb27;
                            }
                            gm_b16_8 t245;
                            GM_ST(void *, (uint8_t *)&t245, (void *)(gm_so4mj8r7k5aek));
                            GM_ST(uintptr_t, (uint8_t *)&t245 + 8, (uintptr_t)(2));
                            gm_l35 = t245;
                            goto gm_lb22;
                        }
gm_lb27:;
                        {
                            gm_b16_8 t246;
                            GM_ST(void *, (uint8_t *)&t246, (void *)(gm_s7cvig9qav6l5));
                            GM_ST(uintptr_t, (uint8_t *)&t246 + 8, (uintptr_t)(2));
                            gm_l35 = t246;
                            goto gm_lb22;
                        }
gm_lb28:;
                        gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 404, 21);
                    }
gm_lb22:;
                    gm_b16_8 t247 = gm_l35;
                    gm_b0_1 t248 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t236, t247);
                    if (gm_unw.kind) {
                        goto gm_ld32_2;
                    }
                }
                {
                    {
                        void * t249 = gm_l4;
                        uint8_t t250 = GM_LD(uint8_t, (((uint8_t *)t249) + 4));
                        if (!t250) {
                            goto gm_lb30;
                        }
                        uint8_t t251 = gm_l14;
                        uint8_t t252 = (uint8_t)!t251;
                        if (!t252) {
                            goto gm_lb30;
                        }
                        void * t253 = gm_l1;
                        gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                        gm_b16_8 t255 = GM_LD(gm_b16_8, ((uint8_t *)&t254));
                        gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                        gm_b16_8 t257 = GM_LD(gm_b16_8, ((uint8_t *)&t256));
                        void * t258 = gm_l4;
                        uint32_t t259 = GM_LD(uint32_t, (((uint8_t *)t258) + 8));
                        void * t260 = gm_l4;
                        uint8_t t261 = GM_LD(uint8_t, ((uint8_t *)t260));
                        uint8_t t262 = gm_l15;
                        gm_t9qkh0rsooc8d t263;
                        GM_ST(uint8_t, ((uint8_t *)&t263 + 0), ((uint8_t)2ULL));
                        gm_b0_1 t264 = gm_f_fmt_pad_ev4lnnu((void *)NULL, cx, NULL, t253, t255, t257, t259, t261, t263, ((uint8_t)0), t262);
                        if (gm_unw.kind) {
                            goto gm_ld32_2;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l36 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l36 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l36 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l36 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l36 + 16, 0);
                        ((uint8_t *)&gm_l36)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l36 + 8), GM_ZERO(gm_b0_1));
                        goto gm_lb29;
                    }
gm_lb30:;
                    void * t265 = gm_l1;
                    gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                    gm_b16_8 t267 = GM_LD(gm_b16_8, ((uint8_t *)&t266));
                    gm_b16_8 t268 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                    gm_b16_8 t269 = GM_LD(gm_b16_8, ((uint8_t *)&t268));
                    void * t270 = gm_l4;
                    uint32_t t271 = GM_LD(uint32_t, (((uint8_t *)t270) + 8));
                    void * t272 = gm_l4;
                    uint8_t t273 = GM_LD(uint8_t, ((uint8_t *)t272));
                    void * t274 = gm_l4;
                    gm_t9qkh0rsooc8d t275 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t274) + 1));
                    void * t276 = gm_l4;
                    uint8_t t277 = GM_LD(uint8_t, (((uint8_t *)t276) + 4));
                    uint8_t t278 = gm_l15;
                    gm_b0_1 t279 = gm_f_fmt_pad_ev4lnnu((void *)NULL, cx, NULL, t265, t267, t269, t271, t273, t275, t277, t278);
                    if (gm_unw.kind) {
                        goto gm_ld32_2;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l36 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l36 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l36 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l36 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l36 + 16, 0);
                    ((uint8_t *)&gm_l36)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l36 + 8), GM_ZERO(gm_b0_1));
                }
gm_lb29:;
            }
            {
                memmove(((uint8_t *)&gm_l25), ((uint8_t *)&gm_l36), 24);
            }
        }
        {
            void * t281 = (void *)((uint8_t *)&F.l24);
            gm_f_deinit_r70pji5(t281);
        }
        {
            void * t283 = (void *)((uint8_t *)&F.l12);
            gm_f_deinit_r70pji5(t283);
        }
        goto gm_ls284;
gm_ld32_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t286 = (void *)((uint8_t *)&F.l24);
            gm_f_deinit_r70pji5(t286);
            gm_unw = gm_saved;
        }
gm_ld32_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t288 = (void *)((uint8_t *)&F.l12);
            gm_f_deinit_r70pji5(t288);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls284:;
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l25), 24);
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
__attribute__((aligned(4))) void gm_f_format_value_vmle7qr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, uint8_t a4) {
    struct gm_fr_format_value_vmle7qr F;
    void * gm_l0; /* m */
    void * gm_l1; /* out */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    uint8_t gm_l4; /* top */
    uint16_t gm_l5; /* bits */
    gm_t88rcucg1b7uk gm_l6; /* elem */
    gm_t2lqu8jsj511d gm_l7; /* sp */
    uint64_t gm_l8; /* esz */
    uint64_t gm_l9; /* total */
    gm_b16_8 gm_l10; /* data */
    uint64_t gm_l12; /* len */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_b16_8 gm_l14; /* elems */
    gm_b16_8 gm_l15; /* names */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* i */
    gm_t88rcucg1b7uk gm_l19; /* et */
    gm_t88rcucg1b7uk gm_l20; /* inner */
    gm_t88rcucg1b7uk gm_l21; /* err */
    gm_t88rcucg1b7uk gm_l22; /* ok */
    gm_b16_8 gm_l23; /* payload */
    GM_STACK_CHECK(&F, 2498u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tl572d7579hns gm_l24;
    gm_tlehlk3mrhb8h gm_l25;
    gm_b16_8 gm_l26;
    gm_tf5srh4mp4b3i gm_l27;
    gm_b16_8 gm_l28;
    gm_t934k1j7u70ct gm_l29;
    gm_tl572d7579hns gm_l30;
    gm_tl572d7579hns gm_l31;
    gm_tl572d7579hns gm_l32;
    gm_tl572d7579hns gm_l33;
    gm_tlcm4lvu3g1a8 gm_l34;
    gm_tl572d7579hns gm_l35;
    gm_tl572d7579hns gm_l36;
    gm_tl572d7579hns gm_l37;
    gm_tl572d7579hns gm_l38;
    gm_tl572d7579hns gm_l39;
    gm_tl572d7579hns gm_l40;
    gm_tl572d7579hns gm_l41;
    {
        void * t30 = gm_l0;
        gm_t88rcucg1b7uk t31 = gm_l2;
        gm_f_kind_htv6093((void *)&gm_l25, t30, GM_CONV(gm_csguankko4lmhd, t31));
        {
            {
                {
                    {
                        {
                            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)0ULL));
                            if (!t33) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)1ULL));
                            if (!t35) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)2ULL));
                            if (!t37) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t38 = gm_l0;
                    void * t39 = gm_l1;
                    gm_t88rcucg1b7uk t40 = gm_l2;
                    gm_b16_8 t41 = gm_l3;
                    gm_b0_1 t42 = gm_f_fmt_int_svhqra7((void *)NULL, cx, NULL, t38, t39, t40, t41);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l24 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l24 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l24 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l24 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l24 + 16, 0);
                    ((uint8_t *)&gm_l24)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l24 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                    uint8_t t44 = (uint8_t)(t43 == ((uint8_t)3ULL));
                    if (!t44) {
                        goto gm_lb7;
                    }
                    uint16_t t45 = GM_LD(uint16_t, (((uint8_t *)&gm_l25) + 8));
                    gm_l5 = t45;
                    void * t46 = gm_l1;
                    void * t47 = gm_l0;
                    uint16_t t48 = gm_l5;
                    gm_b16_8 t49 = gm_l3;
                    gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
                    double t51 = gm_f_fmt_float_bits_9d6f5r5(t47, t48, t50);
                    uint16_t t52 = gm_l5;
                    gm_b0_1 t53 = gm_f_fmt_float_1ivmudg((void *)NULL, cx, NULL, t46, t51, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l24 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l24 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l24 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l24 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l24 + 16, 0);
                    ((uint8_t *)&gm_l24)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l24 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                    uint8_t t55 = (uint8_t)(t54 == ((uint8_t)4ULL));
                    if (!t55) {
                        goto gm_lb8;
                    }
                    void * t56 = gm_l1;
                    void * t57 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t58, gm_srcfde9lsgge1ld, 11, 28);
                    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)t57) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t60 = (!(t59 == ((uint8_t)0ULL)));
                    if (t60) {
                        gm_b16_8 t61;
                        GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sehko5bb96s6p));
                        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(4));
                        gm_l26 = t61;
                    } else {
                        gm_b16_8 t62;
                        GM_ST(void *, (uint8_t *)&t62, (void *)(gm_sogehh8t1m7tn));
                        GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(5));
                        gm_l26 = t62;
                    }
                    gm_b16_8 t63 = gm_l26;
                    gm_b0_1 t64 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t56, t63);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l24 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l24 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l24 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l24 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l24 + 16, 0);
                    ((uint8_t *)&gm_l24)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l24 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb8:;
                {
                    {
                        {
                            uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)8ULL));
                            if (!t66) {
                                goto gm_lb11;
                            }
                            goto gm_lb10;
                        }
gm_lb11:;
                        {
                            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)9ULL));
                            if (!t68) {
                                goto gm_lb12;
                            }
                            goto gm_lb10;
                        }
gm_lb12:;
                        {
                            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)7ULL));
                            if (!t70) {
                                goto gm_lb13;
                            }
                            goto gm_lb10;
                        }
gm_lb13:;
                        {
                            uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                            uint8_t t72 = (uint8_t)(t71 == ((uint8_t)16ULL));
                            if (!t72) {
                                goto gm_lb14;
                            }
                            goto gm_lb10;
                        }
gm_lb14:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    void * t73 = gm_l1;
                    void * t74 = gm_l0;
                    gm_b16_8 t75 = gm_l3;
                    gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                    uint64_t t77 = gm_f_ptr_of_b77b4c9(t74, t76);
                    gm_t4ce0jd3tdro4 t78;
                    GM_ST(uint64_t, ((uint8_t *)&t78 + 0), t77);
                    gm_b0_1 t79 = gm_f_write_kvqtui9((void *)NULL, cx, NULL, t73, t78);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l24 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l24 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l24 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l24 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l24 + 16, 0);
                    ((uint8_t *)&gm_l24)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l24 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb9:;
            }
            {
                {
                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                    uint8_t t81 = (uint8_t)(t80 == ((uint8_t)10ULL));
                    if (!t81) {
                        goto gm_lb15;
                    }
                    gm_t88rcucg1b7uk t82 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l25) + 8) + 4));
                    gm_l6 = t82;
                    void * t83 = gm_l0;
                    gm_b16_8 t84 = gm_l3;
                    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
                    gm_t2lqu8jsj511d t86 = gm_f_slice_parts_1se5hu4(t83, t85);
                    gm_l7 = t86;
                    void * t87 = gm_l0;
                    gm_t88rcucg1b7uk t88 = gm_l6;
                    uint64_t t89 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t87, t88);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l8 = t89;
                    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t91 = gm_l8;
                    uint64_t r92; bool o93 = __builtin_mul_overflow(t90, t91, &r92);
                    gm_tf5srh4mp4b3i t94;
                    if (o93) {
                    gm_tf5srh4mp4b3i t95;
                    memset(&t95, 0, sizeof t95);
                        t94 = t95;
                    } else {
                    uint64_t t96 = r92;
                    gm_tf5srh4mp4b3i t97;
                    GM_ST(uint8_t, (uint8_t *)&t97 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t97 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t97 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t97), t96);
                    ((uint8_t *)&t97)[8] = 1;
                        t94 = t97;
                    }
                    gm_l27 = t94;
                    uint8_t t98 = (uint8_t)((((uint8_t *)&gm_l27))[8] != 0);
                    if (t98) {
                        uint64_t t99 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                        gm_l9 = t99;
                    } else {
                        gm_b16_8 t100;
                        GM_ST(void *, (uint8_t *)&t100, (void *)(gm_sqp26euqk4rkd));
                        GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(15));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t100);
                        goto gm_fdone;
                    }
                    gm_b16_8 t101 = gm_f_empty_slice_ijtp9lo();
                    gm_l10 = t101;
                    uint64_t t102 = gm_l9;
                    uint8_t t103 = (t102 > ((uint64_t)0ULL));
                    if (t103) {
                        void * t104 = gm_l0;
                        void * t105 = (void *)(((uint8_t *)t104) + 112);
                        uint64_t t106 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                        uint64_t t107 = gm_l9;
                        gm_f_read_u6r4vns((void *)&gm_l29, t105, t106, t107, ((uint64_t)1ULL));
                        uint8_t t108 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                        if (t108) {
                            gm_b16_8 t109 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                            gm_l28 = t109;
                        } else {
                            {
                                memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l29) + 8), 40);
                            }
                            {
                                gm_b16_8 t110 = gm_f_mem_message_e0go901((void *)NULL, cx, NULL, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l11)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t110);
                                goto gm_fdone;
                            }
                        }
                        gm_b16_8 t111 = gm_l28;
                        gm_l10 = t111;
                    }
                    {
                        void * t112 = gm_l0;
                        gm_t88rcucg1b7uk t113 = gm_l6;
                        gm_tlehlk3mrhb8h t114;
                        gm_f_kind_htv6093((void *)&t114, t112, GM_CONV(gm_csguankko4lmhd, t113));
                        gm_tjcj4j2gbh6c8 t115;
                        GM_ST(uint8_t, (uint8_t *)&t115 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)0));
                        GM_ST(uint16_t, ((uint8_t *)&t115 + 2), ((uint16_t)8ULL));
                        uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&t114) + 0));
                        uint8_t t117 = (uint8_t)(t116 == ((uint8_t)0ULL));
                        if (t117) {
                            gm_tjcj4j2gbh6c8 t118 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t114) + 8));
                            t117 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t118), ((uint8_t *)&t115));
                        }
                        uint8_t t119 = (uint8_t)(t117);
                        gm_tlehlk3mrhb8h t120;
                        memset(&t120, 0, sizeof t120);
                        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t120 + 8), t115);
                        if (t119) {
                            uint8_t t121 = gm_l4;
                            if (t121) {
                                void * t122 = gm_l1;
                                gm_b16_8 t123 = gm_l10;
                                gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                                gm_b0_1 t125 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t122, t124);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&gm_l31 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l31 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l31 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l31 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l31 + 16, 0);
                                ((uint8_t *)&gm_l31)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l31 + 8), GM_ZERO(gm_b0_1));
                            } else {
                                void * t126 = gm_l1;
                                gm_b16_8 t127 = gm_l10;
                                gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                                gm_b0_1 t129 = gm_f_fmt_quote_f7sotri((void *)NULL, cx, NULL, t126, t128);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&gm_l31 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l31 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l31 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l31 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l31 + 16, 0);
                                ((uint8_t *)&gm_l31)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l31 + 8), GM_ZERO(gm_b0_1));
                            }
                            memmove(((uint8_t *)&gm_l30), ((uint8_t *)&gm_l31), 24);
                        } else {
                            {
                                void * t130 = gm_l0;
                                void * t131 = gm_l1;
                                gm_t88rcucg1b7uk t132 = gm_l6;
                                uint64_t t133 = gm_l8;
                                uint64_t t134 = gm_f_us_cuv01fp(t133);
                                gm_b16_8 t135 = gm_l10;
                                uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint64_t t137 = gm_f_us_cuv01fp(t136);
                                gm_f_fmt_seq_c3i8abi((void *)&gm_l32, (void *)NULL, cx, NULL, t130, t131, t132, t134, t135, t137);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t138 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                            if (t138) {
                            } else {
                                gm_b16_8 t139 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l32) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t139);
                                goto gm_fdone;
                            }
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l30 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l30 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l30 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l30 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l30 + 16, 0);
                                ((uint8_t *)&gm_l30)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l30 + 8), GM_ZERO(gm_b0_1));
                            }
                        }
                    }
                    {
                        memmove(((uint8_t *)&gm_l24), ((uint8_t *)&gm_l30), 24);
                    }
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                    uint8_t t141 = (uint8_t)(t140 == ((uint8_t)11ULL));
                    if (!t141) {
                        goto gm_lb16;
                    }
                    uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    gm_l12 = t142;
                    gm_t88rcucg1b7uk t143 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l25) + 8) + 8));
                    gm_l13 = t143;
                    {
                        void * t144 = gm_l0;
                        void * t145 = gm_l1;
                        gm_t88rcucg1b7uk t146 = gm_l13;
                        void * t147 = gm_l0;
                        gm_t88rcucg1b7uk t148 = gm_l13;
                        uint64_t t149 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t147, t148);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t150 = gm_f_us_cuv01fp(t149);
                        gm_b16_8 t151 = gm_l3;
                        uint64_t t152 = gm_l12;
                        uint64_t t153 = gm_f_us_cuv01fp(t152);
                        gm_f_fmt_seq_c3i8abi((void *)&gm_l33, (void *)NULL, cx, NULL, t144, t145, t146, t150, t151, t153);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t154 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
                    if (t154) {
                    } else {
                        gm_b16_8 t155 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l33) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t155);
                        goto gm_fdone;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l24 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l24 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l24 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l24 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l24 + 16, 0);
                        ((uint8_t *)&gm_l24)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l24 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb16:;
                {
                    uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                    uint8_t t157 = (uint8_t)(t156 == ((uint8_t)12ULL));
                    if (!t157) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t158 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l25) + 8));
                    gm_l14 = t158;
                    gm_b16_8 t159 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l25) + 8) + 16));
                    gm_l15 = t159;
                    void * t160 = gm_l1;
                    gm_b0_1 t161 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t160, ((uint8_t)40ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t162 = gm_l14;
                    gm_l16 = t162;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t163 = gm_l17;
                            uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t165 = (t163 < t164);
                            if (!t165) {
                                goto gm_lb18;
                            }
                            {
                                uint64_t t166 = gm_l17;
                                void * t167 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t169 = gm_l17;
                                gm_t88rcucg1b7uk t170 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t167) + (uintptr_t)t169 * 4));
                                gm_tlcm4lvu3g1a8 t171;
                                GM_ST(uint32_t, (uint8_t *)&t171 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t171 + 0), t166);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t171 + 8), t170);
                                gm_l34 = t171;
                                {
                                    {
                                        uint64_t t172 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                                        gm_l18 = t172;
                                        gm_t88rcucg1b7uk t173 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l34) + 8));
                                        gm_l19 = t173;
                                        uint64_t t174 = gm_l18;
                                        uint8_t t175 = (t174 > ((uint64_t)0ULL));
                                        if (t175) {
                                            void * t176 = gm_l1;
                                            gm_b16_8 t177;
                                            GM_ST(void *, (uint8_t *)&t177, (void *)(gm_sg5gdnrith2i6));
                                            GM_ST(uintptr_t, (uint8_t *)&t177 + 8, (uintptr_t)(2));
                                            gm_b0_1 t178 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t176, t177);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t180 = (t179 > ((uint64_t)0ULL));
                                        if (t180) {
                                            void * t181 = gm_l1;
                                            void * t182 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            uint64_t t184 = gm_l18;
                                            if ((uintptr_t)t184 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t184, t183, gm_srcfde9lsgge1ld, 31, 28);
                                            gm_b16_8 t185 = GM_LD(gm_b16_8, (((uint8_t *)t182) + (uintptr_t)t184 * 16));
                                            gm_b0_1 t186 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t181, t185);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t187 = gm_l1;
                                            gm_b16_8 t188;
                                            GM_ST(void *, (uint8_t *)&t188, (void *)(gm_slgmqgkioa4u6));
                                            GM_ST(uintptr_t, (uint8_t *)&t188 + 8, (uintptr_t)(2));
                                            gm_b0_1 t189 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t187, t188);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t190 = gm_l0;
                                        void * t191 = gm_l1;
                                        gm_t88rcucg1b7uk t192 = gm_l19;
                                        void * t193 = gm_l0;
                                        gm_t88rcucg1b7uk t194 = gm_l2;
                                        gm_b16_8 t195 = gm_l3;
                                        uint64_t t196 = gm_l18;
                                        if (!((uint64_t)(t196) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 34, 62);
                                        uint32_t t197 = (uint32_t)t196;
                                        gm_b16_8 t198 = gm_f_field_bytes_bhivr4s((void *)NULL, cx, NULL, t193, t194, t195, t197);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_f_format_value_vmle7qr((void *)&gm_l35, (void *)NULL, cx, NULL, t190, t191, t192, t198, ((uint8_t)0));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t199 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
                                        if (t199) {
                                        } else {
                                            gm_b16_8 t200 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l35) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t200);
                                            goto gm_fdone;
                                        }
                                        goto gm_lb21;
                                    }
gm_lb22:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 28, 9);
                                }
gm_lb21:;
                            }
gm_lb20:;
                            uint64_t t201 = gm_l17;
                            uint64_t t202 = (uint64_t)((uint64_t)t201 + (uint64_t)((uint64_t)1ULL));
                            gm_l17 = t202;
                        }
                    }
gm_lb18:;
                    {
                        {
                            uint64_t t203 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                            uint8_t t204 = ((t203 == ((uint64_t)1ULL)));
                            if (!t204) {
                                goto gm_lb24;
                            }
                            uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint8_t t206 = ((t205 == ((uint64_t)0ULL)));
                            if (!t206) {
                                goto gm_lb24;
                            }
                            void * t207 = gm_l1;
                            gm_b0_1 t208 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t207, ((uint8_t)44ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                    }
gm_lb23:;
                    void * t209 = gm_l1;
                    gm_b0_1 t210 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t209, ((uint8_t)41ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l24 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l24 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l24 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l24 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l24 + 16, 0);
                    ((uint8_t *)&gm_l24)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l24 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t211 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                    uint8_t t212 = (uint8_t)(t211 == ((uint8_t)13ULL));
                    if (!t212) {
                        goto gm_lb25;
                    }
                    gm_t88rcucg1b7uk t213 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l25) + 8));
                    gm_l20 = t213;
                    void * t214 = gm_l0;
                    gm_t88rcucg1b7uk t215 = gm_l2;
                    gm_b16_8 t216 = gm_l3;
                    gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&t216));
                    uint8_t t218 = gm_f_opt_present_lb4i2ip((void *)NULL, cx, NULL, t214, t215, t217);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t218) {
                        {
                            void * t219 = gm_l0;
                            void * t220 = gm_l1;
                            gm_t88rcucg1b7uk t221 = gm_l20;
                            void * t222 = gm_l0;
                            gm_t88rcucg1b7uk t223 = gm_l2;
                            gm_b16_8 t224 = gm_l3;
                            gm_b16_8 t225 = gm_f_opt_payload_1pbnobb((void *)NULL, cx, NULL, t222, t223, t224);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_f_format_value_vmle7qr((void *)&gm_l37, (void *)NULL, cx, NULL, t219, t220, t221, t225, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t226 = (uint8_t)!((((uint8_t *)&gm_l37))[0] != 0);
                        if (t226) {
                        } else {
                            gm_b16_8 t227 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l37) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t227);
                            goto gm_fdone;
                        }
                        {
                            GM_ST(uint8_t, (uint8_t *)&gm_l36 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l36 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l36 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l36 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l36 + 16, 0);
                            ((uint8_t *)&gm_l36)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l36 + 8), GM_ZERO(gm_b0_1));
                        }
                    } else {
                        void * t228 = gm_l1;
                        gm_b16_8 t229;
                        GM_ST(void *, (uint8_t *)&t229, (void *)(gm_squedv51820an));
                        GM_ST(uintptr_t, (uint8_t *)&t229 + 8, (uintptr_t)(4));
                        gm_b0_1 t230 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t228, t229);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l36 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l36 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l36 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l36 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l36 + 16, 0);
                        ((uint8_t *)&gm_l36)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l36 + 8), GM_ZERO(gm_b0_1));
                    }
                    memmove(((uint8_t *)&gm_l24), ((uint8_t *)&gm_l36), 24);
                    goto gm_lb1;
                }
gm_lb25:;
                {
                    uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                    uint8_t t232 = (uint8_t)(t231 == ((uint8_t)14ULL));
                    if (!t232) {
                        goto gm_lb26;
                    }
                    gm_t88rcucg1b7uk t233 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l25) + 8));
                    gm_l21 = t233;
                    gm_t88rcucg1b7uk t234 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l25) + 8) + 4));
                    gm_l22 = t234;
                    void * t235 = gm_l0;
                    gm_t88rcucg1b7uk t236 = gm_l2;
                    gm_b16_8 t237 = gm_l3;
                    gm_b16_8 t238 = gm_f_res_payload_pb2hcmh((void *)NULL, cx, NULL, t235, t236, t237);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l23 = t238;
                    void * t239 = gm_l0;
                    gm_t88rcucg1b7uk t240 = gm_l2;
                    gm_b16_8 t241 = gm_l3;
                    gm_b16_8 t242 = GM_LD(gm_b16_8, ((uint8_t *)&t241));
                    uint8_t t243 = gm_f_res_is_err_8jbgndp((void *)NULL, cx, NULL, t239, t240, t242);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t243) {
                        void * t244 = gm_l1;
                        gm_b0_1 t245 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t244, ((uint8_t)33ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            void * t246 = gm_l0;
                            void * t247 = gm_l1;
                            gm_t88rcucg1b7uk t248 = gm_l21;
                            gm_b16_8 t249 = gm_l23;
                            gm_f_format_value_vmle7qr((void *)&gm_l39, (void *)NULL, cx, NULL, t246, t247, t248, t249, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t250 = (uint8_t)!((((uint8_t *)&gm_l39))[0] != 0);
                        if (t250) {
                        } else {
                            gm_b16_8 t251 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l39) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t251);
                            goto gm_fdone;
                        }
                        {
                            GM_ST(uint8_t, (uint8_t *)&gm_l38 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l38 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l38 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l38 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l38 + 16, 0);
                            ((uint8_t *)&gm_l38)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l38 + 8), GM_ZERO(gm_b0_1));
                        }
                    } else {
                        {
                            void * t252 = gm_l0;
                            void * t253 = gm_l1;
                            gm_t88rcucg1b7uk t254 = gm_l22;
                            gm_b16_8 t255 = gm_l23;
                            gm_f_format_value_vmle7qr((void *)&gm_l40, (void *)NULL, cx, NULL, t252, t253, t254, t255, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t256 = (uint8_t)!((((uint8_t *)&gm_l40))[0] != 0);
                        if (t256) {
                        } else {
                            gm_b16_8 t257 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l40) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t257);
                            goto gm_fdone;
                        }
                        {
                            GM_ST(uint8_t, (uint8_t *)&gm_l38 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l38 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l38 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l38 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l38 + 16, 0);
                            ((uint8_t *)&gm_l38)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l38 + 8), GM_ZERO(gm_b0_1));
                        }
                    }
                    memmove(((uint8_t *)&gm_l24), ((uint8_t *)&gm_l38), 24);
                    goto gm_lb1;
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)17ULL));
                    if (!t259) {
                        goto gm_lb27;
                    }
                    {
                        void * t260 = gm_l0;
                        void * t261 = gm_l1;
                        gm_t88rcucg1b7uk t262 = gm_l2;
                        gm_b16_8 t263 = gm_l3;
                        gm_f_fmt_adt_p6448k2((void *)&gm_l41, (void *)NULL, cx, NULL, t260, t261, t262, t263);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t264 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                    if (t264) {
                    } else {
                        gm_b16_8 t265 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t265);
                        goto gm_fdone;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l24 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l24 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l24 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l24 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l24 + 16, 0);
                        ((uint8_t *)&gm_l24)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l24 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    void * t266 = gm_l1;
                    void * t267 = gm_l0;
                    void * t268 = GM_LD(void *, (((uint8_t *)t267) + 8));
                    gm_t88rcucg1b7uk t269 = gm_l2;
                    gm_b16_8 t270 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t268, t269);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t271;
                    GM_ST(gm_b16_8, ((uint8_t *)&t271 + 0), t270);
                    gm_b0_1 t272 = gm_f_write_jvie1fn((void *)NULL, cx, NULL, t266, t271);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l24 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l24 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l24 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l24 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l24 + 16, 0);
                    ((uint8_t *)&gm_l24)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l24 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb28:;
                gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 8, 104);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l24), 24);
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
