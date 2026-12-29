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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c3ie6k8k763_4_t;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_ta24rd13gupia;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; } gm_thpdbp3q7rdrc;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; uint32_t v1; } f1; } gm_tj2m9dbh1ekv6;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint32_t a[3]; } gm_tnvjvq9sj1ue3;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint32_t a[2]; } gm_ts570389m931o;
typedef struct { uint32_t f0; uint32_t f1; int64_t f2; } gm_tthoja965mkca;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint64_t f2; } gm_tuglhjjmj2g58;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
typedef struct { void * f0; gm_t88rcucg1b7uk f1; uint32_t f2; } gm_t138r3lctj54l;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_b16_8 f0; gm_tmn7n0n9raou5 f1; uint8_t f2; uint8_t f3; uint8_t p4[6]; gm_b16_8 f4; uint8_t f5; uint8_t pe[7]; } gm_t72botj6mlufl;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; } gm_t9d4sf0vqn7dt;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta24rd13gupia) == 32 && _Alignof(gm_ta24rd13gupia) == 16 && offsetof(gm_ta24rd13gupia, f0) == 0 && offsetof(gm_ta24rd13gupia, f1) == 16, "layout of `?i128`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; } f1; } gm_tftb1odc739t5;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_thpdbp3q7rdrc) == 16 && _Alignof(gm_thpdbp3q7rdrc) == 4 && offsetof(gm_thpdbp3q7rdrc, f0) == 0 && offsetof(gm_thpdbp3q7rdrc, f1) == 4 && offsetof(gm_thpdbp3q7rdrc, f2) == 8 && offsetof(gm_thpdbp3q7rdrc, f3) == 12, "layout of `(u32, u32, u32, u32)`");
typedef struct { gm_ttovhfee8mf28 f0; uint32_t f1; } gm_thqhn2g23srlf;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tj2m9dbh1ekv6) == 8 && _Alignof(gm_tj2m9dbh1ekv6) == 4 && offsetof(gm_tj2m9dbh1ekv6, f0) == 0 && offsetof(gm_tj2m9dbh1ekv6, f1) == 4, "layout of `IntSuffix`");
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tnvjvq9sj1ue3) == 12 && _Alignof(gm_tnvjvq9sj1ue3) == 4 && offsetof(gm_tnvjvq9sj1ue3, a) == 0, "layout of `[3]u32`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_tuglhjjmj2g58 f0; uint8_t f1; uint8_t pe[7]; } gm_tqcc6dmlne11b;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ts570389m931o) == 8 && _Alignof(gm_ts570389m931o) == 4 && offsetof(gm_ts570389m931o, a) == 0, "layout of `[2]u32`");
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tthoja965mkca) == 16 && _Alignof(gm_tthoja965mkca) == 8 && offsetof(gm_tthoja965mkca, f0) == 0 && offsetof(gm_tthoja965mkca, f1) == 4 && offsetof(gm_tthoja965mkca, f2) == 8, "layout of `(u32, u32, i64)`");
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
_Static_assert(sizeof(gm_tuglhjjmj2g58) == 16 && _Alignof(gm_tuglhjjmj2g58) == 8 && offsetof(gm_tuglhjjmj2g58, f0) == 0 && offsetof(gm_tuglhjjmj2g58, f1) == 4 && offsetof(gm_tuglhjjmj2g58, f2) == 8, "layout of `(signed: bool, bits: u32, storage: u64)`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; uint32_t f6; uint32_t f7; uint32_t f8; uint32_t f9; uint8_t p10[4]; int64_t f10; } gm_tv02ib90236ti;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; uint32_t f2; } gm_tv4c1lhro13ed;
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; uint8_t p3[2]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; gm_trqfvmjtt4sij f7; gm_trqfvmjtt4sij f8; gm_trqfvmjtt4sij f9; gm_trqfvmjtt4sij f10; gm_trqfvmjtt4sij f11; gm_trqfvmjtt4sij f12; uint32_t f13; uint8_t f14; gm_t9qkh0rsooc8d f15; gm_t9qkh0rsooc8d f16; uint8_t f17; gm_tqs5p4n2tq19v f18; uint8_t f19; uint8_t pe[5]; } gm_t05bfjdquj5n0;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
_Static_assert(sizeof(gm_t138r3lctj54l) == 16 && _Alignof(gm_t138r3lctj54l) == 8 && offsetof(gm_t138r3lctj54l, f0) == 0 && offsetof(gm_t138r3lctj54l, f1) == 8 && offsetof(gm_t138r3lctj54l, f2) == 12, "layout of `(cell: ^Cell, ty: Ty, sym: u32)`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_tcmkompbl09il f0; uint8_t f1; uint8_t pe[7]; } gm_t57euh612ligr;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcc1rq4n1avb2 v0; uint32_t v1; gm_tv4c1lhro13ed v2; gm_thpdbp3q7rdrc v3; gm_t138r3lctj54l v4; gm_tcc1rq4n1avb2 v5; } f1; } gm_t59653503skif;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t72botj6mlufl) == 56 && _Alignof(gm_t72botj6mlufl) == 8 && offsetof(gm_t72botj6mlufl, f0) == 0 && offsetof(gm_t72botj6mlufl, f1) == 16 && offsetof(gm_t72botj6mlufl, f2) == 24 && offsetof(gm_t72botj6mlufl, f3) == 25 && offsetof(gm_t72botj6mlufl, f4) == 32 && offsetof(gm_t72botj6mlufl, f5) == 48, "layout of `Sym`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint64_t f0; gm_t0mglksrkfa5e f1; } gm_t8ta482bl6be0;
_Static_assert(sizeof(gm_t9d4sf0vqn7dt) == 16 && _Alignof(gm_t9d4sf0vqn7dt) == 4 && offsetof(gm_t9d4sf0vqn7dt, f0) == 0 && offsetof(gm_t9d4sf0vqn7dt, f1) == 4, "layout of `(u32, Span)`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tftb1odc739t5) == 2 && _Alignof(gm_tftb1odc739t5) == 1 && offsetof(gm_tftb1odc739t5, f0) == 0 && offsetof(gm_tftb1odc739t5, f1) == 1, "layout of `Rep`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_thqhn2g23srlf) == 12 && _Alignof(gm_thqhn2g23srlf) == 4 && offsetof(gm_thqhn2g23srlf, f0) == 0 && offsetof(gm_thqhn2g23srlf, f1) == 8, "layout of `Slot((u8, u32), u32)`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t f3; uint8_t p4[3]; uint32_t f4; uint32_t f5; uint64_t f6; uint64_t f7; uint32_t f8; uint8_t f9; uint8_t p10[3]; uint64_t f10; uint64_t f11; uint64_t f12; uint64_t f13; uint8_t f14; uint8_t p15[7]; gm_trqfvmjtt4sij f15; } gm_tq5h4r3jav45u;
typedef struct { gm_trqfvmjtt4sij f0; uint64_t f1; uint64_t f2; uint8_t f3; uint8_t f4; uint8_t p5[6]; uint64_t f5; gm_trqfvmjtt4sij f6; } gm_tq7l3f0hgmam0;
_Static_assert(sizeof(gm_tqcc6dmlne11b) == 24 && _Alignof(gm_tqcc6dmlne11b) == 8 && offsetof(gm_tqcc6dmlne11b, f0) == 0 && offsetof(gm_tqcc6dmlne11b, f1) == 16, "layout of `?IntInfo`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tv02ib90236ti) == 40 && _Alignof(gm_tv02ib90236ti) == 8 && offsetof(gm_tv02ib90236ti, f0) == 0 && offsetof(gm_tv02ib90236ti, f1) == 1 && offsetof(gm_tv02ib90236ti, f2) == 2 && offsetof(gm_tv02ib90236ti, f3) == 3 && offsetof(gm_tv02ib90236ti, f4) == 4 && offsetof(gm_tv02ib90236ti, f5) == 8 && offsetof(gm_tv02ib90236ti, f6) == 12 && offsetof(gm_tv02ib90236ti, f7) == 16 && offsetof(gm_tv02ib90236ti, f8) == 20 && offsetof(gm_tv02ib90236ti, f9) == 24 && offsetof(gm_tv02ib90236ti, f10) == 32, "layout of `Ins`");
_Static_assert(sizeof(gm_tv4c1lhro13ed) == 12 && _Alignof(gm_tv4c1lhro13ed) == 4 && offsetof(gm_tv4c1lhro13ed, f0) == 0 && offsetof(gm_tv4c1lhro13ed, f1) == 4 && offsetof(gm_tv4c1lhro13ed, f2) == 8, "layout of `(kind: u8, ty: Ty, sym: u32)`");
_Static_assert(sizeof(gm_t05bfjdquj5n0) == 424 && _Alignof(gm_t05bfjdquj5n0) == 8 && offsetof(gm_t05bfjdquj5n0, f0) == 0 && offsetof(gm_t05bfjdquj5n0, f1) == 4 && offsetof(gm_t05bfjdquj5n0, f2) == 5 && offsetof(gm_t05bfjdquj5n0, f3) == 8 && offsetof(gm_t05bfjdquj5n0, f4) == 48 && offsetof(gm_t05bfjdquj5n0, f5) == 88 && offsetof(gm_t05bfjdquj5n0, f6) == 128 && offsetof(gm_t05bfjdquj5n0, f7) == 168 && offsetof(gm_t05bfjdquj5n0, f8) == 208 && offsetof(gm_t05bfjdquj5n0, f9) == 248 && offsetof(gm_t05bfjdquj5n0, f10) == 288 && offsetof(gm_t05bfjdquj5n0, f11) == 328 && offsetof(gm_t05bfjdquj5n0, f12) == 368 && offsetof(gm_t05bfjdquj5n0, f13) == 408 && offsetof(gm_t05bfjdquj5n0, f14) == 412 && offsetof(gm_t05bfjdquj5n0, f15) == 413 && offsetof(gm_t05bfjdquj5n0, f16) == 414 && offsetof(gm_t05bfjdquj5n0, f17) == 415 && offsetof(gm_t05bfjdquj5n0, f18) == 416 && offsetof(gm_t05bfjdquj5n0, f19) == 418, "layout of `Fn`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t57euh612ligr) == 32 && _Alignof(gm_t57euh612ligr) == 8 && offsetof(gm_t57euh612ligr, f0) == 0 && offsetof(gm_t57euh612ligr, f1) == 24, "layout of `?BitsLayout`");
_Static_assert(sizeof(gm_t59653503skif) == 24 && _Alignof(gm_t59653503skif) == 8 && offsetof(gm_t59653503skif, f0) == 0 && offsetof(gm_t59653503skif, f1) == 8, "layout of `Job`");
typedef struct { void * f0; gm_t05bfjdquj5n0 f1; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; gm_ti1pf1a08scv7 f4; void * f5; uint32_t f6; uint8_t f7; uint8_t f8; uint8_t p9[2]; uint32_t f9; uint8_t p10[4]; void * f10; void * f11; uint32_t f12; uint32_t f13; uint32_t f14; uint32_t f15; void * f16; uint32_t f17; uint32_t f18; gm_b16_8 f19; gm_b16_8 f20; void * f21; uint32_t f22; uint8_t p23[4]; gm_b16_8 f23; gm_b16_8 f24; gm_trqfvmjtt4sij f25; gm_b16_8 f26; gm_b16_8 f27; gm_trqfvmjtt4sij f28; gm_trqfvmjtt4sij f29; gm_trqfvmjtt4sij f30; gm_trqfvmjtt4sij f31; uint32_t f32; uint32_t f33; uint32_t f34; uint32_t f35; gm_tl874t2atnlh3 f36; uint8_t p37[4]; gm_t1s75i08qtptd f37; uint32_t f38; uint8_t p39[4]; gm_b16_8 f39; uint32_t f40; gm_t9d4sf0vqn7dt f41; uint8_t pe[4]; } gm_t776r0s69asof;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8ta482bl6be0) == 48 && _Alignof(gm_t8ta482bl6be0) == 8 && offsetof(gm_t8ta482bl6be0, f0) == 0 && offsetof(gm_t8ta482bl6be0, f1) == 8, "layout of `(usize, FieldDef)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tq5h4r3jav45u) == 128 && _Alignof(gm_tq5h4r3jav45u) == 8 && offsetof(gm_tq5h4r3jav45u, f0) == 0 && offsetof(gm_tq5h4r3jav45u, f1) == 4 && offsetof(gm_tq5h4r3jav45u, f2) == 8 && offsetof(gm_tq5h4r3jav45u, f3) == 12 && offsetof(gm_tq5h4r3jav45u, f4) == 16 && offsetof(gm_tq5h4r3jav45u, f5) == 20 && offsetof(gm_tq5h4r3jav45u, f6) == 24 && offsetof(gm_tq5h4r3jav45u, f7) == 32 && offsetof(gm_tq5h4r3jav45u, f8) == 40 && offsetof(gm_tq5h4r3jav45u, f9) == 44 && offsetof(gm_tq5h4r3jav45u, f10) == 48 && offsetof(gm_tq5h4r3jav45u, f11) == 56 && offsetof(gm_tq5h4r3jav45u, f12) == 64 && offsetof(gm_tq5h4r3jav45u, f13) == 72 && offsetof(gm_tq5h4r3jav45u, f14) == 80 && offsetof(gm_tq5h4r3jav45u, f15) == 88, "layout of `Desc`");
_Static_assert(sizeof(gm_tq7l3f0hgmam0) == 112 && _Alignof(gm_tq7l3f0hgmam0) == 8 && offsetof(gm_tq7l3f0hgmam0, f0) == 0 && offsetof(gm_tq7l3f0hgmam0, f1) == 40 && offsetof(gm_tq7l3f0hgmam0, f2) == 48 && offsetof(gm_tq7l3f0hgmam0, f3) == 56 && offsetof(gm_tq7l3f0hgmam0, f4) == 57 && offsetof(gm_tq7l3f0hgmam0, f5) == 64 && offsetof(gm_tq7l3f0hgmam0, f6) == 72, "layout of `Data`");
_Static_assert(sizeof(gm_t776r0s69asof) == 1080 && _Alignof(gm_t776r0s69asof) == 8 && offsetof(gm_t776r0s69asof, f0) == 0 && offsetof(gm_t776r0s69asof, f1) == 8 && offsetof(gm_t776r0s69asof, f2) == 432 && offsetof(gm_t776r0s69asof, f3) == 472 && offsetof(gm_t776r0s69asof, f4) == 512 && offsetof(gm_t776r0s69asof, f5) == 576 && offsetof(gm_t776r0s69asof, f6) == 584 && offsetof(gm_t776r0s69asof, f7) == 588 && offsetof(gm_t776r0s69asof, f8) == 589 && offsetof(gm_t776r0s69asof, f9) == 592 && offsetof(gm_t776r0s69asof, f10) == 600 && offsetof(gm_t776r0s69asof, f11) == 608 && offsetof(gm_t776r0s69asof, f12) == 616 && offsetof(gm_t776r0s69asof, f13) == 620 && offsetof(gm_t776r0s69asof, f14) == 624 && offsetof(gm_t776r0s69asof, f15) == 628 && offsetof(gm_t776r0s69asof, f16) == 632 && offsetof(gm_t776r0s69asof, f17) == 640 && offsetof(gm_t776r0s69asof, f18) == 644 && offsetof(gm_t776r0s69asof, f19) == 648 && offsetof(gm_t776r0s69asof, f20) == 664 && offsetof(gm_t776r0s69asof, f21) == 680 && offsetof(gm_t776r0s69asof, f22) == 688 && offsetof(gm_t776r0s69asof, f23) == 696 && offsetof(gm_t776r0s69asof, f24) == 712 && offsetof(gm_t776r0s69asof, f25) == 728 && offsetof(gm_t776r0s69asof, f26) == 768 && offsetof(gm_t776r0s69asof, f27) == 784 && offsetof(gm_t776r0s69asof, f28) == 800 && offsetof(gm_t776r0s69asof, f29) == 840 && offsetof(gm_t776r0s69asof, f30) == 880 && offsetof(gm_t776r0s69asof, f31) == 920 && offsetof(gm_t776r0s69asof, f32) == 960 && offsetof(gm_t776r0s69asof, f33) == 964 && offsetof(gm_t776r0s69asof, f34) == 968 && offsetof(gm_t776r0s69asof, f35) == 972 && offsetof(gm_t776r0s69asof, f36) == 976 && offsetof(gm_t776r0s69asof, f37) == 992 && offsetof(gm_t776r0s69asof, f38) == 1032 && offsetof(gm_t776r0s69asof, f39) == 1040 && offsetof(gm_t776r0s69asof, f40) == 1056 && offsetof(gm_t776r0s69asof, f41) == 1060, "layout of `Body`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
typedef struct { uint64_t f0; gm_tn8h8p6g79tcs f1; } gm_tr07c0cocqm1g;
_Static_assert(sizeof(gm_tr07c0cocqm1g) == 80 && _Alignof(gm_tr07c0cocqm1g) == 8 && offsetof(gm_tr07c0cocqm1g, f0) == 0 && offsetof(gm_tr07c0cocqm1g, f1) == 8, "layout of `(usize, VariantDef)`");
struct gm_fr_add_jpm83m4 {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_align_of_jdv3811 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_desc_9mueq6a {
    gm_frame h;
    void * l0; /* g */
    uint64_t l4; /* w */
    gm_tq5h4r3jav45u l6; /* v */
    gm_tq7l3f0hgmam0 l7; /* fields */
    gm_tpautr4br7h3l l25; /* sd */
    gm_t0mglksrkfa5e l29; /* f */
    gm_t0mglksrkfa5e l34; /* f */
    gm_tn8h8p6g79tcs l39; /* x */
    gm_tq7l3f0hgmam0 l41; /* vs */
    gm_tq7l3f0hgmam0 l47; /* d */
    void * l48; /* out */
    uint32_t ret;
};
struct gm_fr_empty_slice_6j9vtbj {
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
struct gm_fr_empty_slice_j41rrvu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_tn8eq1o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_end_gtevqvv {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    gm_b0_1 ret;
};
struct gm_fr_entry_e31atda {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_r6500i5 {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_field_lecbvm8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_hashed_2j27l9d {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_k5ap8tj {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_iegifbl {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_jueu08l {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_flag_j159tko {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_b1hf3tu_27 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_31 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_bc9kp68 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_h5jkv9n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_lga9onm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_2lgoflc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gkjg5ld {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fresh_0dpu8tg {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_get_b80lfmq {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_get_q3uemcr {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_get_usize_5hmm8k3 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_7ncmhk5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_7v4hbga {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_key_eq_nduu9j7 {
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
struct gm_fr_key_hash_rs1hm95 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_of_3jjrs0s {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_less_at_l7si69t {
    gm_frame h;
    void * l0; /* b */
    uint32_t l2; /* x */
    uint32_t l3; /* y */
    uint32_t l5; /* r */
    uint32_t l6; /* done */
    gm_closure l7; /* part */
    gm_t88rcucg1b7uk l15; /* elem */
    uint64_t l16; /* size */
    gm_t88rcucg1b7uk l17; /* elem */
    uint32_t l20; /* p */
    uint32_t l21; /* q */
    uint64_t l24; /* size */
    gm_tpautr4br7h3l l28; /* def */
    uint32_t ret;
};
struct gm_fr_list_4g95sfv {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lower_type_fn_t7om0hc {
    gm_frame h;
    gm_t776r0s69asof l4; /* b */
    gm_b0_1 ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_mix_3o42n99 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_mix_at_r3ejh26 {
    gm_frame h;
    gm_tpautr4br7h3l l29; /* def */
    gm_t0mglksrkfa5e l34; /* f */
    gm_tn8h8p6g79tcs l43; /* v */
    uint32_t ret;
};
struct gm_fr_mix_elems_s9kfb6t {
    gm_frame h;
    void * l0; /* b */
    gm_t88rcucg1b7uk l1; /* elem */
    uint32_t l2; /* p */
    uint32_t l6; /* r */
    uint64_t l7; /* size */
    uint32_t ret;
};
struct gm_fr_mix_word_8lslqu1 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_new_ins_0iqo16j {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_new_table_86mol7v {
    gm_frame h;
    gm_tq7l3f0hgmam0 l1; /* d */
    gm_tq7l3f0hgmam0 ret;
};
struct gm_fr_pad_to_jsqssjv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_part_j8b0ok8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_ptr_mt_e6bhfsa {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_push_7g6eqp6 {
    gm_frame h;
    gm_tv02ib90236ti l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_boarefp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_e52p2vo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_33kejrs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_ebdk3sp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_80s6ctu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_brhj11j {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_c672b7u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_set_const_9hmlvgl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_set_data_r64i678 {
    gm_frame h;
    gm_tq7l3f0hgmam0 l2; /* d */
    gm_b0_1 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_size_of_na7dscb {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_slot_bytes_lhh2p0m {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_start_0o17kvs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_to_i128_o7ud1ue {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_ta24rd13gupia ret;
};
struct gm_fr_type_fn_telp1ug {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqir8j0sbh1r(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint32_t gm_f_add_data_sjv48vb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_add_data_sjv48vb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_add_data_sjv48vb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fn_gdd7qn1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fn_gdd7qn1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fn_gdd7qn1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_add_sym_fieqf8c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_add_sym_fieqf8c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_add_sym_fieqf8c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_call_c_p9mo7vp(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint32_t gm_f_call_c_p9mo7vp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint32_t gm_f_call_c_p9mo7vp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint32_t gm_f_call_rt_7ejf901(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint32_t gm_f_call_rt_7ejf901_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint32_t gm_f_call_rt_7ejf901_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint32_t gm_f_canonical_2jfok37(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_canonical_2jfok37_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_canonical_2jfok37_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_choose_sjtkeck(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3, gm_t9qkh0rsooc8d a4);
__attribute__((aligned(4))) uint32_t gm_f_choose_sjtkeck_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3, gm_t9qkh0rsooc8d a4);
__attribute__((aligned(4))) uint32_t gm_f_choose_sjtkeck_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3, gm_t9qkh0rsooc8d a4);
__attribute__((aligned(4))) uint32_t gm_f_cmp_5c1pdns(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_5c1pdns_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_5c1pdns_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_imm_qaovhot(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_imm_qaovhot_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_cmp_imm_qaovhot_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_compare_bytes_sa4p94g(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_compare_bytes_sa4p94g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_compare_bytes_sa4p94g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_compare_cost_h6jd25u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_compare_cost_h6jd25u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_compare_cost_h6jd25u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_count_loop_ine1hnr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_count_loop_ine1hnr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_count_loop_ine1hnr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_closure a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void * gm_f_data_of_6k6rs7s(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_desc_9mueq6a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_desc_9mueq6a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_desc_9mueq6a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_element_buvpt09(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6j9vtbj(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tn8eq1o(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_gtevqvv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_gtevqvv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_gtevqvv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_r6500i5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttovhfee8mf28 a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_r6500i5_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttovhfee8mf28 a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_r6500i5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttovhfee8mf28 a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_equal_at_9jh1bpc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint8_t a4);
__attribute__((aligned(4))) uint32_t gm_f_equal_at_9jh1bpc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint8_t a4);
__attribute__((aligned(4))) uint32_t gm_f_equal_at_9jh1bpc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint8_t a4);
__attribute__((aligned(4))) uint32_t gm_f_equal_t2oo5et(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tj2m9dbh1ekv6 a2, gm_tj2m9dbh1ekv6 a3);
__attribute__((aligned(4))) uint32_t gm_f_equal_t2oo5et_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tj2m9dbh1ekv6 a2, gm_tj2m9dbh1ekv6 a3);
__attribute__((aligned(4))) uint32_t gm_f_equal_t2oo5et_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tj2m9dbh1ekv6 a2, gm_tj2m9dbh1ekv6 a3);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_field_lecbvm8(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_2j27l9d(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_k5ap8tj(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_iegifbl(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_jueu08l(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_flag_j159tko(void *env, gm_node *cx, gm_node *inst, uint8_t a0);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_27(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_31(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_bc9kp68(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_h5jkv9n(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_lga9onm(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2lgoflc(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2lgoflc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2lgoflc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gkjg5ld(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gkjg5ld_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gkjg5ld_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_b80lfmq(void * a0, gm_ttovhfee8mf28 a1);
__attribute__((aligned(4))) uint32_t gm_f_get_mem_0eoode2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_get_mem_0eoode2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_get_mem_0eoode2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) uint32_t gm_f_get_ptr_sr46ag2(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_get_ptr_sr46ag2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_get_ptr_sr46ag2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_q3uemcr(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_get_usize_5hmm8k3(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_get_usize_5hmm8k3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_get_usize_5hmm8k3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_goto_7ergjtc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_goto_7ergjtc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_goto_7ergjtc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7v4hbga(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7v4hbga_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7v4hbga_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) uint32_t gm_f_in_flight_e3spvun(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_in_flight_e3spvun_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_in_flight_e3spvun_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_int_8pufbas(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_int_8pufbas_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_int_8pufbas_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_int_const_fd4i42c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_int_const_fd4i42c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_int_const_fd4i42c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_is_error_85i1tl2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_is_error_85i1tl2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_is_error_85i1tl2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_s66djm7(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_keep_hraitlt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_keep_hraitlt_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_keep_hraitlt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_nduu9j7(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_rs1hm95(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_of_3jjrs0s(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_less_at_l7si69t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_less_at_l7si69t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_less_at_l7si69t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3);
inline __attribute__((aligned(4))) void gm_f_list_4g95sfv(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_4g95sfv_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_4g95sfv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_lower_type_fn_t7om0hc(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2, uint32_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_lower_type_fn_t7om0hc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2, uint32_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_lower_type_fn_t7om0hc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2, uint32_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_mix_3o42n99(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tj2m9dbh1ekv6 a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_mix_3o42n99_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tj2m9dbh1ekv6 a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_mix_3o42n99_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tj2m9dbh1ekv6 a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_mix_at_r3ejh26(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint8_t a4);
__attribute__((aligned(4))) uint32_t gm_f_mix_at_r3ejh26_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint8_t a4);
__attribute__((aligned(4))) uint32_t gm_f_mix_at_r3ejh26_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint8_t a4);
__attribute__((aligned(4))) uint32_t gm_f_mix_elems_s9kfb6t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) uint32_t gm_f_mix_elems_s9kfb6t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) uint32_t gm_f_mix_elems_s9kfb6t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4);
__attribute__((aligned(4))) uint32_t gm_f_mix_word_8lslqu1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_mix_word_8lslqu1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_mix_word_8lslqu1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_new_body_d3gjmcq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_new_body_d3gjmcq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_new_body_d3gjmcq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_new_data_qpu3e5p(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_new_data_qpu3e5p_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_new_data_qpu3e5p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_slot_0agjbb3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_new_slot_0agjbb3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_new_slot_0agjbb3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_new_table_86mol7v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_new_table_86mol7v_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_new_table_86mol7v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_num_of_422e9hl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_num_of_422e9hl_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_num_of_422e9hl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_offset_8v9plgf(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_offset_8v9plgf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_offset_8v9plgf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_op2_b8ruras(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op2_b8ruras_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_op2_b8ruras_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_ordered_a3lh63c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, gm_tj2m9dbh1ekv6 a3, gm_tj2m9dbh1ekv6 a4);
__attribute__((aligned(4))) uint32_t gm_f_ordered_a3lh63c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, gm_tj2m9dbh1ekv6 a3, gm_tj2m9dbh1ekv6 a4);
__attribute__((aligned(4))) uint32_t gm_f_ordered_a3lh63c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_ts6oqppjh0ba3 a2, gm_tj2m9dbh1ekv6 a3, gm_tj2m9dbh1ekv6 a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) uint32_t gm_f_param_h5p36h1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) uint32_t gm_f_param_h5p36h1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) uint32_t gm_f_param_h5p36h1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_part_j8b0ok8(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_ptr_mt_e6bhfsa(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_boarefp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tthoja965mkca a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_boarefp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tthoja965mkca a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_boarefp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tthoja965mkca a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e52p2vo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e52p2vo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e52p2vo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ebdk3sp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttovhfee8mf28 a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ebdk3sp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttovhfee8mf28 a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ebdk3sp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttovhfee8mf28 a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_int_lcm5fgf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_int_lcm5fgf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_int_lcm5fgf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_ptr_75mt4gg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, int64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_ptr_75mt4gg_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, int64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_ptr_75mt4gg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, int64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_readable_0bgpl0t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_readable_0bgpl0t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_readable_0bgpl0t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_brhj11j(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_brhj11j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_brhj11j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c672b7u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c672b7u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c672b7u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_rep_of_t2rl79g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_rep_of_t2rl79g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_rep_of_t2rl79g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_const_9hmlvgl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3, uint64_t a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_const_9hmlvgl_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3, uint64_t a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_const_9hmlvgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3, uint64_t a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_data_r64i678(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_data_r64i678_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_data_r64i678_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_mem_ki6qrhr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_mem_ki6qrhr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_mem_ki6qrhr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) uint32_t gm_f_shared_245c429(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_shared_245c429_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_shared_245c429_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_slot_addr_46umsoc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_text_6teacsn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint32_t gm_f_text_6teacsn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint32_t gm_f_text_6teacsn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint32_t gm_f_to_f64_sikqq66(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_to_f64_sikqq66_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) uint32_t gm_f_to_f64_sikqq66_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_to_i128_4k46qfq(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) void gm_f_to_i128_o7ud1ue(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_type_fn_telp1ug(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint32_t gm_f_type_fn_telp1ug_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint32_t gm_f_type_fn_telp1ug_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_union_of_rk4qb64(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_value_at_22le8av(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_value_at_22le8av_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_value_at_22le8av_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_false_b3lgoa0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_false_b3lgoa0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_false_b3lgoa0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_true_i5i48vj(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashir8j0sbh1r(const uint8_t *v, uint64_t h);
extern const gm_c3ie6k8k763_4_t gm_c3ie6k8k763_4[1] __attribute__((aligned(8)));
extern const uint8_t gm_cdeitfka372[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_2[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_7[1] __attribute__((aligned(1)));
extern const uint8_t gm_s1s57v200fem0[6];
extern const uint8_t gm_s3erfe82rop7u[5];
extern const uint8_t gm_s7f20jcvi8b21[16];
extern const uint8_t gm_s9iu5gsqog7uc[5];
extern const uint8_t gm_sgsb1qicsvim1[5];
extern const uint8_t gm_sqiv5mfo3419m[6];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src1vqcngjdmom7[];
extern const char gm_srcb9ccvcdlp6nm[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcppn2t3g9eo6g[];
extern const char gm_srcrgc9bkquf6nr[];
extern const gm_tmpl gm_tplkhnuvgfhr9v5;
extern const gm_tmpl gm_tplodl7i2apj0bs;
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b) {
    return (a[0] != 0) == (b[0] != 0);
}
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint16_t, a) == GM_LD(uint16_t, b);
}
inline bool gm_eqir8j0sbh1r(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqjmccqdb90f(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    return true;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq929lennfd3(a + 0, b + 0)) return false;
    if (!gm_eq9oqmmiu8qc(a + 2, b + 2)) return false;
    return true;
}
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_jpm83m4 F;
    void * gm_l0; /* b */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
    uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcb9ccvcdlp6nm, 427, 5);
    void * t10 = (void *)(((uint8_t *)t6) + (uintptr_t)t9 * 88);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_jpm83m4 F;
    void * gm_l0; /* b */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
    uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcb9ccvcdlp6nm, 427, 5);
    void * t10 = (void *)(((uint8_t *)t6) + (uintptr_t)t9 * 88);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_add_jpm83m4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_jpm83m4 F;
    void * gm_l0; /* b */
    uint32_t gm_l2; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 88));
    uint64_t t7 = GM_LD(uint64_t, (((((uint8_t *)t5) + 8) + 88) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 584));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srcb9ccvcdlp6nm, 427, 5);
    void * t10 = (void *)(((uint8_t *)t6) + (uintptr_t)t9 * 88);
    uint32_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t13 = gm_l2;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_jdv3811 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 96u);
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
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t6 = (t5 > ((uint64_t)1ULL) ? t5 : ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_jdv3811 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t6 = (t5 > ((uint64_t)1ULL) ? t5 : ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_jdv3811_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_jdv3811 F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t6 = (t5 > ((uint64_t)1ULL) ? t5 : ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6j9vtbj(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_6j9vtbj F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tn8eq1o(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_tn8eq1o F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_gtevqvv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_end_gtevqvv F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t2, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t4 = gm_l0;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    uint32_t t7 = gm_f_new_block_9e7d5je((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t8 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t4, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_gtevqvv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_end_gtevqvv F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t2, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t4 = gm_l0;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    uint32_t t7 = gm_f_new_block_9e7d5je_s8bq5vr((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t8 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t4, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_gtevqvv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_end_gtevqvv F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t4 = gm_l0;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    uint32_t t7 = gm_f_new_block_9e7d5je_sso7d0d((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t8 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t4, t7);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_e31atda_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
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
        gm_b0_1 t29 = gm_f_grow_7ncmhk5_s8bq5vr((void *)NULL, cx, NULL, t28);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_r6500i5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttovhfee8mf28 a1, uint32_t a2) {
    struct gm_fr_entry_r6500i5 F;
    void * gm_l0; /* m */
    gm_ttovhfee8mf28 gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 529u);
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
    uint64_t t7 = gm_f_key_hash_rs1hm95(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_2j27l9d(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 12);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 12) + 8);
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
        gm_b0_1 t29 = gm_f_grow_7v4hbga((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 12);
    gm_l6 = t61;
    void * t62 = gm_l6;
    gm_ttovhfee8mf28 t63 = gm_l1;
    uint32_t t64 = gm_l2;
    gm_thqhn2g23srlf t65;
    GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_thqhn2g23srlf, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_r6500i5_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttovhfee8mf28 a1, uint32_t a2) {
    struct gm_fr_entry_r6500i5 F;
    void * gm_l0; /* m */
    gm_ttovhfee8mf28 gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 529u);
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
    uint64_t t7 = gm_f_key_hash_rs1hm95(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_2j27l9d(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 12);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 12) + 8);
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
        gm_b0_1 t29 = gm_f_grow_7v4hbga_s8bq5vr((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 12);
    gm_l6 = t61;
    void * t62 = gm_l6;
    gm_ttovhfee8mf28 t63 = gm_l1;
    uint32_t t64 = gm_l2;
    gm_thqhn2g23srlf t65;
    GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_thqhn2g23srlf, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_r6500i5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttovhfee8mf28 a1, uint32_t a2) {
    struct gm_fr_entry_r6500i5 F;
    void * gm_l0; /* m */
    gm_ttovhfee8mf28 gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 529u);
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
    uint64_t t7 = gm_f_key_hash_rs1hm95(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_2j27l9d(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 12);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 12) + 8);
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
        gm_b0_1 t29 = gm_f_grow_7v4hbga_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 12);
    gm_l6 = t61;
    void * t62 = gm_l6;
    gm_ttovhfee8mf28 t63 = gm_l1;
    uint32_t t64 = gm_l2;
    gm_thqhn2g23srlf t65;
    GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_thqhn2g23srlf, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_2j27l9d(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_2j27l9d F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 12);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_nduu9j7(t60, t61);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_iegifbl(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_iegifbl F;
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
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_k5ap8tj(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_jueu08l(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_jueu08l F;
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
    uint64_t t11 = gm_f_key_hash_rs1hm95(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_2j27l9d(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_flag_j159tko(void *env, gm_node *cx, gm_node *inst, uint8_t a0) {
    struct gm_fr_flag_j159tko F;
    uint8_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_desc_9mueq6a *)((&F.h)->up))->l48));
    uint8_t t3 = gm_l0;
    if (t3) {
        gm_l1 = ((uint8_t)1ULL);
    } else {
        gm_l1 = ((uint8_t)0ULL);
    }
    uint8_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t2, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_31(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_31 F;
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
    uint64_t t6 = gm_f_key_hash_rs1hm95(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2lgoflc(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2lgoflc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1s57v200fem0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplkhnuvgfhr9v5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2lgoflc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2lgoflc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1s57v200fem0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplkhnuvgfhr9v5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2lgoflc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2lgoflc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1s57v200fem0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplkhnuvgfhr9v5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gkjg5ld(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gkjg5ld F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3erfe82rop7u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplodl7i2apj0bs), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gkjg5ld_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gkjg5ld F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3erfe82rop7u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplodl7i2apj0bs), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gkjg5ld_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gkjg5ld F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3erfe82rop7u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplodl7i2apj0bs), t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fresh_0dpu8tg F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_block_9e7d5je((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fresh_0dpu8tg F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_block_9e7d5je_s8bq5vr((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_0dpu8tg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fresh_0dpu8tg F;
    void * gm_l0; /* b */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    uint32_t t4 = gm_f_new_block_9e7d5je_sso7d0d((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_b80lfmq(void * a0, gm_ttovhfee8mf28 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_b80lfmq F;
    void * gm_l0; /* m */
    gm_ttovhfee8mf28 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 149u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_jueu08l(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 12) + 8));
    gm_t9805qtonbsag t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[4] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_q3uemcr(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_q3uemcr F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_iegifbl(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 8) + 4));
    gm_t9805qtonbsag t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[4] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_get_usize_5hmm8k3(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_get_usize_5hmm8k3 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint64_t gm_l2; /* off */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_t9qkh0rsooc8d t5 = gm_f_ptr_mt_e6bhfsa(t4);
    uint32_t t6 = gm_l1;
    uint64_t t7 = gm_l2;
    uint32_t t8 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t2, t5, t6, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_get_usize_5hmm8k3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_get_usize_5hmm8k3 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint64_t gm_l2; /* off */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_t9qkh0rsooc8d t5 = gm_f_ptr_mt_e6bhfsa(t4);
    uint32_t t6 = gm_l1;
    uint64_t t7 = gm_l2;
    uint32_t t8 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t2, t5, t6, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_get_usize_5hmm8k3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_get_usize_5hmm8k3 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* a */
    uint64_t gm_l2; /* off */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_t9qkh0rsooc8d t5 = gm_f_ptr_mt_e6bhfsa(t4);
    uint32_t t6 = gm_l1;
    uint64_t t7 = gm_l2;
    uint32_t t8 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t2, t5, t6, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7ncmhk5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7ncmhk5 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_s8bq5vr((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_27));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7v4hbga(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7v4hbga F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)12ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_31));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7v4hbga_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7v4hbga F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_s8bq5vr((void *)NULL, cx, NULL, t3, ((uint64_t)12ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_31));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_7v4hbga_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_7v4hbga F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)12ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_31));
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
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_nduu9j7(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_nduu9j7 F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 109u);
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
    gm_ttovhfee8mf28 t12 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_ttovhfee8mf28 t14 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)t13));
    uint8_t t15 = (gm_eqir8j0sbh1r(((uint8_t *)&t12), ((uint8_t *)&t14)));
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
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_rs1hm95(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_rs1hm95 F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 129u);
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
    gm_ttovhfee8mf28 t12 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hashir8j0sbh1r(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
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
inline __attribute__((aligned(4))) void gm_f_kind_of_3jjrs0s(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_of_3jjrs0s F;
    void * gm_l0; /* g */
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
inline __attribute__((aligned(4))) void gm_f_list_4g95sfv(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_4g95sfv F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6j9vtbj();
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
inline __attribute__((aligned(4))) void gm_f_list_4g95sfv_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_4g95sfv F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6j9vtbj();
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
inline __attribute__((aligned(4))) void gm_f_list_4g95sfv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_4g95sfv F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6j9vtbj();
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
inline __attribute__((aligned(4))) void gm_f_new_table_86mol7v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_new_table_86mol7v F;
    void * gm_l0; /* g */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_f_new_data_qpu3e5p((void *)&F.l1, (void *)NULL, cx, NULL, ((uint64_t)8ULL), ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 496));
    GM_ST(uint64_t, (((uint8_t *)&F.l1) + 64), t3);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 112);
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
inline __attribute__((aligned(4))) void gm_f_new_table_86mol7v_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_new_table_86mol7v F;
    void * gm_l0; /* g */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_f_new_data_qpu3e5p_s8bq5vr((void *)&F.l1, (void *)NULL, cx, NULL, ((uint64_t)8ULL), ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 496));
    GM_ST(uint64_t, (((uint8_t *)&F.l1) + 64), t3);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 112);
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
inline __attribute__((aligned(4))) void gm_f_new_table_86mol7v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_new_table_86mol7v F;
    void * gm_l0; /* g */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_f_new_data_qpu3e5p_sso7d0d((void *)&F.l1, (void *)NULL, cx, NULL, ((uint64_t)8ULL), ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 496));
    GM_ST(uint64_t, (((uint8_t *)&F.l1) + 64), t3);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 112);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_pad_to_jsqssjv F;
    void * gm_l0; /* out */
    uint64_t gm_l1; /* align */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        for (;;) {
            void * t5 = gm_l0;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 8));
            uint64_t t7 = gm_l1;
            if (t7 == 0) gm_trap("division by zero", gm_srcppn2t3g9eo6g, 192, 11);
            uint64_t t8 = (uint64_t)(t6 % t7);
            uint8_t t9 = (!(t8 == ((uint64_t)0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                gm_b0_1 t11 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t10, ((uint8_t)0ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_pad_to_jsqssjv F;
    void * gm_l0; /* out */
    uint64_t gm_l1; /* align */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        for (;;) {
            void * t5 = gm_l0;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 8));
            uint64_t t7 = gm_l1;
            if (t7 == 0) gm_trap("division by zero", gm_srcppn2t3g9eo6g, 192, 11);
            uint64_t t8 = (uint64_t)(t6 % t7);
            uint8_t t9 = (!(t8 == ((uint64_t)0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                gm_b0_1 t11 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t10, ((uint8_t)0ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_pad_to_jsqssjv F;
    void * gm_l0; /* out */
    uint64_t gm_l1; /* align */
    GM_STACK_CHECK(&F, 57u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        for (;;) {
            void * t5 = gm_l0;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 8));
            uint64_t t7 = gm_l1;
            if (t7 == 0) gm_trap("division by zero", gm_srcppn2t3g9eo6g, 192, 11);
            uint64_t t8 = (uint64_t)(t6 % t7);
            uint8_t t9 = (!(t8 == ((uint64_t)0ULL)));
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                gm_b0_1 t11 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t10, ((uint8_t)0ULL));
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_ptr_mt_e6bhfsa(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_mt_e6bhfsa F;
    void * gm_l0; /* g */
    GM_STACK_CHECK_SHALLOW(&F, 31u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 496));
    uint8_t t4 = ((t3 == ((uint64_t)4ULL)));
    if (t4) {
        gm_t9qkh0rsooc8d t5;
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)5ULL));
        gm_l1 = t5;
    } else {
        gm_t9qkh0rsooc8d t6;
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)7ULL));
        gm_l1 = t6;
    }
    gm_t9qkh0rsooc8d t7 = gm_l1;
    F.ret = t7;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_boarefp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tthoja965mkca a1) {
    struct gm_fr_push_boarefp F;
    void * gm_l0; /* l */
    gm_tthoja965mkca gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_6j9vtbj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_brhj11j((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tthoja965mkca t15 = gm_l1;
    GM_ST(gm_tthoja965mkca, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_boarefp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tthoja965mkca a1) {
    struct gm_fr_push_boarefp F;
    void * gm_l0; /* l */
    gm_tthoja965mkca gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_6j9vtbj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_brhj11j_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tthoja965mkca t15 = gm_l1;
    GM_ST(gm_tthoja965mkca, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_boarefp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tthoja965mkca a1) {
    struct gm_fr_push_boarefp F;
    void * gm_l0; /* l */
    gm_tthoja965mkca gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_6j9vtbj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_brhj11j_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tthoja965mkca t15 = gm_l1;
    GM_ST(gm_tthoja965mkca, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e52p2vo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_e52p2vo F;
    void * gm_l0; /* l */
    gm_t59653503skif gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_tn8eq1o();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_c672b7u((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e52p2vo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_e52p2vo F;
    void * gm_l0; /* l */
    gm_t59653503skif gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_tn8eq1o();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_c672b7u_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e52p2vo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_e52p2vo F;
    void * gm_l0; /* l */
    gm_t59653503skif gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_tn8eq1o();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_c672b7u_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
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
    gm_f_entry_e31atda_s8bq5vr((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ebdk3sp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttovhfee8mf28 a1, uint32_t a2) {
    struct gm_fr_put_ebdk3sp F;
    void * gm_l0; /* m */
    gm_ttovhfee8mf28 gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_ttovhfee8mf28 t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_r6500i5((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ebdk3sp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttovhfee8mf28 a1, uint32_t a2) {
    struct gm_fr_put_ebdk3sp F;
    void * gm_l0; /* m */
    gm_ttovhfee8mf28 gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_ttovhfee8mf28 t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_r6500i5_s8bq5vr((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_ebdk3sp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ttovhfee8mf28 a1, uint32_t a2) {
    struct gm_fr_put_ebdk3sp F;
    void * gm_l0; /* m */
    gm_ttovhfee8mf28 gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_ttovhfee8mf28 t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_r6500i5_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_brhj11j(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_brhj11j F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_brhj11j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_brhj11j F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_brhj11j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_brhj11j F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c672b7u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_c672b7u F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c672b7u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_c672b7u F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c672b7u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_c672b7u F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_const_9hmlvgl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3, uint64_t a4) {
    struct gm_fr_set_const_9hmlvgl F;
    void * gm_l0; /* b */
    gm_t9qkh0rsooc8d gm_l1; /* mt */
    uint32_t gm_l2; /* a */
    int64_t gm_l3; /* v */
    uint64_t gm_l4; /* off */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint32_t t4 = gm_l2;
    void * t5 = gm_l0;
    int64_t t6 = gm_l3;
    uint32_t t7 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t8 = gm_l4;
    gm_b0_1 t9 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t2, t3, t4, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_const_9hmlvgl_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3, uint64_t a4) {
    struct gm_fr_set_const_9hmlvgl F;
    void * gm_l0; /* b */
    gm_t9qkh0rsooc8d gm_l1; /* mt */
    uint32_t gm_l2; /* a */
    int64_t gm_l3; /* v */
    uint64_t gm_l4; /* off */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint32_t t4 = gm_l2;
    void * t5 = gm_l0;
    int64_t t6 = gm_l3;
    uint32_t t7 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t8 = gm_l4;
    gm_b0_1 t9 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t2, t3, t4, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_const_9hmlvgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint32_t a2, int64_t a3, uint64_t a4) {
    struct gm_fr_set_const_9hmlvgl F;
    void * gm_l0; /* b */
    gm_t9qkh0rsooc8d gm_l1; /* mt */
    uint32_t gm_l2; /* a */
    int64_t gm_l3; /* v */
    uint64_t gm_l4; /* off */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint32_t t4 = gm_l2;
    void * t5 = gm_l0;
    int64_t t6 = gm_l3;
    uint32_t t7 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t8 = gm_l4;
    gm_b0_1 t9 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_data_r64i678(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_set_data_r64i678 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* s */
    void * gm_l3; /* to */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * gm_l4;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    void * t4 = gm_f_data_of_6k6rs7s(t2, t3);
    gm_l4 = t4;
    uint8_t t5 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, ((uint8_t *)&gm_l4));
        gm_l3 = t6;
    } else {
        gm_trap("reached `@unreachable()`", gm_srcppn2t3g9eo6g, 149, 27);
    }
    {
        void * t7 = gm_l3;
        void * t8 = gm_l0;
        gm_tq7l3f0hgmam0 t9;
        gm_f_keep_hraitlt((void *)&t9, (void *)NULL, cx, NULL, t8, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_tq7l3f0hgmam0, ((uint8_t *)t7), t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_data_r64i678_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_set_data_r64i678 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* s */
    void * gm_l3; /* to */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * gm_l4;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    void * t4 = gm_f_data_of_6k6rs7s(t2, t3);
    gm_l4 = t4;
    uint8_t t5 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, ((uint8_t *)&gm_l4));
        gm_l3 = t6;
    } else {
        gm_trap("reached `@unreachable()`", gm_srcppn2t3g9eo6g, 149, 27);
    }
    {
        void * t7 = gm_l3;
        void * t8 = gm_l0;
        gm_tq7l3f0hgmam0 t9;
        gm_f_keep_hraitlt_s8bq5vr((void *)&t9, (void *)NULL, cx, NULL, t8, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_tq7l3f0hgmam0, ((uint8_t *)t7), t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_data_r64i678_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_set_data_r64i678 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* s */
    void * gm_l3; /* to */
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * gm_l4;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    void * t4 = gm_f_data_of_6k6rs7s(t2, t3);
    gm_l4 = t4;
    uint8_t t5 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, ((uint8_t *)&gm_l4));
        gm_l3 = t6;
    } else {
        gm_trap("reached `@unreachable()`", gm_srcppn2t3g9eo6g, 149, 27);
    }
    {
        void * t7 = gm_l3;
        void * t8 = gm_l0;
        gm_tq7l3f0hgmam0 t9;
        gm_f_keep_hraitlt_sso7d0d((void *)&t9, (void *)NULL, cx, NULL, t8, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_tq7l3f0hgmam0, ((uint8_t *)t7), t9);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_na7dscb F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_na7dscb F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_na7dscb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_na7dscb F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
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
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_slot_bytes_lhh2p0m F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint32_t t7 = gm_f_new_slot_0agjbb3((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_slot_addr_46umsoc((void *)NULL, cx, NULL, t2, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_slot_bytes_lhh2p0m F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint32_t t7 = gm_f_new_slot_0agjbb3_s8bq5vr((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_slot_addr_46umsoc_s8bq5vr((void *)NULL, cx, NULL, t2, t7);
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
inline __attribute__((aligned(4))) uint32_t gm_f_slot_bytes_lhh2p0m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_slot_bytes_lhh2p0m F;
    void * gm_l0; /* b */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint32_t t7 = gm_f_new_slot_0agjbb3_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = gm_f_slot_addr_46umsoc_sso7d0d((void *)NULL, cx, NULL, t2, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_start_0o17kvs F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)((((uint8_t *)t2) + 8) + 128);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 88));
    uint64_t t8 = GM_LD(uint64_t, (((((uint8_t *)t6) + 8) + 88) + 8));
    uint32_t t9 = gm_l1;
    if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srcb9ccvcdlp6nm, 441, 5);
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 588));
    GM_ST(uint8_t, ((((uint8_t *)t7) + (uintptr_t)t9 * 88) + 80), t11);
    void * t12 = gm_l0;
    uint32_t t13 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t12) + 584), t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_start_0o17kvs F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)((((uint8_t *)t2) + 8) + 128);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 88));
    uint64_t t8 = GM_LD(uint64_t, (((((uint8_t *)t6) + 8) + 88) + 8));
    uint32_t t9 = gm_l1;
    if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srcb9ccvcdlp6nm, 441, 5);
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 588));
    GM_ST(uint8_t, ((((uint8_t *)t7) + (uintptr_t)t9 * 88) + 80), t11);
    void * t12 = gm_l0;
    uint32_t t13 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t12) + 584), t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_start_0o17kvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_start_0o17kvs F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)((((uint8_t *)t2) + 8) + 128);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 88));
    uint64_t t8 = GM_LD(uint64_t, (((((uint8_t *)t6) + 8) + 88) + 8));
    uint32_t t9 = gm_l1;
    if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_srcb9ccvcdlp6nm, 441, 5);
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 588));
    GM_ST(uint8_t, ((((uint8_t *)t7) + (uintptr_t)t9 * 88) + 80), t11);
    void * t12 = gm_l0;
    uint32_t t13 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t12) + 584), t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) void gm_f_to_i128_o7ud1ue(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_i128_o7ud1ue F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
    gm_f_to_i128_4k46qfq((void *)&(*(gm_ta24rd13gupia *)gm_out), &t2);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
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
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint32_t, v));
}
inline uint64_t gm_hashir8j0sbh1r(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint8_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    return h;
}
__attribute__((aligned(4))) uint32_t gm_f_desc_9mueq6a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_desc_9mueq6a F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* s */
    uint32_t gm_l3; /* s */
    gm_b16_8 gm_l5; /* offs */
    gm_closure gm_l8; /* field */
    gm_tuglhjjmj2g58 gm_l9; /* n */
    uint16_t gm_l10; /* bits */
    gm_t88rcucg1b7uk gm_l11; /* elem */
    uint64_t gm_l12; /* len */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_b16_8 gm_l14; /* elems */
    gm_b16_8 gm_l15; /* names */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* k */
    gm_t88rcucg1b7uk gm_l19; /* e */
    gm_t88rcucg1b7uk gm_l20; /* inner */
    gm_t88rcucg1b7uk gm_l21; /* err */
    gm_t88rcucg1b7uk gm_l22; /* ok */
    uint32_t gm_l23; /* id */
    void * gm_l24; /* def */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* k */
    gm_tcmkompbl09il gm_l30; /* bl */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* k */
    gm_t88rcucg1b7uk gm_l35; /* tag */
    gm_b16_8 gm_l36; /* variants */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    gm_t88rcucg1b7uk gm_l40; /* p */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* name */
    uint32_t gm_l45; /* payload */
    int64_t gm_l46; /* tag */
    gm_closure gm_l49; /* flag */
    GM_STACK_CHECK(&F, 4299u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l50;
    gm_tbccvikg6b96e gm_l51;
    gm_tlehlk3mrhb8h gm_l52;
    gm_tqcc6dmlne11b gm_l53;
    gm_tlcm4lvu3g1a8 gm_l54;
    uint32_t gm_l55;
    uint64_t gm_l56;
    uint8_t gm_l57;
    gm_t8ta482bl6be0 gm_l58;
    gm_t57euh612ligr gm_l59;
    gm_t8ta482bl6be0 gm_l60;
    uint64_t gm_l61;
    uint32_t gm_l62;
    __int128 gm_l63;
    gm_ta24rd13gupia gm_l64;
    uint32_t gm_l65;
    {
        {
            {
                void * t59 = F.l0;
                void * t60 = (void *)(((uint8_t *)t59) + 1368);
                uint32_t t61 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                gm_t9805qtonbsag t62 = gm_f_get_q3uemcr(t60, t61);
                gm_l50 = t62;
                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l50))[4] != 0);
                if (!t63) {
                    goto gm_lb2;
                }
                uint32_t t64 = GM_LD(uint32_t, ((uint8_t *)&gm_l50));
                gm_l2 = t64;
                uint32_t t65 = gm_l2;
                F.ret = t65;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t66 = F.l0;
        void * t67 = (void *)(((uint8_t *)t66) + 16);
        gm_b16_8 t68;
        GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(0));
        void * t69 = F.l0;
        gm_tq7l3f0hgmam0 t70;
        gm_f_new_table_86mol7v((void *)&t70, (void *)NULL, cx, NULL, t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t71 = gm_f_add_data_sjv48vb((void *)NULL, cx, NULL, t67, t68, &t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t71;
        void * t72 = F.l0;
        void * t73 = (void *)(((uint8_t *)t72) + 1368);
        uint32_t t74 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint32_t t75 = gm_l3;
        gm_b0_1 t76 = gm_f_put_33kejrs((void *)NULL, cx, NULL, t73, t74, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t77 = F.l0;
        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)t77) + 496));
        uint64_t t79 = (uint64_t)t78;
        F.l4 = t79;
        void * t80 = F.l0;
        void * t81 = GM_LD(void *, (((uint8_t *)t80) + 8));
        gm_t88rcucg1b7uk t82 = gm_l1;
        gm_f_layout_a5ovnrm((void *)&gm_l51, (void *)NULL, cx, NULL, t81, t82);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 16));
        gm_l5 = t83;
        gm_trqfvmjtt4sij t84;
        gm_f_list_4g95sfv((void *)&t84, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tq5h4r3jav45u t85;
        GM_ST(uint8_t, (uint8_t *)&t85 + 13, 0);
        GM_ST(uint16_t, (uint8_t *)&t85 + 14, 0);
        GM_ST(uint8_t, (uint8_t *)&t85 + 45, 0);
        GM_ST(uint16_t, (uint8_t *)&t85 + 46, 0);
        GM_ST(uint8_t, (uint8_t *)&t85 + 81, 0);
        GM_ST(uint16_t, (uint8_t *)&t85 + 82, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 84, 0);
        GM_ST(uint32_t, ((uint8_t *)&t85 + 0), ((uint32_t)11ULL));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 4), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 8), ((uint32_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t85 + 12), ((uint8_t)0));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 20), ((uint32_t)4294967295ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 24), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 32), ((uint64_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 40), ((uint32_t)4294967295ULL));
        GM_ST(uint8_t, ((uint8_t *)&t85 + 44), ((uint8_t)0));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 48), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 56), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 64), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 72), ((uint64_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t85 + 80), ((uint8_t)0));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t85 + 88), t84);
        F.l6 = t85;
        void * t86 = F.l0;
        gm_tq7l3f0hgmam0 t87;
        gm_f_new_table_86mol7v((void *)&t87, (void *)NULL, cx, NULL, t86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t87;
        gm_closure t88 = ((gm_closure){(void *)gm_f_field_lecbvm8, (void *)&F.h, cx});
        gm_l8 = t88;
        void * t89 = F.l0;
        gm_t88rcucg1b7uk t90 = gm_l1;
        gm_f_kind_of_3jjrs0s((void *)&gm_l52, t89, GM_CONV(gm_csguankko4lmhd, t90));
        {
            {
                {
                    {
                        {
                            uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)0ULL));
                            if (!t92) {
                                goto gm_lb6;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)1ULL));
                            if (!t94) {
                                goto gm_lb7;
                            }
                            goto gm_lb5;
                        }
gm_lb7:;
                        {
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)2ULL));
                            if (!t96) {
                                goto gm_lb8;
                            }
                            goto gm_lb5;
                        }
gm_lb8:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t97 = F.l0;
                    gm_t88rcucg1b7uk t98 = gm_l1;
                    gm_f_num_of_422e9hl((void *)&gm_l53, (void *)NULL, cx, NULL, t97, t98);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t99 = (uint8_t)((((uint8_t *)&gm_l53))[16] != 0);
                    if (t99) {
                        gm_tuglhjjmj2g58 t100 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l53));
                        gm_l9 = t100;
                    } else {
                        gm_trap("reached `@unreachable()`", gm_src1vqcngjdmom7, 270, 33);
                    }
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)0ULL));
                    uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 4));
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 8), t101);
                    uint8_t t102 = GM_LD(uint8_t, ((uint8_t *)&gm_l9));
                    GM_ST(uint8_t, (((uint8_t *)&F.l6) + 12), t102);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)3ULL));
                    if (!t104) {
                        goto gm_lb9;
                    }
                    uint16_t t105 = GM_LD(uint16_t, (((uint8_t *)&gm_l52) + 8));
                    gm_l10 = t105;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)1ULL));
                    uint16_t t106 = gm_l10;
                    uint32_t t107 = (uint32_t)t106;
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 8), t107);
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t109 = (uint8_t)(t108 == ((uint8_t)4ULL));
                    if (!t109) {
                        goto gm_lb10;
                    }
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)2ULL));
                    goto gm_lb3;
                }
gm_lb10:;
                {
                    {
                        {
                            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)8ULL));
                            if (!t111) {
                                goto gm_lb13;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)9ULL));
                            if (!t113) {
                                goto gm_lb14;
                            }
                            goto gm_lb12;
                        }
gm_lb14:;
                        {
                            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)7ULL));
                            if (!t115) {
                                goto gm_lb15;
                            }
                            goto gm_lb12;
                        }
gm_lb15:;
                        {
                            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)16ULL));
                            if (!t117) {
                                goto gm_lb16;
                            }
                            goto gm_lb12;
                        }
gm_lb16:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)3ULL));
                    goto gm_lb3;
                }
gm_lb11:;
            }
            {
                {
                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)10ULL));
                    if (!t119) {
                        goto gm_lb17;
                    }
                    gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l52) + 8) + 4));
                    gm_l11 = t120;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)4ULL));
                    void * t121 = F.l0;
                    gm_t88rcucg1b7uk t122 = gm_l11;
                    uint32_t t123 = gm_f_desc_9mueq6a((void *)NULL, cx, NULL, t121, t122);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 16), t123);
                    goto gm_lb3;
                }
gm_lb17:;
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)11ULL));
                    if (!t125) {
                        goto gm_lb18;
                    }
                    uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                    gm_l12 = t126;
                    gm_t88rcucg1b7uk t127 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l52) + 8) + 8));
                    gm_l13 = t127;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)5ULL));
                    void * t128 = F.l0;
                    gm_t88rcucg1b7uk t129 = gm_l13;
                    uint32_t t130 = gm_f_desc_9mueq6a((void *)NULL, cx, NULL, t128, t129);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 16), t130);
                    uint64_t t131 = gm_l12;
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 24), t131);
                    goto gm_lb3;
                }
gm_lb18:;
                {
                    uint8_t t132 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t133 = (uint8_t)(t132 == ((uint8_t)12ULL));
                    if (!t133) {
                        goto gm_lb19;
                    }
                    gm_b16_8 t134 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 8));
                    gm_l14 = t134;
                    gm_b16_8 t135 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l52) + 8) + 16));
                    gm_l15 = t135;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)6ULL));
                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint8_t t137 = (t136 > ((uint64_t)0ULL));
                    GM_ST(uint8_t, (((uint8_t *)&F.l6) + 44), t137);
                    gm_b16_8 t138 = gm_l14;
                    gm_l16 = t138;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t140 = gm_l17;
                            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t142 = (t140 < t141);
                            if (!t142) {
                                goto gm_lb20;
                            }
                            {
                                uint64_t t143 = gm_l17;
                                void * t144 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t146 = gm_l17;
                                gm_t88rcucg1b7uk t147 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t144) + (uintptr_t)t146 * 4));
                                gm_tlcm4lvu3g1a8 t148;
                                GM_ST(uint32_t, (uint8_t *)&t148 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t148 + 0), t143);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t148 + 8), t147);
                                gm_l54 = t148;
                                {
                                    {
                                        uint64_t t149 = GM_LD(uint64_t, ((uint8_t *)&gm_l54));
                                        gm_l18 = t149;
                                        gm_t88rcucg1b7uk t150 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l54) + 8));
                                        gm_l19 = t150;
                                        gm_closure t151 = gm_l8;
                                        uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t153 = (t152 > ((uint64_t)0ULL));
                                        if (t153) {
                                            void * t154 = F.l0;
                                            void * t155 = (void *)(((uint8_t *)t154) + 16);
                                            void * t156 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            uint64_t t158 = gm_l18;
                                            if ((uintptr_t)t158 >= (uintptr_t)(t157)) gm_trap_index((uintptr_t)t158, t157, gm_src1vqcngjdmom7, 293, 79);
                                            gm_b16_8 t159 = GM_LD(gm_b16_8, (((uint8_t *)t156) + (uintptr_t)t158 * 16));
                                            uint32_t t160 = gm_f_text_6teacsn((void *)NULL, cx, NULL, t155, t159);
                                            if (gm_unw.kind) {
                                                goto gm_ll139;
                                            }
                                            gm_l55 = t160;
                                        } else {
                                            gm_l55 = ((uint32_t)4294967295ULL);
                                        }
                                        uint32_t t161 = gm_l55;
                                        void * t162 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        uint64_t t164 = gm_l18;
                                        if ((uintptr_t)t164 >= (uintptr_t)(t163)) gm_trap_index((uintptr_t)t164, t163, gm_src1vqcngjdmom7, 293, 100);
                                        uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)t162) + (uintptr_t)t164 * 8));
                                        gm_t88rcucg1b7uk t166 = gm_l19;
                                        gm_closure t167 = t151;
                                        gm_node *ccx168 = t167.cx;
                                        gm_node cn169; { gm_node *f = gm_find(cx, 587034433); if (f) { cn169 = *f; cn169.next = ccx168; ccx168 = &cn169; } }
                                        void * t170 = t167.code;
                                        gm_b0_1 t171;
                                        if (GM_PTR_TAGGED(t170)) {
                                            ((void (*)(uint32_t, uint64_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t170))(t161, t165, GM_CONV(gm_csguankko4lmhd, t166));
                                        } else {
                                            t171 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t, gm_t88rcucg1b7uk))t170)(t167.env, ccx168, NULL, t161, t165, t166);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll139;
                                        }
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                    gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 293, 13);
                                }
gm_lb23:;
                            }
gm_lb22:;
                            uint64_t t172 = gm_l17;
                            uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                            gm_l17 = t173;
                        }
                    }
                    goto gm_ls174;
gm_ll139:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb20; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb22; }
                    }
                    goto gm_lad;
gm_ls174:;
gm_lb20:;
                    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint64_t t176 = (uint64_t)t175;
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 32), t176);
                    goto gm_lb3;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)13ULL));
                    if (!t178) {
                        goto gm_lb25;
                    }
                    gm_t88rcucg1b7uk t179 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l52) + 8));
                    gm_l20 = t179;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)7ULL));
                    void * t180 = F.l0;
                    gm_t88rcucg1b7uk t181 = gm_l20;
                    uint32_t t182 = gm_f_desc_9mueq6a((void *)NULL, cx, NULL, t180, t181);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 16), t182);
                    void * t183 = F.l0;
                    void * t184 = GM_LD(void *, (((uint8_t *)t183) + 8));
                    gm_t88rcucg1b7uk t185 = gm_l20;
                    uint8_t t186 = gm_f_is_nullable_pointer_nkie06s(t184, GM_CONV(gm_csguankko4lmhd, t185));
                    if (t186) {
                        gm_l56 = ((uint64_t)4294967295ULL);
                    } else {
                        void * t187 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t188)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t188, gm_src1vqcngjdmom7, 299, 77);
                        uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)t187) + (uintptr_t)((uint64_t)1ULL) * 8));
                        gm_l56 = t189;
                    }
                    uint64_t t190 = gm_l56;
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 48), t190);
                    goto gm_lb3;
                }
gm_lb25:;
                {
                    uint8_t t191 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t192 = (uint8_t)(t191 == ((uint8_t)14ULL));
                    if (!t192) {
                        goto gm_lb26;
                    }
                    gm_t88rcucg1b7uk t193 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l52) + 8));
                    gm_l21 = t193;
                    gm_t88rcucg1b7uk t194 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l52) + 8) + 4));
                    gm_l22 = t194;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)8ULL));
                    void * t195 = F.l0;
                    gm_t88rcucg1b7uk t196 = gm_l22;
                    uint32_t t197 = gm_f_desc_9mueq6a((void *)NULL, cx, NULL, t195, t196);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 16), t197);
                    void * t198 = F.l0;
                    gm_t88rcucg1b7uk t199 = gm_l21;
                    uint32_t t200 = gm_f_desc_9mueq6a((void *)NULL, cx, NULL, t198, t199);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 20), t200);
                    void * t201 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t202)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t202, gm_src1vqcngjdmom7, 305, 28);
                    uint64_t t203 = GM_LD(uint64_t, (((uint8_t *)t201) + (uintptr_t)((uint64_t)0ULL) * 8));
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 56), t203);
                    void * t204 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t205)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t205, gm_src1vqcngjdmom7, 306, 32);
                    uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)t204) + (uintptr_t)((uint64_t)1ULL) * 8));
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 64), t206);
                    goto gm_lb3;
                }
gm_lb26:;
                {
                    uint8_t t207 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t208 = (uint8_t)(t207 == ((uint8_t)17ULL));
                    if (!t208) {
                        goto gm_lb27;
                    }
                    uint32_t t209 = GM_LD(uint32_t, (((uint8_t *)&gm_l52) + 8));
                    gm_l23 = t209;
                    void * t210 = F.l0;
                    void * t211 = GM_LD(void *, (((uint8_t *)t210) + 8));
                    void * t212 = GM_LD(void *, (((uint8_t *)t211) + 1200));
                    uint64_t t213 = GM_LD(uint64_t, ((((uint8_t *)t211) + 1200) + 8));
                    uint32_t t214 = gm_l23;
                    if ((uintptr_t)t214 >= (uintptr_t)(t213)) gm_trap_index((uintptr_t)t214, t213, gm_src1vqcngjdmom7, 309, 21);
                    void * t215 = (void *)(((uint8_t *)t212) + (uintptr_t)t214 * 208);
                    gm_l24 = t215;
                    void * t216 = F.l0;
                    void * t217 = (void *)(((uint8_t *)t216) + 16);
                    void * t218 = gm_l24;
                    gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)t218));
                    uint32_t t220 = gm_f_text_6teacsn((void *)NULL, cx, NULL, t217, t219);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 4), t220);
                    void * t221 = gm_l24;
                    {
                        {
                            uint8_t t222 = GM_LD(uint8_t, ((((uint8_t *)t221) + 24) + 0));
                            uint8_t t223 = (uint8_t)(t222 == ((uint8_t)0ULL));
                            if (!t223) {
                                goto gm_lb29;
                            }
                            memmove(((uint8_t *)&F.l25), ((((uint8_t *)t221) + 24) + 8), 48);
                            uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                            uint64_t t225 = (uint64_t)t224;
                            GM_ST(uint64_t, (((uint8_t *)&F.l6) + 32), t225);
                            {
                                {
                                    uint8_t t226 = (uint8_t)(((((uint8_t *)&F.l25) + 40))[4] != 0);
                                    if (t226) {
                                        goto gm_lb31;
                                    }
                                    gm_l57 = ((uint8_t)1);
                                    goto gm_lb30;
                                }
gm_lb31:;
                                {
                                    gm_l57 = ((uint8_t)0);
                                    goto gm_lb30;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 314, 24);
                            }
gm_lb30:;
                            uint8_t t227 = gm_l57;
                            if (t227) {
                                GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)9ULL));
                                gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&t228));
                                gm_l26 = t229;
                                gm_l27 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t231 = gm_l27;
                                        uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                        uint8_t t233 = (t231 < t232);
                                        if (!t233) {
                                            goto gm_lb33;
                                        }
                                        {
                                            {
                                                uint64_t t234 = gm_l27;
                                                void * t235 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                                uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                uint64_t t237 = gm_l27;
                                                gm_t0mglksrkfa5e t238 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t235) + (uintptr_t)t237 * 40));
                                                GM_ST(uint64_t, ((uint8_t *)&gm_l58 + 0), t234);
                                                GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l58 + 8), t238);
                                            }
                                            {
                                                {
                                                    uint64_t t239 = GM_LD(uint64_t, ((uint8_t *)&gm_l58));
                                                    gm_l28 = t239;
                                                    memmove(((uint8_t *)&F.l29), (((uint8_t *)&gm_l58) + 8), 40);
                                                    gm_closure t240 = gm_l8;
                                                    void * t241 = F.l0;
                                                    void * t242 = (void *)(((uint8_t *)t241) + 16);
                                                    gm_b16_8 t243 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                                                    uint32_t t244 = gm_f_text_6teacsn((void *)NULL, cx, NULL, t242, t243);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll230;
                                                    }
                                                    void * t245 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                                    uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                                    uint64_t t247 = gm_l28;
                                                    if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_src1vqcngjdmom7, 316, 84);
                                                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)t245) + (uintptr_t)t247 * 8));
                                                    gm_t88rcucg1b7uk t249 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l29) + 16));
                                                    gm_closure t250 = t240;
                                                    gm_node *ccx251 = t250.cx;
                                                    gm_node cn252; { gm_node *f = gm_find(cx, 587034433); if (f) { cn252 = *f; cn252.next = ccx251; ccx251 = &cn252; } }
                                                    void * t253 = t250.code;
                                                    gm_b0_1 t254;
                                                    if (GM_PTR_TAGGED(t253)) {
                                                        ((void (*)(uint32_t, uint64_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t253))(t244, t248, GM_CONV(gm_csguankko4lmhd, t249));
                                                    } else {
                                                        t254 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t, gm_t88rcucg1b7uk))t253)(t250.env, ccx251, NULL, t244, t248, t249);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll230;
                                                    }
                                                    goto gm_lb36;
                                                }
gm_lb37:;
                                                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 316, 25);
                                            }
gm_lb36:;
                                        }
gm_lb35:;
                                        uint64_t t255 = gm_l27;
                                        uint64_t t256 = (uint64_t)((uint64_t)t255 + (uint64_t)((uint64_t)1ULL));
                                        gm_l27 = t256;
                                    }
                                }
                                goto gm_ls257;
gm_ll230:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                if (gm_unw.kind == GM_BREAK) {
                                gm_unw.kind = GM_NONE; goto gm_lb33; }
                                if (gm_unw.kind == GM_CONTINUE) {
                                gm_unw.kind = GM_NONE; goto gm_lb35; }
                                }
                                goto gm_lad;
gm_ls257:;
gm_lb33:;
                            } else {
                                void * t258 = F.l0;
                                void * t259 = GM_LD(void *, (((uint8_t *)t258) + 8));
                                gm_t88rcucg1b7uk t260 = gm_l1;
                                gm_f_bits_layout_u6kkccp((void *)&gm_l59, (void *)NULL, cx, NULL, t259, t260);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t261 = (uint8_t)((((uint8_t *)&gm_l59))[24] != 0);
                                if (t261) {
                                    memmove(((uint8_t *)&gm_l30), ((uint8_t *)&gm_l59), 24);
                                } else {
                                    gm_trap("reached `@unreachable()`", gm_src1vqcngjdmom7, 318, 53);
                                }
                                GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)12ULL));
                                void * t262 = F.l0;
                                void * t263 = GM_LD(void *, (((uint8_t *)t262) + 8));
                                gm_t88rcucg1b7uk t264 = gm_l1;
                                uint32_t t265 = gm_f_field_bits_2ktfm1k((void *)NULL, cx, NULL, t263, t264);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint32_t, (((uint8_t *)&F.l6) + 8), t265);
                                gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                gm_b16_8 t267 = GM_LD(gm_b16_8, ((uint8_t *)&t266));
                                gm_l31 = t267;
                                gm_l32 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t269 = gm_l32;
                                        uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint8_t t271 = (t269 < t270);
                                        if (!t271) {
                                            goto gm_lb38;
                                        }
                                        {
                                            {
                                                uint64_t t272 = gm_l32;
                                                void * t273 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                                uint64_t t274 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                uint64_t t275 = gm_l32;
                                                gm_t0mglksrkfa5e t276 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t273) + (uintptr_t)t275 * 40));
                                                GM_ST(uint64_t, ((uint8_t *)&gm_l60 + 0), t272);
                                                GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l60 + 8), t276);
                                            }
                                            {
                                                {
                                                    uint64_t t277 = GM_LD(uint64_t, ((uint8_t *)&gm_l60));
                                                    gm_l33 = t277;
                                                    memmove(((uint8_t *)&F.l34), (((uint8_t *)&gm_l60) + 8), 40);
                                                    gm_closure t278 = gm_l8;
                                                    void * t279 = F.l0;
                                                    void * t280 = (void *)(((uint8_t *)t279) + 16);
                                                    gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
                                                    uint32_t t282 = gm_f_text_6teacsn((void *)NULL, cx, NULL, t280, t281);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll268;
                                                    }
                                                    void * t283 = GM_LD(void *, (((uint8_t *)&gm_l30) + 8));
                                                    uint64_t t284 = GM_LD(uint64_t, ((((uint8_t *)&gm_l30) + 8) + 8));
                                                    uint64_t t285 = gm_l33;
                                                    if ((uintptr_t)t285 >= (uintptr_t)(t284)) gm_trap_index((uintptr_t)t285, t284, gm_src1vqcngjdmom7, 321, 88);
                                                    uint32_t t286 = GM_LD(uint32_t, (((uint8_t *)t283) + (uintptr_t)t285 * 12));
                                                    uint64_t t287 = (uint64_t)t286;
                                                    void * t288 = GM_LD(void *, (((uint8_t *)&gm_l30) + 8));
                                                    uint64_t t289 = GM_LD(uint64_t, ((((uint8_t *)&gm_l30) + 8) + 8));
                                                    uint64_t t290 = gm_l33;
                                                    if ((uintptr_t)t290 >= (uintptr_t)(t289)) gm_trap_index((uintptr_t)t290, t289, gm_src1vqcngjdmom7, 321, 107);
                                                    gm_t88rcucg1b7uk t291 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t288) + (uintptr_t)t290 * 12) + 8));
                                                    gm_closure t292 = t278;
                                                    gm_node *ccx293 = t292.cx;
                                                    gm_node cn294; { gm_node *f = gm_find(cx, 587034433); if (f) { cn294 = *f; cn294.next = ccx293; ccx293 = &cn294; } }
                                                    void * t295 = t292.code;
                                                    gm_b0_1 t296;
                                                    if (GM_PTR_TAGGED(t295)) {
                                                        ((void (*)(uint32_t, uint64_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t295))(t282, t287, GM_CONV(gm_csguankko4lmhd, t291));
                                                    } else {
                                                        t296 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t, gm_t88rcucg1b7uk))t295)(t292.env, ccx293, NULL, t282, t287, t291);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll268;
                                                    }
                                                    goto gm_lb41;
                                                }
gm_lb42:;
                                                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 321, 25);
                                            }
gm_lb41:;
                                        }
gm_lb40:;
                                        uint64_t t297 = gm_l32;
                                        uint64_t t298 = (uint64_t)((uint64_t)t297 + (uint64_t)((uint64_t)1ULL));
                                        gm_l32 = t298;
                                    }
                                }
                                goto gm_ls299;
gm_ll268:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                if (gm_unw.kind == GM_BREAK) {
                                gm_unw.kind = GM_NONE; goto gm_lb38; }
                                if (gm_unw.kind == GM_CONTINUE) {
                                gm_unw.kind = GM_NONE; goto gm_lb40; }
                                }
                                goto gm_lad;
gm_ls299:;
gm_lb38:;
                            }
                            goto gm_lb28;
                        }
gm_lb29:;
                        {
                            uint8_t t300 = GM_LD(uint8_t, ((((uint8_t *)t221) + 24) + 0));
                            uint8_t t301 = (uint8_t)(t300 == ((uint8_t)1ULL));
                            if (!t301) {
                                goto gm_lb43;
                            }
                            gm_t88rcucg1b7uk t302 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t221) + 24) + 8));
                            gm_l35 = t302;
                            gm_b16_8 t303 = GM_LD(gm_b16_8, (((((uint8_t *)t221) + 24) + 8) + 8));
                            gm_l36 = t303;
                            GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)10ULL));
                            void * t304 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t305)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t305, gm_src1vqcngjdmom7, 326, 36);
                            uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)t304) + (uintptr_t)((uint64_t)0ULL) * 8));
                            GM_ST(uint64_t, (((uint8_t *)&F.l6) + 56), t306);
                            uint64_t t307 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint8_t t308 = (t307 > ((uint64_t)1ULL));
                            if (t308) {
                                void * t309 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)t309) + (uintptr_t)((uint64_t)1ULL) * 8));
                                gm_l61 = t311;
                            } else {
                                gm_l61 = ((uint64_t)0ULL);
                            }
                            uint64_t t312 = gm_l61;
                            GM_ST(uint64_t, (((uint8_t *)&F.l6) + 64), t312);
                            void * t313 = F.l0;
                            gm_t88rcucg1b7uk t314 = gm_l35;
                            uint64_t t315 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t313, t314);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint64_t, (((uint8_t *)&F.l6) + 72), t315);
                            void * t316 = F.l0;
                            void * t317 = GM_LD(void *, (((uint8_t *)t316) + 8));
                            gm_t88rcucg1b7uk t318 = gm_l35;
                            uint32_t t319 = gm_f_field_bits_2ktfm1k((void *)NULL, cx, NULL, t317, t318);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint32_t, (((uint8_t *)&F.l6) + 8), t319);
                            void * t320 = F.l0;
                            void * t321 = GM_LD(void *, (((uint8_t *)t320) + 8));
                            void * t322 = (void *)(((uint8_t *)t321) + 8);
                            gm_t88rcucg1b7uk t323 = gm_l35;
                            uint8_t t324 = gm_f_is_signed_integer_s66djm7(t322, GM_CONV(gm_csguankko4lmhd, t323));
                            GM_ST(uint8_t, (((uint8_t *)&F.l6) + 80), t324);
                            gm_b16_8 t325 = gm_l36;
                            gm_l37 = t325;
                            gm_l38 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t327 = gm_l38;
                                    uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                    uint8_t t329 = (t327 < t328);
                                    if (!t329) {
                                        goto gm_lb44;
                                    }
                                    {
                                        void * t330 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                        uint64_t t331 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                        uint64_t t332 = gm_l38;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l39), (((uint8_t *)t330) + (uintptr_t)t332 * 72), 72);
                                                }
                                                {
                                                    void * t333 = (void *)(((uint8_t *)&F.l6) + 88);
                                                    void * t334 = F.l0;
                                                    void * t335 = (void *)(((uint8_t *)t334) + 16);
                                                    gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
                                                    uint32_t t337 = gm_f_text_6teacsn((void *)NULL, cx, NULL, t335, t336);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll326;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t338 = (uint8_t)(((((uint8_t *)&F.l39) + 16))[4] != 0);
                                                            if (!t338) {
                                                                goto gm_lb50;
                                                            }
                                                            gm_t88rcucg1b7uk t339 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l39) + 16));
                                                            gm_l40 = t339;
                                                            void * t340 = F.l0;
                                                            gm_t88rcucg1b7uk t341 = gm_l40;
                                                            uint32_t t342 = gm_f_desc_9mueq6a((void *)NULL, cx, NULL, t340, t341);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll326;
                                                            }
                                                            gm_l62 = t342;
                                                            goto gm_lb49;
                                                        }
gm_lb50:;
                                                        gm_l62 = ((uint32_t)4294967295ULL);
                                                    }
gm_lb49:;
                                                    uint32_t t343 = gm_l62;
                                                    gm_tbil905j7kv47 t344 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l39) + 24));
                                                    gm_f_to_i128_o7ud1ue((void *)&gm_l64, &t344);
                                                    uint8_t t345 = (uint8_t)((((uint8_t *)&gm_l64))[16] != 0);
                                                    if (t345) {
                                                        __int128 t346 = GM_LD(__int128, ((uint8_t *)&gm_l64));
                                                        gm_l63 = t346;
                                                    } else {
                                                        gm_l63 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                                    }
                                                    __int128 t347 = gm_l63;
                                                    int64_t t348 = (int64_t)t347;
                                                    gm_tthoja965mkca t349;
                                                    GM_ST(uint32_t, ((uint8_t *)&t349 + 0), t337);
                                                    GM_ST(uint32_t, ((uint8_t *)&t349 + 4), t343);
                                                    GM_ST(int64_t, ((uint8_t *)&t349 + 8), t348);
                                                    gm_b0_1 t350 = gm_f_push_boarefp((void *)NULL, cx, NULL, t333, t349);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll326;
                                                    }
                                                }
                                                goto gm_lb47;
                                            }
gm_lb48:;
                                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 331, 21);
                                        }
gm_lb47:;
                                    }
gm_lb46:;
                                    uint64_t t351 = gm_l38;
                                    uint64_t t352 = (uint64_t)((uint64_t)t351 + (uint64_t)((uint64_t)1ULL));
                                    gm_l38 = t352;
                                }
                            }
                            goto gm_ls353;
gm_ll326:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb44; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb46; }
                            }
                            goto gm_lad;
gm_ls353:;
gm_lb44:;
                            goto gm_lb28;
                        }
gm_lb43:;
                        {
                            uint8_t t354 = GM_LD(uint8_t, ((((uint8_t *)t221) + 24) + 0));
                            uint8_t t355 = (uint8_t)(t354 == ((uint8_t)2ULL));
                            if (!t355) {
                                goto gm_lb51;
                            }
                            void * t356 = F.l0;
                            void * t357 = (void *)(((uint8_t *)t356) + 16);
                            void * t358 = gm_l24;
                            gm_b16_8 t359 = GM_LD(gm_b16_8, ((uint8_t *)t358));
                            gm_tnpifv20irnph t360;
                            GM_ST(gm_b16_8, ((uint8_t *)&t360 + 0), t359);
                            gm_b16_8 t361 = gm_f_format_gkjg5ld((void *)NULL, cx, NULL, t360);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t362 = GM_LD(gm_b16_8, ((uint8_t *)&t361));
                            uint32_t t363 = gm_f_text_6teacsn((void *)NULL, cx, NULL, t357, t362);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint32_t, (((uint8_t *)&F.l6) + 4), t363);
                            goto gm_lb28;
                        }
gm_lb51:;
                        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 311, 13);
                    }
gm_lb28:;
                    goto gm_lb3;
                }
gm_lb27:;
            }
            {
                {
                    void * t364 = F.l0;
                    void * t365 = (void *)(((uint8_t *)t364) + 16);
                    void * t366 = F.l0;
                    void * t367 = GM_LD(void *, (((uint8_t *)t366) + 8));
                    void * t368 = (void *)(((uint8_t *)t367) + 8);
                    gm_t88rcucg1b7uk t369 = gm_l1;
                    gm_b16_8 t370 = gm_f_show_kmjeh8s((void *)NULL, cx, NULL, t368, t369);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t371;
                    GM_ST(gm_b16_8, ((uint8_t *)&t371 + 0), t370);
                    gm_b16_8 t372 = gm_f_format_gkjg5ld((void *)NULL, cx, NULL, t371);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t373 = GM_LD(gm_b16_8, ((uint8_t *)&t372));
                    uint32_t t374 = gm_f_text_6teacsn((void *)NULL, cx, NULL, t365, t373);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 4), t374);
                    goto gm_lb3;
                }
gm_lb52:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 268, 5);
            }
        }
gm_lb3:;
    }
    {
        uint64_t t375 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 32));
        uint8_t t376 = (t375 > ((uint64_t)0ULL));
        if (t376) {
            void * t377 = F.l0;
            uint32_t t378 = gm_f_shared_245c429((void *)NULL, cx, NULL, t377, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l7)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint32_t, (((uint8_t *)&F.l6) + 40), t378);
        }
        void * t379 = F.l0;
        gm_tq7l3f0hgmam0 t380;
        gm_f_new_table_86mol7v((void *)&t380, (void *)NULL, cx, NULL, t379);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l41 = t380;
        gm_b16_8 t381 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 88));
        gm_l42 = t381;
        gm_l43 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t383 = gm_l43;
                uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                uint8_t t385 = (t383 < t384);
                if (!t385) {
                    goto gm_lb53;
                }
                {
                    void * t386 = GM_LD(void *, ((uint8_t *)&gm_l42));
                    uint64_t t387 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                    uint64_t t388 = gm_l43;
                    {
                        {
                            uint32_t t389 = GM_LD(uint32_t, (((uint8_t *)t386) + (uintptr_t)t388 * 16));
                            gm_l44 = t389;
                            uint32_t t390 = GM_LD(uint32_t, ((((uint8_t *)t386) + (uintptr_t)t388 * 16) + 4));
                            gm_l45 = t390;
                            int64_t t391 = GM_LD(int64_t, ((((uint8_t *)t386) + (uintptr_t)t388 * 16) + 8));
                            gm_l46 = t391;
                            void * t392 = (void *)((uint8_t *)&F.l41);
                            uint32_t t393 = gm_l44;
                            gm_b0_1 t394 = gm_f_put_ptr_75mt4gg((void *)NULL, cx, NULL, t392, t393, ((int64_t)0LL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            void * t395 = (void *)((uint8_t *)&F.l41);
                            gm_b0_1 t396 = gm_f_pad_to_jsqssjv((void *)NULL, cx, NULL, t395, ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            void * t397 = (void *)((uint8_t *)&F.l41);
                            int64_t t398 = gm_l46;
                            uint64_t t399;
                            memset(&t399, 0, sizeof t399); memcpy(&t399, ((uint8_t *)&t398), sizeof t399 < 8 ? sizeof t399 : 8);
                            gm_b0_1 t400 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t397, t399, ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            void * t401 = (void *)((uint8_t *)&F.l41);
                            uint32_t t402 = gm_l45;
                            gm_b0_1 t403 = gm_f_put_ptr_75mt4gg((void *)NULL, cx, NULL, t401, t402, ((int64_t)0LL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            void * t404 = (void *)((uint8_t *)&F.l41);
                            gm_b0_1 t405 = gm_f_pad_to_jsqssjv((void *)NULL, cx, NULL, t404, ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            goto gm_lb56;
                        }
gm_lb57:;
                        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 340, 5);
                    }
gm_lb56:;
                }
gm_lb55:;
                uint64_t t406 = gm_l43;
                uint64_t t407 = (uint64_t)((uint64_t)t406 + (uint64_t)((uint64_t)1ULL));
                gm_l43 = t407;
            }
        }
        goto gm_ls408;
gm_ll382:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb53; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb55; }
        }
        goto gm_lad;
gm_ls408:;
gm_lb53:;
        void * t409 = F.l0;
        gm_tq7l3f0hgmam0 t410;
        gm_f_new_table_86mol7v((void *)&t410, (void *)NULL, cx, NULL, t409);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l47 = t410;
        void * t411 = (void *)((uint8_t *)&F.l47);
        F.l48 = t411;
        gm_closure t412 = ((gm_closure){(void *)gm_f_flag_j159tko, (void *)&F.h, cx});
        gm_l49 = t412;
        void * t413 = F.l48;
        uint32_t t414 = GM_LD(uint32_t, ((uint8_t *)&F.l6));
        uint64_t t415 = (uint64_t)t414;
        gm_b0_1 t416 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t413, t415, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t417 = F.l48;
        void * t418 = F.l0;
        gm_t88rcucg1b7uk t419 = gm_l1;
        uint64_t t420 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t418, t419);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t421 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t417, t420, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t422 = F.l48;
        void * t423 = F.l0;
        gm_t88rcucg1b7uk t424 = gm_l1;
        uint64_t t425 = gm_f_align_of_jdv3811((void *)NULL, cx, NULL, t423, t424);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t426 = F.l4;
        gm_b0_1 t427 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t422, t425, t426);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t428 = (void *)((uint8_t *)&F.l47);
        uint32_t t429 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 4));
        gm_b0_1 t430 = gm_f_put_ptr_75mt4gg((void *)NULL, cx, NULL, t428, t429, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t431 = F.l48;
        uint32_t t432 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 8));
        uint64_t t433 = (uint64_t)t432;
        gm_b0_1 t434 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t431, t433, ((uint64_t)2ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t435 = gm_l49;
        uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 12));
        gm_closure t437 = t435;
        gm_node *ccx438 = t437.cx;
        gm_node cn439; { gm_node *f = gm_find(cx, 587034433); if (f) { cn439 = *f; cn439.next = ccx438; ccx438 = &cn439; } }
        void * t440 = t437.code;
        gm_b0_1 t441;
        if (GM_PTR_TAGGED(t440)) {
            ((void (*)(uint8_t))GM_PTR_UNTAG(t440))(t436);
        } else {
            t441 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))t440)(t437.env, ccx438, NULL, t436);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t442 = F.l48;
        uint64_t t443 = F.l4;
        gm_b0_1 t444 = gm_f_pad_to_jsqssjv((void *)NULL, cx, NULL, t442, t443);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t445 = (void *)((uint8_t *)&F.l47);
        uint32_t t446 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 16));
        gm_b0_1 t447 = gm_f_put_ptr_75mt4gg((void *)NULL, cx, NULL, t445, t446, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t448 = (void *)((uint8_t *)&F.l47);
        uint32_t t449 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 20));
        gm_b0_1 t450 = gm_f_put_ptr_75mt4gg((void *)NULL, cx, NULL, t448, t449, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t451 = F.l48;
        gm_b0_1 t452 = gm_f_pad_to_jsqssjv((void *)NULL, cx, NULL, t451, ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t453 = F.l48;
        uint64_t t454 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 24));
        gm_b0_1 t455 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t453, t454, ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t456 = F.l48;
        uint64_t t457 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 32));
        uint64_t t458 = F.l4;
        gm_b0_1 t459 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t456, t457, t458);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t460 = (void *)((uint8_t *)&F.l47);
        uint32_t t461 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 40));
        gm_b0_1 t462 = gm_f_put_ptr_75mt4gg((void *)NULL, cx, NULL, t460, t461, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t463 = gm_l49;
        uint8_t t464 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 44));
        gm_closure t465 = t463;
        gm_node *ccx466 = t465.cx;
        gm_node cn467; { gm_node *f = gm_find(cx, 587034433); if (f) { cn467 = *f; cn467.next = ccx466; ccx466 = &cn467; } }
        void * t468 = t465.code;
        gm_b0_1 t469;
        if (GM_PTR_TAGGED(t468)) {
            ((void (*)(uint8_t))GM_PTR_UNTAG(t468))(t464);
        } else {
            t469 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))t468)(t465.env, ccx466, NULL, t464);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t470 = F.l48;
        gm_b0_1 t471 = gm_f_pad_to_jsqssjv((void *)NULL, cx, NULL, t470, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t472 = F.l48;
        uint64_t t473 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 48));
        gm_b0_1 t474 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t472, t473, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t475 = F.l48;
        uint64_t t476 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 56));
        gm_b0_1 t477 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t475, t476, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t478 = F.l48;
        uint64_t t479 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 64));
        gm_b0_1 t480 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t478, t479, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t481 = F.l48;
        uint64_t t482 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 72));
        if (!((uint64_t)(t482) <= 255ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 368, 14);
        uint8_t t483 = (uint8_t)t482;
        gm_b0_1 t484 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t481, t483);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t485 = gm_l49;
        uint8_t t486 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 80));
        gm_closure t487 = t485;
        gm_node *ccx488 = t487.cx;
        gm_node cn489; { gm_node *f = gm_find(cx, 587034433); if (f) { cn489 = *f; cn489.next = ccx488; ccx488 = &cn489; } }
        void * t490 = t487.code;
        gm_b0_1 t491;
        if (GM_PTR_TAGGED(t490)) {
            ((void (*)(uint8_t))GM_PTR_UNTAG(t490))(t486);
        } else {
            t491 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))t490)(t487.env, ccx488, NULL, t486);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t492 = F.l48;
        gm_b0_1 t493 = gm_f_pad_to_jsqssjv((void *)NULL, cx, NULL, t492, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t494 = F.l48;
        uint64_t t495 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 88) + 8));
        uint64_t t496 = (uint64_t)t495;
        gm_b0_1 t497 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t494, t496, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t498 = (void *)((uint8_t *)&F.l47);
        uint64_t t499 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 88) + 8));
        uint8_t t500 = ((t499 == ((uint64_t)0ULL)));
        if (t500) {
            gm_l65 = ((uint32_t)4294967295ULL);
        } else {
            void * t501 = F.l0;
            uint32_t t502 = gm_f_shared_245c429((void *)NULL, cx, NULL, t501, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l41)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l65 = t502;
        }
        uint32_t t503 = gm_l65;
        gm_b0_1 t504 = gm_f_put_ptr_75mt4gg((void *)NULL, cx, NULL, t498, t503, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t505 = F.l0;
        void * t506 = (void *)(((uint8_t *)t505) + 16);
        uint32_t t507 = gm_l3;
        gm_b0_1 t508 = gm_f_set_data_r64i678((void *)NULL, cx, NULL, t506, t507, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l47)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t509 = gm_l3;
        F.ret = t509;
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
__attribute__((aligned(4))) uint32_t gm_f_desc_9mueq6a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_desc_9mueq6a F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* s */
    uint32_t gm_l3; /* s */
    gm_b16_8 gm_l5; /* offs */
    gm_closure gm_l8; /* field */
    gm_tuglhjjmj2g58 gm_l9; /* n */
    uint16_t gm_l10; /* bits */
    gm_t88rcucg1b7uk gm_l11; /* elem */
    uint64_t gm_l12; /* len */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_b16_8 gm_l14; /* elems */
    gm_b16_8 gm_l15; /* names */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* k */
    gm_t88rcucg1b7uk gm_l19; /* e */
    gm_t88rcucg1b7uk gm_l20; /* inner */
    gm_t88rcucg1b7uk gm_l21; /* err */
    gm_t88rcucg1b7uk gm_l22; /* ok */
    uint32_t gm_l23; /* id */
    void * gm_l24; /* def */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* k */
    gm_tcmkompbl09il gm_l30; /* bl */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* k */
    gm_t88rcucg1b7uk gm_l35; /* tag */
    gm_b16_8 gm_l36; /* variants */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    gm_t88rcucg1b7uk gm_l40; /* p */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* name */
    uint32_t gm_l45; /* payload */
    int64_t gm_l46; /* tag */
    gm_closure gm_l49; /* flag */
    GM_STACK_CHECK(&F, 4299u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l50;
    gm_tbccvikg6b96e gm_l51;
    gm_tlehlk3mrhb8h gm_l52;
    gm_tqcc6dmlne11b gm_l53;
    gm_tlcm4lvu3g1a8 gm_l54;
    uint32_t gm_l55;
    uint64_t gm_l56;
    uint8_t gm_l57;
    gm_t8ta482bl6be0 gm_l58;
    gm_t57euh612ligr gm_l59;
    gm_t8ta482bl6be0 gm_l60;
    uint64_t gm_l61;
    uint32_t gm_l62;
    __int128 gm_l63;
    gm_ta24rd13gupia gm_l64;
    uint32_t gm_l65;
    {
        {
            {
                void * t59 = F.l0;
                void * t60 = (void *)(((uint8_t *)t59) + 1368);
                uint32_t t61 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                gm_t9805qtonbsag t62 = gm_f_get_q3uemcr(t60, t61);
                gm_l50 = t62;
                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l50))[4] != 0);
                if (!t63) {
                    goto gm_lb2;
                }
                uint32_t t64 = GM_LD(uint32_t, ((uint8_t *)&gm_l50));
                gm_l2 = t64;
                uint32_t t65 = gm_l2;
                F.ret = t65;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t66 = F.l0;
        void * t67 = (void *)(((uint8_t *)t66) + 16);
        gm_b16_8 t68;
        GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(0));
        void * t69 = F.l0;
        gm_tq7l3f0hgmam0 t70;
        gm_f_new_table_86mol7v_s8bq5vr((void *)&t70, (void *)NULL, cx, NULL, t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t71 = gm_f_add_data_sjv48vb_s8bq5vr((void *)NULL, cx, NULL, t67, t68, &t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t71;
        void * t72 = F.l0;
        void * t73 = (void *)(((uint8_t *)t72) + 1368);
        uint32_t t74 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint32_t t75 = gm_l3;
        gm_b0_1 t76 = gm_f_put_33kejrs_s8bq5vr((void *)NULL, cx, NULL, t73, t74, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t77 = F.l0;
        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)t77) + 496));
        uint64_t t79 = (uint64_t)t78;
        F.l4 = t79;
        void * t80 = F.l0;
        void * t81 = GM_LD(void *, (((uint8_t *)t80) + 8));
        gm_t88rcucg1b7uk t82 = gm_l1;
        gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l51, (void *)NULL, cx, NULL, t81, t82);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 16));
        gm_l5 = t83;
        gm_trqfvmjtt4sij t84;
        gm_f_list_4g95sfv_s8bq5vr((void *)&t84, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tq5h4r3jav45u t85;
        GM_ST(uint8_t, (uint8_t *)&t85 + 13, 0);
        GM_ST(uint16_t, (uint8_t *)&t85 + 14, 0);
        GM_ST(uint8_t, (uint8_t *)&t85 + 45, 0);
        GM_ST(uint16_t, (uint8_t *)&t85 + 46, 0);
        GM_ST(uint8_t, (uint8_t *)&t85 + 81, 0);
        GM_ST(uint16_t, (uint8_t *)&t85 + 82, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 84, 0);
        GM_ST(uint32_t, ((uint8_t *)&t85 + 0), ((uint32_t)11ULL));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 4), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 8), ((uint32_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t85 + 12), ((uint8_t)0));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 20), ((uint32_t)4294967295ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 24), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 32), ((uint64_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 40), ((uint32_t)4294967295ULL));
        GM_ST(uint8_t, ((uint8_t *)&t85 + 44), ((uint8_t)0));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 48), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 56), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 64), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 72), ((uint64_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t85 + 80), ((uint8_t)0));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t85 + 88), t84);
        F.l6 = t85;
        void * t86 = F.l0;
        gm_tq7l3f0hgmam0 t87;
        gm_f_new_table_86mol7v_s8bq5vr((void *)&t87, (void *)NULL, cx, NULL, t86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t87;
        gm_closure t88 = ((gm_closure){(void *)gm_f_field_lecbvm8, (void *)&F.h, cx});
        gm_l8 = t88;
        void * t89 = F.l0;
        gm_t88rcucg1b7uk t90 = gm_l1;
        gm_f_kind_of_3jjrs0s((void *)&gm_l52, t89, GM_CONV(gm_csguankko4lmhd, t90));
        {
            {
                {
                    {
                        {
                            uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)0ULL));
                            if (!t92) {
                                goto gm_lb6;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)1ULL));
                            if (!t94) {
                                goto gm_lb7;
                            }
                            goto gm_lb5;
                        }
gm_lb7:;
                        {
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)2ULL));
                            if (!t96) {
                                goto gm_lb8;
                            }
                            goto gm_lb5;
                        }
gm_lb8:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t97 = F.l0;
                    gm_t88rcucg1b7uk t98 = gm_l1;
                    gm_f_num_of_422e9hl_s8bq5vr((void *)&gm_l53, (void *)NULL, cx, NULL, t97, t98);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t99 = (uint8_t)((((uint8_t *)&gm_l53))[16] != 0);
                    if (t99) {
                        gm_tuglhjjmj2g58 t100 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l53));
                        gm_l9 = t100;
                    } else {
                        gm_trap("reached `@unreachable()`", gm_src1vqcngjdmom7, 270, 33);
                    }
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)0ULL));
                    uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 4));
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 8), t101);
                    uint8_t t102 = GM_LD(uint8_t, ((uint8_t *)&gm_l9));
                    GM_ST(uint8_t, (((uint8_t *)&F.l6) + 12), t102);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)3ULL));
                    if (!t104) {
                        goto gm_lb9;
                    }
                    uint16_t t105 = GM_LD(uint16_t, (((uint8_t *)&gm_l52) + 8));
                    gm_l10 = t105;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)1ULL));
                    uint16_t t106 = gm_l10;
                    uint32_t t107 = (uint32_t)t106;
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 8), t107);
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t109 = (uint8_t)(t108 == ((uint8_t)4ULL));
                    if (!t109) {
                        goto gm_lb10;
                    }
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)2ULL));
                    goto gm_lb3;
                }
gm_lb10:;
                {
                    {
                        {
                            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)8ULL));
                            if (!t111) {
                                goto gm_lb13;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)9ULL));
                            if (!t113) {
                                goto gm_lb14;
                            }
                            goto gm_lb12;
                        }
gm_lb14:;
                        {
                            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)7ULL));
                            if (!t115) {
                                goto gm_lb15;
                            }
                            goto gm_lb12;
                        }
gm_lb15:;
                        {
                            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)16ULL));
                            if (!t117) {
                                goto gm_lb16;
                            }
                            goto gm_lb12;
                        }
gm_lb16:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)3ULL));
                    goto gm_lb3;
                }
gm_lb11:;
            }
            {
                {
                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)10ULL));
                    if (!t119) {
                        goto gm_lb17;
                    }
                    gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l52) + 8) + 4));
                    gm_l11 = t120;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)4ULL));
                    void * t121 = F.l0;
                    gm_t88rcucg1b7uk t122 = gm_l11;
                    uint32_t t123 = gm_f_desc_9mueq6a_s8bq5vr((void *)NULL, cx, NULL, t121, t122);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 16), t123);
                    goto gm_lb3;
                }
gm_lb17:;
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)11ULL));
                    if (!t125) {
                        goto gm_lb18;
                    }
                    uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                    gm_l12 = t126;
                    gm_t88rcucg1b7uk t127 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l52) + 8) + 8));
                    gm_l13 = t127;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)5ULL));
                    void * t128 = F.l0;
                    gm_t88rcucg1b7uk t129 = gm_l13;
                    uint32_t t130 = gm_f_desc_9mueq6a_s8bq5vr((void *)NULL, cx, NULL, t128, t129);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 16), t130);
                    uint64_t t131 = gm_l12;
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 24), t131);
                    goto gm_lb3;
                }
gm_lb18:;
                {
                    uint8_t t132 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t133 = (uint8_t)(t132 == ((uint8_t)12ULL));
                    if (!t133) {
                        goto gm_lb19;
                    }
                    gm_b16_8 t134 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 8));
                    gm_l14 = t134;
                    gm_b16_8 t135 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l52) + 8) + 16));
                    gm_l15 = t135;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)6ULL));
                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint8_t t137 = (t136 > ((uint64_t)0ULL));
                    GM_ST(uint8_t, (((uint8_t *)&F.l6) + 44), t137);
                    gm_b16_8 t138 = gm_l14;
                    gm_l16 = t138;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t140 = gm_l17;
                            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t142 = (t140 < t141);
                            if (!t142) {
                                goto gm_lb20;
                            }
                            {
                                uint64_t t143 = gm_l17;
                                void * t144 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t146 = gm_l17;
                                gm_t88rcucg1b7uk t147 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t144) + (uintptr_t)t146 * 4));
                                gm_tlcm4lvu3g1a8 t148;
                                GM_ST(uint32_t, (uint8_t *)&t148 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t148 + 0), t143);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t148 + 8), t147);
                                gm_l54 = t148;
                                {
                                    {
                                        uint64_t t149 = GM_LD(uint64_t, ((uint8_t *)&gm_l54));
                                        gm_l18 = t149;
                                        gm_t88rcucg1b7uk t150 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l54) + 8));
                                        gm_l19 = t150;
                                        gm_closure t151 = gm_l8;
                                        uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t153 = (t152 > ((uint64_t)0ULL));
                                        if (t153) {
                                            void * t154 = F.l0;
                                            void * t155 = (void *)(((uint8_t *)t154) + 16);
                                            void * t156 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            uint64_t t158 = gm_l18;
                                            if ((uintptr_t)t158 >= (uintptr_t)(t157)) gm_trap_index((uintptr_t)t158, t157, gm_src1vqcngjdmom7, 293, 79);
                                            gm_b16_8 t159 = GM_LD(gm_b16_8, (((uint8_t *)t156) + (uintptr_t)t158 * 16));
                                            uint32_t t160 = gm_f_text_6teacsn_s8bq5vr((void *)NULL, cx, NULL, t155, t159);
                                            if (gm_unw.kind) {
                                                goto gm_ll139;
                                            }
                                            gm_l55 = t160;
                                        } else {
                                            gm_l55 = ((uint32_t)4294967295ULL);
                                        }
                                        uint32_t t161 = gm_l55;
                                        void * t162 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        uint64_t t164 = gm_l18;
                                        if ((uintptr_t)t164 >= (uintptr_t)(t163)) gm_trap_index((uintptr_t)t164, t163, gm_src1vqcngjdmom7, 293, 100);
                                        uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)t162) + (uintptr_t)t164 * 8));
                                        gm_t88rcucg1b7uk t166 = gm_l19;
                                        gm_closure t167 = t151;
                                        gm_node *ccx168 = t167.cx;
                                        gm_node cn169; { gm_node *f = gm_find(cx, 587034433); if (f) { cn169 = *f; cn169.next = ccx168; ccx168 = &cn169; } }
                                        void * t170 = t167.code;
                                        gm_b0_1 t171;
                                        if (GM_PTR_TAGGED(t170)) {
                                            ((void (*)(uint32_t, uint64_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t170))(t161, t165, GM_CONV(gm_csguankko4lmhd, t166));
                                        } else {
                                            t171 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t, gm_t88rcucg1b7uk))t170)(t167.env, ccx168, NULL, t161, t165, t166);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll139;
                                        }
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                    gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 293, 13);
                                }
gm_lb23:;
                            }
gm_lb22:;
                            uint64_t t172 = gm_l17;
                            uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                            gm_l17 = t173;
                        }
                    }
                    goto gm_ls174;
gm_ll139:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb20; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb22; }
                    }
                    goto gm_lad;
gm_ls174:;
gm_lb20:;
                    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint64_t t176 = (uint64_t)t175;
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 32), t176);
                    goto gm_lb3;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)13ULL));
                    if (!t178) {
                        goto gm_lb25;
                    }
                    gm_t88rcucg1b7uk t179 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l52) + 8));
                    gm_l20 = t179;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)7ULL));
                    void * t180 = F.l0;
                    gm_t88rcucg1b7uk t181 = gm_l20;
                    uint32_t t182 = gm_f_desc_9mueq6a_s8bq5vr((void *)NULL, cx, NULL, t180, t181);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 16), t182);
                    void * t183 = F.l0;
                    void * t184 = GM_LD(void *, (((uint8_t *)t183) + 8));
                    gm_t88rcucg1b7uk t185 = gm_l20;
                    uint8_t t186 = gm_f_is_nullable_pointer_nkie06s(t184, GM_CONV(gm_csguankko4lmhd, t185));
                    if (t186) {
                        gm_l56 = ((uint64_t)4294967295ULL);
                    } else {
                        void * t187 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t188)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t188, gm_src1vqcngjdmom7, 299, 77);
                        uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)t187) + (uintptr_t)((uint64_t)1ULL) * 8));
                        gm_l56 = t189;
                    }
                    uint64_t t190 = gm_l56;
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 48), t190);
                    goto gm_lb3;
                }
gm_lb25:;
                {
                    uint8_t t191 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t192 = (uint8_t)(t191 == ((uint8_t)14ULL));
                    if (!t192) {
                        goto gm_lb26;
                    }
                    gm_t88rcucg1b7uk t193 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l52) + 8));
                    gm_l21 = t193;
                    gm_t88rcucg1b7uk t194 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l52) + 8) + 4));
                    gm_l22 = t194;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)8ULL));
                    void * t195 = F.l0;
                    gm_t88rcucg1b7uk t196 = gm_l22;
                    uint32_t t197 = gm_f_desc_9mueq6a_s8bq5vr((void *)NULL, cx, NULL, t195, t196);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 16), t197);
                    void * t198 = F.l0;
                    gm_t88rcucg1b7uk t199 = gm_l21;
                    uint32_t t200 = gm_f_desc_9mueq6a_s8bq5vr((void *)NULL, cx, NULL, t198, t199);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 20), t200);
                    void * t201 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t202)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t202, gm_src1vqcngjdmom7, 305, 28);
                    uint64_t t203 = GM_LD(uint64_t, (((uint8_t *)t201) + (uintptr_t)((uint64_t)0ULL) * 8));
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 56), t203);
                    void * t204 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t205)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t205, gm_src1vqcngjdmom7, 306, 32);
                    uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)t204) + (uintptr_t)((uint64_t)1ULL) * 8));
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 64), t206);
                    goto gm_lb3;
                }
gm_lb26:;
                {
                    uint8_t t207 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t208 = (uint8_t)(t207 == ((uint8_t)17ULL));
                    if (!t208) {
                        goto gm_lb27;
                    }
                    uint32_t t209 = GM_LD(uint32_t, (((uint8_t *)&gm_l52) + 8));
                    gm_l23 = t209;
                    void * t210 = F.l0;
                    void * t211 = GM_LD(void *, (((uint8_t *)t210) + 8));
                    void * t212 = GM_LD(void *, (((uint8_t *)t211) + 1200));
                    uint64_t t213 = GM_LD(uint64_t, ((((uint8_t *)t211) + 1200) + 8));
                    uint32_t t214 = gm_l23;
                    if ((uintptr_t)t214 >= (uintptr_t)(t213)) gm_trap_index((uintptr_t)t214, t213, gm_src1vqcngjdmom7, 309, 21);
                    void * t215 = (void *)(((uint8_t *)t212) + (uintptr_t)t214 * 208);
                    gm_l24 = t215;
                    void * t216 = F.l0;
                    void * t217 = (void *)(((uint8_t *)t216) + 16);
                    void * t218 = gm_l24;
                    gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)t218));
                    uint32_t t220 = gm_f_text_6teacsn_s8bq5vr((void *)NULL, cx, NULL, t217, t219);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 4), t220);
                    void * t221 = gm_l24;
                    {
                        {
                            uint8_t t222 = GM_LD(uint8_t, ((((uint8_t *)t221) + 24) + 0));
                            uint8_t t223 = (uint8_t)(t222 == ((uint8_t)0ULL));
                            if (!t223) {
                                goto gm_lb29;
                            }
                            memmove(((uint8_t *)&F.l25), ((((uint8_t *)t221) + 24) + 8), 48);
                            uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                            uint64_t t225 = (uint64_t)t224;
                            GM_ST(uint64_t, (((uint8_t *)&F.l6) + 32), t225);
                            {
                                {
                                    uint8_t t226 = (uint8_t)(((((uint8_t *)&F.l25) + 40))[4] != 0);
                                    if (t226) {
                                        goto gm_lb31;
                                    }
                                    gm_l57 = ((uint8_t)1);
                                    goto gm_lb30;
                                }
gm_lb31:;
                                {
                                    gm_l57 = ((uint8_t)0);
                                    goto gm_lb30;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 314, 24);
                            }
gm_lb30:;
                            uint8_t t227 = gm_l57;
                            if (t227) {
                                GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)9ULL));
                                gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&t228));
                                gm_l26 = t229;
                                gm_l27 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t231 = gm_l27;
                                        uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                        uint8_t t233 = (t231 < t232);
                                        if (!t233) {
                                            goto gm_lb33;
                                        }
                                        {
                                            {
                                                uint64_t t234 = gm_l27;
                                                void * t235 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                                uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                uint64_t t237 = gm_l27;
                                                gm_t0mglksrkfa5e t238 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t235) + (uintptr_t)t237 * 40));
                                                GM_ST(uint64_t, ((uint8_t *)&gm_l58 + 0), t234);
                                                GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l58 + 8), t238);
                                            }
                                            {
                                                {
                                                    uint64_t t239 = GM_LD(uint64_t, ((uint8_t *)&gm_l58));
                                                    gm_l28 = t239;
                                                    memmove(((uint8_t *)&F.l29), (((uint8_t *)&gm_l58) + 8), 40);
                                                    gm_closure t240 = gm_l8;
                                                    void * t241 = F.l0;
                                                    void * t242 = (void *)(((uint8_t *)t241) + 16);
                                                    gm_b16_8 t243 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                                                    uint32_t t244 = gm_f_text_6teacsn_s8bq5vr((void *)NULL, cx, NULL, t242, t243);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll230;
                                                    }
                                                    void * t245 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                                    uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                                    uint64_t t247 = gm_l28;
                                                    if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_src1vqcngjdmom7, 316, 84);
                                                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)t245) + (uintptr_t)t247 * 8));
                                                    gm_t88rcucg1b7uk t249 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l29) + 16));
                                                    gm_closure t250 = t240;
                                                    gm_node *ccx251 = t250.cx;
                                                    gm_node cn252; { gm_node *f = gm_find(cx, 587034433); if (f) { cn252 = *f; cn252.next = ccx251; ccx251 = &cn252; } }
                                                    void * t253 = t250.code;
                                                    gm_b0_1 t254;
                                                    if (GM_PTR_TAGGED(t253)) {
                                                        ((void (*)(uint32_t, uint64_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t253))(t244, t248, GM_CONV(gm_csguankko4lmhd, t249));
                                                    } else {
                                                        t254 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t, gm_t88rcucg1b7uk))t253)(t250.env, ccx251, NULL, t244, t248, t249);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll230;
                                                    }
                                                    goto gm_lb36;
                                                }
gm_lb37:;
                                                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 316, 25);
                                            }
gm_lb36:;
                                        }
gm_lb35:;
                                        uint64_t t255 = gm_l27;
                                        uint64_t t256 = (uint64_t)((uint64_t)t255 + (uint64_t)((uint64_t)1ULL));
                                        gm_l27 = t256;
                                    }
                                }
                                goto gm_ls257;
gm_ll230:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                if (gm_unw.kind == GM_BREAK) {
                                gm_unw.kind = GM_NONE; goto gm_lb33; }
                                if (gm_unw.kind == GM_CONTINUE) {
                                gm_unw.kind = GM_NONE; goto gm_lb35; }
                                }
                                goto gm_lad;
gm_ls257:;
gm_lb33:;
                            } else {
                                void * t258 = F.l0;
                                void * t259 = GM_LD(void *, (((uint8_t *)t258) + 8));
                                gm_t88rcucg1b7uk t260 = gm_l1;
                                gm_f_bits_layout_u6kkccp_s8bq5vr((void *)&gm_l59, (void *)NULL, cx, NULL, t259, t260);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t261 = (uint8_t)((((uint8_t *)&gm_l59))[24] != 0);
                                if (t261) {
                                    memmove(((uint8_t *)&gm_l30), ((uint8_t *)&gm_l59), 24);
                                } else {
                                    gm_trap("reached `@unreachable()`", gm_src1vqcngjdmom7, 318, 53);
                                }
                                GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)12ULL));
                                void * t262 = F.l0;
                                void * t263 = GM_LD(void *, (((uint8_t *)t262) + 8));
                                gm_t88rcucg1b7uk t264 = gm_l1;
                                uint32_t t265 = gm_f_field_bits_2ktfm1k_s8bq5vr((void *)NULL, cx, NULL, t263, t264);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint32_t, (((uint8_t *)&F.l6) + 8), t265);
                                gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                gm_b16_8 t267 = GM_LD(gm_b16_8, ((uint8_t *)&t266));
                                gm_l31 = t267;
                                gm_l32 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t269 = gm_l32;
                                        uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint8_t t271 = (t269 < t270);
                                        if (!t271) {
                                            goto gm_lb38;
                                        }
                                        {
                                            {
                                                uint64_t t272 = gm_l32;
                                                void * t273 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                                uint64_t t274 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                uint64_t t275 = gm_l32;
                                                gm_t0mglksrkfa5e t276 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t273) + (uintptr_t)t275 * 40));
                                                GM_ST(uint64_t, ((uint8_t *)&gm_l60 + 0), t272);
                                                GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l60 + 8), t276);
                                            }
                                            {
                                                {
                                                    uint64_t t277 = GM_LD(uint64_t, ((uint8_t *)&gm_l60));
                                                    gm_l33 = t277;
                                                    memmove(((uint8_t *)&F.l34), (((uint8_t *)&gm_l60) + 8), 40);
                                                    gm_closure t278 = gm_l8;
                                                    void * t279 = F.l0;
                                                    void * t280 = (void *)(((uint8_t *)t279) + 16);
                                                    gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
                                                    uint32_t t282 = gm_f_text_6teacsn_s8bq5vr((void *)NULL, cx, NULL, t280, t281);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll268;
                                                    }
                                                    void * t283 = GM_LD(void *, (((uint8_t *)&gm_l30) + 8));
                                                    uint64_t t284 = GM_LD(uint64_t, ((((uint8_t *)&gm_l30) + 8) + 8));
                                                    uint64_t t285 = gm_l33;
                                                    if ((uintptr_t)t285 >= (uintptr_t)(t284)) gm_trap_index((uintptr_t)t285, t284, gm_src1vqcngjdmom7, 321, 88);
                                                    uint32_t t286 = GM_LD(uint32_t, (((uint8_t *)t283) + (uintptr_t)t285 * 12));
                                                    uint64_t t287 = (uint64_t)t286;
                                                    void * t288 = GM_LD(void *, (((uint8_t *)&gm_l30) + 8));
                                                    uint64_t t289 = GM_LD(uint64_t, ((((uint8_t *)&gm_l30) + 8) + 8));
                                                    uint64_t t290 = gm_l33;
                                                    if ((uintptr_t)t290 >= (uintptr_t)(t289)) gm_trap_index((uintptr_t)t290, t289, gm_src1vqcngjdmom7, 321, 107);
                                                    gm_t88rcucg1b7uk t291 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t288) + (uintptr_t)t290 * 12) + 8));
                                                    gm_closure t292 = t278;
                                                    gm_node *ccx293 = t292.cx;
                                                    gm_node cn294; { gm_node *f = gm_find(cx, 587034433); if (f) { cn294 = *f; cn294.next = ccx293; ccx293 = &cn294; } }
                                                    void * t295 = t292.code;
                                                    gm_b0_1 t296;
                                                    if (GM_PTR_TAGGED(t295)) {
                                                        ((void (*)(uint32_t, uint64_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t295))(t282, t287, GM_CONV(gm_csguankko4lmhd, t291));
                                                    } else {
                                                        t296 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t, gm_t88rcucg1b7uk))t295)(t292.env, ccx293, NULL, t282, t287, t291);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll268;
                                                    }
                                                    goto gm_lb41;
                                                }
gm_lb42:;
                                                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 321, 25);
                                            }
gm_lb41:;
                                        }
gm_lb40:;
                                        uint64_t t297 = gm_l32;
                                        uint64_t t298 = (uint64_t)((uint64_t)t297 + (uint64_t)((uint64_t)1ULL));
                                        gm_l32 = t298;
                                    }
                                }
                                goto gm_ls299;
gm_ll268:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                if (gm_unw.kind == GM_BREAK) {
                                gm_unw.kind = GM_NONE; goto gm_lb38; }
                                if (gm_unw.kind == GM_CONTINUE) {
                                gm_unw.kind = GM_NONE; goto gm_lb40; }
                                }
                                goto gm_lad;
gm_ls299:;
gm_lb38:;
                            }
                            goto gm_lb28;
                        }
gm_lb29:;
                        {
                            uint8_t t300 = GM_LD(uint8_t, ((((uint8_t *)t221) + 24) + 0));
                            uint8_t t301 = (uint8_t)(t300 == ((uint8_t)1ULL));
                            if (!t301) {
                                goto gm_lb43;
                            }
                            gm_t88rcucg1b7uk t302 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t221) + 24) + 8));
                            gm_l35 = t302;
                            gm_b16_8 t303 = GM_LD(gm_b16_8, (((((uint8_t *)t221) + 24) + 8) + 8));
                            gm_l36 = t303;
                            GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)10ULL));
                            void * t304 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t305)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t305, gm_src1vqcngjdmom7, 326, 36);
                            uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)t304) + (uintptr_t)((uint64_t)0ULL) * 8));
                            GM_ST(uint64_t, (((uint8_t *)&F.l6) + 56), t306);
                            uint64_t t307 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint8_t t308 = (t307 > ((uint64_t)1ULL));
                            if (t308) {
                                void * t309 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)t309) + (uintptr_t)((uint64_t)1ULL) * 8));
                                gm_l61 = t311;
                            } else {
                                gm_l61 = ((uint64_t)0ULL);
                            }
                            uint64_t t312 = gm_l61;
                            GM_ST(uint64_t, (((uint8_t *)&F.l6) + 64), t312);
                            void * t313 = F.l0;
                            gm_t88rcucg1b7uk t314 = gm_l35;
                            uint64_t t315 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t313, t314);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint64_t, (((uint8_t *)&F.l6) + 72), t315);
                            void * t316 = F.l0;
                            void * t317 = GM_LD(void *, (((uint8_t *)t316) + 8));
                            gm_t88rcucg1b7uk t318 = gm_l35;
                            uint32_t t319 = gm_f_field_bits_2ktfm1k_s8bq5vr((void *)NULL, cx, NULL, t317, t318);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint32_t, (((uint8_t *)&F.l6) + 8), t319);
                            void * t320 = F.l0;
                            void * t321 = GM_LD(void *, (((uint8_t *)t320) + 8));
                            void * t322 = (void *)(((uint8_t *)t321) + 8);
                            gm_t88rcucg1b7uk t323 = gm_l35;
                            uint8_t t324 = gm_f_is_signed_integer_s66djm7(t322, GM_CONV(gm_csguankko4lmhd, t323));
                            GM_ST(uint8_t, (((uint8_t *)&F.l6) + 80), t324);
                            gm_b16_8 t325 = gm_l36;
                            gm_l37 = t325;
                            gm_l38 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t327 = gm_l38;
                                    uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                    uint8_t t329 = (t327 < t328);
                                    if (!t329) {
                                        goto gm_lb44;
                                    }
                                    {
                                        void * t330 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                        uint64_t t331 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                        uint64_t t332 = gm_l38;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l39), (((uint8_t *)t330) + (uintptr_t)t332 * 72), 72);
                                                }
                                                {
                                                    void * t333 = (void *)(((uint8_t *)&F.l6) + 88);
                                                    void * t334 = F.l0;
                                                    void * t335 = (void *)(((uint8_t *)t334) + 16);
                                                    gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
                                                    uint32_t t337 = gm_f_text_6teacsn_s8bq5vr((void *)NULL, cx, NULL, t335, t336);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll326;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t338 = (uint8_t)(((((uint8_t *)&F.l39) + 16))[4] != 0);
                                                            if (!t338) {
                                                                goto gm_lb50;
                                                            }
                                                            gm_t88rcucg1b7uk t339 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l39) + 16));
                                                            gm_l40 = t339;
                                                            void * t340 = F.l0;
                                                            gm_t88rcucg1b7uk t341 = gm_l40;
                                                            uint32_t t342 = gm_f_desc_9mueq6a_s8bq5vr((void *)NULL, cx, NULL, t340, t341);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll326;
                                                            }
                                                            gm_l62 = t342;
                                                            goto gm_lb49;
                                                        }
gm_lb50:;
                                                        gm_l62 = ((uint32_t)4294967295ULL);
                                                    }
gm_lb49:;
                                                    uint32_t t343 = gm_l62;
                                                    gm_tbil905j7kv47 t344 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l39) + 24));
                                                    gm_f_to_i128_o7ud1ue((void *)&gm_l64, &t344);
                                                    uint8_t t345 = (uint8_t)((((uint8_t *)&gm_l64))[16] != 0);
                                                    if (t345) {
                                                        __int128 t346 = GM_LD(__int128, ((uint8_t *)&gm_l64));
                                                        gm_l63 = t346;
                                                    } else {
                                                        gm_l63 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                                    }
                                                    __int128 t347 = gm_l63;
                                                    int64_t t348 = (int64_t)t347;
                                                    gm_tthoja965mkca t349;
                                                    GM_ST(uint32_t, ((uint8_t *)&t349 + 0), t337);
                                                    GM_ST(uint32_t, ((uint8_t *)&t349 + 4), t343);
                                                    GM_ST(int64_t, ((uint8_t *)&t349 + 8), t348);
                                                    gm_b0_1 t350 = gm_f_push_boarefp_s8bq5vr((void *)NULL, cx, NULL, t333, t349);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll326;
                                                    }
                                                }
                                                goto gm_lb47;
                                            }
gm_lb48:;
                                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 331, 21);
                                        }
gm_lb47:;
                                    }
gm_lb46:;
                                    uint64_t t351 = gm_l38;
                                    uint64_t t352 = (uint64_t)((uint64_t)t351 + (uint64_t)((uint64_t)1ULL));
                                    gm_l38 = t352;
                                }
                            }
                            goto gm_ls353;
gm_ll326:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb44; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb46; }
                            }
                            goto gm_lad;
gm_ls353:;
gm_lb44:;
                            goto gm_lb28;
                        }
gm_lb43:;
                        {
                            uint8_t t354 = GM_LD(uint8_t, ((((uint8_t *)t221) + 24) + 0));
                            uint8_t t355 = (uint8_t)(t354 == ((uint8_t)2ULL));
                            if (!t355) {
                                goto gm_lb51;
                            }
                            void * t356 = F.l0;
                            void * t357 = (void *)(((uint8_t *)t356) + 16);
                            void * t358 = gm_l24;
                            gm_b16_8 t359 = GM_LD(gm_b16_8, ((uint8_t *)t358));
                            gm_tnpifv20irnph t360;
                            GM_ST(gm_b16_8, ((uint8_t *)&t360 + 0), t359);
                            gm_b16_8 t361 = gm_f_format_gkjg5ld_s8bq5vr((void *)NULL, cx, NULL, t360);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t362 = GM_LD(gm_b16_8, ((uint8_t *)&t361));
                            uint32_t t363 = gm_f_text_6teacsn_s8bq5vr((void *)NULL, cx, NULL, t357, t362);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint32_t, (((uint8_t *)&F.l6) + 4), t363);
                            goto gm_lb28;
                        }
gm_lb51:;
                        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 311, 13);
                    }
gm_lb28:;
                    goto gm_lb3;
                }
gm_lb27:;
            }
            {
                {
                    void * t364 = F.l0;
                    void * t365 = (void *)(((uint8_t *)t364) + 16);
                    void * t366 = F.l0;
                    void * t367 = GM_LD(void *, (((uint8_t *)t366) + 8));
                    void * t368 = (void *)(((uint8_t *)t367) + 8);
                    gm_t88rcucg1b7uk t369 = gm_l1;
                    gm_b16_8 t370 = gm_f_show_kmjeh8s_s8bq5vr((void *)NULL, cx, NULL, t368, t369);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t371;
                    GM_ST(gm_b16_8, ((uint8_t *)&t371 + 0), t370);
                    gm_b16_8 t372 = gm_f_format_gkjg5ld_s8bq5vr((void *)NULL, cx, NULL, t371);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t373 = GM_LD(gm_b16_8, ((uint8_t *)&t372));
                    uint32_t t374 = gm_f_text_6teacsn_s8bq5vr((void *)NULL, cx, NULL, t365, t373);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 4), t374);
                    goto gm_lb3;
                }
gm_lb52:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 268, 5);
            }
        }
gm_lb3:;
    }
    {
        uint64_t t375 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 32));
        uint8_t t376 = (t375 > ((uint64_t)0ULL));
        if (t376) {
            void * t377 = F.l0;
            uint32_t t378 = gm_f_shared_245c429_s8bq5vr((void *)NULL, cx, NULL, t377, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l7)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint32_t, (((uint8_t *)&F.l6) + 40), t378);
        }
        void * t379 = F.l0;
        gm_tq7l3f0hgmam0 t380;
        gm_f_new_table_86mol7v_s8bq5vr((void *)&t380, (void *)NULL, cx, NULL, t379);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l41 = t380;
        gm_b16_8 t381 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 88));
        gm_l42 = t381;
        gm_l43 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t383 = gm_l43;
                uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                uint8_t t385 = (t383 < t384);
                if (!t385) {
                    goto gm_lb53;
                }
                {
                    void * t386 = GM_LD(void *, ((uint8_t *)&gm_l42));
                    uint64_t t387 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                    uint64_t t388 = gm_l43;
                    {
                        {
                            uint32_t t389 = GM_LD(uint32_t, (((uint8_t *)t386) + (uintptr_t)t388 * 16));
                            gm_l44 = t389;
                            uint32_t t390 = GM_LD(uint32_t, ((((uint8_t *)t386) + (uintptr_t)t388 * 16) + 4));
                            gm_l45 = t390;
                            int64_t t391 = GM_LD(int64_t, ((((uint8_t *)t386) + (uintptr_t)t388 * 16) + 8));
                            gm_l46 = t391;
                            void * t392 = (void *)((uint8_t *)&F.l41);
                            uint32_t t393 = gm_l44;
                            gm_b0_1 t394 = gm_f_put_ptr_75mt4gg_s8bq5vr((void *)NULL, cx, NULL, t392, t393, ((int64_t)0LL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            void * t395 = (void *)((uint8_t *)&F.l41);
                            gm_b0_1 t396 = gm_f_pad_to_jsqssjv_s8bq5vr((void *)NULL, cx, NULL, t395, ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            void * t397 = (void *)((uint8_t *)&F.l41);
                            int64_t t398 = gm_l46;
                            uint64_t t399;
                            memset(&t399, 0, sizeof t399); memcpy(&t399, ((uint8_t *)&t398), sizeof t399 < 8 ? sizeof t399 : 8);
                            gm_b0_1 t400 = gm_f_put_int_lcm5fgf_s8bq5vr((void *)NULL, cx, NULL, t397, t399, ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            void * t401 = (void *)((uint8_t *)&F.l41);
                            uint32_t t402 = gm_l45;
                            gm_b0_1 t403 = gm_f_put_ptr_75mt4gg_s8bq5vr((void *)NULL, cx, NULL, t401, t402, ((int64_t)0LL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            void * t404 = (void *)((uint8_t *)&F.l41);
                            gm_b0_1 t405 = gm_f_pad_to_jsqssjv_s8bq5vr((void *)NULL, cx, NULL, t404, ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            goto gm_lb56;
                        }
gm_lb57:;
                        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 340, 5);
                    }
gm_lb56:;
                }
gm_lb55:;
                uint64_t t406 = gm_l43;
                uint64_t t407 = (uint64_t)((uint64_t)t406 + (uint64_t)((uint64_t)1ULL));
                gm_l43 = t407;
            }
        }
        goto gm_ls408;
gm_ll382:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb53; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb55; }
        }
        goto gm_lad;
gm_ls408:;
gm_lb53:;
        void * t409 = F.l0;
        gm_tq7l3f0hgmam0 t410;
        gm_f_new_table_86mol7v_s8bq5vr((void *)&t410, (void *)NULL, cx, NULL, t409);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l47 = t410;
        void * t411 = (void *)((uint8_t *)&F.l47);
        F.l48 = t411;
        gm_closure t412 = ((gm_closure){(void *)gm_f_flag_j159tko, (void *)&F.h, cx});
        gm_l49 = t412;
        void * t413 = F.l48;
        uint32_t t414 = GM_LD(uint32_t, ((uint8_t *)&F.l6));
        uint64_t t415 = (uint64_t)t414;
        gm_b0_1 t416 = gm_f_put_int_lcm5fgf_s8bq5vr((void *)NULL, cx, NULL, t413, t415, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t417 = F.l48;
        void * t418 = F.l0;
        gm_t88rcucg1b7uk t419 = gm_l1;
        uint64_t t420 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t418, t419);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t421 = gm_f_put_int_lcm5fgf_s8bq5vr((void *)NULL, cx, NULL, t417, t420, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t422 = F.l48;
        void * t423 = F.l0;
        gm_t88rcucg1b7uk t424 = gm_l1;
        uint64_t t425 = gm_f_align_of_jdv3811_s8bq5vr((void *)NULL, cx, NULL, t423, t424);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t426 = F.l4;
        gm_b0_1 t427 = gm_f_put_int_lcm5fgf_s8bq5vr((void *)NULL, cx, NULL, t422, t425, t426);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t428 = (void *)((uint8_t *)&F.l47);
        uint32_t t429 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 4));
        gm_b0_1 t430 = gm_f_put_ptr_75mt4gg_s8bq5vr((void *)NULL, cx, NULL, t428, t429, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t431 = F.l48;
        uint32_t t432 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 8));
        uint64_t t433 = (uint64_t)t432;
        gm_b0_1 t434 = gm_f_put_int_lcm5fgf_s8bq5vr((void *)NULL, cx, NULL, t431, t433, ((uint64_t)2ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t435 = gm_l49;
        uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 12));
        gm_closure t437 = t435;
        gm_node *ccx438 = t437.cx;
        gm_node cn439; { gm_node *f = gm_find(cx, 587034433); if (f) { cn439 = *f; cn439.next = ccx438; ccx438 = &cn439; } }
        void * t440 = t437.code;
        gm_b0_1 t441;
        if (GM_PTR_TAGGED(t440)) {
            ((void (*)(uint8_t))GM_PTR_UNTAG(t440))(t436);
        } else {
            t441 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))t440)(t437.env, ccx438, NULL, t436);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t442 = F.l48;
        uint64_t t443 = F.l4;
        gm_b0_1 t444 = gm_f_pad_to_jsqssjv_s8bq5vr((void *)NULL, cx, NULL, t442, t443);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t445 = (void *)((uint8_t *)&F.l47);
        uint32_t t446 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 16));
        gm_b0_1 t447 = gm_f_put_ptr_75mt4gg_s8bq5vr((void *)NULL, cx, NULL, t445, t446, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t448 = (void *)((uint8_t *)&F.l47);
        uint32_t t449 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 20));
        gm_b0_1 t450 = gm_f_put_ptr_75mt4gg_s8bq5vr((void *)NULL, cx, NULL, t448, t449, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t451 = F.l48;
        gm_b0_1 t452 = gm_f_pad_to_jsqssjv_s8bq5vr((void *)NULL, cx, NULL, t451, ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t453 = F.l48;
        uint64_t t454 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 24));
        gm_b0_1 t455 = gm_f_put_int_lcm5fgf_s8bq5vr((void *)NULL, cx, NULL, t453, t454, ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t456 = F.l48;
        uint64_t t457 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 32));
        uint64_t t458 = F.l4;
        gm_b0_1 t459 = gm_f_put_int_lcm5fgf_s8bq5vr((void *)NULL, cx, NULL, t456, t457, t458);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t460 = (void *)((uint8_t *)&F.l47);
        uint32_t t461 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 40));
        gm_b0_1 t462 = gm_f_put_ptr_75mt4gg_s8bq5vr((void *)NULL, cx, NULL, t460, t461, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t463 = gm_l49;
        uint8_t t464 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 44));
        gm_closure t465 = t463;
        gm_node *ccx466 = t465.cx;
        gm_node cn467; { gm_node *f = gm_find(cx, 587034433); if (f) { cn467 = *f; cn467.next = ccx466; ccx466 = &cn467; } }
        void * t468 = t465.code;
        gm_b0_1 t469;
        if (GM_PTR_TAGGED(t468)) {
            ((void (*)(uint8_t))GM_PTR_UNTAG(t468))(t464);
        } else {
            t469 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))t468)(t465.env, ccx466, NULL, t464);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t470 = F.l48;
        gm_b0_1 t471 = gm_f_pad_to_jsqssjv_s8bq5vr((void *)NULL, cx, NULL, t470, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t472 = F.l48;
        uint64_t t473 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 48));
        gm_b0_1 t474 = gm_f_put_int_lcm5fgf_s8bq5vr((void *)NULL, cx, NULL, t472, t473, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t475 = F.l48;
        uint64_t t476 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 56));
        gm_b0_1 t477 = gm_f_put_int_lcm5fgf_s8bq5vr((void *)NULL, cx, NULL, t475, t476, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t478 = F.l48;
        uint64_t t479 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 64));
        gm_b0_1 t480 = gm_f_put_int_lcm5fgf_s8bq5vr((void *)NULL, cx, NULL, t478, t479, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t481 = F.l48;
        uint64_t t482 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 72));
        if (!((uint64_t)(t482) <= 255ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 368, 14);
        uint8_t t483 = (uint8_t)t482;
        gm_b0_1 t484 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t481, t483);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t485 = gm_l49;
        uint8_t t486 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 80));
        gm_closure t487 = t485;
        gm_node *ccx488 = t487.cx;
        gm_node cn489; { gm_node *f = gm_find(cx, 587034433); if (f) { cn489 = *f; cn489.next = ccx488; ccx488 = &cn489; } }
        void * t490 = t487.code;
        gm_b0_1 t491;
        if (GM_PTR_TAGGED(t490)) {
            ((void (*)(uint8_t))GM_PTR_UNTAG(t490))(t486);
        } else {
            t491 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))t490)(t487.env, ccx488, NULL, t486);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t492 = F.l48;
        gm_b0_1 t493 = gm_f_pad_to_jsqssjv_s8bq5vr((void *)NULL, cx, NULL, t492, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t494 = F.l48;
        uint64_t t495 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 88) + 8));
        uint64_t t496 = (uint64_t)t495;
        gm_b0_1 t497 = gm_f_put_int_lcm5fgf_s8bq5vr((void *)NULL, cx, NULL, t494, t496, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t498 = (void *)((uint8_t *)&F.l47);
        uint64_t t499 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 88) + 8));
        uint8_t t500 = ((t499 == ((uint64_t)0ULL)));
        if (t500) {
            gm_l65 = ((uint32_t)4294967295ULL);
        } else {
            void * t501 = F.l0;
            uint32_t t502 = gm_f_shared_245c429_s8bq5vr((void *)NULL, cx, NULL, t501, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l41)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l65 = t502;
        }
        uint32_t t503 = gm_l65;
        gm_b0_1 t504 = gm_f_put_ptr_75mt4gg_s8bq5vr((void *)NULL, cx, NULL, t498, t503, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t505 = F.l0;
        void * t506 = (void *)(((uint8_t *)t505) + 16);
        uint32_t t507 = gm_l3;
        gm_b0_1 t508 = gm_f_set_data_r64i678_s8bq5vr((void *)NULL, cx, NULL, t506, t507, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l47)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t509 = gm_l3;
        F.ret = t509;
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
__attribute__((aligned(4))) uint32_t gm_f_desc_9mueq6a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_desc_9mueq6a F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* s */
    uint32_t gm_l3; /* s */
    gm_b16_8 gm_l5; /* offs */
    gm_closure gm_l8; /* field */
    gm_tuglhjjmj2g58 gm_l9; /* n */
    uint16_t gm_l10; /* bits */
    gm_t88rcucg1b7uk gm_l11; /* elem */
    uint64_t gm_l12; /* len */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_b16_8 gm_l14; /* elems */
    gm_b16_8 gm_l15; /* names */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* k */
    gm_t88rcucg1b7uk gm_l19; /* e */
    gm_t88rcucg1b7uk gm_l20; /* inner */
    gm_t88rcucg1b7uk gm_l21; /* err */
    gm_t88rcucg1b7uk gm_l22; /* ok */
    uint32_t gm_l23; /* id */
    void * gm_l24; /* def */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* k */
    gm_tcmkompbl09il gm_l30; /* bl */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* k */
    gm_t88rcucg1b7uk gm_l35; /* tag */
    gm_b16_8 gm_l36; /* variants */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    gm_t88rcucg1b7uk gm_l40; /* p */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* name */
    uint32_t gm_l45; /* payload */
    int64_t gm_l46; /* tag */
    gm_closure gm_l49; /* flag */
    GM_STACK_CHECK(&F, 4299u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l50;
    gm_tbccvikg6b96e gm_l51;
    gm_tlehlk3mrhb8h gm_l52;
    gm_tqcc6dmlne11b gm_l53;
    gm_tlcm4lvu3g1a8 gm_l54;
    uint32_t gm_l55;
    uint64_t gm_l56;
    uint8_t gm_l57;
    gm_t8ta482bl6be0 gm_l58;
    gm_t57euh612ligr gm_l59;
    gm_t8ta482bl6be0 gm_l60;
    uint64_t gm_l61;
    uint32_t gm_l62;
    __int128 gm_l63;
    gm_ta24rd13gupia gm_l64;
    uint32_t gm_l65;
    {
        {
            {
                void * t59 = F.l0;
                void * t60 = (void *)(((uint8_t *)t59) + 1368);
                uint32_t t61 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                gm_t9805qtonbsag t62 = gm_f_get_q3uemcr(t60, t61);
                gm_l50 = t62;
                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l50))[4] != 0);
                if (!t63) {
                    goto gm_lb2;
                }
                uint32_t t64 = GM_LD(uint32_t, ((uint8_t *)&gm_l50));
                gm_l2 = t64;
                uint32_t t65 = gm_l2;
                F.ret = t65;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t66 = F.l0;
        void * t67 = (void *)(((uint8_t *)t66) + 16);
        gm_b16_8 t68;
        GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(0));
        void * t69 = F.l0;
        gm_tq7l3f0hgmam0 t70;
        gm_f_new_table_86mol7v_sso7d0d((void *)&t70, (void *)NULL, cx, NULL, t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t71 = gm_f_add_data_sjv48vb_sso7d0d((void *)NULL, cx, NULL, t67, t68, &t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t71;
        void * t72 = F.l0;
        void * t73 = (void *)(((uint8_t *)t72) + 1368);
        uint32_t t74 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint32_t t75 = gm_l3;
        gm_b0_1 t76 = gm_f_put_33kejrs_sso7d0d((void *)NULL, cx, NULL, t73, t74, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t77 = F.l0;
        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)t77) + 496));
        uint64_t t79 = (uint64_t)t78;
        F.l4 = t79;
        void * t80 = F.l0;
        void * t81 = GM_LD(void *, (((uint8_t *)t80) + 8));
        gm_t88rcucg1b7uk t82 = gm_l1;
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l51, (void *)NULL, cx, NULL, t81, t82);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 16));
        gm_l5 = t83;
        gm_trqfvmjtt4sij t84;
        gm_f_list_4g95sfv_sso7d0d((void *)&t84, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tq5h4r3jav45u t85;
        GM_ST(uint8_t, (uint8_t *)&t85 + 13, 0);
        GM_ST(uint16_t, (uint8_t *)&t85 + 14, 0);
        GM_ST(uint8_t, (uint8_t *)&t85 + 45, 0);
        GM_ST(uint16_t, (uint8_t *)&t85 + 46, 0);
        GM_ST(uint8_t, (uint8_t *)&t85 + 81, 0);
        GM_ST(uint16_t, (uint8_t *)&t85 + 82, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 84, 0);
        GM_ST(uint32_t, ((uint8_t *)&t85 + 0), ((uint32_t)11ULL));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 4), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 8), ((uint32_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t85 + 12), ((uint8_t)0));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 20), ((uint32_t)4294967295ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 24), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 32), ((uint64_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t85 + 40), ((uint32_t)4294967295ULL));
        GM_ST(uint8_t, ((uint8_t *)&t85 + 44), ((uint8_t)0));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 48), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 56), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 64), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t85 + 72), ((uint64_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t85 + 80), ((uint8_t)0));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t85 + 88), t84);
        F.l6 = t85;
        void * t86 = F.l0;
        gm_tq7l3f0hgmam0 t87;
        gm_f_new_table_86mol7v_sso7d0d((void *)&t87, (void *)NULL, cx, NULL, t86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t87;
        gm_closure t88 = ((gm_closure){(void *)gm_f_field_lecbvm8, (void *)&F.h, cx});
        gm_l8 = t88;
        void * t89 = F.l0;
        gm_t88rcucg1b7uk t90 = gm_l1;
        gm_f_kind_of_3jjrs0s((void *)&gm_l52, t89, GM_CONV(gm_csguankko4lmhd, t90));
        {
            {
                {
                    {
                        {
                            uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)0ULL));
                            if (!t92) {
                                goto gm_lb6;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)1ULL));
                            if (!t94) {
                                goto gm_lb7;
                            }
                            goto gm_lb5;
                        }
gm_lb7:;
                        {
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)2ULL));
                            if (!t96) {
                                goto gm_lb8;
                            }
                            goto gm_lb5;
                        }
gm_lb8:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t97 = F.l0;
                    gm_t88rcucg1b7uk t98 = gm_l1;
                    gm_f_num_of_422e9hl_sso7d0d((void *)&gm_l53, (void *)NULL, cx, NULL, t97, t98);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t99 = (uint8_t)((((uint8_t *)&gm_l53))[16] != 0);
                    if (t99) {
                        gm_tuglhjjmj2g58 t100 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l53));
                        gm_l9 = t100;
                    } else {
                        gm_trap("reached `@unreachable()`", gm_src1vqcngjdmom7, 270, 33);
                    }
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)0ULL));
                    uint32_t t101 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 4));
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 8), t101);
                    uint8_t t102 = GM_LD(uint8_t, ((uint8_t *)&gm_l9));
                    GM_ST(uint8_t, (((uint8_t *)&F.l6) + 12), t102);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)3ULL));
                    if (!t104) {
                        goto gm_lb9;
                    }
                    uint16_t t105 = GM_LD(uint16_t, (((uint8_t *)&gm_l52) + 8));
                    gm_l10 = t105;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)1ULL));
                    uint16_t t106 = gm_l10;
                    uint32_t t107 = (uint32_t)t106;
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 8), t107);
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t109 = (uint8_t)(t108 == ((uint8_t)4ULL));
                    if (!t109) {
                        goto gm_lb10;
                    }
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)2ULL));
                    goto gm_lb3;
                }
gm_lb10:;
                {
                    {
                        {
                            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)8ULL));
                            if (!t111) {
                                goto gm_lb13;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)9ULL));
                            if (!t113) {
                                goto gm_lb14;
                            }
                            goto gm_lb12;
                        }
gm_lb14:;
                        {
                            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)7ULL));
                            if (!t115) {
                                goto gm_lb15;
                            }
                            goto gm_lb12;
                        }
gm_lb15:;
                        {
                            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)16ULL));
                            if (!t117) {
                                goto gm_lb16;
                            }
                            goto gm_lb12;
                        }
gm_lb16:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)3ULL));
                    goto gm_lb3;
                }
gm_lb11:;
            }
            {
                {
                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t119 = (uint8_t)(t118 == ((uint8_t)10ULL));
                    if (!t119) {
                        goto gm_lb17;
                    }
                    gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l52) + 8) + 4));
                    gm_l11 = t120;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)4ULL));
                    void * t121 = F.l0;
                    gm_t88rcucg1b7uk t122 = gm_l11;
                    uint32_t t123 = gm_f_desc_9mueq6a_sso7d0d((void *)NULL, cx, NULL, t121, t122);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 16), t123);
                    goto gm_lb3;
                }
gm_lb17:;
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)11ULL));
                    if (!t125) {
                        goto gm_lb18;
                    }
                    uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                    gm_l12 = t126;
                    gm_t88rcucg1b7uk t127 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l52) + 8) + 8));
                    gm_l13 = t127;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)5ULL));
                    void * t128 = F.l0;
                    gm_t88rcucg1b7uk t129 = gm_l13;
                    uint32_t t130 = gm_f_desc_9mueq6a_sso7d0d((void *)NULL, cx, NULL, t128, t129);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 16), t130);
                    uint64_t t131 = gm_l12;
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 24), t131);
                    goto gm_lb3;
                }
gm_lb18:;
                {
                    uint8_t t132 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t133 = (uint8_t)(t132 == ((uint8_t)12ULL));
                    if (!t133) {
                        goto gm_lb19;
                    }
                    gm_b16_8 t134 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 8));
                    gm_l14 = t134;
                    gm_b16_8 t135 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l52) + 8) + 16));
                    gm_l15 = t135;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)6ULL));
                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint8_t t137 = (t136 > ((uint64_t)0ULL));
                    GM_ST(uint8_t, (((uint8_t *)&F.l6) + 44), t137);
                    gm_b16_8 t138 = gm_l14;
                    gm_l16 = t138;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t140 = gm_l17;
                            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t142 = (t140 < t141);
                            if (!t142) {
                                goto gm_lb20;
                            }
                            {
                                uint64_t t143 = gm_l17;
                                void * t144 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t146 = gm_l17;
                                gm_t88rcucg1b7uk t147 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t144) + (uintptr_t)t146 * 4));
                                gm_tlcm4lvu3g1a8 t148;
                                GM_ST(uint32_t, (uint8_t *)&t148 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t148 + 0), t143);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t148 + 8), t147);
                                gm_l54 = t148;
                                {
                                    {
                                        uint64_t t149 = GM_LD(uint64_t, ((uint8_t *)&gm_l54));
                                        gm_l18 = t149;
                                        gm_t88rcucg1b7uk t150 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l54) + 8));
                                        gm_l19 = t150;
                                        gm_closure t151 = gm_l8;
                                        uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t153 = (t152 > ((uint64_t)0ULL));
                                        if (t153) {
                                            void * t154 = F.l0;
                                            void * t155 = (void *)(((uint8_t *)t154) + 16);
                                            void * t156 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            uint64_t t158 = gm_l18;
                                            if ((uintptr_t)t158 >= (uintptr_t)(t157)) gm_trap_index((uintptr_t)t158, t157, gm_src1vqcngjdmom7, 293, 79);
                                            gm_b16_8 t159 = GM_LD(gm_b16_8, (((uint8_t *)t156) + (uintptr_t)t158 * 16));
                                            uint32_t t160 = gm_f_text_6teacsn_sso7d0d((void *)NULL, cx, NULL, t155, t159);
                                            if (gm_unw.kind) {
                                                goto gm_ll139;
                                            }
                                            gm_l55 = t160;
                                        } else {
                                            gm_l55 = ((uint32_t)4294967295ULL);
                                        }
                                        uint32_t t161 = gm_l55;
                                        void * t162 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        uint64_t t164 = gm_l18;
                                        if ((uintptr_t)t164 >= (uintptr_t)(t163)) gm_trap_index((uintptr_t)t164, t163, gm_src1vqcngjdmom7, 293, 100);
                                        uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)t162) + (uintptr_t)t164 * 8));
                                        gm_t88rcucg1b7uk t166 = gm_l19;
                                        gm_closure t167 = t151;
                                        gm_node *ccx168 = t167.cx;
                                        gm_node cn169; { gm_node *f = gm_find(cx, 587034433); if (f) { cn169 = *f; cn169.next = ccx168; ccx168 = &cn169; } }
                                        void * t170 = t167.code;
                                        gm_b0_1 t171;
                                        if (GM_PTR_TAGGED(t170)) {
                                            ((void (*)(uint32_t, uint64_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t170))(t161, t165, GM_CONV(gm_csguankko4lmhd, t166));
                                        } else {
                                            t171 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t, gm_t88rcucg1b7uk))t170)(t167.env, ccx168, NULL, t161, t165, t166);
                                        }
                                        if (gm_unw.kind) {
                                            goto gm_ll139;
                                        }
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                    gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 293, 13);
                                }
gm_lb23:;
                            }
gm_lb22:;
                            uint64_t t172 = gm_l17;
                            uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                            gm_l17 = t173;
                        }
                    }
                    goto gm_ls174;
gm_ll139:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb20; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb22; }
                    }
                    goto gm_lad;
gm_ls174:;
gm_lb20:;
                    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint64_t t176 = (uint64_t)t175;
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 32), t176);
                    goto gm_lb3;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)13ULL));
                    if (!t178) {
                        goto gm_lb25;
                    }
                    gm_t88rcucg1b7uk t179 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l52) + 8));
                    gm_l20 = t179;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)7ULL));
                    void * t180 = F.l0;
                    gm_t88rcucg1b7uk t181 = gm_l20;
                    uint32_t t182 = gm_f_desc_9mueq6a_sso7d0d((void *)NULL, cx, NULL, t180, t181);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 16), t182);
                    void * t183 = F.l0;
                    void * t184 = GM_LD(void *, (((uint8_t *)t183) + 8));
                    gm_t88rcucg1b7uk t185 = gm_l20;
                    uint8_t t186 = gm_f_is_nullable_pointer_nkie06s(t184, GM_CONV(gm_csguankko4lmhd, t185));
                    if (t186) {
                        gm_l56 = ((uint64_t)4294967295ULL);
                    } else {
                        void * t187 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t188)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t188, gm_src1vqcngjdmom7, 299, 77);
                        uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)t187) + (uintptr_t)((uint64_t)1ULL) * 8));
                        gm_l56 = t189;
                    }
                    uint64_t t190 = gm_l56;
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 48), t190);
                    goto gm_lb3;
                }
gm_lb25:;
                {
                    uint8_t t191 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t192 = (uint8_t)(t191 == ((uint8_t)14ULL));
                    if (!t192) {
                        goto gm_lb26;
                    }
                    gm_t88rcucg1b7uk t193 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l52) + 8));
                    gm_l21 = t193;
                    gm_t88rcucg1b7uk t194 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l52) + 8) + 4));
                    gm_l22 = t194;
                    GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)8ULL));
                    void * t195 = F.l0;
                    gm_t88rcucg1b7uk t196 = gm_l22;
                    uint32_t t197 = gm_f_desc_9mueq6a_sso7d0d((void *)NULL, cx, NULL, t195, t196);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 16), t197);
                    void * t198 = F.l0;
                    gm_t88rcucg1b7uk t199 = gm_l21;
                    uint32_t t200 = gm_f_desc_9mueq6a_sso7d0d((void *)NULL, cx, NULL, t198, t199);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 20), t200);
                    void * t201 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t202)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t202, gm_src1vqcngjdmom7, 305, 28);
                    uint64_t t203 = GM_LD(uint64_t, (((uint8_t *)t201) + (uintptr_t)((uint64_t)0ULL) * 8));
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 56), t203);
                    void * t204 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t205)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t205, gm_src1vqcngjdmom7, 306, 32);
                    uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)t204) + (uintptr_t)((uint64_t)1ULL) * 8));
                    GM_ST(uint64_t, (((uint8_t *)&F.l6) + 64), t206);
                    goto gm_lb3;
                }
gm_lb26:;
                {
                    uint8_t t207 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 0));
                    uint8_t t208 = (uint8_t)(t207 == ((uint8_t)17ULL));
                    if (!t208) {
                        goto gm_lb27;
                    }
                    uint32_t t209 = GM_LD(uint32_t, (((uint8_t *)&gm_l52) + 8));
                    gm_l23 = t209;
                    void * t210 = F.l0;
                    void * t211 = GM_LD(void *, (((uint8_t *)t210) + 8));
                    void * t212 = GM_LD(void *, (((uint8_t *)t211) + 1200));
                    uint64_t t213 = GM_LD(uint64_t, ((((uint8_t *)t211) + 1200) + 8));
                    uint32_t t214 = gm_l23;
                    if ((uintptr_t)t214 >= (uintptr_t)(t213)) gm_trap_index((uintptr_t)t214, t213, gm_src1vqcngjdmom7, 309, 21);
                    void * t215 = (void *)(((uint8_t *)t212) + (uintptr_t)t214 * 208);
                    gm_l24 = t215;
                    void * t216 = F.l0;
                    void * t217 = (void *)(((uint8_t *)t216) + 16);
                    void * t218 = gm_l24;
                    gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)t218));
                    uint32_t t220 = gm_f_text_6teacsn_sso7d0d((void *)NULL, cx, NULL, t217, t219);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 4), t220);
                    void * t221 = gm_l24;
                    {
                        {
                            uint8_t t222 = GM_LD(uint8_t, ((((uint8_t *)t221) + 24) + 0));
                            uint8_t t223 = (uint8_t)(t222 == ((uint8_t)0ULL));
                            if (!t223) {
                                goto gm_lb29;
                            }
                            memmove(((uint8_t *)&F.l25), ((((uint8_t *)t221) + 24) + 8), 48);
                            uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                            uint64_t t225 = (uint64_t)t224;
                            GM_ST(uint64_t, (((uint8_t *)&F.l6) + 32), t225);
                            {
                                {
                                    uint8_t t226 = (uint8_t)(((((uint8_t *)&F.l25) + 40))[4] != 0);
                                    if (t226) {
                                        goto gm_lb31;
                                    }
                                    gm_l57 = ((uint8_t)1);
                                    goto gm_lb30;
                                }
gm_lb31:;
                                {
                                    gm_l57 = ((uint8_t)0);
                                    goto gm_lb30;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 314, 24);
                            }
gm_lb30:;
                            uint8_t t227 = gm_l57;
                            if (t227) {
                                GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)9ULL));
                                gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&t228));
                                gm_l26 = t229;
                                gm_l27 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t231 = gm_l27;
                                        uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                        uint8_t t233 = (t231 < t232);
                                        if (!t233) {
                                            goto gm_lb33;
                                        }
                                        {
                                            {
                                                uint64_t t234 = gm_l27;
                                                void * t235 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                                uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                uint64_t t237 = gm_l27;
                                                gm_t0mglksrkfa5e t238 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t235) + (uintptr_t)t237 * 40));
                                                GM_ST(uint64_t, ((uint8_t *)&gm_l58 + 0), t234);
                                                GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l58 + 8), t238);
                                            }
                                            {
                                                {
                                                    uint64_t t239 = GM_LD(uint64_t, ((uint8_t *)&gm_l58));
                                                    gm_l28 = t239;
                                                    memmove(((uint8_t *)&F.l29), (((uint8_t *)&gm_l58) + 8), 40);
                                                    gm_closure t240 = gm_l8;
                                                    void * t241 = F.l0;
                                                    void * t242 = (void *)(((uint8_t *)t241) + 16);
                                                    gm_b16_8 t243 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                                                    uint32_t t244 = gm_f_text_6teacsn_sso7d0d((void *)NULL, cx, NULL, t242, t243);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll230;
                                                    }
                                                    void * t245 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                                    uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                                    uint64_t t247 = gm_l28;
                                                    if ((uintptr_t)t247 >= (uintptr_t)(t246)) gm_trap_index((uintptr_t)t247, t246, gm_src1vqcngjdmom7, 316, 84);
                                                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)t245) + (uintptr_t)t247 * 8));
                                                    gm_t88rcucg1b7uk t249 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l29) + 16));
                                                    gm_closure t250 = t240;
                                                    gm_node *ccx251 = t250.cx;
                                                    gm_node cn252; { gm_node *f = gm_find(cx, 587034433); if (f) { cn252 = *f; cn252.next = ccx251; ccx251 = &cn252; } }
                                                    void * t253 = t250.code;
                                                    gm_b0_1 t254;
                                                    if (GM_PTR_TAGGED(t253)) {
                                                        ((void (*)(uint32_t, uint64_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t253))(t244, t248, GM_CONV(gm_csguankko4lmhd, t249));
                                                    } else {
                                                        t254 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t, gm_t88rcucg1b7uk))t253)(t250.env, ccx251, NULL, t244, t248, t249);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll230;
                                                    }
                                                    goto gm_lb36;
                                                }
gm_lb37:;
                                                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 316, 25);
                                            }
gm_lb36:;
                                        }
gm_lb35:;
                                        uint64_t t255 = gm_l27;
                                        uint64_t t256 = (uint64_t)((uint64_t)t255 + (uint64_t)((uint64_t)1ULL));
                                        gm_l27 = t256;
                                    }
                                }
                                goto gm_ls257;
gm_ll230:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                if (gm_unw.kind == GM_BREAK) {
                                gm_unw.kind = GM_NONE; goto gm_lb33; }
                                if (gm_unw.kind == GM_CONTINUE) {
                                gm_unw.kind = GM_NONE; goto gm_lb35; }
                                }
                                goto gm_lad;
gm_ls257:;
gm_lb33:;
                            } else {
                                void * t258 = F.l0;
                                void * t259 = GM_LD(void *, (((uint8_t *)t258) + 8));
                                gm_t88rcucg1b7uk t260 = gm_l1;
                                gm_f_bits_layout_u6kkccp_sso7d0d((void *)&gm_l59, (void *)NULL, cx, NULL, t259, t260);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t261 = (uint8_t)((((uint8_t *)&gm_l59))[24] != 0);
                                if (t261) {
                                    memmove(((uint8_t *)&gm_l30), ((uint8_t *)&gm_l59), 24);
                                } else {
                                    gm_trap("reached `@unreachable()`", gm_src1vqcngjdmom7, 318, 53);
                                }
                                GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)12ULL));
                                void * t262 = F.l0;
                                void * t263 = GM_LD(void *, (((uint8_t *)t262) + 8));
                                gm_t88rcucg1b7uk t264 = gm_l1;
                                uint32_t t265 = gm_f_field_bits_2ktfm1k_sso7d0d((void *)NULL, cx, NULL, t263, t264);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint32_t, (((uint8_t *)&F.l6) + 8), t265);
                                gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                gm_b16_8 t267 = GM_LD(gm_b16_8, ((uint8_t *)&t266));
                                gm_l31 = t267;
                                gm_l32 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t269 = gm_l32;
                                        uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint8_t t271 = (t269 < t270);
                                        if (!t271) {
                                            goto gm_lb38;
                                        }
                                        {
                                            {
                                                uint64_t t272 = gm_l32;
                                                void * t273 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                                uint64_t t274 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                uint64_t t275 = gm_l32;
                                                gm_t0mglksrkfa5e t276 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t273) + (uintptr_t)t275 * 40));
                                                GM_ST(uint64_t, ((uint8_t *)&gm_l60 + 0), t272);
                                                GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l60 + 8), t276);
                                            }
                                            {
                                                {
                                                    uint64_t t277 = GM_LD(uint64_t, ((uint8_t *)&gm_l60));
                                                    gm_l33 = t277;
                                                    memmove(((uint8_t *)&F.l34), (((uint8_t *)&gm_l60) + 8), 40);
                                                    gm_closure t278 = gm_l8;
                                                    void * t279 = F.l0;
                                                    void * t280 = (void *)(((uint8_t *)t279) + 16);
                                                    gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
                                                    uint32_t t282 = gm_f_text_6teacsn_sso7d0d((void *)NULL, cx, NULL, t280, t281);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll268;
                                                    }
                                                    void * t283 = GM_LD(void *, (((uint8_t *)&gm_l30) + 8));
                                                    uint64_t t284 = GM_LD(uint64_t, ((((uint8_t *)&gm_l30) + 8) + 8));
                                                    uint64_t t285 = gm_l33;
                                                    if ((uintptr_t)t285 >= (uintptr_t)(t284)) gm_trap_index((uintptr_t)t285, t284, gm_src1vqcngjdmom7, 321, 88);
                                                    uint32_t t286 = GM_LD(uint32_t, (((uint8_t *)t283) + (uintptr_t)t285 * 12));
                                                    uint64_t t287 = (uint64_t)t286;
                                                    void * t288 = GM_LD(void *, (((uint8_t *)&gm_l30) + 8));
                                                    uint64_t t289 = GM_LD(uint64_t, ((((uint8_t *)&gm_l30) + 8) + 8));
                                                    uint64_t t290 = gm_l33;
                                                    if ((uintptr_t)t290 >= (uintptr_t)(t289)) gm_trap_index((uintptr_t)t290, t289, gm_src1vqcngjdmom7, 321, 107);
                                                    gm_t88rcucg1b7uk t291 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t288) + (uintptr_t)t290 * 12) + 8));
                                                    gm_closure t292 = t278;
                                                    gm_node *ccx293 = t292.cx;
                                                    gm_node cn294; { gm_node *f = gm_find(cx, 587034433); if (f) { cn294 = *f; cn294.next = ccx293; ccx293 = &cn294; } }
                                                    void * t295 = t292.code;
                                                    gm_b0_1 t296;
                                                    if (GM_PTR_TAGGED(t295)) {
                                                        ((void (*)(uint32_t, uint64_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t295))(t282, t287, GM_CONV(gm_csguankko4lmhd, t291));
                                                    } else {
                                                        t296 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint64_t, gm_t88rcucg1b7uk))t295)(t292.env, ccx293, NULL, t282, t287, t291);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll268;
                                                    }
                                                    goto gm_lb41;
                                                }
gm_lb42:;
                                                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 321, 25);
                                            }
gm_lb41:;
                                        }
gm_lb40:;
                                        uint64_t t297 = gm_l32;
                                        uint64_t t298 = (uint64_t)((uint64_t)t297 + (uint64_t)((uint64_t)1ULL));
                                        gm_l32 = t298;
                                    }
                                }
                                goto gm_ls299;
gm_ll268:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                if (gm_unw.kind == GM_BREAK) {
                                gm_unw.kind = GM_NONE; goto gm_lb38; }
                                if (gm_unw.kind == GM_CONTINUE) {
                                gm_unw.kind = GM_NONE; goto gm_lb40; }
                                }
                                goto gm_lad;
gm_ls299:;
gm_lb38:;
                            }
                            goto gm_lb28;
                        }
gm_lb29:;
                        {
                            uint8_t t300 = GM_LD(uint8_t, ((((uint8_t *)t221) + 24) + 0));
                            uint8_t t301 = (uint8_t)(t300 == ((uint8_t)1ULL));
                            if (!t301) {
                                goto gm_lb43;
                            }
                            gm_t88rcucg1b7uk t302 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t221) + 24) + 8));
                            gm_l35 = t302;
                            gm_b16_8 t303 = GM_LD(gm_b16_8, (((((uint8_t *)t221) + 24) + 8) + 8));
                            gm_l36 = t303;
                            GM_ST(uint32_t, ((uint8_t *)&F.l6), ((uint32_t)10ULL));
                            void * t304 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t305)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t305, gm_src1vqcngjdmom7, 326, 36);
                            uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)t304) + (uintptr_t)((uint64_t)0ULL) * 8));
                            GM_ST(uint64_t, (((uint8_t *)&F.l6) + 56), t306);
                            uint64_t t307 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint8_t t308 = (t307 > ((uint64_t)1ULL));
                            if (t308) {
                                void * t309 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)t309) + (uintptr_t)((uint64_t)1ULL) * 8));
                                gm_l61 = t311;
                            } else {
                                gm_l61 = ((uint64_t)0ULL);
                            }
                            uint64_t t312 = gm_l61;
                            GM_ST(uint64_t, (((uint8_t *)&F.l6) + 64), t312);
                            void * t313 = F.l0;
                            gm_t88rcucg1b7uk t314 = gm_l35;
                            uint64_t t315 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t313, t314);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint64_t, (((uint8_t *)&F.l6) + 72), t315);
                            void * t316 = F.l0;
                            void * t317 = GM_LD(void *, (((uint8_t *)t316) + 8));
                            gm_t88rcucg1b7uk t318 = gm_l35;
                            uint32_t t319 = gm_f_field_bits_2ktfm1k_sso7d0d((void *)NULL, cx, NULL, t317, t318);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint32_t, (((uint8_t *)&F.l6) + 8), t319);
                            void * t320 = F.l0;
                            void * t321 = GM_LD(void *, (((uint8_t *)t320) + 8));
                            void * t322 = (void *)(((uint8_t *)t321) + 8);
                            gm_t88rcucg1b7uk t323 = gm_l35;
                            uint8_t t324 = gm_f_is_signed_integer_s66djm7(t322, GM_CONV(gm_csguankko4lmhd, t323));
                            GM_ST(uint8_t, (((uint8_t *)&F.l6) + 80), t324);
                            gm_b16_8 t325 = gm_l36;
                            gm_l37 = t325;
                            gm_l38 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t327 = gm_l38;
                                    uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                    uint8_t t329 = (t327 < t328);
                                    if (!t329) {
                                        goto gm_lb44;
                                    }
                                    {
                                        void * t330 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                        uint64_t t331 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                        uint64_t t332 = gm_l38;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l39), (((uint8_t *)t330) + (uintptr_t)t332 * 72), 72);
                                                }
                                                {
                                                    void * t333 = (void *)(((uint8_t *)&F.l6) + 88);
                                                    void * t334 = F.l0;
                                                    void * t335 = (void *)(((uint8_t *)t334) + 16);
                                                    gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
                                                    uint32_t t337 = gm_f_text_6teacsn_sso7d0d((void *)NULL, cx, NULL, t335, t336);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll326;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t338 = (uint8_t)(((((uint8_t *)&F.l39) + 16))[4] != 0);
                                                            if (!t338) {
                                                                goto gm_lb50;
                                                            }
                                                            gm_t88rcucg1b7uk t339 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l39) + 16));
                                                            gm_l40 = t339;
                                                            void * t340 = F.l0;
                                                            gm_t88rcucg1b7uk t341 = gm_l40;
                                                            uint32_t t342 = gm_f_desc_9mueq6a_sso7d0d((void *)NULL, cx, NULL, t340, t341);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll326;
                                                            }
                                                            gm_l62 = t342;
                                                            goto gm_lb49;
                                                        }
gm_lb50:;
                                                        gm_l62 = ((uint32_t)4294967295ULL);
                                                    }
gm_lb49:;
                                                    uint32_t t343 = gm_l62;
                                                    gm_tbil905j7kv47 t344 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l39) + 24));
                                                    gm_f_to_i128_o7ud1ue((void *)&gm_l64, &t344);
                                                    uint8_t t345 = (uint8_t)((((uint8_t *)&gm_l64))[16] != 0);
                                                    if (t345) {
                                                        __int128 t346 = GM_LD(__int128, ((uint8_t *)&gm_l64));
                                                        gm_l63 = t346;
                                                    } else {
                                                        gm_l63 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                                    }
                                                    __int128 t347 = gm_l63;
                                                    int64_t t348 = (int64_t)t347;
                                                    gm_tthoja965mkca t349;
                                                    GM_ST(uint32_t, ((uint8_t *)&t349 + 0), t337);
                                                    GM_ST(uint32_t, ((uint8_t *)&t349 + 4), t343);
                                                    GM_ST(int64_t, ((uint8_t *)&t349 + 8), t348);
                                                    gm_b0_1 t350 = gm_f_push_boarefp_sso7d0d((void *)NULL, cx, NULL, t333, t349);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll326;
                                                    }
                                                }
                                                goto gm_lb47;
                                            }
gm_lb48:;
                                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 331, 21);
                                        }
gm_lb47:;
                                    }
gm_lb46:;
                                    uint64_t t351 = gm_l38;
                                    uint64_t t352 = (uint64_t)((uint64_t)t351 + (uint64_t)((uint64_t)1ULL));
                                    gm_l38 = t352;
                                }
                            }
                            goto gm_ls353;
gm_ll326:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb44; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb46; }
                            }
                            goto gm_lad;
gm_ls353:;
gm_lb44:;
                            goto gm_lb28;
                        }
gm_lb43:;
                        {
                            uint8_t t354 = GM_LD(uint8_t, ((((uint8_t *)t221) + 24) + 0));
                            uint8_t t355 = (uint8_t)(t354 == ((uint8_t)2ULL));
                            if (!t355) {
                                goto gm_lb51;
                            }
                            void * t356 = F.l0;
                            void * t357 = (void *)(((uint8_t *)t356) + 16);
                            void * t358 = gm_l24;
                            gm_b16_8 t359 = GM_LD(gm_b16_8, ((uint8_t *)t358));
                            gm_tnpifv20irnph t360;
                            GM_ST(gm_b16_8, ((uint8_t *)&t360 + 0), t359);
                            gm_b16_8 t361 = gm_f_format_gkjg5ld_sso7d0d((void *)NULL, cx, NULL, t360);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t362 = GM_LD(gm_b16_8, ((uint8_t *)&t361));
                            uint32_t t363 = gm_f_text_6teacsn_sso7d0d((void *)NULL, cx, NULL, t357, t362);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint32_t, (((uint8_t *)&F.l6) + 4), t363);
                            goto gm_lb28;
                        }
gm_lb51:;
                        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 311, 13);
                    }
gm_lb28:;
                    goto gm_lb3;
                }
gm_lb27:;
            }
            {
                {
                    void * t364 = F.l0;
                    void * t365 = (void *)(((uint8_t *)t364) + 16);
                    void * t366 = F.l0;
                    void * t367 = GM_LD(void *, (((uint8_t *)t366) + 8));
                    void * t368 = (void *)(((uint8_t *)t367) + 8);
                    gm_t88rcucg1b7uk t369 = gm_l1;
                    gm_b16_8 t370 = gm_f_show_kmjeh8s_sso7d0d((void *)NULL, cx, NULL, t368, t369);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t371;
                    GM_ST(gm_b16_8, ((uint8_t *)&t371 + 0), t370);
                    gm_b16_8 t372 = gm_f_format_gkjg5ld_sso7d0d((void *)NULL, cx, NULL, t371);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t373 = GM_LD(gm_b16_8, ((uint8_t *)&t372));
                    uint32_t t374 = gm_f_text_6teacsn_sso7d0d((void *)NULL, cx, NULL, t365, t373);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)&F.l6) + 4), t374);
                    goto gm_lb3;
                }
gm_lb52:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 268, 5);
            }
        }
gm_lb3:;
    }
    {
        uint64_t t375 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 32));
        uint8_t t376 = (t375 > ((uint64_t)0ULL));
        if (t376) {
            void * t377 = F.l0;
            uint32_t t378 = gm_f_shared_245c429_sso7d0d((void *)NULL, cx, NULL, t377, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l7)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint32_t, (((uint8_t *)&F.l6) + 40), t378);
        }
        void * t379 = F.l0;
        gm_tq7l3f0hgmam0 t380;
        gm_f_new_table_86mol7v_sso7d0d((void *)&t380, (void *)NULL, cx, NULL, t379);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l41 = t380;
        gm_b16_8 t381 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 88));
        gm_l42 = t381;
        gm_l43 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t383 = gm_l43;
                uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                uint8_t t385 = (t383 < t384);
                if (!t385) {
                    goto gm_lb53;
                }
                {
                    void * t386 = GM_LD(void *, ((uint8_t *)&gm_l42));
                    uint64_t t387 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                    uint64_t t388 = gm_l43;
                    {
                        {
                            uint32_t t389 = GM_LD(uint32_t, (((uint8_t *)t386) + (uintptr_t)t388 * 16));
                            gm_l44 = t389;
                            uint32_t t390 = GM_LD(uint32_t, ((((uint8_t *)t386) + (uintptr_t)t388 * 16) + 4));
                            gm_l45 = t390;
                            int64_t t391 = GM_LD(int64_t, ((((uint8_t *)t386) + (uintptr_t)t388 * 16) + 8));
                            gm_l46 = t391;
                            void * t392 = (void *)((uint8_t *)&F.l41);
                            uint32_t t393 = gm_l44;
                            gm_b0_1 t394 = gm_f_put_ptr_75mt4gg_sso7d0d((void *)NULL, cx, NULL, t392, t393, ((int64_t)0LL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            void * t395 = (void *)((uint8_t *)&F.l41);
                            gm_b0_1 t396 = gm_f_pad_to_jsqssjv_sso7d0d((void *)NULL, cx, NULL, t395, ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            void * t397 = (void *)((uint8_t *)&F.l41);
                            int64_t t398 = gm_l46;
                            uint64_t t399;
                            memset(&t399, 0, sizeof t399); memcpy(&t399, ((uint8_t *)&t398), sizeof t399 < 8 ? sizeof t399 : 8);
                            gm_b0_1 t400 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t397, t399, ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            void * t401 = (void *)((uint8_t *)&F.l41);
                            uint32_t t402 = gm_l45;
                            gm_b0_1 t403 = gm_f_put_ptr_75mt4gg_sso7d0d((void *)NULL, cx, NULL, t401, t402, ((int64_t)0LL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            void * t404 = (void *)((uint8_t *)&F.l41);
                            gm_b0_1 t405 = gm_f_pad_to_jsqssjv_sso7d0d((void *)NULL, cx, NULL, t404, ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_ll382;
                            }
                            goto gm_lb56;
                        }
gm_lb57:;
                        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 340, 5);
                    }
gm_lb56:;
                }
gm_lb55:;
                uint64_t t406 = gm_l43;
                uint64_t t407 = (uint64_t)((uint64_t)t406 + (uint64_t)((uint64_t)1ULL));
                gm_l43 = t407;
            }
        }
        goto gm_ls408;
gm_ll382:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb53; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb55; }
        }
        goto gm_lad;
gm_ls408:;
gm_lb53:;
        void * t409 = F.l0;
        gm_tq7l3f0hgmam0 t410;
        gm_f_new_table_86mol7v_sso7d0d((void *)&t410, (void *)NULL, cx, NULL, t409);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l47 = t410;
        void * t411 = (void *)((uint8_t *)&F.l47);
        F.l48 = t411;
        gm_closure t412 = ((gm_closure){(void *)gm_f_flag_j159tko, (void *)&F.h, cx});
        gm_l49 = t412;
        void * t413 = F.l48;
        uint32_t t414 = GM_LD(uint32_t, ((uint8_t *)&F.l6));
        uint64_t t415 = (uint64_t)t414;
        gm_b0_1 t416 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t413, t415, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t417 = F.l48;
        void * t418 = F.l0;
        gm_t88rcucg1b7uk t419 = gm_l1;
        uint64_t t420 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t418, t419);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t421 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t417, t420, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t422 = F.l48;
        void * t423 = F.l0;
        gm_t88rcucg1b7uk t424 = gm_l1;
        uint64_t t425 = gm_f_align_of_jdv3811_sso7d0d((void *)NULL, cx, NULL, t423, t424);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t426 = F.l4;
        gm_b0_1 t427 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t422, t425, t426);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t428 = (void *)((uint8_t *)&F.l47);
        uint32_t t429 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 4));
        gm_b0_1 t430 = gm_f_put_ptr_75mt4gg_sso7d0d((void *)NULL, cx, NULL, t428, t429, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t431 = F.l48;
        uint32_t t432 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 8));
        uint64_t t433 = (uint64_t)t432;
        gm_b0_1 t434 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t431, t433, ((uint64_t)2ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t435 = gm_l49;
        uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 12));
        gm_closure t437 = t435;
        gm_node *ccx438 = t437.cx;
        gm_node cn439; { gm_node *f = gm_find(cx, 587034433); if (f) { cn439 = *f; cn439.next = ccx438; ccx438 = &cn439; } }
        void * t440 = t437.code;
        gm_b0_1 t441;
        if (GM_PTR_TAGGED(t440)) {
            ((void (*)(uint8_t))GM_PTR_UNTAG(t440))(t436);
        } else {
            t441 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))t440)(t437.env, ccx438, NULL, t436);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t442 = F.l48;
        uint64_t t443 = F.l4;
        gm_b0_1 t444 = gm_f_pad_to_jsqssjv_sso7d0d((void *)NULL, cx, NULL, t442, t443);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t445 = (void *)((uint8_t *)&F.l47);
        uint32_t t446 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 16));
        gm_b0_1 t447 = gm_f_put_ptr_75mt4gg_sso7d0d((void *)NULL, cx, NULL, t445, t446, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t448 = (void *)((uint8_t *)&F.l47);
        uint32_t t449 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 20));
        gm_b0_1 t450 = gm_f_put_ptr_75mt4gg_sso7d0d((void *)NULL, cx, NULL, t448, t449, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t451 = F.l48;
        gm_b0_1 t452 = gm_f_pad_to_jsqssjv_sso7d0d((void *)NULL, cx, NULL, t451, ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t453 = F.l48;
        uint64_t t454 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 24));
        gm_b0_1 t455 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t453, t454, ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t456 = F.l48;
        uint64_t t457 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 32));
        uint64_t t458 = F.l4;
        gm_b0_1 t459 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t456, t457, t458);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t460 = (void *)((uint8_t *)&F.l47);
        uint32_t t461 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 40));
        gm_b0_1 t462 = gm_f_put_ptr_75mt4gg_sso7d0d((void *)NULL, cx, NULL, t460, t461, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t463 = gm_l49;
        uint8_t t464 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 44));
        gm_closure t465 = t463;
        gm_node *ccx466 = t465.cx;
        gm_node cn467; { gm_node *f = gm_find(cx, 587034433); if (f) { cn467 = *f; cn467.next = ccx466; ccx466 = &cn467; } }
        void * t468 = t465.code;
        gm_b0_1 t469;
        if (GM_PTR_TAGGED(t468)) {
            ((void (*)(uint8_t))GM_PTR_UNTAG(t468))(t464);
        } else {
            t469 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))t468)(t465.env, ccx466, NULL, t464);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t470 = F.l48;
        gm_b0_1 t471 = gm_f_pad_to_jsqssjv_sso7d0d((void *)NULL, cx, NULL, t470, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t472 = F.l48;
        uint64_t t473 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 48));
        gm_b0_1 t474 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t472, t473, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t475 = F.l48;
        uint64_t t476 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 56));
        gm_b0_1 t477 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t475, t476, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t478 = F.l48;
        uint64_t t479 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 64));
        gm_b0_1 t480 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t478, t479, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t481 = F.l48;
        uint64_t t482 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 72));
        if (!((uint64_t)(t482) <= 255ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 368, 14);
        uint8_t t483 = (uint8_t)t482;
        gm_b0_1 t484 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t481, t483);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t485 = gm_l49;
        uint8_t t486 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 80));
        gm_closure t487 = t485;
        gm_node *ccx488 = t487.cx;
        gm_node cn489; { gm_node *f = gm_find(cx, 587034433); if (f) { cn489 = *f; cn489.next = ccx488; ccx488 = &cn489; } }
        void * t490 = t487.code;
        gm_b0_1 t491;
        if (GM_PTR_TAGGED(t490)) {
            ((void (*)(uint8_t))GM_PTR_UNTAG(t490))(t486);
        } else {
            t491 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t))t490)(t487.env, ccx488, NULL, t486);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t492 = F.l48;
        gm_b0_1 t493 = gm_f_pad_to_jsqssjv_sso7d0d((void *)NULL, cx, NULL, t492, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t494 = F.l48;
        uint64_t t495 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 88) + 8));
        uint64_t t496 = (uint64_t)t495;
        gm_b0_1 t497 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t494, t496, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t498 = (void *)((uint8_t *)&F.l47);
        uint64_t t499 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 88) + 8));
        uint8_t t500 = ((t499 == ((uint64_t)0ULL)));
        if (t500) {
            gm_l65 = ((uint32_t)4294967295ULL);
        } else {
            void * t501 = F.l0;
            uint32_t t502 = gm_f_shared_245c429_sso7d0d((void *)NULL, cx, NULL, t501, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l41)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l65 = t502;
        }
        uint32_t t503 = gm_l65;
        gm_b0_1 t504 = gm_f_put_ptr_75mt4gg_sso7d0d((void *)NULL, cx, NULL, t498, t503, ((int64_t)0LL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t505 = F.l0;
        void * t506 = (void *)(((uint8_t *)t505) + 16);
        uint32_t t507 = gm_l3;
        gm_b0_1 t508 = gm_f_set_data_r64i678_sso7d0d((void *)NULL, cx, NULL, t506, t507, &(*(gm_tq7l3f0hgmam0 *)((uint8_t *)&F.l47)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t509 = gm_l3;
        F.ret = t509;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_field_lecbvm8(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint64_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_field_lecbvm8 F;
    uint32_t gm_l0; /* name */
    uint64_t gm_l1; /* off */
    gm_t88rcucg1b7uk gm_l2; /* ft */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_desc_9mueq6a *)((&F.h)->up))->l7);
    uint32_t t3 = gm_l0;
    gm_b0_1 t4 = gm_f_put_ptr_75mt4gg((void *)NULL, cx, NULL, t2, t3, ((int64_t)0LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = (void *)((uint8_t *)&((struct gm_fr_desc_9mueq6a *)((&F.h)->up))->l7);
    uint64_t t6 = gm_l1;
    uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_desc_9mueq6a *)((&F.h)->up))->l4));
    gm_b0_1 t8 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = (void *)((uint8_t *)&((struct gm_fr_desc_9mueq6a *)((&F.h)->up))->l7);
    void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_desc_9mueq6a *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t11 = gm_l2;
    uint32_t t12 = gm_f_desc_9mueq6a((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t13 = gm_f_put_ptr_75mt4gg((void *)NULL, cx, NULL, t9, t12, ((int64_t)0LL));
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_flag_j159tko(void *env, gm_node *cx, gm_node *inst, uint8_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_bc9kp68(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_bc9kp68 F;
    uint32_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_closure t2 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l7));
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l17));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l20));
    uint32_t t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l24));
    uint32_t t8 = gm_f_element_buvpt09((void *)NULL, cx, NULL, t4, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l21));
    uint32_t t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l24));
    uint32_t t13 = gm_f_element_buvpt09((void *)NULL, cx, NULL, t9, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t14 = t2;
    gm_node *ccx15 = t14.cx;
    gm_node cn16; { gm_node *f = gm_find(cx, 587034433); if (f) { cn16 = *f; cn16.next = ccx15; ccx15 = &cn16; } }
    void * t17 = t14.code;
    gm_b0_1 t18;
    if (GM_PTR_TAGGED(t17)) {
        ((void (*)(gm_csguankko4lmhd, uint32_t, uint32_t))GM_PTR_UNTAG(t17))(GM_CONV(gm_csguankko4lmhd, t3), t8, t13);
    } else {
        t18 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk, uint32_t, uint32_t))t17)(t14.env, ccx15, NULL, t3, t8, t13);
    }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_h5jkv9n(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_h5jkv9n F;
    uint32_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_closure t2 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l7));
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l15));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l2));
    uint32_t t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l16));
    uint32_t t8 = gm_f_element_buvpt09((void *)NULL, cx, NULL, t4, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l3));
    uint32_t t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l16));
    uint32_t t13 = gm_f_element_buvpt09((void *)NULL, cx, NULL, t9, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_closure t14 = t2;
    gm_node *ccx15 = t14.cx;
    gm_node cn16; { gm_node *f = gm_find(cx, 587034433); if (f) { cn16 = *f; cn16.next = ccx15; ccx15 = &cn16; } }
    void * t17 = t14.code;
    gm_b0_1 t18;
    if (GM_PTR_TAGGED(t17)) {
        ((void (*)(gm_csguankko4lmhd, uint32_t, uint32_t))GM_PTR_UNTAG(t17))(GM_CONV(gm_csguankko4lmhd, t3), t8, t13);
    } else {
        t18 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk, uint32_t, uint32_t))t17)(t14.env, ccx15, NULL, t3, t8, t13);
    }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_lga9onm(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_lga9onm F;
    uint32_t gm_l0; /* k */
    GM_STACK_CHECK(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mix_elems_s9kfb6t *)((&F.h)->up))->l0));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_mix_elems_s9kfb6t *)((&F.h)->up))->l6));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mix_elems_s9kfb6t *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t5 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_mix_elems_s9kfb6t *)((&F.h)->up))->l1));
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mix_elems_s9kfb6t *)((&F.h)->up))->l0));
    uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_mix_elems_s9kfb6t *)((&F.h)->up))->l2));
    uint32_t t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_mix_elems_s9kfb6t *)((&F.h)->up))->l7));
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)7ULL));
    uint32_t t11 = gm_f_element_buvpt09((void *)NULL, cx, NULL, t6, t7, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mix_elems_s9kfb6t *)((&F.h)->up))->l0));
    uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_mix_elems_s9kfb6t *)((&F.h)->up))->l6));
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)7ULL));
    uint32_t t15 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t12, t14, t13, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t16 = gm_f_mix_at_r3ejh26((void *)NULL, cx, NULL, t4, t5, t11, t15, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t17 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t2, t10, t3, t16, ((uint64_t)0ULL));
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
__attribute__((aligned(4))) uint32_t gm_f_less_at_l7si69t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_less_at_l7si69t F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    void * gm_l4; /* g */
    gm_b16_8 gm_l8; /* offs */
    gm_b16_8 gm_l9; /* elems */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_t88rcucg1b7uk gm_l13; /* e */
    uint64_t gm_l14; /* len */
    uint32_t gm_l18; /* pn */
    uint32_t gm_l19; /* qn */
    uint32_t gm_l22; /* shorter */
    uint32_t gm_l23; /* n */
    uint32_t gm_l25; /* c */
    uint32_t gm_l26; /* id */
    gm_t88rcucg1b7uk gm_l27; /* tag */
    gm_t88rcucg1b7uk gm_l29; /* u */
    GM_STACK_CHECK(&F, 1868u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    uint8_t gm_l30;
    uint8_t gm_l31;
    gm_tftb1odc739t5 gm_l32;
    uint8_t gm_l33;
    gm_tqcc6dmlne11b gm_l34;
    gm_tbccvikg6b96e gm_l35;
    gm_tlehlk3mrhb8h gm_l36;
    gm_tlcm4lvu3g1a8 gm_l37;
    {
        void * t25 = F.l0;
        void * t26 = GM_LD(void *, ((uint8_t *)t25));
        gm_l4 = t26;
        void * t27 = gm_l4;
        gm_t88rcucg1b7uk t28 = gm_l1;
        gm_tftb1odc739t5 t29 = gm_f_rep_of_t2rl79g((void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l32 = t29;
        {
            {
                uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                uint8_t t31 = (uint8_t)(t30 == ((uint8_t)1ULL));
                if (!t31) {
                    goto gm_lb2;
                }
                gm_l31 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l31 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 42, 8);
        }
gm_lb1:;
        uint8_t t32 = gm_l31;
        if (t32) {
            gm_l30 = ((uint8_t)1);
        } else {
            void * t33 = gm_l4;
            gm_t88rcucg1b7uk t34 = gm_l1;
            gm_f_num_of_422e9hl((void *)&gm_l34, (void *)NULL, cx, NULL, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l34))[16] != 0);
                    if (t35) {
                        goto gm_lb5;
                    }
                    gm_l33 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l33 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 42, 37);
            }
gm_lb4:;
            uint8_t t36 = gm_l33;
            gm_l30 = t36;
        }
        uint8_t t37 = gm_l30;
        if (t37) {
            void * t38 = F.l0;
            gm_t88rcucg1b7uk t39 = gm_l1;
            void * t40 = F.l0;
            gm_t88rcucg1b7uk t41 = gm_l1;
            uint32_t t42 = F.l2;
            gm_ts6oqppjh0ba3 t43;
            GM_ST(uint8_t, (uint8_t *)&t43 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)10ULL));
            gm_tj2m9dbh1ekv6 t44 = gm_f_value_at_22le8av((void *)NULL, cx, NULL, t40, t41, t42, ((uint64_t)0ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t45 = F.l0;
            gm_t88rcucg1b7uk t46 = gm_l1;
            uint32_t t47 = F.l3;
            gm_tj2m9dbh1ekv6 t48 = gm_f_value_at_22le8av((void *)NULL, cx, NULL, t45, t46, t47, ((uint64_t)0ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t49 = gm_f_ordered_a3lh63c((void *)NULL, cx, NULL, t38, t39, t43, t44, t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t49;
            goto gm_fret;
        }
        void * t50 = F.l0;
        uint32_t t51 = gm_f_slot_bytes_lhh2p0m((void *)NULL, cx, NULL, t50, ((uint64_t)8ULL), ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t51;
        void * t52 = F.l0;
        uint32_t t53 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t53;
        gm_closure t54 = ((gm_closure){(void *)gm_f_part_j8b0ok8, (void *)&F.h, cx});
        F.l7 = t54;
        void * t55 = gm_l4;
        void * t56 = GM_LD(void *, (((uint8_t *)t55) + 8));
        gm_t88rcucg1b7uk t57 = gm_l1;
        gm_f_layout_a5ovnrm((void *)&gm_l35, (void *)NULL, cx, NULL, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l35) + 16));
        gm_l8 = t58;
        void * t59 = gm_l4;
        gm_t88rcucg1b7uk t60 = gm_l1;
        gm_f_kind_of_3jjrs0s((void *)&gm_l36, t59, GM_CONV(gm_csguankko4lmhd, t60));
        {
            {
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)12ULL));
                    if (!t62) {
                        goto gm_lb8;
                    }
                    gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l36) + 8));
                    gm_l9 = t63;
                    gm_b16_8 t64 = gm_l9;
                    gm_l10 = t64;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t66 = gm_l11;
                            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t68 = (t66 < t67);
                            if (!t68) {
                                goto gm_lb9;
                            }
                            {
                                uint64_t t69 = gm_l11;
                                void * t70 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t72 = gm_l11;
                                gm_t88rcucg1b7uk t73 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t70) + (uintptr_t)t72 * 4));
                                gm_tlcm4lvu3g1a8 t74;
                                GM_ST(uint32_t, (uint8_t *)&t74 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t74 + 0), t69);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t74 + 8), t73);
                                gm_l37 = t74;
                                {
                                    {
                                        uint64_t t75 = GM_LD(uint64_t, ((uint8_t *)&gm_l37));
                                        gm_l12 = t75;
                                        gm_t88rcucg1b7uk t76 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l37) + 8));
                                        gm_l13 = t76;
                                        void * t77 = gm_l4;
                                        gm_t88rcucg1b7uk t78 = gm_l13;
                                        gm_tftb1odc739t5 t79 = gm_f_rep_of_t2rl79g((void *)NULL, cx, NULL, t77, t78);
                                        if (gm_unw.kind) {
                                            goto gm_ll65;
                                        }
                                        uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
                                        uint8_t t81 = (uint8_t)(!(t80 == ((uint8_t)0ULL)));
                                        gm_tftb1odc739t5 t82;
                                        GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)0ULL));
                                        if (t81) {
                                            gm_closure t83 = F.l7;
                                            gm_t88rcucg1b7uk t84 = gm_l13;
                                            void * t85 = F.l0;
                                            uint32_t t86 = F.l2;
                                            void * t87 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint64_t t89 = gm_l12;
                                            if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_src1vqcngjdmom7, 58, 94);
                                            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)t87) + (uintptr_t)t89 * 8));
                                            uint32_t t91 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t85, t86, t90);
                                            if (gm_unw.kind) {
                                                goto gm_ll65;
                                            }
                                            void * t92 = F.l0;
                                            uint32_t t93 = F.l3;
                                            void * t94 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint64_t t96 = gm_l12;
                                            if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_src1vqcngjdmom7, 58, 116);
                                            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)t94) + (uintptr_t)t96 * 8));
                                            uint32_t t98 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t92, t93, t97);
                                            if (gm_unw.kind) {
                                                goto gm_ll65;
                                            }
                                            gm_closure t99 = t83;
                                            gm_node *ccx100 = t99.cx;
                                            gm_node cn101; { gm_node *f = gm_find(cx, 587034433); if (f) { cn101 = *f; cn101.next = ccx100; ccx100 = &cn101; } }
                                            void * t102 = t99.code;
                                            gm_b0_1 t103;
                                            if (GM_PTR_TAGGED(t102)) {
                                                ((void (*)(gm_csguankko4lmhd, uint32_t, uint32_t))GM_PTR_UNTAG(t102))(GM_CONV(gm_csguankko4lmhd, t84), t91, t98);
                                            } else {
                                                t103 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk, uint32_t, uint32_t))t102)(t99.env, ccx100, NULL, t84, t91, t98);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll65;
                                            }
                                        }
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 58, 13);
                                }
gm_lb12:;
                            }
gm_lb11:;
                            uint64_t t104 = gm_l11;
                            uint64_t t105 = (uint64_t)((uint64_t)t104 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t105;
                        }
                    }
                    goto gm_ls106;
gm_ll65:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb9; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb11; }
                    }
                    goto gm_lad;
gm_ls106:;
gm_lb9:;
                    void * t107 = F.l0;
                    uint32_t t108 = F.l5;
                    gm_t9qkh0rsooc8d t109;
                    GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)7ULL));
                    gm_b0_1 t110 = gm_f_set_const_9hmlvgl((void *)NULL, cx, NULL, t107, t109, t108, ((int64_t)0LL), ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                    uint8_t t112 = (uint8_t)(t111 == ((uint8_t)11ULL));
                    if (!t112) {
                        goto gm_lb14;
                    }
                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                    gm_l14 = t113;
                    gm_t88rcucg1b7uk t114 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l36) + 8) + 8));
                    F.l15 = t114;
                    void * t115 = gm_l4;
                    gm_t88rcucg1b7uk t116 = F.l15;
                    uint64_t t117 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t115, t116);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l16 = t117;
                    {
                        void * t118 = gm_l4;
                        gm_t88rcucg1b7uk t119 = F.l15;
                        gm_tlehlk3mrhb8h t120;
                        gm_f_kind_of_3jjrs0s((void *)&t120, t118, GM_CONV(gm_csguankko4lmhd, t119));
                        gm_tjcj4j2gbh6c8 t121;
                        GM_ST(uint8_t, (uint8_t *)&t121 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)0));
                        GM_ST(uint16_t, ((uint8_t *)&t121 + 2), ((uint16_t)8ULL));
                        uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&t120) + 0));
                        uint8_t t123 = (uint8_t)(t122 == ((uint8_t)0ULL));
                        if (t123) {
                            gm_tjcj4j2gbh6c8 t124 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t120) + 8));
                            t123 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t124), ((uint8_t *)&t121));
                        }
                        uint8_t t125 = (uint8_t)(t123);
                        gm_tlehlk3mrhb8h t126;
                        memset(&t126, 0, sizeof t126);
                        GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t126 + 8), t121);
                        if (t125) {
                            void * t127 = F.l0;
                            uint32_t t128 = F.l5;
                            void * t129 = F.l0;
                            void * t130 = F.l0;
                            uint32_t t131 = F.l2;
                            uint32_t t132 = F.l3;
                            void * t133 = F.l0;
                            uint64_t t134 = gm_l14;
                            gm_t9qkh0rsooc8d t135;
                            GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)7ULL));
                            gm_t9qkh0rsooc8d t136;
                            GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)2ULL));
                            if (!((uint64_t)(t134) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 64, 79);
                            int64_t t137 = (int64_t)t134;
                            uint32_t t138 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t133, t137);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint32_t t139 = gm_f_compare_bytes_sa4p94g((void *)NULL, cx, NULL, t130, t131, t132, t138);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint32_t t140 = gm_f_cmp_imm_qaovhot((void *)NULL, cx, NULL, t129, t136, t139, ((int64_t)0LL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t141 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t127, t135, t128, t140, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t142 = F.l0;
                            void * t143 = F.l0;
                            uint64_t t144 = gm_l14;
                            if (!((uint64_t)(t144) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 66, 36);
                            int64_t t145 = (int64_t)t144;
                            uint32_t t146 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t143, t145);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_closure t147 = ((gm_closure){(void *)gm_f_fn_h5jkv9n, (void *)&F.h, cx});
                            gm_b0_1 t148 = gm_f_count_loop_ine1hnr((void *)NULL, cx, NULL, t142, t146, t147);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t149 = F.l0;
                            uint32_t t150 = F.l5;
                            gm_t9qkh0rsooc8d t151;
                            GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)7ULL));
                            gm_b0_1 t152 = gm_f_set_const_9hmlvgl((void *)NULL, cx, NULL, t149, t151, t150, ((int64_t)0LL), ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb7;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                    uint8_t t154 = (uint8_t)(t153 == ((uint8_t)10ULL));
                    if (!t154) {
                        goto gm_lb15;
                    }
                    gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l36) + 8) + 4));
                    F.l17 = t155;
                    void * t156 = F.l0;
                    uint32_t t157 = F.l2;
                    void * t158 = gm_l4;
                    uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)t158) + 496));
                    uint32_t t160 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t156, t157, t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t160;
                    void * t161 = F.l0;
                    uint32_t t162 = F.l3;
                    void * t163 = gm_l4;
                    uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)t163) + 496));
                    uint32_t t165 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t161, t162, t164);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t165;
                    void * t166 = F.l0;
                    gm_t88rcucg1b7uk t167 = F.l17;
                    void * t168 = F.l0;
                    uint32_t t169 = F.l2;
                    uint32_t t170 = gm_f_get_ptr_sr46ag2((void *)NULL, cx, NULL, t168, t169, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t171 = gm_l18;
                    uint32_t t172 = gm_f_readable_0bgpl0t((void *)NULL, cx, NULL, t166, t167, t170, t171);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l20 = t172;
                    void * t173 = F.l0;
                    gm_t88rcucg1b7uk t174 = F.l17;
                    void * t175 = F.l0;
                    uint32_t t176 = F.l3;
                    uint32_t t177 = gm_f_get_ptr_sr46ag2((void *)NULL, cx, NULL, t175, t176, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t178 = gm_l19;
                    uint32_t t179 = gm_f_readable_0bgpl0t((void *)NULL, cx, NULL, t173, t174, t177, t178);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l21 = t179;
                    void * t180 = F.l0;
                    uint32_t t181 = gm_l18;
                    uint32_t t182 = gm_l19;
                    gm_t9qkh0rsooc8d t183;
                    GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)6ULL));
                    uint32_t t184 = gm_f_cmp_5c1pdns((void *)NULL, cx, NULL, t180, t183, t181, t182);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t184;
                    void * t185 = F.l0;
                    uint32_t t186 = gm_l22;
                    uint32_t t187 = gm_l18;
                    uint32_t t188 = gm_l19;
                    gm_t9qkh0rsooc8d t189 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
                    uint32_t t190 = gm_f_choose_sjtkeck((void *)NULL, cx, NULL, t185, t186, t187, t188, t189);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l23 = t190;
                    void * t191 = gm_l4;
                    gm_t88rcucg1b7uk t192 = F.l17;
                    uint64_t t193 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t191, t192);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l24 = t193;
                    void * t194 = F.l0;
                    uint32_t t195 = F.l5;
                    uint32_t t196 = gm_l22;
                    gm_t9qkh0rsooc8d t197;
                    GM_ST(uint8_t, ((uint8_t *)&t197 + 0), ((uint8_t)7ULL));
                    gm_b0_1 t198 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t194, t197, t195, t196, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t199 = gm_l4;
                        gm_t88rcucg1b7uk t200 = F.l17;
                        gm_tlehlk3mrhb8h t201;
                        gm_f_kind_of_3jjrs0s((void *)&t201, t199, GM_CONV(gm_csguankko4lmhd, t200));
                        gm_tjcj4j2gbh6c8 t202;
                        GM_ST(uint8_t, (uint8_t *)&t202 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t202 + 0), ((uint8_t)0));
                        GM_ST(uint16_t, ((uint8_t *)&t202 + 2), ((uint16_t)8ULL));
                        uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&t201) + 0));
                        uint8_t t204 = (uint8_t)(t203 == ((uint8_t)0ULL));
                        if (t204) {
                            gm_tjcj4j2gbh6c8 t205 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t201) + 8));
                            t204 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t205), ((uint8_t *)&t202));
                        }
                        uint8_t t206 = (uint8_t)(t204);
                        gm_tlehlk3mrhb8h t207;
                        memset(&t207, 0, sizeof t207);
                        GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t207 + 8), t202);
                        if (t206) {
                            void * t208 = F.l0;
                            uint32_t t209 = gm_l23;
                            uint32_t t210 = F.l6;
                            gm_b0_1 t211 = gm_f_when_false_b3lgoa0((void *)NULL, cx, NULL, t208, t209, t210);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t212 = F.l0;
                            uint32_t t213 = F.l20;
                            uint32_t t214 = F.l21;
                            uint32_t t215 = gm_l23;
                            uint32_t t216 = gm_f_compare_bytes_sa4p94g((void *)NULL, cx, NULL, t212, t213, t214, t215);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l25 = t216;
                            void * t217 = F.l0;
                            uint32_t t218 = gm_l25;
                            uint32_t t219 = F.l6;
                            gm_b0_1 t220 = gm_f_when_false_b3lgoa0((void *)NULL, cx, NULL, t217, t218, t219);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t221 = F.l0;
                            uint32_t t222 = F.l5;
                            void * t223 = F.l0;
                            uint32_t t224 = gm_l25;
                            gm_t9qkh0rsooc8d t225;
                            GM_ST(uint8_t, ((uint8_t *)&t225 + 0), ((uint8_t)7ULL));
                            gm_t9qkh0rsooc8d t226;
                            GM_ST(uint8_t, ((uint8_t *)&t226 + 0), ((uint8_t)2ULL));
                            uint32_t t227 = gm_f_cmp_imm_qaovhot((void *)NULL, cx, NULL, t223, t226, t224, ((int64_t)0LL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t228 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t221, t225, t222, t227, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t229 = F.l0;
                            uint32_t t230 = gm_l23;
                            gm_closure t231 = ((gm_closure){(void *)gm_f_fn_bc9kp68, (void *)&F.h, cx});
                            gm_b0_1 t232 = gm_f_count_loop_ine1hnr((void *)NULL, cx, NULL, t229, t230, t231);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb7;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                    uint8_t t234 = (uint8_t)(t233 == ((uint8_t)17ULL));
                    if (!t234) {
                        goto gm_lb16;
                    }
                    uint32_t t235 = GM_LD(uint32_t, (((uint8_t *)&gm_l36) + 8));
                    gm_l26 = t235;
                    void * t236 = gm_l4;
                    void * t237 = GM_LD(void *, (((uint8_t *)t236) + 8));
                    void * t238 = GM_LD(void *, (((uint8_t *)t237) + 1200));
                    uint64_t t239 = GM_LD(uint64_t, ((((uint8_t *)t237) + 1200) + 8));
                    uint32_t t240 = gm_l26;
                    if ((uintptr_t)t240 >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)t240, t239, gm_src1vqcngjdmom7, 88, 30);
                    {
                        {
                            uint8_t t241 = GM_LD(uint8_t, (((((uint8_t *)t238) + (uintptr_t)t240 * 208) + 24) + 0));
                            uint8_t t242 = (uint8_t)(t241 == ((uint8_t)1ULL));
                            if (!t242) {
                                goto gm_lb18;
                            }
                            gm_t88rcucg1b7uk t243 = GM_LD(gm_t88rcucg1b7uk, (((((uint8_t *)t238) + (uintptr_t)t240 * 208) + 24) + 8));
                            gm_l27 = t243;
                            void * t244 = F.l0;
                            uint32_t t245 = F.l5;
                            void * t246 = F.l0;
                            gm_t88rcucg1b7uk t247 = gm_l27;
                            void * t248 = F.l0;
                            uint32_t t249 = F.l2;
                            void * t250 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t251, gm_src1vqcngjdmom7, 89, 77);
                            uint64_t t252 = GM_LD(uint64_t, (((uint8_t *)t250) + (uintptr_t)((uint64_t)0ULL) * 8));
                            gm_t9qkh0rsooc8d t253;
                            GM_ST(uint8_t, ((uint8_t *)&t253 + 0), ((uint8_t)7ULL));
                            uint32_t t254 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t248, t249, t252);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t255 = F.l0;
                            uint32_t t256 = F.l3;
                            void * t257 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t258)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t258, gm_src1vqcngjdmom7, 89, 99);
                            uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)t257) + (uintptr_t)((uint64_t)0ULL) * 8));
                            uint32_t t260 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t255, t256, t259);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint32_t t261 = gm_f_less_at_l7si69t((void *)NULL, cx, NULL, t246, t247, t254, t260);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t262 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t244, t253, t245, t261, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            uint8_t t263 = GM_LD(uint8_t, (((((uint8_t *)t238) + (uintptr_t)t240 * 208) + 24) + 0));
                            uint8_t t264 = (uint8_t)(t263 == ((uint8_t)0ULL));
                            if (!t264) {
                                goto gm_lb19;
                            }
                            memmove(((uint8_t *)&F.l28), (((((uint8_t *)t238) + (uintptr_t)t240 * 208) + 24) + 8), 48);
                            {
                                {
                                    uint8_t t265 = (uint8_t)(((((uint8_t *)&F.l28) + 40))[4] != 0);
                                    if (!t265) {
                                        goto gm_lb21;
                                    }
                                    gm_t88rcucg1b7uk t266 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l28) + 40));
                                    gm_l29 = t266;
                                    void * t267 = F.l0;
                                    uint32_t t268 = F.l5;
                                    void * t269 = F.l0;
                                    gm_t88rcucg1b7uk t270 = gm_l29;
                                    uint32_t t271 = F.l2;
                                    uint32_t t272 = F.l3;
                                    gm_t9qkh0rsooc8d t273;
                                    GM_ST(uint8_t, ((uint8_t *)&t273 + 0), ((uint8_t)7ULL));
                                    uint32_t t274 = gm_f_less_at_l7si69t((void *)NULL, cx, NULL, t269, t270, t271, t272);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t275 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t267, t273, t268, t274, ((uint64_t)0ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb20;
                                }
gm_lb21:;
                                void * t276 = F.l0;
                                uint32_t t277 = F.l5;
                                gm_t9qkh0rsooc8d t278;
                                GM_ST(uint8_t, ((uint8_t *)&t278 + 0), ((uint8_t)7ULL));
                                gm_b0_1 t279 = gm_f_set_const_9hmlvgl((void *)NULL, cx, NULL, t276, t278, t277, ((int64_t)0LL), ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb20:;
                            goto gm_lb17;
                        }
gm_lb19:;
                        {
                            void * t280 = F.l0;
                            uint32_t t281 = F.l5;
                            gm_t9qkh0rsooc8d t282;
                            GM_ST(uint8_t, ((uint8_t *)&t282 + 0), ((uint8_t)7ULL));
                            gm_b0_1 t283 = gm_f_set_const_9hmlvgl((void *)NULL, cx, NULL, t280, t282, t281, ((int64_t)0LL), ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb17;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 88, 24);
                    }
gm_lb17:;
                    goto gm_lb7;
                }
gm_lb16:;
            }
            {
                {
                    void * t284 = F.l0;
                    uint32_t t285 = F.l5;
                    gm_t9qkh0rsooc8d t286;
                    GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)7ULL));
                    gm_b0_1 t287 = gm_f_set_const_9hmlvgl((void *)NULL, cx, NULL, t284, t286, t285, ((int64_t)0LL), ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb7;
                }
gm_lb23:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 56, 5);
            }
        }
gm_lb7:;
    }
    {
        void * t288 = F.l0;
        uint32_t t289 = F.l6;
        gm_b0_1 t290 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t288, t289);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t291 = F.l0;
        uint32_t t292 = F.l6;
        gm_b0_1 t293 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t291, t292);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t294 = F.l0;
        uint32_t t295 = F.l5;
        gm_t9qkh0rsooc8d t296;
        GM_ST(uint8_t, ((uint8_t *)&t296 + 0), ((uint8_t)7ULL));
        uint32_t t297 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t294, t296, t295, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t297;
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
__attribute__((aligned(4))) uint32_t gm_f_less_at_l7si69t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_less_at_l7si69t F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    void * gm_l4; /* g */
    gm_b16_8 gm_l8; /* offs */
    gm_b16_8 gm_l9; /* elems */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_t88rcucg1b7uk gm_l13; /* e */
    uint64_t gm_l14; /* len */
    uint32_t gm_l18; /* pn */
    uint32_t gm_l19; /* qn */
    uint32_t gm_l22; /* shorter */
    uint32_t gm_l23; /* n */
    uint32_t gm_l25; /* c */
    uint32_t gm_l26; /* id */
    gm_t88rcucg1b7uk gm_l27; /* tag */
    gm_t88rcucg1b7uk gm_l29; /* u */
    GM_STACK_CHECK(&F, 1868u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    uint8_t gm_l30;
    uint8_t gm_l31;
    gm_tftb1odc739t5 gm_l32;
    uint8_t gm_l33;
    gm_tqcc6dmlne11b gm_l34;
    gm_tbccvikg6b96e gm_l35;
    gm_tlehlk3mrhb8h gm_l36;
    gm_tlcm4lvu3g1a8 gm_l37;
    {
        void * t25 = F.l0;
        void * t26 = GM_LD(void *, ((uint8_t *)t25));
        gm_l4 = t26;
        void * t27 = gm_l4;
        gm_t88rcucg1b7uk t28 = gm_l1;
        gm_tftb1odc739t5 t29 = gm_f_rep_of_t2rl79g_s8bq5vr((void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l32 = t29;
        {
            {
                uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                uint8_t t31 = (uint8_t)(t30 == ((uint8_t)1ULL));
                if (!t31) {
                    goto gm_lb2;
                }
                gm_l31 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l31 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 42, 8);
        }
gm_lb1:;
        uint8_t t32 = gm_l31;
        if (t32) {
            gm_l30 = ((uint8_t)1);
        } else {
            void * t33 = gm_l4;
            gm_t88rcucg1b7uk t34 = gm_l1;
            gm_f_num_of_422e9hl_s8bq5vr((void *)&gm_l34, (void *)NULL, cx, NULL, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l34))[16] != 0);
                    if (t35) {
                        goto gm_lb5;
                    }
                    gm_l33 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l33 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 42, 37);
            }
gm_lb4:;
            uint8_t t36 = gm_l33;
            gm_l30 = t36;
        }
        uint8_t t37 = gm_l30;
        if (t37) {
            void * t38 = F.l0;
            gm_t88rcucg1b7uk t39 = gm_l1;
            void * t40 = F.l0;
            gm_t88rcucg1b7uk t41 = gm_l1;
            uint32_t t42 = F.l2;
            gm_ts6oqppjh0ba3 t43;
            GM_ST(uint8_t, (uint8_t *)&t43 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)10ULL));
            gm_tj2m9dbh1ekv6 t44 = gm_f_value_at_22le8av_s8bq5vr((void *)NULL, cx, NULL, t40, t41, t42, ((uint64_t)0ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t45 = F.l0;
            gm_t88rcucg1b7uk t46 = gm_l1;
            uint32_t t47 = F.l3;
            gm_tj2m9dbh1ekv6 t48 = gm_f_value_at_22le8av_s8bq5vr((void *)NULL, cx, NULL, t45, t46, t47, ((uint64_t)0ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t49 = gm_f_ordered_a3lh63c_s8bq5vr((void *)NULL, cx, NULL, t38, t39, t43, t44, t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t49;
            goto gm_fret;
        }
        void * t50 = F.l0;
        uint32_t t51 = gm_f_slot_bytes_lhh2p0m_s8bq5vr((void *)NULL, cx, NULL, t50, ((uint64_t)8ULL), ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t51;
        void * t52 = F.l0;
        uint32_t t53 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t53;
        gm_closure t54 = ((gm_closure){(void *)gm_f_part_j8b0ok8, (void *)&F.h, cx});
        F.l7 = t54;
        void * t55 = gm_l4;
        void * t56 = GM_LD(void *, (((uint8_t *)t55) + 8));
        gm_t88rcucg1b7uk t57 = gm_l1;
        gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l35, (void *)NULL, cx, NULL, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l35) + 16));
        gm_l8 = t58;
        void * t59 = gm_l4;
        gm_t88rcucg1b7uk t60 = gm_l1;
        gm_f_kind_of_3jjrs0s((void *)&gm_l36, t59, GM_CONV(gm_csguankko4lmhd, t60));
        {
            {
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)12ULL));
                    if (!t62) {
                        goto gm_lb8;
                    }
                    gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l36) + 8));
                    gm_l9 = t63;
                    gm_b16_8 t64 = gm_l9;
                    gm_l10 = t64;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t66 = gm_l11;
                            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t68 = (t66 < t67);
                            if (!t68) {
                                goto gm_lb9;
                            }
                            {
                                uint64_t t69 = gm_l11;
                                void * t70 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t72 = gm_l11;
                                gm_t88rcucg1b7uk t73 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t70) + (uintptr_t)t72 * 4));
                                gm_tlcm4lvu3g1a8 t74;
                                GM_ST(uint32_t, (uint8_t *)&t74 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t74 + 0), t69);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t74 + 8), t73);
                                gm_l37 = t74;
                                {
                                    {
                                        uint64_t t75 = GM_LD(uint64_t, ((uint8_t *)&gm_l37));
                                        gm_l12 = t75;
                                        gm_t88rcucg1b7uk t76 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l37) + 8));
                                        gm_l13 = t76;
                                        void * t77 = gm_l4;
                                        gm_t88rcucg1b7uk t78 = gm_l13;
                                        gm_tftb1odc739t5 t79 = gm_f_rep_of_t2rl79g_s8bq5vr((void *)NULL, cx, NULL, t77, t78);
                                        if (gm_unw.kind) {
                                            goto gm_ll65;
                                        }
                                        uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
                                        uint8_t t81 = (uint8_t)(!(t80 == ((uint8_t)0ULL)));
                                        gm_tftb1odc739t5 t82;
                                        GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)0ULL));
                                        if (t81) {
                                            gm_closure t83 = F.l7;
                                            gm_t88rcucg1b7uk t84 = gm_l13;
                                            void * t85 = F.l0;
                                            uint32_t t86 = F.l2;
                                            void * t87 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint64_t t89 = gm_l12;
                                            if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_src1vqcngjdmom7, 58, 94);
                                            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)t87) + (uintptr_t)t89 * 8));
                                            uint32_t t91 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t85, t86, t90);
                                            if (gm_unw.kind) {
                                                goto gm_ll65;
                                            }
                                            void * t92 = F.l0;
                                            uint32_t t93 = F.l3;
                                            void * t94 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint64_t t96 = gm_l12;
                                            if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_src1vqcngjdmom7, 58, 116);
                                            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)t94) + (uintptr_t)t96 * 8));
                                            uint32_t t98 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t92, t93, t97);
                                            if (gm_unw.kind) {
                                                goto gm_ll65;
                                            }
                                            gm_closure t99 = t83;
                                            gm_node *ccx100 = t99.cx;
                                            gm_node cn101; { gm_node *f = gm_find(cx, 587034433); if (f) { cn101 = *f; cn101.next = ccx100; ccx100 = &cn101; } }
                                            void * t102 = t99.code;
                                            gm_b0_1 t103;
                                            if (GM_PTR_TAGGED(t102)) {
                                                ((void (*)(gm_csguankko4lmhd, uint32_t, uint32_t))GM_PTR_UNTAG(t102))(GM_CONV(gm_csguankko4lmhd, t84), t91, t98);
                                            } else {
                                                t103 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk, uint32_t, uint32_t))t102)(t99.env, ccx100, NULL, t84, t91, t98);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll65;
                                            }
                                        }
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 58, 13);
                                }
gm_lb12:;
                            }
gm_lb11:;
                            uint64_t t104 = gm_l11;
                            uint64_t t105 = (uint64_t)((uint64_t)t104 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t105;
                        }
                    }
                    goto gm_ls106;
gm_ll65:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb9; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb11; }
                    }
                    goto gm_lad;
gm_ls106:;
gm_lb9:;
                    void * t107 = F.l0;
                    uint32_t t108 = F.l5;
                    gm_t9qkh0rsooc8d t109;
                    GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)7ULL));
                    gm_b0_1 t110 = gm_f_set_const_9hmlvgl_s8bq5vr((void *)NULL, cx, NULL, t107, t109, t108, ((int64_t)0LL), ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                    uint8_t t112 = (uint8_t)(t111 == ((uint8_t)11ULL));
                    if (!t112) {
                        goto gm_lb14;
                    }
                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                    gm_l14 = t113;
                    gm_t88rcucg1b7uk t114 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l36) + 8) + 8));
                    F.l15 = t114;
                    void * t115 = gm_l4;
                    gm_t88rcucg1b7uk t116 = F.l15;
                    uint64_t t117 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t115, t116);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l16 = t117;
                    {
                        void * t118 = gm_l4;
                        gm_t88rcucg1b7uk t119 = F.l15;
                        gm_tlehlk3mrhb8h t120;
                        gm_f_kind_of_3jjrs0s((void *)&t120, t118, GM_CONV(gm_csguankko4lmhd, t119));
                        gm_tjcj4j2gbh6c8 t121;
                        GM_ST(uint8_t, (uint8_t *)&t121 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)0));
                        GM_ST(uint16_t, ((uint8_t *)&t121 + 2), ((uint16_t)8ULL));
                        uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&t120) + 0));
                        uint8_t t123 = (uint8_t)(t122 == ((uint8_t)0ULL));
                        if (t123) {
                            gm_tjcj4j2gbh6c8 t124 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t120) + 8));
                            t123 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t124), ((uint8_t *)&t121));
                        }
                        uint8_t t125 = (uint8_t)(t123);
                        gm_tlehlk3mrhb8h t126;
                        memset(&t126, 0, sizeof t126);
                        GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t126 + 8), t121);
                        if (t125) {
                            void * t127 = F.l0;
                            uint32_t t128 = F.l5;
                            void * t129 = F.l0;
                            void * t130 = F.l0;
                            uint32_t t131 = F.l2;
                            uint32_t t132 = F.l3;
                            void * t133 = F.l0;
                            uint64_t t134 = gm_l14;
                            gm_t9qkh0rsooc8d t135;
                            GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)7ULL));
                            gm_t9qkh0rsooc8d t136;
                            GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)2ULL));
                            if (!((uint64_t)(t134) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 64, 79);
                            int64_t t137 = (int64_t)t134;
                            uint32_t t138 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t133, t137);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint32_t t139 = gm_f_compare_bytes_sa4p94g_s8bq5vr((void *)NULL, cx, NULL, t130, t131, t132, t138);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint32_t t140 = gm_f_cmp_imm_qaovhot_s8bq5vr((void *)NULL, cx, NULL, t129, t136, t139, ((int64_t)0LL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t141 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t127, t135, t128, t140, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t142 = F.l0;
                            void * t143 = F.l0;
                            uint64_t t144 = gm_l14;
                            if (!((uint64_t)(t144) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 66, 36);
                            int64_t t145 = (int64_t)t144;
                            uint32_t t146 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t143, t145);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_closure t147 = ((gm_closure){(void *)gm_f_fn_h5jkv9n, (void *)&F.h, cx});
                            gm_b0_1 t148 = gm_f_count_loop_ine1hnr_s8bq5vr((void *)NULL, cx, NULL, t142, t146, t147);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t149 = F.l0;
                            uint32_t t150 = F.l5;
                            gm_t9qkh0rsooc8d t151;
                            GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)7ULL));
                            gm_b0_1 t152 = gm_f_set_const_9hmlvgl_s8bq5vr((void *)NULL, cx, NULL, t149, t151, t150, ((int64_t)0LL), ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb7;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                    uint8_t t154 = (uint8_t)(t153 == ((uint8_t)10ULL));
                    if (!t154) {
                        goto gm_lb15;
                    }
                    gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l36) + 8) + 4));
                    F.l17 = t155;
                    void * t156 = F.l0;
                    uint32_t t157 = F.l2;
                    void * t158 = gm_l4;
                    uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)t158) + 496));
                    uint32_t t160 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t156, t157, t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t160;
                    void * t161 = F.l0;
                    uint32_t t162 = F.l3;
                    void * t163 = gm_l4;
                    uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)t163) + 496));
                    uint32_t t165 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t161, t162, t164);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t165;
                    void * t166 = F.l0;
                    gm_t88rcucg1b7uk t167 = F.l17;
                    void * t168 = F.l0;
                    uint32_t t169 = F.l2;
                    uint32_t t170 = gm_f_get_ptr_sr46ag2_s8bq5vr((void *)NULL, cx, NULL, t168, t169, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t171 = gm_l18;
                    uint32_t t172 = gm_f_readable_0bgpl0t_s8bq5vr((void *)NULL, cx, NULL, t166, t167, t170, t171);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l20 = t172;
                    void * t173 = F.l0;
                    gm_t88rcucg1b7uk t174 = F.l17;
                    void * t175 = F.l0;
                    uint32_t t176 = F.l3;
                    uint32_t t177 = gm_f_get_ptr_sr46ag2_s8bq5vr((void *)NULL, cx, NULL, t175, t176, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t178 = gm_l19;
                    uint32_t t179 = gm_f_readable_0bgpl0t_s8bq5vr((void *)NULL, cx, NULL, t173, t174, t177, t178);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l21 = t179;
                    void * t180 = F.l0;
                    uint32_t t181 = gm_l18;
                    uint32_t t182 = gm_l19;
                    gm_t9qkh0rsooc8d t183;
                    GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)6ULL));
                    uint32_t t184 = gm_f_cmp_5c1pdns_s8bq5vr((void *)NULL, cx, NULL, t180, t183, t181, t182);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t184;
                    void * t185 = F.l0;
                    uint32_t t186 = gm_l22;
                    uint32_t t187 = gm_l18;
                    uint32_t t188 = gm_l19;
                    gm_t9qkh0rsooc8d t189 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
                    uint32_t t190 = gm_f_choose_sjtkeck_s8bq5vr((void *)NULL, cx, NULL, t185, t186, t187, t188, t189);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l23 = t190;
                    void * t191 = gm_l4;
                    gm_t88rcucg1b7uk t192 = F.l17;
                    uint64_t t193 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t191, t192);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l24 = t193;
                    void * t194 = F.l0;
                    uint32_t t195 = F.l5;
                    uint32_t t196 = gm_l22;
                    gm_t9qkh0rsooc8d t197;
                    GM_ST(uint8_t, ((uint8_t *)&t197 + 0), ((uint8_t)7ULL));
                    gm_b0_1 t198 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t194, t197, t195, t196, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t199 = gm_l4;
                        gm_t88rcucg1b7uk t200 = F.l17;
                        gm_tlehlk3mrhb8h t201;
                        gm_f_kind_of_3jjrs0s((void *)&t201, t199, GM_CONV(gm_csguankko4lmhd, t200));
                        gm_tjcj4j2gbh6c8 t202;
                        GM_ST(uint8_t, (uint8_t *)&t202 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t202 + 0), ((uint8_t)0));
                        GM_ST(uint16_t, ((uint8_t *)&t202 + 2), ((uint16_t)8ULL));
                        uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&t201) + 0));
                        uint8_t t204 = (uint8_t)(t203 == ((uint8_t)0ULL));
                        if (t204) {
                            gm_tjcj4j2gbh6c8 t205 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t201) + 8));
                            t204 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t205), ((uint8_t *)&t202));
                        }
                        uint8_t t206 = (uint8_t)(t204);
                        gm_tlehlk3mrhb8h t207;
                        memset(&t207, 0, sizeof t207);
                        GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t207 + 8), t202);
                        if (t206) {
                            void * t208 = F.l0;
                            uint32_t t209 = gm_l23;
                            uint32_t t210 = F.l6;
                            gm_b0_1 t211 = gm_f_when_false_b3lgoa0_s8bq5vr((void *)NULL, cx, NULL, t208, t209, t210);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t212 = F.l0;
                            uint32_t t213 = F.l20;
                            uint32_t t214 = F.l21;
                            uint32_t t215 = gm_l23;
                            uint32_t t216 = gm_f_compare_bytes_sa4p94g_s8bq5vr((void *)NULL, cx, NULL, t212, t213, t214, t215);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l25 = t216;
                            void * t217 = F.l0;
                            uint32_t t218 = gm_l25;
                            uint32_t t219 = F.l6;
                            gm_b0_1 t220 = gm_f_when_false_b3lgoa0_s8bq5vr((void *)NULL, cx, NULL, t217, t218, t219);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t221 = F.l0;
                            uint32_t t222 = F.l5;
                            void * t223 = F.l0;
                            uint32_t t224 = gm_l25;
                            gm_t9qkh0rsooc8d t225;
                            GM_ST(uint8_t, ((uint8_t *)&t225 + 0), ((uint8_t)7ULL));
                            gm_t9qkh0rsooc8d t226;
                            GM_ST(uint8_t, ((uint8_t *)&t226 + 0), ((uint8_t)2ULL));
                            uint32_t t227 = gm_f_cmp_imm_qaovhot_s8bq5vr((void *)NULL, cx, NULL, t223, t226, t224, ((int64_t)0LL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t228 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t221, t225, t222, t227, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t229 = F.l0;
                            uint32_t t230 = gm_l23;
                            gm_closure t231 = ((gm_closure){(void *)gm_f_fn_bc9kp68, (void *)&F.h, cx});
                            gm_b0_1 t232 = gm_f_count_loop_ine1hnr_s8bq5vr((void *)NULL, cx, NULL, t229, t230, t231);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb7;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                    uint8_t t234 = (uint8_t)(t233 == ((uint8_t)17ULL));
                    if (!t234) {
                        goto gm_lb16;
                    }
                    uint32_t t235 = GM_LD(uint32_t, (((uint8_t *)&gm_l36) + 8));
                    gm_l26 = t235;
                    void * t236 = gm_l4;
                    void * t237 = GM_LD(void *, (((uint8_t *)t236) + 8));
                    void * t238 = GM_LD(void *, (((uint8_t *)t237) + 1200));
                    uint64_t t239 = GM_LD(uint64_t, ((((uint8_t *)t237) + 1200) + 8));
                    uint32_t t240 = gm_l26;
                    if ((uintptr_t)t240 >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)t240, t239, gm_src1vqcngjdmom7, 88, 30);
                    {
                        {
                            uint8_t t241 = GM_LD(uint8_t, (((((uint8_t *)t238) + (uintptr_t)t240 * 208) + 24) + 0));
                            uint8_t t242 = (uint8_t)(t241 == ((uint8_t)1ULL));
                            if (!t242) {
                                goto gm_lb18;
                            }
                            gm_t88rcucg1b7uk t243 = GM_LD(gm_t88rcucg1b7uk, (((((uint8_t *)t238) + (uintptr_t)t240 * 208) + 24) + 8));
                            gm_l27 = t243;
                            void * t244 = F.l0;
                            uint32_t t245 = F.l5;
                            void * t246 = F.l0;
                            gm_t88rcucg1b7uk t247 = gm_l27;
                            void * t248 = F.l0;
                            uint32_t t249 = F.l2;
                            void * t250 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t251, gm_src1vqcngjdmom7, 89, 77);
                            uint64_t t252 = GM_LD(uint64_t, (((uint8_t *)t250) + (uintptr_t)((uint64_t)0ULL) * 8));
                            gm_t9qkh0rsooc8d t253;
                            GM_ST(uint8_t, ((uint8_t *)&t253 + 0), ((uint8_t)7ULL));
                            uint32_t t254 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t248, t249, t252);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t255 = F.l0;
                            uint32_t t256 = F.l3;
                            void * t257 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t258)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t258, gm_src1vqcngjdmom7, 89, 99);
                            uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)t257) + (uintptr_t)((uint64_t)0ULL) * 8));
                            uint32_t t260 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t255, t256, t259);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint32_t t261 = gm_f_less_at_l7si69t_s8bq5vr((void *)NULL, cx, NULL, t246, t247, t254, t260);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t262 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t244, t253, t245, t261, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            uint8_t t263 = GM_LD(uint8_t, (((((uint8_t *)t238) + (uintptr_t)t240 * 208) + 24) + 0));
                            uint8_t t264 = (uint8_t)(t263 == ((uint8_t)0ULL));
                            if (!t264) {
                                goto gm_lb19;
                            }
                            memmove(((uint8_t *)&F.l28), (((((uint8_t *)t238) + (uintptr_t)t240 * 208) + 24) + 8), 48);
                            {
                                {
                                    uint8_t t265 = (uint8_t)(((((uint8_t *)&F.l28) + 40))[4] != 0);
                                    if (!t265) {
                                        goto gm_lb21;
                                    }
                                    gm_t88rcucg1b7uk t266 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l28) + 40));
                                    gm_l29 = t266;
                                    void * t267 = F.l0;
                                    uint32_t t268 = F.l5;
                                    void * t269 = F.l0;
                                    gm_t88rcucg1b7uk t270 = gm_l29;
                                    uint32_t t271 = F.l2;
                                    uint32_t t272 = F.l3;
                                    gm_t9qkh0rsooc8d t273;
                                    GM_ST(uint8_t, ((uint8_t *)&t273 + 0), ((uint8_t)7ULL));
                                    uint32_t t274 = gm_f_less_at_l7si69t_s8bq5vr((void *)NULL, cx, NULL, t269, t270, t271, t272);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t275 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t267, t273, t268, t274, ((uint64_t)0ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb20;
                                }
gm_lb21:;
                                void * t276 = F.l0;
                                uint32_t t277 = F.l5;
                                gm_t9qkh0rsooc8d t278;
                                GM_ST(uint8_t, ((uint8_t *)&t278 + 0), ((uint8_t)7ULL));
                                gm_b0_1 t279 = gm_f_set_const_9hmlvgl_s8bq5vr((void *)NULL, cx, NULL, t276, t278, t277, ((int64_t)0LL), ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb20:;
                            goto gm_lb17;
                        }
gm_lb19:;
                        {
                            void * t280 = F.l0;
                            uint32_t t281 = F.l5;
                            gm_t9qkh0rsooc8d t282;
                            GM_ST(uint8_t, ((uint8_t *)&t282 + 0), ((uint8_t)7ULL));
                            gm_b0_1 t283 = gm_f_set_const_9hmlvgl_s8bq5vr((void *)NULL, cx, NULL, t280, t282, t281, ((int64_t)0LL), ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb17;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 88, 24);
                    }
gm_lb17:;
                    goto gm_lb7;
                }
gm_lb16:;
            }
            {
                {
                    void * t284 = F.l0;
                    uint32_t t285 = F.l5;
                    gm_t9qkh0rsooc8d t286;
                    GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)7ULL));
                    gm_b0_1 t287 = gm_f_set_const_9hmlvgl_s8bq5vr((void *)NULL, cx, NULL, t284, t286, t285, ((int64_t)0LL), ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb7;
                }
gm_lb23:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 56, 5);
            }
        }
gm_lb7:;
    }
    {
        void * t288 = F.l0;
        uint32_t t289 = F.l6;
        gm_b0_1 t290 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t288, t289);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t291 = F.l0;
        uint32_t t292 = F.l6;
        gm_b0_1 t293 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t291, t292);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t294 = F.l0;
        uint32_t t295 = F.l5;
        gm_t9qkh0rsooc8d t296;
        GM_ST(uint8_t, ((uint8_t *)&t296 + 0), ((uint8_t)7ULL));
        uint32_t t297 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t294, t296, t295, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t297;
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
__attribute__((aligned(4))) uint32_t gm_f_less_at_l7si69t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_less_at_l7si69t F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    void * gm_l4; /* g */
    gm_b16_8 gm_l8; /* offs */
    gm_b16_8 gm_l9; /* elems */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_t88rcucg1b7uk gm_l13; /* e */
    uint64_t gm_l14; /* len */
    uint32_t gm_l18; /* pn */
    uint32_t gm_l19; /* qn */
    uint32_t gm_l22; /* shorter */
    uint32_t gm_l23; /* n */
    uint32_t gm_l25; /* c */
    uint32_t gm_l26; /* id */
    gm_t88rcucg1b7uk gm_l27; /* tag */
    gm_t88rcucg1b7uk gm_l29; /* u */
    GM_STACK_CHECK(&F, 1868u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    uint8_t gm_l30;
    uint8_t gm_l31;
    gm_tftb1odc739t5 gm_l32;
    uint8_t gm_l33;
    gm_tqcc6dmlne11b gm_l34;
    gm_tbccvikg6b96e gm_l35;
    gm_tlehlk3mrhb8h gm_l36;
    gm_tlcm4lvu3g1a8 gm_l37;
    {
        void * t25 = F.l0;
        void * t26 = GM_LD(void *, ((uint8_t *)t25));
        gm_l4 = t26;
        void * t27 = gm_l4;
        gm_t88rcucg1b7uk t28 = gm_l1;
        gm_tftb1odc739t5 t29 = gm_f_rep_of_t2rl79g_sso7d0d((void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l32 = t29;
        {
            {
                uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                uint8_t t31 = (uint8_t)(t30 == ((uint8_t)1ULL));
                if (!t31) {
                    goto gm_lb2;
                }
                gm_l31 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l31 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 42, 8);
        }
gm_lb1:;
        uint8_t t32 = gm_l31;
        if (t32) {
            gm_l30 = ((uint8_t)1);
        } else {
            void * t33 = gm_l4;
            gm_t88rcucg1b7uk t34 = gm_l1;
            gm_f_num_of_422e9hl_sso7d0d((void *)&gm_l34, (void *)NULL, cx, NULL, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l34))[16] != 0);
                    if (t35) {
                        goto gm_lb5;
                    }
                    gm_l33 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l33 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 42, 37);
            }
gm_lb4:;
            uint8_t t36 = gm_l33;
            gm_l30 = t36;
        }
        uint8_t t37 = gm_l30;
        if (t37) {
            void * t38 = F.l0;
            gm_t88rcucg1b7uk t39 = gm_l1;
            void * t40 = F.l0;
            gm_t88rcucg1b7uk t41 = gm_l1;
            uint32_t t42 = F.l2;
            gm_ts6oqppjh0ba3 t43;
            GM_ST(uint8_t, (uint8_t *)&t43 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)10ULL));
            gm_tj2m9dbh1ekv6 t44 = gm_f_value_at_22le8av_sso7d0d((void *)NULL, cx, NULL, t40, t41, t42, ((uint64_t)0ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t45 = F.l0;
            gm_t88rcucg1b7uk t46 = gm_l1;
            uint32_t t47 = F.l3;
            gm_tj2m9dbh1ekv6 t48 = gm_f_value_at_22le8av_sso7d0d((void *)NULL, cx, NULL, t45, t46, t47, ((uint64_t)0ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t49 = gm_f_ordered_a3lh63c_sso7d0d((void *)NULL, cx, NULL, t38, t39, t43, t44, t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t49;
            goto gm_fret;
        }
        void * t50 = F.l0;
        uint32_t t51 = gm_f_slot_bytes_lhh2p0m_sso7d0d((void *)NULL, cx, NULL, t50, ((uint64_t)8ULL), ((uint64_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t51;
        void * t52 = F.l0;
        uint32_t t53 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t53;
        gm_closure t54 = ((gm_closure){(void *)gm_f_part_j8b0ok8, (void *)&F.h, cx});
        F.l7 = t54;
        void * t55 = gm_l4;
        void * t56 = GM_LD(void *, (((uint8_t *)t55) + 8));
        gm_t88rcucg1b7uk t57 = gm_l1;
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l35, (void *)NULL, cx, NULL, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l35) + 16));
        gm_l8 = t58;
        void * t59 = gm_l4;
        gm_t88rcucg1b7uk t60 = gm_l1;
        gm_f_kind_of_3jjrs0s((void *)&gm_l36, t59, GM_CONV(gm_csguankko4lmhd, t60));
        {
            {
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)12ULL));
                    if (!t62) {
                        goto gm_lb8;
                    }
                    gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l36) + 8));
                    gm_l9 = t63;
                    gm_b16_8 t64 = gm_l9;
                    gm_l10 = t64;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t66 = gm_l11;
                            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t68 = (t66 < t67);
                            if (!t68) {
                                goto gm_lb9;
                            }
                            {
                                uint64_t t69 = gm_l11;
                                void * t70 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t72 = gm_l11;
                                gm_t88rcucg1b7uk t73 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t70) + (uintptr_t)t72 * 4));
                                gm_tlcm4lvu3g1a8 t74;
                                GM_ST(uint32_t, (uint8_t *)&t74 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t74 + 0), t69);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t74 + 8), t73);
                                gm_l37 = t74;
                                {
                                    {
                                        uint64_t t75 = GM_LD(uint64_t, ((uint8_t *)&gm_l37));
                                        gm_l12 = t75;
                                        gm_t88rcucg1b7uk t76 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l37) + 8));
                                        gm_l13 = t76;
                                        void * t77 = gm_l4;
                                        gm_t88rcucg1b7uk t78 = gm_l13;
                                        gm_tftb1odc739t5 t79 = gm_f_rep_of_t2rl79g_sso7d0d((void *)NULL, cx, NULL, t77, t78);
                                        if (gm_unw.kind) {
                                            goto gm_ll65;
                                        }
                                        uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
                                        uint8_t t81 = (uint8_t)(!(t80 == ((uint8_t)0ULL)));
                                        gm_tftb1odc739t5 t82;
                                        GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)0ULL));
                                        if (t81) {
                                            gm_closure t83 = F.l7;
                                            gm_t88rcucg1b7uk t84 = gm_l13;
                                            void * t85 = F.l0;
                                            uint32_t t86 = F.l2;
                                            void * t87 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint64_t t89 = gm_l12;
                                            if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_src1vqcngjdmom7, 58, 94);
                                            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)t87) + (uintptr_t)t89 * 8));
                                            uint32_t t91 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t85, t86, t90);
                                            if (gm_unw.kind) {
                                                goto gm_ll65;
                                            }
                                            void * t92 = F.l0;
                                            uint32_t t93 = F.l3;
                                            void * t94 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint64_t t96 = gm_l12;
                                            if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_src1vqcngjdmom7, 58, 116);
                                            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)t94) + (uintptr_t)t96 * 8));
                                            uint32_t t98 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t92, t93, t97);
                                            if (gm_unw.kind) {
                                                goto gm_ll65;
                                            }
                                            gm_closure t99 = t83;
                                            gm_node *ccx100 = t99.cx;
                                            gm_node cn101; { gm_node *f = gm_find(cx, 587034433); if (f) { cn101 = *f; cn101.next = ccx100; ccx100 = &cn101; } }
                                            void * t102 = t99.code;
                                            gm_b0_1 t103;
                                            if (GM_PTR_TAGGED(t102)) {
                                                ((void (*)(gm_csguankko4lmhd, uint32_t, uint32_t))GM_PTR_UNTAG(t102))(GM_CONV(gm_csguankko4lmhd, t84), t91, t98);
                                            } else {
                                                t103 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk, uint32_t, uint32_t))t102)(t99.env, ccx100, NULL, t84, t91, t98);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll65;
                                            }
                                        }
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 58, 13);
                                }
gm_lb12:;
                            }
gm_lb11:;
                            uint64_t t104 = gm_l11;
                            uint64_t t105 = (uint64_t)((uint64_t)t104 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t105;
                        }
                    }
                    goto gm_ls106;
gm_ll65:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb9; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb11; }
                    }
                    goto gm_lad;
gm_ls106:;
gm_lb9:;
                    void * t107 = F.l0;
                    uint32_t t108 = F.l5;
                    gm_t9qkh0rsooc8d t109;
                    GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)7ULL));
                    gm_b0_1 t110 = gm_f_set_const_9hmlvgl_sso7d0d((void *)NULL, cx, NULL, t107, t109, t108, ((int64_t)0LL), ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                    uint8_t t112 = (uint8_t)(t111 == ((uint8_t)11ULL));
                    if (!t112) {
                        goto gm_lb14;
                    }
                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                    gm_l14 = t113;
                    gm_t88rcucg1b7uk t114 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l36) + 8) + 8));
                    F.l15 = t114;
                    void * t115 = gm_l4;
                    gm_t88rcucg1b7uk t116 = F.l15;
                    uint64_t t117 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t115, t116);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l16 = t117;
                    {
                        void * t118 = gm_l4;
                        gm_t88rcucg1b7uk t119 = F.l15;
                        gm_tlehlk3mrhb8h t120;
                        gm_f_kind_of_3jjrs0s((void *)&t120, t118, GM_CONV(gm_csguankko4lmhd, t119));
                        gm_tjcj4j2gbh6c8 t121;
                        GM_ST(uint8_t, (uint8_t *)&t121 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)0));
                        GM_ST(uint16_t, ((uint8_t *)&t121 + 2), ((uint16_t)8ULL));
                        uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&t120) + 0));
                        uint8_t t123 = (uint8_t)(t122 == ((uint8_t)0ULL));
                        if (t123) {
                            gm_tjcj4j2gbh6c8 t124 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t120) + 8));
                            t123 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t124), ((uint8_t *)&t121));
                        }
                        uint8_t t125 = (uint8_t)(t123);
                        gm_tlehlk3mrhb8h t126;
                        memset(&t126, 0, sizeof t126);
                        GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t126 + 8), t121);
                        if (t125) {
                            void * t127 = F.l0;
                            uint32_t t128 = F.l5;
                            void * t129 = F.l0;
                            void * t130 = F.l0;
                            uint32_t t131 = F.l2;
                            uint32_t t132 = F.l3;
                            void * t133 = F.l0;
                            uint64_t t134 = gm_l14;
                            gm_t9qkh0rsooc8d t135;
                            GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)7ULL));
                            gm_t9qkh0rsooc8d t136;
                            GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)2ULL));
                            if (!((uint64_t)(t134) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 64, 79);
                            int64_t t137 = (int64_t)t134;
                            uint32_t t138 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t133, t137);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint32_t t139 = gm_f_compare_bytes_sa4p94g_sso7d0d((void *)NULL, cx, NULL, t130, t131, t132, t138);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint32_t t140 = gm_f_cmp_imm_qaovhot_sso7d0d((void *)NULL, cx, NULL, t129, t136, t139, ((int64_t)0LL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t141 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t127, t135, t128, t140, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t142 = F.l0;
                            void * t143 = F.l0;
                            uint64_t t144 = gm_l14;
                            if (!((uint64_t)(t144) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 66, 36);
                            int64_t t145 = (int64_t)t144;
                            uint32_t t146 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t143, t145);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_closure t147 = ((gm_closure){(void *)gm_f_fn_h5jkv9n, (void *)&F.h, cx});
                            gm_b0_1 t148 = gm_f_count_loop_ine1hnr_sso7d0d((void *)NULL, cx, NULL, t142, t146, t147);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t149 = F.l0;
                            uint32_t t150 = F.l5;
                            gm_t9qkh0rsooc8d t151;
                            GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)7ULL));
                            gm_b0_1 t152 = gm_f_set_const_9hmlvgl_sso7d0d((void *)NULL, cx, NULL, t149, t151, t150, ((int64_t)0LL), ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb7;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                    uint8_t t154 = (uint8_t)(t153 == ((uint8_t)10ULL));
                    if (!t154) {
                        goto gm_lb15;
                    }
                    gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l36) + 8) + 4));
                    F.l17 = t155;
                    void * t156 = F.l0;
                    uint32_t t157 = F.l2;
                    void * t158 = gm_l4;
                    uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)t158) + 496));
                    uint32_t t160 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t156, t157, t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t160;
                    void * t161 = F.l0;
                    uint32_t t162 = F.l3;
                    void * t163 = gm_l4;
                    uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)t163) + 496));
                    uint32_t t165 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t161, t162, t164);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t165;
                    void * t166 = F.l0;
                    gm_t88rcucg1b7uk t167 = F.l17;
                    void * t168 = F.l0;
                    uint32_t t169 = F.l2;
                    uint32_t t170 = gm_f_get_ptr_sr46ag2_sso7d0d((void *)NULL, cx, NULL, t168, t169, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t171 = gm_l18;
                    uint32_t t172 = gm_f_readable_0bgpl0t_sso7d0d((void *)NULL, cx, NULL, t166, t167, t170, t171);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l20 = t172;
                    void * t173 = F.l0;
                    gm_t88rcucg1b7uk t174 = F.l17;
                    void * t175 = F.l0;
                    uint32_t t176 = F.l3;
                    uint32_t t177 = gm_f_get_ptr_sr46ag2_sso7d0d((void *)NULL, cx, NULL, t175, t176, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t178 = gm_l19;
                    uint32_t t179 = gm_f_readable_0bgpl0t_sso7d0d((void *)NULL, cx, NULL, t173, t174, t177, t178);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l21 = t179;
                    void * t180 = F.l0;
                    uint32_t t181 = gm_l18;
                    uint32_t t182 = gm_l19;
                    gm_t9qkh0rsooc8d t183;
                    GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)6ULL));
                    uint32_t t184 = gm_f_cmp_5c1pdns_sso7d0d((void *)NULL, cx, NULL, t180, t183, t181, t182);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t184;
                    void * t185 = F.l0;
                    uint32_t t186 = gm_l22;
                    uint32_t t187 = gm_l18;
                    uint32_t t188 = gm_l19;
                    gm_t9qkh0rsooc8d t189 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
                    uint32_t t190 = gm_f_choose_sjtkeck_sso7d0d((void *)NULL, cx, NULL, t185, t186, t187, t188, t189);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l23 = t190;
                    void * t191 = gm_l4;
                    gm_t88rcucg1b7uk t192 = F.l17;
                    uint64_t t193 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t191, t192);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l24 = t193;
                    void * t194 = F.l0;
                    uint32_t t195 = F.l5;
                    uint32_t t196 = gm_l22;
                    gm_t9qkh0rsooc8d t197;
                    GM_ST(uint8_t, ((uint8_t *)&t197 + 0), ((uint8_t)7ULL));
                    gm_b0_1 t198 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t194, t197, t195, t196, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t199 = gm_l4;
                        gm_t88rcucg1b7uk t200 = F.l17;
                        gm_tlehlk3mrhb8h t201;
                        gm_f_kind_of_3jjrs0s((void *)&t201, t199, GM_CONV(gm_csguankko4lmhd, t200));
                        gm_tjcj4j2gbh6c8 t202;
                        GM_ST(uint8_t, (uint8_t *)&t202 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t202 + 0), ((uint8_t)0));
                        GM_ST(uint16_t, ((uint8_t *)&t202 + 2), ((uint16_t)8ULL));
                        uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&t201) + 0));
                        uint8_t t204 = (uint8_t)(t203 == ((uint8_t)0ULL));
                        if (t204) {
                            gm_tjcj4j2gbh6c8 t205 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t201) + 8));
                            t204 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t205), ((uint8_t *)&t202));
                        }
                        uint8_t t206 = (uint8_t)(t204);
                        gm_tlehlk3mrhb8h t207;
                        memset(&t207, 0, sizeof t207);
                        GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t207 + 8), t202);
                        if (t206) {
                            void * t208 = F.l0;
                            uint32_t t209 = gm_l23;
                            uint32_t t210 = F.l6;
                            gm_b0_1 t211 = gm_f_when_false_b3lgoa0_sso7d0d((void *)NULL, cx, NULL, t208, t209, t210);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t212 = F.l0;
                            uint32_t t213 = F.l20;
                            uint32_t t214 = F.l21;
                            uint32_t t215 = gm_l23;
                            uint32_t t216 = gm_f_compare_bytes_sa4p94g_sso7d0d((void *)NULL, cx, NULL, t212, t213, t214, t215);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l25 = t216;
                            void * t217 = F.l0;
                            uint32_t t218 = gm_l25;
                            uint32_t t219 = F.l6;
                            gm_b0_1 t220 = gm_f_when_false_b3lgoa0_sso7d0d((void *)NULL, cx, NULL, t217, t218, t219);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t221 = F.l0;
                            uint32_t t222 = F.l5;
                            void * t223 = F.l0;
                            uint32_t t224 = gm_l25;
                            gm_t9qkh0rsooc8d t225;
                            GM_ST(uint8_t, ((uint8_t *)&t225 + 0), ((uint8_t)7ULL));
                            gm_t9qkh0rsooc8d t226;
                            GM_ST(uint8_t, ((uint8_t *)&t226 + 0), ((uint8_t)2ULL));
                            uint32_t t227 = gm_f_cmp_imm_qaovhot_sso7d0d((void *)NULL, cx, NULL, t223, t226, t224, ((int64_t)0LL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t228 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t221, t225, t222, t227, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t229 = F.l0;
                            uint32_t t230 = gm_l23;
                            gm_closure t231 = ((gm_closure){(void *)gm_f_fn_bc9kp68, (void *)&F.h, cx});
                            gm_b0_1 t232 = gm_f_count_loop_ine1hnr_sso7d0d((void *)NULL, cx, NULL, t229, t230, t231);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb7;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                    uint8_t t234 = (uint8_t)(t233 == ((uint8_t)17ULL));
                    if (!t234) {
                        goto gm_lb16;
                    }
                    uint32_t t235 = GM_LD(uint32_t, (((uint8_t *)&gm_l36) + 8));
                    gm_l26 = t235;
                    void * t236 = gm_l4;
                    void * t237 = GM_LD(void *, (((uint8_t *)t236) + 8));
                    void * t238 = GM_LD(void *, (((uint8_t *)t237) + 1200));
                    uint64_t t239 = GM_LD(uint64_t, ((((uint8_t *)t237) + 1200) + 8));
                    uint32_t t240 = gm_l26;
                    if ((uintptr_t)t240 >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)t240, t239, gm_src1vqcngjdmom7, 88, 30);
                    {
                        {
                            uint8_t t241 = GM_LD(uint8_t, (((((uint8_t *)t238) + (uintptr_t)t240 * 208) + 24) + 0));
                            uint8_t t242 = (uint8_t)(t241 == ((uint8_t)1ULL));
                            if (!t242) {
                                goto gm_lb18;
                            }
                            gm_t88rcucg1b7uk t243 = GM_LD(gm_t88rcucg1b7uk, (((((uint8_t *)t238) + (uintptr_t)t240 * 208) + 24) + 8));
                            gm_l27 = t243;
                            void * t244 = F.l0;
                            uint32_t t245 = F.l5;
                            void * t246 = F.l0;
                            gm_t88rcucg1b7uk t247 = gm_l27;
                            void * t248 = F.l0;
                            uint32_t t249 = F.l2;
                            void * t250 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t251, gm_src1vqcngjdmom7, 89, 77);
                            uint64_t t252 = GM_LD(uint64_t, (((uint8_t *)t250) + (uintptr_t)((uint64_t)0ULL) * 8));
                            gm_t9qkh0rsooc8d t253;
                            GM_ST(uint8_t, ((uint8_t *)&t253 + 0), ((uint8_t)7ULL));
                            uint32_t t254 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t248, t249, t252);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t255 = F.l0;
                            uint32_t t256 = F.l3;
                            void * t257 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t258)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t258, gm_src1vqcngjdmom7, 89, 99);
                            uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)t257) + (uintptr_t)((uint64_t)0ULL) * 8));
                            uint32_t t260 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t255, t256, t259);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint32_t t261 = gm_f_less_at_l7si69t_sso7d0d((void *)NULL, cx, NULL, t246, t247, t254, t260);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t262 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t244, t253, t245, t261, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            uint8_t t263 = GM_LD(uint8_t, (((((uint8_t *)t238) + (uintptr_t)t240 * 208) + 24) + 0));
                            uint8_t t264 = (uint8_t)(t263 == ((uint8_t)0ULL));
                            if (!t264) {
                                goto gm_lb19;
                            }
                            memmove(((uint8_t *)&F.l28), (((((uint8_t *)t238) + (uintptr_t)t240 * 208) + 24) + 8), 48);
                            {
                                {
                                    uint8_t t265 = (uint8_t)(((((uint8_t *)&F.l28) + 40))[4] != 0);
                                    if (!t265) {
                                        goto gm_lb21;
                                    }
                                    gm_t88rcucg1b7uk t266 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l28) + 40));
                                    gm_l29 = t266;
                                    void * t267 = F.l0;
                                    uint32_t t268 = F.l5;
                                    void * t269 = F.l0;
                                    gm_t88rcucg1b7uk t270 = gm_l29;
                                    uint32_t t271 = F.l2;
                                    uint32_t t272 = F.l3;
                                    gm_t9qkh0rsooc8d t273;
                                    GM_ST(uint8_t, ((uint8_t *)&t273 + 0), ((uint8_t)7ULL));
                                    uint32_t t274 = gm_f_less_at_l7si69t_sso7d0d((void *)NULL, cx, NULL, t269, t270, t271, t272);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t275 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t267, t273, t268, t274, ((uint64_t)0ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb20;
                                }
gm_lb21:;
                                void * t276 = F.l0;
                                uint32_t t277 = F.l5;
                                gm_t9qkh0rsooc8d t278;
                                GM_ST(uint8_t, ((uint8_t *)&t278 + 0), ((uint8_t)7ULL));
                                gm_b0_1 t279 = gm_f_set_const_9hmlvgl_sso7d0d((void *)NULL, cx, NULL, t276, t278, t277, ((int64_t)0LL), ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb20:;
                            goto gm_lb17;
                        }
gm_lb19:;
                        {
                            void * t280 = F.l0;
                            uint32_t t281 = F.l5;
                            gm_t9qkh0rsooc8d t282;
                            GM_ST(uint8_t, ((uint8_t *)&t282 + 0), ((uint8_t)7ULL));
                            gm_b0_1 t283 = gm_f_set_const_9hmlvgl_sso7d0d((void *)NULL, cx, NULL, t280, t282, t281, ((int64_t)0LL), ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb17;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 88, 24);
                    }
gm_lb17:;
                    goto gm_lb7;
                }
gm_lb16:;
            }
            {
                {
                    void * t284 = F.l0;
                    uint32_t t285 = F.l5;
                    gm_t9qkh0rsooc8d t286;
                    GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)7ULL));
                    gm_b0_1 t287 = gm_f_set_const_9hmlvgl_sso7d0d((void *)NULL, cx, NULL, t284, t286, t285, ((int64_t)0LL), ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb7;
                }
gm_lb23:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 56, 5);
            }
        }
gm_lb7:;
    }
    {
        void * t288 = F.l0;
        uint32_t t289 = F.l6;
        gm_b0_1 t290 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t288, t289);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t291 = F.l0;
        uint32_t t292 = F.l6;
        gm_b0_1 t293 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t291, t292);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t294 = F.l0;
        uint32_t t295 = F.l5;
        gm_t9qkh0rsooc8d t296;
        GM_ST(uint8_t, ((uint8_t *)&t296 + 0), ((uint8_t)7ULL));
        uint32_t t297 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t294, t296, t295, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t297;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lower_type_fn_t7om0hc(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2, uint32_t a3) {
    struct gm_fr_lower_type_fn_t7om0hc F;
    void * gm_l0; /* g */
    uint8_t gm_l1; /* kind */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* sym */
    uint32_t gm_l5; /* x */
    uint32_t gm_l6; /* y */
    uint8_t gm_l7; /* k */
    uint8_t gm_l8; /* k */
    uint32_t gm_l9; /* r */
    GM_STACK_CHECK(&F, 1382u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        void * t6 = gm_l0;
        uint32_t t7 = gm_l3;
        gm_t776r0s69asof t8;
        gm_f_new_body_d3gjmcq((void *)&t8, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t8;
    }
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)7ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)&F.l4) + 8) + 413), t9);
    void * t10 = (void *)((uint8_t *)&F.l4);
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)7ULL));
    uint32_t t12 = gm_f_param_h5p36h1((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t12;
    void * t13 = (void *)((uint8_t *)&F.l4);
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)7ULL));
    uint32_t t15 = gm_f_param_h5p36h1((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t15;
    {
        {
            uint8_t t16 = gm_l1;
            gm_l7 = t16;
            uint8_t t17 = gm_l7;
            uint8_t t18 = ((t17 == ((uint8_t)0ULL)));
            if (!t18) {
                goto gm_lb2;
            }
            void * t19 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t20 = gm_l2;
            void * t21 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t22 = gm_l2;
            uint32_t t23 = gm_l5;
            uint32_t t24 = gm_f_in_flight_e3spvun((void *)NULL, cx, NULL, t21, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t25 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t26 = gm_l2;
            uint32_t t27 = gm_l6;
            uint32_t t28 = gm_f_in_flight_e3spvun((void *)NULL, cx, NULL, t25, t26, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t29 = gm_f_equal_at_9jh1bpc((void *)NULL, cx, NULL, t19, t20, t24, t28, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t29;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t30 = gm_l1;
            gm_l8 = t30;
            uint8_t t31 = gm_l8;
            uint8_t t32 = ((t31 == ((uint8_t)1ULL)));
            if (!t32) {
                goto gm_lb3;
            }
            void * t33 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t34 = gm_l2;
            void * t35 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t36 = gm_l2;
            uint32_t t37 = gm_l5;
            uint32_t t38 = gm_f_in_flight_e3spvun((void *)NULL, cx, NULL, t35, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t39 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t40 = gm_l2;
            uint32_t t41 = gm_l6;
            uint32_t t42 = gm_f_in_flight_e3spvun((void *)NULL, cx, NULL, t39, t40, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t43 = gm_f_less_at_l7si69t((void *)NULL, cx, NULL, t33, t34, t38, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t43;
            goto gm_lb1;
        }
gm_lb3:;
        {
            void * t44 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t45 = gm_l2;
            void * t46 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t47 = gm_l2;
            uint32_t t48 = gm_l5;
            uint32_t t49 = gm_f_in_flight_e3spvun((void *)NULL, cx, NULL, t46, t47, t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t50 = gm_l6;
            uint32_t t51 = gm_f_mix_at_r3ejh26((void *)NULL, cx, NULL, t44, t45, t49, t50, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t51;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 28, 10);
    }
gm_lb1:;
    {
        void * t52 = (void *)((uint8_t *)&F.l4);
        gm_t9qkh0rsooc8d t53 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t54 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t55 = gm_l9;
        gm_t9qkh0rsooc8d t56;
        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)78ULL));
        gm_t9qkh0rsooc8d t57;
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)7ULL));
        gm_tv02ib90236ti t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t58 + 0), t56);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t58 + 1), t57);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t58 + 2), t53);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t58 + 3), t54);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t58 + 8), t55);
        GM_ST(uint32_t, ((uint8_t *)&t58 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t58 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t58 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t58 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t58 + 32), ((int64_t)0LL));
        gm_b0_1 t59 = gm_f_end_gtevqvv((void *)NULL, cx, NULL, t52, &t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_tqs5p4n2tq19v t60;
    memset(&t60, 0, sizeof t60);
    GM_ST(gm_tqs5p4n2tq19v, ((((uint8_t *)&F.l4) + 8) + 416), t60);
    void * t61 = gm_l0;
    void * t62 = (void *)(((uint8_t *)&F.l4) + 8);
    gm_b0_1 t63 = gm_f_add_fn_gdd7qn1((void *)NULL, cx, NULL, t61, t62);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lower_type_fn_t7om0hc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2, uint32_t a3) {
    struct gm_fr_lower_type_fn_t7om0hc F;
    void * gm_l0; /* g */
    uint8_t gm_l1; /* kind */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* sym */
    uint32_t gm_l5; /* x */
    uint32_t gm_l6; /* y */
    uint8_t gm_l7; /* k */
    uint8_t gm_l8; /* k */
    uint32_t gm_l9; /* r */
    GM_STACK_CHECK(&F, 1382u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        void * t6 = gm_l0;
        uint32_t t7 = gm_l3;
        gm_t776r0s69asof t8;
        gm_f_new_body_d3gjmcq_s8bq5vr((void *)&t8, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t8;
    }
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)7ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)&F.l4) + 8) + 413), t9);
    void * t10 = (void *)((uint8_t *)&F.l4);
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)7ULL));
    uint32_t t12 = gm_f_param_h5p36h1_s8bq5vr((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t12;
    void * t13 = (void *)((uint8_t *)&F.l4);
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)7ULL));
    uint32_t t15 = gm_f_param_h5p36h1_s8bq5vr((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t15;
    {
        {
            uint8_t t16 = gm_l1;
            gm_l7 = t16;
            uint8_t t17 = gm_l7;
            uint8_t t18 = ((t17 == ((uint8_t)0ULL)));
            if (!t18) {
                goto gm_lb2;
            }
            void * t19 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t20 = gm_l2;
            void * t21 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t22 = gm_l2;
            uint32_t t23 = gm_l5;
            uint32_t t24 = gm_f_in_flight_e3spvun_s8bq5vr((void *)NULL, cx, NULL, t21, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t25 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t26 = gm_l2;
            uint32_t t27 = gm_l6;
            uint32_t t28 = gm_f_in_flight_e3spvun_s8bq5vr((void *)NULL, cx, NULL, t25, t26, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t29 = gm_f_equal_at_9jh1bpc_s8bq5vr((void *)NULL, cx, NULL, t19, t20, t24, t28, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t29;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t30 = gm_l1;
            gm_l8 = t30;
            uint8_t t31 = gm_l8;
            uint8_t t32 = ((t31 == ((uint8_t)1ULL)));
            if (!t32) {
                goto gm_lb3;
            }
            void * t33 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t34 = gm_l2;
            void * t35 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t36 = gm_l2;
            uint32_t t37 = gm_l5;
            uint32_t t38 = gm_f_in_flight_e3spvun_s8bq5vr((void *)NULL, cx, NULL, t35, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t39 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t40 = gm_l2;
            uint32_t t41 = gm_l6;
            uint32_t t42 = gm_f_in_flight_e3spvun_s8bq5vr((void *)NULL, cx, NULL, t39, t40, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t43 = gm_f_less_at_l7si69t_s8bq5vr((void *)NULL, cx, NULL, t33, t34, t38, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t43;
            goto gm_lb1;
        }
gm_lb3:;
        {
            void * t44 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t45 = gm_l2;
            void * t46 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t47 = gm_l2;
            uint32_t t48 = gm_l5;
            uint32_t t49 = gm_f_in_flight_e3spvun_s8bq5vr((void *)NULL, cx, NULL, t46, t47, t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t50 = gm_l6;
            uint32_t t51 = gm_f_mix_at_r3ejh26_s8bq5vr((void *)NULL, cx, NULL, t44, t45, t49, t50, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t51;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 28, 10);
    }
gm_lb1:;
    {
        void * t52 = (void *)((uint8_t *)&F.l4);
        gm_t9qkh0rsooc8d t53 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t54 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t55 = gm_l9;
        gm_t9qkh0rsooc8d t56;
        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)78ULL));
        gm_t9qkh0rsooc8d t57;
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)7ULL));
        gm_tv02ib90236ti t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t58 + 0), t56);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t58 + 1), t57);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t58 + 2), t53);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t58 + 3), t54);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t58 + 8), t55);
        GM_ST(uint32_t, ((uint8_t *)&t58 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t58 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t58 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t58 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t58 + 32), ((int64_t)0LL));
        gm_b0_1 t59 = gm_f_end_gtevqvv_s8bq5vr((void *)NULL, cx, NULL, t52, &t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_tqs5p4n2tq19v t60;
    memset(&t60, 0, sizeof t60);
    GM_ST(gm_tqs5p4n2tq19v, ((((uint8_t *)&F.l4) + 8) + 416), t60);
    void * t61 = gm_l0;
    void * t62 = (void *)(((uint8_t *)&F.l4) + 8);
    gm_b0_1 t63 = gm_f_add_fn_gdd7qn1_s8bq5vr((void *)NULL, cx, NULL, t61, t62);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lower_type_fn_t7om0hc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2, uint32_t a3) {
    struct gm_fr_lower_type_fn_t7om0hc F;
    void * gm_l0; /* g */
    uint8_t gm_l1; /* kind */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* sym */
    uint32_t gm_l5; /* x */
    uint32_t gm_l6; /* y */
    uint8_t gm_l7; /* k */
    uint8_t gm_l8; /* k */
    uint32_t gm_l9; /* r */
    GM_STACK_CHECK(&F, 1382u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        void * t6 = gm_l0;
        uint32_t t7 = gm_l3;
        gm_t776r0s69asof t8;
        gm_f_new_body_d3gjmcq_sso7d0d((void *)&t8, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t8;
    }
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)7ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)&F.l4) + 8) + 413), t9);
    void * t10 = (void *)((uint8_t *)&F.l4);
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)7ULL));
    uint32_t t12 = gm_f_param_h5p36h1_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t12;
    void * t13 = (void *)((uint8_t *)&F.l4);
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)7ULL));
    uint32_t t15 = gm_f_param_h5p36h1_sso7d0d((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t15;
    {
        {
            uint8_t t16 = gm_l1;
            gm_l7 = t16;
            uint8_t t17 = gm_l7;
            uint8_t t18 = ((t17 == ((uint8_t)0ULL)));
            if (!t18) {
                goto gm_lb2;
            }
            void * t19 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t20 = gm_l2;
            void * t21 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t22 = gm_l2;
            uint32_t t23 = gm_l5;
            uint32_t t24 = gm_f_in_flight_e3spvun_sso7d0d((void *)NULL, cx, NULL, t21, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t25 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t26 = gm_l2;
            uint32_t t27 = gm_l6;
            uint32_t t28 = gm_f_in_flight_e3spvun_sso7d0d((void *)NULL, cx, NULL, t25, t26, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t29 = gm_f_equal_at_9jh1bpc_sso7d0d((void *)NULL, cx, NULL, t19, t20, t24, t28, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t29;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t30 = gm_l1;
            gm_l8 = t30;
            uint8_t t31 = gm_l8;
            uint8_t t32 = ((t31 == ((uint8_t)1ULL)));
            if (!t32) {
                goto gm_lb3;
            }
            void * t33 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t34 = gm_l2;
            void * t35 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t36 = gm_l2;
            uint32_t t37 = gm_l5;
            uint32_t t38 = gm_f_in_flight_e3spvun_sso7d0d((void *)NULL, cx, NULL, t35, t36, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t39 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t40 = gm_l2;
            uint32_t t41 = gm_l6;
            uint32_t t42 = gm_f_in_flight_e3spvun_sso7d0d((void *)NULL, cx, NULL, t39, t40, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t43 = gm_f_less_at_l7si69t_sso7d0d((void *)NULL, cx, NULL, t33, t34, t38, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t43;
            goto gm_lb1;
        }
gm_lb3:;
        {
            void * t44 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t45 = gm_l2;
            void * t46 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t47 = gm_l2;
            uint32_t t48 = gm_l5;
            uint32_t t49 = gm_f_in_flight_e3spvun_sso7d0d((void *)NULL, cx, NULL, t46, t47, t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t50 = gm_l6;
            uint32_t t51 = gm_f_mix_at_r3ejh26_sso7d0d((void *)NULL, cx, NULL, t44, t45, t49, t50, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t51;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 28, 10);
    }
gm_lb1:;
    {
        void * t52 = (void *)((uint8_t *)&F.l4);
        gm_t9qkh0rsooc8d t53 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t54 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t55 = gm_l9;
        gm_t9qkh0rsooc8d t56;
        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)78ULL));
        gm_t9qkh0rsooc8d t57;
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)7ULL));
        gm_tv02ib90236ti t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t58 + 0), t56);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t58 + 1), t57);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t58 + 2), t53);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t58 + 3), t54);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t58 + 8), t55);
        GM_ST(uint32_t, ((uint8_t *)&t58 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t58 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t58 + 20), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t58 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t58 + 32), ((int64_t)0LL));
        gm_b0_1 t59 = gm_f_end_gtevqvv_sso7d0d((void *)NULL, cx, NULL, t52, &t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_tqs5p4n2tq19v t60;
    memset(&t60, 0, sizeof t60);
    GM_ST(gm_tqs5p4n2tq19v, ((((uint8_t *)&F.l4) + 8) + 416), t60);
    void * t61 = gm_l0;
    void * t62 = (void *)(((uint8_t *)&F.l4) + 8);
    gm_b0_1 t63 = gm_f_add_fn_gdd7qn1_sso7d0d((void *)NULL, cx, NULL, t61, t62);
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
__attribute__((aligned(4))) uint32_t gm_f_mix_3o42n99(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tj2m9dbh1ekv6 a2, uint32_t a3) {
    struct gm_fr_mix_3o42n99 F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tj2m9dbh1ekv6 gm_l2; /* v */
    uint32_t gm_l3; /* h */
    uint32_t gm_l4; /* x */
    uint32_t gm_l5; /* f */
    uint32_t gm_l6; /* zero */
    uint32_t gm_l7; /* c */
    uint32_t gm_l8; /* a */
    GM_STACK_CHECK(&F, 445u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l9;
    gm_tlehlk3mrhb8h gm_l10;
    uint32_t gm_l11;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb2;
            }
            uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
            gm_l4 = t11;
            {
                void * t12 = gm_l0;
                void * t13 = GM_LD(void *, ((uint8_t *)t12));
                gm_t88rcucg1b7uk t14 = gm_l1;
                gm_f_kind_of_3jjrs0s((void *)&gm_l10, t13, GM_CONV(gm_csguankko4lmhd, t14));
            }
            {
                {
                    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)3ULL));
                    if (!t16) {
                        goto gm_lb4;
                    }
                    gm_l9 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l9 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 116, 12);
            }
gm_lb3:;
            uint8_t t17 = gm_l9;
            if (t17) {
                void * t18 = gm_l0;
                uint32_t t19 = gm_l3;
                uint32_t t20 = gm_l4;
                uint32_t t21 = gm_f_mix_word_8lslqu1((void *)NULL, cx, NULL, t18, t19, t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t21;
                goto gm_fret;
            }
            void * t22 = gm_l0;
            gm_t88rcucg1b7uk t23 = gm_l1;
            uint32_t t24 = gm_l4;
            uint32_t t25 = gm_f_to_f64_sikqq66((void *)NULL, cx, NULL, t22, t23, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t25;
            {
                void * t26 = gm_l0;
                gm_t9qkh0rsooc8d t27 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                gm_t9qkh0rsooc8d t28 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                gm_t9qkh0rsooc8d t29;
                GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)2ULL));
                gm_t9qkh0rsooc8d t30;
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)9ULL));
                gm_tv02ib90236ti t31;
                GM_ST(uint8_t, (uint8_t *)&t31 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t31 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t31 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 0), t29);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 1), t30);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 2), t27);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 3), t28);
                GM_ST(uint8_t, ((uint8_t *)&t31 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 8), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 20), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 24), ((uint32_t)0ULL));
                GM_ST(int64_t, ((uint8_t *)&t31 + 32), ((int64_t)0LL));
                uint32_t t32 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t26, &t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t32;
            }
            {
                void * t33 = gm_l0;
                gm_t9qkh0rsooc8d t34 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                uint32_t t35 = gm_l5;
                uint32_t t36 = gm_l6;
                gm_t9qkh0rsooc8d t37;
                GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)36ULL));
                gm_t9qkh0rsooc8d t38;
                GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)9ULL));
                gm_t9qkh0rsooc8d t39;
                GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)0ULL));
                gm_tv02ib90236ti t40;
                GM_ST(uint8_t, (uint8_t *)&t40 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t40 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t40 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 0), t37);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 1), t38);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 2), t34);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 3), t39);
                GM_ST(uint8_t, ((uint8_t *)&t40 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t40 + 8), t35);
                GM_ST(uint32_t, ((uint8_t *)&t40 + 12), t36);
                GM_ST(uint32_t, ((uint8_t *)&t40 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t40 + 20), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t40 + 24), ((uint32_t)0ULL));
                GM_ST(int64_t, ((uint8_t *)&t40 + 32), ((int64_t)0LL));
                uint32_t t41 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t33, &t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t41;
            }
            {
                void * t42 = gm_l0;
                uint32_t t43 = gm_l3;
                void * t44 = gm_l0;
                uint32_t t45 = gm_l7;
                void * t46 = gm_l0;
                uint32_t t47 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t46, ((int64_t)0LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t48 = gm_l0;
                gm_t9qkh0rsooc8d t49 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                gm_t9qkh0rsooc8d t50 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                uint32_t t51 = gm_l5;
                gm_t9qkh0rsooc8d t52;
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)60ULL));
                gm_t9qkh0rsooc8d t53;
                GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)9ULL));
                gm_tv02ib90236ti t54;
                GM_ST(uint8_t, (uint8_t *)&t54 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t54 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t54 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 0), t52);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 1), t53);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 2), t49);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 3), t50);
                GM_ST(uint8_t, ((uint8_t *)&t54 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t54 + 8), t51);
                GM_ST(uint32_t, ((uint8_t *)&t54 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t54 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t54 + 20), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t54 + 24), ((uint32_t)0ULL));
                GM_ST(int64_t, ((uint8_t *)&t54 + 32), ((int64_t)0LL));
                uint32_t t55 = gm_f_add_jpm83m4((void *)NULL, cx, NULL, t48, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
                uint32_t t57 = gm_f_choose_sjtkeck((void *)NULL, cx, NULL, t44, t45, t47, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t58 = gm_f_mix_word_8lslqu1((void *)NULL, cx, NULL, t42, t43, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t58;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)2ULL));
            if (!t60) {
                goto gm_lb7;
            }
            uint32_t t61 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
            gm_l8 = t61;
            void * t62 = gm_l0;
            gm_t88rcucg1b7uk t63 = gm_l1;
            uint32_t t64 = gm_l8;
            uint32_t t65 = gm_l3;
            uint32_t t66 = gm_f_mix_at_r3ejh26((void *)NULL, cx, NULL, t62, t63, t64, t65, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t66;
            goto gm_lb6;
        }
gm_lb7:;
        uint32_t t67 = gm_l3;
        gm_l11 = t67;
    }
gm_lb6:;
    uint32_t t68 = gm_l11;
    F.ret = t68;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint32_t gm_f_mix_3o42n99_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tj2m9dbh1ekv6 a2, uint32_t a3) {
    struct gm_fr_mix_3o42n99 F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tj2m9dbh1ekv6 gm_l2; /* v */
    uint32_t gm_l3; /* h */
    uint32_t gm_l4; /* x */
    uint32_t gm_l5; /* f */
    uint32_t gm_l6; /* zero */
    uint32_t gm_l7; /* c */
    uint32_t gm_l8; /* a */
    GM_STACK_CHECK(&F, 445u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l9;
    gm_tlehlk3mrhb8h gm_l10;
    uint32_t gm_l11;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb2;
            }
            uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
            gm_l4 = t11;
            {
                void * t12 = gm_l0;
                void * t13 = GM_LD(void *, ((uint8_t *)t12));
                gm_t88rcucg1b7uk t14 = gm_l1;
                gm_f_kind_of_3jjrs0s((void *)&gm_l10, t13, GM_CONV(gm_csguankko4lmhd, t14));
            }
            {
                {
                    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)3ULL));
                    if (!t16) {
                        goto gm_lb4;
                    }
                    gm_l9 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l9 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 116, 12);
            }
gm_lb3:;
            uint8_t t17 = gm_l9;
            if (t17) {
                void * t18 = gm_l0;
                uint32_t t19 = gm_l3;
                uint32_t t20 = gm_l4;
                uint32_t t21 = gm_f_mix_word_8lslqu1_s8bq5vr((void *)NULL, cx, NULL, t18, t19, t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t21;
                goto gm_fret;
            }
            void * t22 = gm_l0;
            gm_t88rcucg1b7uk t23 = gm_l1;
            uint32_t t24 = gm_l4;
            uint32_t t25 = gm_f_to_f64_sikqq66_s8bq5vr((void *)NULL, cx, NULL, t22, t23, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t25;
            {
                void * t26 = gm_l0;
                gm_t9qkh0rsooc8d t27 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                gm_t9qkh0rsooc8d t28 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                gm_t9qkh0rsooc8d t29;
                GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)2ULL));
                gm_t9qkh0rsooc8d t30;
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)9ULL));
                gm_tv02ib90236ti t31;
                GM_ST(uint8_t, (uint8_t *)&t31 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t31 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t31 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 0), t29);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 1), t30);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 2), t27);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 3), t28);
                GM_ST(uint8_t, ((uint8_t *)&t31 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 8), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 20), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 24), ((uint32_t)0ULL));
                GM_ST(int64_t, ((uint8_t *)&t31 + 32), ((int64_t)0LL));
                uint32_t t32 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t26, &t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t32;
            }
            {
                void * t33 = gm_l0;
                gm_t9qkh0rsooc8d t34 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                uint32_t t35 = gm_l5;
                uint32_t t36 = gm_l6;
                gm_t9qkh0rsooc8d t37;
                GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)36ULL));
                gm_t9qkh0rsooc8d t38;
                GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)9ULL));
                gm_t9qkh0rsooc8d t39;
                GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)0ULL));
                gm_tv02ib90236ti t40;
                GM_ST(uint8_t, (uint8_t *)&t40 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t40 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t40 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 0), t37);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 1), t38);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 2), t34);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 3), t39);
                GM_ST(uint8_t, ((uint8_t *)&t40 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t40 + 8), t35);
                GM_ST(uint32_t, ((uint8_t *)&t40 + 12), t36);
                GM_ST(uint32_t, ((uint8_t *)&t40 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t40 + 20), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t40 + 24), ((uint32_t)0ULL));
                GM_ST(int64_t, ((uint8_t *)&t40 + 32), ((int64_t)0LL));
                uint32_t t41 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t33, &t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t41;
            }
            {
                void * t42 = gm_l0;
                uint32_t t43 = gm_l3;
                void * t44 = gm_l0;
                uint32_t t45 = gm_l7;
                void * t46 = gm_l0;
                uint32_t t47 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t46, ((int64_t)0LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t48 = gm_l0;
                gm_t9qkh0rsooc8d t49 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                gm_t9qkh0rsooc8d t50 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                uint32_t t51 = gm_l5;
                gm_t9qkh0rsooc8d t52;
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)60ULL));
                gm_t9qkh0rsooc8d t53;
                GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)9ULL));
                gm_tv02ib90236ti t54;
                GM_ST(uint8_t, (uint8_t *)&t54 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t54 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t54 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 0), t52);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 1), t53);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 2), t49);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 3), t50);
                GM_ST(uint8_t, ((uint8_t *)&t54 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t54 + 8), t51);
                GM_ST(uint32_t, ((uint8_t *)&t54 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t54 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t54 + 20), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t54 + 24), ((uint32_t)0ULL));
                GM_ST(int64_t, ((uint8_t *)&t54 + 32), ((int64_t)0LL));
                uint32_t t55 = gm_f_add_jpm83m4_s8bq5vr((void *)NULL, cx, NULL, t48, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
                uint32_t t57 = gm_f_choose_sjtkeck_s8bq5vr((void *)NULL, cx, NULL, t44, t45, t47, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t58 = gm_f_mix_word_8lslqu1_s8bq5vr((void *)NULL, cx, NULL, t42, t43, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t58;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)2ULL));
            if (!t60) {
                goto gm_lb7;
            }
            uint32_t t61 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
            gm_l8 = t61;
            void * t62 = gm_l0;
            gm_t88rcucg1b7uk t63 = gm_l1;
            uint32_t t64 = gm_l8;
            uint32_t t65 = gm_l3;
            uint32_t t66 = gm_f_mix_at_r3ejh26_s8bq5vr((void *)NULL, cx, NULL, t62, t63, t64, t65, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t66;
            goto gm_lb6;
        }
gm_lb7:;
        uint32_t t67 = gm_l3;
        gm_l11 = t67;
    }
gm_lb6:;
    uint32_t t68 = gm_l11;
    F.ret = t68;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint32_t gm_f_mix_3o42n99_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tj2m9dbh1ekv6 a2, uint32_t a3) {
    struct gm_fr_mix_3o42n99 F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tj2m9dbh1ekv6 gm_l2; /* v */
    uint32_t gm_l3; /* h */
    uint32_t gm_l4; /* x */
    uint32_t gm_l5; /* f */
    uint32_t gm_l6; /* zero */
    uint32_t gm_l7; /* c */
    uint32_t gm_l8; /* a */
    GM_STACK_CHECK(&F, 445u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l9;
    gm_tlehlk3mrhb8h gm_l10;
    uint32_t gm_l11;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb2;
            }
            uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
            gm_l4 = t11;
            {
                void * t12 = gm_l0;
                void * t13 = GM_LD(void *, ((uint8_t *)t12));
                gm_t88rcucg1b7uk t14 = gm_l1;
                gm_f_kind_of_3jjrs0s((void *)&gm_l10, t13, GM_CONV(gm_csguankko4lmhd, t14));
            }
            {
                {
                    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)3ULL));
                    if (!t16) {
                        goto gm_lb4;
                    }
                    gm_l9 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l9 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 116, 12);
            }
gm_lb3:;
            uint8_t t17 = gm_l9;
            if (t17) {
                void * t18 = gm_l0;
                uint32_t t19 = gm_l3;
                uint32_t t20 = gm_l4;
                uint32_t t21 = gm_f_mix_word_8lslqu1_sso7d0d((void *)NULL, cx, NULL, t18, t19, t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t21;
                goto gm_fret;
            }
            void * t22 = gm_l0;
            gm_t88rcucg1b7uk t23 = gm_l1;
            uint32_t t24 = gm_l4;
            uint32_t t25 = gm_f_to_f64_sikqq66_sso7d0d((void *)NULL, cx, NULL, t22, t23, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t25;
            {
                void * t26 = gm_l0;
                gm_t9qkh0rsooc8d t27 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                gm_t9qkh0rsooc8d t28 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                gm_t9qkh0rsooc8d t29;
                GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)2ULL));
                gm_t9qkh0rsooc8d t30;
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)9ULL));
                gm_tv02ib90236ti t31;
                GM_ST(uint8_t, (uint8_t *)&t31 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t31 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t31 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 0), t29);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 1), t30);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 2), t27);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 3), t28);
                GM_ST(uint8_t, ((uint8_t *)&t31 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 8), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 20), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 24), ((uint32_t)0ULL));
                GM_ST(int64_t, ((uint8_t *)&t31 + 32), ((int64_t)0LL));
                uint32_t t32 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t26, &t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t32;
            }
            {
                void * t33 = gm_l0;
                gm_t9qkh0rsooc8d t34 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                uint32_t t35 = gm_l5;
                uint32_t t36 = gm_l6;
                gm_t9qkh0rsooc8d t37;
                GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)36ULL));
                gm_t9qkh0rsooc8d t38;
                GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)9ULL));
                gm_t9qkh0rsooc8d t39;
                GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)0ULL));
                gm_tv02ib90236ti t40;
                GM_ST(uint8_t, (uint8_t *)&t40 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t40 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t40 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 0), t37);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 1), t38);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 2), t34);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 3), t39);
                GM_ST(uint8_t, ((uint8_t *)&t40 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t40 + 8), t35);
                GM_ST(uint32_t, ((uint8_t *)&t40 + 12), t36);
                GM_ST(uint32_t, ((uint8_t *)&t40 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t40 + 20), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t40 + 24), ((uint32_t)0ULL));
                GM_ST(int64_t, ((uint8_t *)&t40 + 32), ((int64_t)0LL));
                uint32_t t41 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t33, &t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t41;
            }
            {
                void * t42 = gm_l0;
                uint32_t t43 = gm_l3;
                void * t44 = gm_l0;
                uint32_t t45 = gm_l7;
                void * t46 = gm_l0;
                uint32_t t47 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t46, ((int64_t)0LL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t48 = gm_l0;
                gm_t9qkh0rsooc8d t49 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                gm_t9qkh0rsooc8d t50 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                uint32_t t51 = gm_l5;
                gm_t9qkh0rsooc8d t52;
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)60ULL));
                gm_t9qkh0rsooc8d t53;
                GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)9ULL));
                gm_tv02ib90236ti t54;
                GM_ST(uint8_t, (uint8_t *)&t54 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t54 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t54 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 0), t52);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 1), t53);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 2), t49);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 3), t50);
                GM_ST(uint8_t, ((uint8_t *)&t54 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t54 + 8), t51);
                GM_ST(uint32_t, ((uint8_t *)&t54 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t54 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t54 + 20), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t54 + 24), ((uint32_t)0ULL));
                GM_ST(int64_t, ((uint8_t *)&t54 + 32), ((int64_t)0LL));
                uint32_t t55 = gm_f_add_jpm83m4_sso7d0d((void *)NULL, cx, NULL, t48, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_7));
                uint32_t t57 = gm_f_choose_sjtkeck_sso7d0d((void *)NULL, cx, NULL, t44, t45, t47, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t58 = gm_f_mix_word_8lslqu1_sso7d0d((void *)NULL, cx, NULL, t42, t43, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t58;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)2ULL));
            if (!t60) {
                goto gm_lb7;
            }
            uint32_t t61 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
            gm_l8 = t61;
            void * t62 = gm_l0;
            gm_t88rcucg1b7uk t63 = gm_l1;
            uint32_t t64 = gm_l8;
            uint32_t t65 = gm_l3;
            uint32_t t66 = gm_f_mix_at_r3ejh26_sso7d0d((void *)NULL, cx, NULL, t62, t63, t64, t65, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t66;
            goto gm_lb6;
        }
gm_lb7:;
        uint32_t t67 = gm_l3;
        gm_l11 = t67;
    }
gm_lb6:;
    uint32_t t68 = gm_l11;
    F.ret = t68;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint32_t gm_f_mix_at_r3ejh26(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint8_t a4) {
    struct gm_fr_mix_at_r3ejh26 F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* a */
    uint32_t gm_l3; /* h0 */
    uint8_t gm_l4; /* here */
    void * gm_l5; /* g */
    gm_ts570389m931o gm_l6; /* <temporary array> */
    gm_b16_8 gm_l7; /* offs */
    uint32_t gm_l8; /* h */
    gm_b16_8 gm_l9; /* elems */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_t88rcucg1b7uk gm_l13; /* e */
    uint64_t gm_l14; /* len */
    gm_t88rcucg1b7uk gm_l15; /* elem */
    gm_t88rcucg1b7uk gm_l16; /* elem */
    uint32_t gm_l17; /* n */
    gm_t88rcucg1b7uk gm_l18; /* inner */
    uint32_t gm_l19; /* some */
    uint32_t gm_l20; /* r */
    uint32_t gm_l21; /* done */
    gm_t88rcucg1b7uk gm_l22; /* err */
    gm_t88rcucg1b7uk gm_l23; /* ok */
    uint32_t gm_l24; /* e */
    uint32_t gm_l25; /* r */
    uint32_t gm_l26; /* good */
    uint32_t gm_l27; /* done */
    uint32_t gm_l28; /* id */
    gm_t88rcucg1b7uk gm_l30; /* u */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* k */
    gm_t88rcucg1b7uk gm_l35; /* tag */
    gm_b16_8 gm_l36; /* variants */
    uint32_t gm_l37; /* r */
    gm_tj2m9dbh1ekv6 gm_l38; /* tv */
    uint32_t gm_l39; /* done */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* k */
    uint32_t gm_l44; /* next */
    uint32_t gm_l45; /* x */
    gm_t88rcucg1b7uk gm_l46; /* p */
    GM_STACK_CHECK(&F, 2743u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tftb1odc739t5 gm_l47;
    uint8_t gm_l48;
    gm_t57euh612ligr gm_l49;
    uint8_t gm_l50;
    gm_tlehlk3mrhb8h gm_l51;
    gm_tbccvikg6b96e gm_l52;
    gm_tlehlk3mrhb8h gm_l53;
    gm_tlcm4lvu3g1a8 gm_l54;
    gm_t8ta482bl6be0 gm_l55;
    gm_tr07c0cocqm1g gm_l56;
    {
        void * t48 = gm_l0;
        void * t49 = GM_LD(void *, ((uint8_t *)t48));
        gm_l5 = t49;
        void * t50 = gm_l5;
        gm_t88rcucg1b7uk t51 = gm_l1;
        gm_tftb1odc739t5 t52 = gm_f_rep_of_t2rl79g((void *)NULL, cx, NULL, t50, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l47 = t52;
        {
            {
                uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                uint8_t t54 = (uint8_t)(t53 == ((uint8_t)0ULL));
                if (!t54) {
                    goto gm_lb2;
                }
                {
                    {
                        {
                            void * t55 = gm_l5;
                            gm_t88rcucg1b7uk t56 = gm_l1;
                            gm_f_union_of_rk4qb64((void *)&gm_l49, t55, GM_CONV(gm_csguankko4lmhd, t56));
                        }
                        {
                            {
                                uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l49))[24] != 0);
                                if (t57) {
                                    goto gm_lb6;
                                }
                                gm_l48 = ((uint8_t)1);
                                goto gm_lb5;
                            }
gm_lb6:;
                            {
                                gm_l48 = ((uint8_t)0);
                                goto gm_lb5;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 130, 21);
                        }
gm_lb5:;
                        uint8_t t58 = gm_l48;
                        if (!t58) {
                            goto gm_lb4;
                        }
                        {
                            void * t59 = gm_l5;
                            gm_t88rcucg1b7uk t60 = gm_l1;
                            gm_f_kind_of_3jjrs0s((void *)&gm_l51, t59, GM_CONV(gm_csguankko4lmhd, t60));
                        }
                        {
                            {
                                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                                uint8_t t62 = (uint8_t)(t61 == ((uint8_t)11ULL));
                                if (!t62) {
                                    goto gm_lb9;
                                }
                                gm_l50 = ((uint8_t)0);
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                gm_l50 = ((uint8_t)1);
                                goto gm_lb8;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 130, 47);
                        }
gm_lb8:;
                        uint8_t t63 = gm_l50;
                        if (!t63) {
                            goto gm_lb4;
                        }
                        uint32_t t64 = gm_l3;
                        F.ret = t64;
                        goto gm_fret;
                    }
gm_lb4:;
                }
gm_lb3:;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                uint8_t t66 = (uint8_t)(t65 == ((uint8_t)1ULL));
                if (!t66) {
                    goto gm_lb11;
                }
                void * t67 = gm_l0;
                gm_t88rcucg1b7uk t68 = gm_l1;
                void * t69 = gm_l0;
                gm_t88rcucg1b7uk t70 = gm_l1;
                uint32_t t71 = gm_l2;
                gm_tj2m9dbh1ekv6 t72 = gm_f_value_at_22le8av((void *)NULL, cx, NULL, t69, t70, t71, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t73 = gm_l3;
                uint32_t t74 = gm_f_mix_3o42n99((void *)NULL, cx, NULL, t67, t68, t72, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t74;
                goto gm_fret;
            }
gm_lb11:;
            {
                uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)2ULL));
                if (!t76) {
                    goto gm_lb12;
                }
                goto gm_lb1;
            }
gm_lb12:;
            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 129, 5);
        }
gm_lb1:;
    }
    {
        {
            {
                uint8_t t77 = gm_l4;
                uint8_t t78 = (uint8_t)!t77;
                if (!t78) {
                    goto gm_lb14;
                }
                void * t79 = gm_l5;
                gm_t88rcucg1b7uk t80 = gm_l1;
                uint32_t t81 = gm_f_compare_cost_h6jd25u((void *)NULL, cx, NULL, t79, t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t82 = (t81 > ((uint32_t)6ULL));
                if (!t82) {
                    goto gm_lb14;
                }
                void * t83 = gm_l0;
                void * t84 = gm_l5;
                gm_t88rcucg1b7uk t85 = gm_l1;
                uint32_t t86 = gm_f_type_fn_telp1ug((void *)NULL, cx, NULL, t84, ((uint8_t)2ULL), t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t87 = gm_l0;
                gm_t88rcucg1b7uk t88 = gm_l1;
                uint32_t t89 = gm_l2;
                gm_t9qkh0rsooc8d t90;
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)7ULL));
                uint32_t t91 = gm_f_canonical_2jfok37((void *)NULL, cx, NULL, t87, t88, t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t92 = gm_l3;
                gm_ts570389m931o t93;
                GM_ST(uint32_t, ((uint8_t *)&t93 + 0), t91);
                GM_ST(uint32_t, ((uint8_t *)&t93 + 4), t92);
                gm_l6 = t93;
                void * t94 = (void *)((uint8_t *)&gm_l6);
                uint64_t t95 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t96;
                GM_ST(void *, (uint8_t *)&t96, (void *)(((uint8_t *)t94 + (uintptr_t)((uint64_t)0ULL) * 4)));
                GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(t95));
                uint32_t t97 = gm_f_call_c_p9mo7vp((void *)NULL, cx, NULL, t83, t86, t90, t96);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t97;
                goto gm_fret;
            }
gm_lb14:;
        }
gm_lb13:;
        void * t98 = gm_l5;
        void * t99 = GM_LD(void *, (((uint8_t *)t98) + 8));
        gm_t88rcucg1b7uk t100 = gm_l1;
        gm_f_layout_a5ovnrm((void *)&gm_l52, (void *)NULL, cx, NULL, t99, t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 16));
        gm_l7 = t101;
        uint32_t t102 = gm_l3;
        gm_l8 = t102;
        void * t103 = gm_l5;
        gm_t88rcucg1b7uk t104 = gm_l1;
        gm_f_kind_of_3jjrs0s((void *)&gm_l53, t103, GM_CONV(gm_csguankko4lmhd, t104));
        {
            {
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)0ULL));
                    if (!t106) {
                        goto gm_lb16;
                    }
                    void * t107 = gm_l0;
                    void * t108 = gm_l0;
                    uint32_t t109 = gm_l8;
                    void * t110 = gm_l0;
                    uint32_t t111 = gm_l2;
                    gm_t9qkh0rsooc8d t112;
                    GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)7ULL));
                    uint32_t t113 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t110, t112, t111, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t114 = gm_f_mix_word_8lslqu1((void *)NULL, cx, NULL, t108, t109, t113);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t115 = gm_l0;
                    uint32_t t116 = gm_l2;
                    gm_t9qkh0rsooc8d t117;
                    GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)7ULL));
                    uint32_t t118 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t115, t117, t116, ((uint64_t)8ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t119 = gm_f_mix_word_8lslqu1((void *)NULL, cx, NULL, t107, t114, t118);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t119;
                    goto gm_fret;
                }
gm_lb16:;
                {
                    uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t121 = (uint8_t)(t120 == ((uint8_t)12ULL));
                    if (!t121) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t122 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                    gm_l9 = t122;
                    gm_b16_8 t123 = gm_l9;
                    gm_l10 = t123;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t124 = gm_l11;
                            uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t126 = (t124 < t125);
                            if (!t126) {
                                goto gm_lb18;
                            }
                            {
                                uint64_t t127 = gm_l11;
                                void * t128 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t130 = gm_l11;
                                gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t128) + (uintptr_t)t130 * 4));
                                gm_tlcm4lvu3g1a8 t132;
                                GM_ST(uint32_t, (uint8_t *)&t132 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t132 + 0), t127);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t132 + 8), t131);
                                gm_l54 = t132;
                                {
                                    {
                                        uint64_t t133 = GM_LD(uint64_t, ((uint8_t *)&gm_l54));
                                        gm_l12 = t133;
                                        gm_t88rcucg1b7uk t134 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l54) + 8));
                                        gm_l13 = t134;
                                        void * t135 = gm_l0;
                                        gm_t88rcucg1b7uk t136 = gm_l13;
                                        void * t137 = gm_l0;
                                        uint32_t t138 = gm_l2;
                                        void * t139 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                        uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint64_t t141 = gm_l12;
                                        if ((uintptr_t)t141 >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)t141, t140, gm_src1vqcngjdmom7, 139, 88);
                                        uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)t139) + (uintptr_t)t141 * 8));
                                        uint32_t t143 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t137, t138, t142);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint32_t t144 = gm_l8;
                                        uint32_t t145 = gm_f_mix_at_r3ejh26((void *)NULL, cx, NULL, t135, t136, t143, t144, ((uint8_t)0));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l8 = t145;
                                        goto gm_lb21;
                                    }
gm_lb22:;
                                    gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 139, 29);
                                }
gm_lb21:;
                            }
gm_lb20:;
                            uint64_t t146 = gm_l11;
                            uint64_t t147 = (uint64_t)((uint64_t)t146 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t147;
                        }
                    }
gm_lb18:;
                    goto gm_lb15;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)11ULL));
                    if (!t149) {
                        goto gm_lb23;
                    }
                    uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                    gm_l14 = t150;
                    gm_t88rcucg1b7uk t151 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l53) + 8) + 8));
                    gm_l15 = t151;
                    void * t152 = gm_l0;
                    gm_t88rcucg1b7uk t153 = gm_l15;
                    uint32_t t154 = gm_l2;
                    void * t155 = gm_l0;
                    uint64_t t156 = gm_l14;
                    if (!((uint64_t)(t156) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 140, 67);
                    int64_t t157 = (int64_t)t156;
                    uint32_t t158 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t155, t157);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t159 = gm_l8;
                    uint32_t t160 = gm_f_mix_elems_s9kfb6t((void *)NULL, cx, NULL, t152, t153, t154, t158, t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t160;
                    goto gm_fret;
                }
gm_lb23:;
                {
                    uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t162 = (uint8_t)(t161 == ((uint8_t)10ULL));
                    if (!t162) {
                        goto gm_lb24;
                    }
                    gm_t88rcucg1b7uk t163 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l53) + 8) + 4));
                    gm_l16 = t163;
                    void * t164 = gm_l0;
                    uint32_t t165 = gm_l2;
                    void * t166 = gm_l5;
                    uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)t166) + 496));
                    uint32_t t168 = gm_f_get_usize_5hmm8k3((void *)NULL, cx, NULL, t164, t165, t167);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l17 = t168;
                    void * t169 = gm_l0;
                    gm_t88rcucg1b7uk t170 = gm_l16;
                    void * t171 = gm_l0;
                    gm_t88rcucg1b7uk t172 = gm_l16;
                    void * t173 = gm_l0;
                    uint32_t t174 = gm_l2;
                    uint32_t t175 = gm_f_get_ptr_sr46ag2((void *)NULL, cx, NULL, t173, t174, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t176 = gm_l17;
                    uint32_t t177 = gm_f_readable_0bgpl0t((void *)NULL, cx, NULL, t171, t172, t175, t176);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t178 = gm_l17;
                    void * t179 = gm_l0;
                    uint32_t t180 = gm_l8;
                    uint32_t t181 = gm_l17;
                    uint32_t t182 = gm_f_mix_word_8lslqu1((void *)NULL, cx, NULL, t179, t180, t181);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t183 = gm_f_mix_elems_s9kfb6t((void *)NULL, cx, NULL, t169, t170, t177, t178, t182);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t183;
                    goto gm_fret;
                }
gm_lb24:;
                {
                    uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t185 = (uint8_t)(t184 == ((uint8_t)13ULL));
                    if (!t185) {
                        goto gm_lb25;
                    }
                    gm_t88rcucg1b7uk t186 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l53) + 8));
                    gm_l18 = t186;
                    void * t187 = gm_l0;
                    uint32_t t188 = gm_l2;
                    void * t189 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t190, gm_src1vqcngjdmom7, 146, 39);
                    uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)t189) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t9qkh0rsooc8d t192;
                    GM_ST(uint8_t, ((uint8_t *)&t192 + 0), ((uint8_t)1ULL));
                    uint32_t t193 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t187, t192, t188, t191);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t193;
                    void * t194 = gm_l0;
                    uint32_t t195 = gm_f_slot_bytes_lhh2p0m((void *)NULL, cx, NULL, t194, ((uint64_t)8ULL), ((uint64_t)8ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t195;
                    void * t196 = gm_l0;
                    uint32_t t197 = gm_l20;
                    void * t198 = gm_l0;
                    uint32_t t199 = gm_l8;
                    uint32_t t200 = gm_l19;
                    gm_t9qkh0rsooc8d t201;
                    GM_ST(uint8_t, ((uint8_t *)&t201 + 0), ((uint8_t)7ULL));
                    uint32_t t202 = gm_f_mix_word_8lslqu1((void *)NULL, cx, NULL, t198, t199, t200);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t203 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t196, t201, t197, t202, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t204 = gm_l0;
                    uint32_t t205 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t204);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l21 = t205;
                    void * t206 = gm_l0;
                    uint32_t t207 = gm_l19;
                    uint32_t t208 = gm_l21;
                    gm_b0_1 t209 = gm_f_when_false_b3lgoa0((void *)NULL, cx, NULL, t206, t207, t208);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t210 = gm_l0;
                    uint32_t t211 = gm_l20;
                    void * t212 = gm_l0;
                    gm_t88rcucg1b7uk t213 = gm_l18;
                    uint32_t t214 = gm_l2;
                    void * t215 = gm_l0;
                    uint32_t t216 = gm_l20;
                    gm_t9qkh0rsooc8d t217;
                    GM_ST(uint8_t, ((uint8_t *)&t217 + 0), ((uint8_t)7ULL));
                    gm_t9qkh0rsooc8d t218;
                    GM_ST(uint8_t, ((uint8_t *)&t218 + 0), ((uint8_t)7ULL));
                    uint32_t t219 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t215, t218, t216, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t220 = gm_f_mix_at_r3ejh26((void *)NULL, cx, NULL, t212, t213, t214, t219, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t221 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t210, t217, t211, t220, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t222 = gm_l0;
                    uint32_t t223 = gm_l21;
                    gm_b0_1 t224 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t222, t223);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t225 = gm_l0;
                    uint32_t t226 = gm_l21;
                    gm_b0_1 t227 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t225, t226);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t228 = gm_l0;
                    uint32_t t229 = gm_l20;
                    gm_t9qkh0rsooc8d t230;
                    GM_ST(uint8_t, ((uint8_t *)&t230 + 0), ((uint8_t)7ULL));
                    uint32_t t231 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t228, t230, t229, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t231;
                    goto gm_fret;
                }
gm_lb25:;
            }
            {
                {
                    uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t233 = (uint8_t)(t232 == ((uint8_t)14ULL));
                    if (!t233) {
                        goto gm_lb26;
                    }
                    gm_t88rcucg1b7uk t234 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l53) + 8));
                    gm_l22 = t234;
                    gm_t88rcucg1b7uk t235 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l53) + 8) + 4));
                    gm_l23 = t235;
                    void * t236 = gm_l0;
                    gm_t88rcucg1b7uk t237 = gm_l1;
                    uint32_t t238 = gm_l2;
                    uint32_t t239 = gm_f_is_error_85i1tl2((void *)NULL, cx, NULL, t236, t237, t238);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l24 = t239;
                    void * t240 = gm_l0;
                    uint32_t t241 = gm_f_slot_bytes_lhh2p0m((void *)NULL, cx, NULL, t240, ((uint64_t)8ULL), ((uint64_t)8ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l25 = t241;
                    void * t242 = gm_l0;
                    uint32_t t243 = gm_l25;
                    void * t244 = gm_l0;
                    uint32_t t245 = gm_l8;
                    uint32_t t246 = gm_l24;
                    gm_t9qkh0rsooc8d t247;
                    GM_ST(uint8_t, ((uint8_t *)&t247 + 0), ((uint8_t)7ULL));
                    uint32_t t248 = gm_f_mix_word_8lslqu1((void *)NULL, cx, NULL, t244, t245, t246);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t249 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t242, t247, t243, t248, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t250 = gm_l0;
                    uint32_t t251 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t250);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t251;
                    void * t252 = gm_l0;
                    uint32_t t253 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t252);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l27 = t253;
                    void * t254 = gm_l0;
                    uint32_t t255 = gm_l24;
                    uint32_t t256 = gm_l26;
                    gm_b0_1 t257 = gm_f_when_false_b3lgoa0((void *)NULL, cx, NULL, t254, t255, t256);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t258 = gm_l0;
                    uint32_t t259 = gm_l25;
                    void * t260 = gm_l0;
                    gm_t88rcucg1b7uk t261 = gm_l22;
                    void * t262 = gm_l0;
                    uint32_t t263 = gm_l2;
                    void * t264 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t265, gm_src1vqcngjdmom7, 163, 58);
                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)t264) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t9qkh0rsooc8d t267;
                    GM_ST(uint8_t, ((uint8_t *)&t267 + 0), ((uint8_t)7ULL));
                    uint32_t t268 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t262, t263, t266);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t269 = gm_l0;
                    uint32_t t270 = gm_l25;
                    gm_t9qkh0rsooc8d t271;
                    GM_ST(uint8_t, ((uint8_t *)&t271 + 0), ((uint8_t)7ULL));
                    uint32_t t272 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t269, t271, t270, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t273 = gm_f_mix_at_r3ejh26((void *)NULL, cx, NULL, t260, t261, t268, t272, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t274 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t258, t267, t259, t273, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t275 = gm_l0;
                    uint32_t t276 = gm_l27;
                    gm_b0_1 t277 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t275, t276);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t278 = gm_l0;
                    uint32_t t279 = gm_l26;
                    gm_b0_1 t280 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t278, t279);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t281 = gm_l0;
                    uint32_t t282 = gm_l25;
                    void * t283 = gm_l0;
                    gm_t88rcucg1b7uk t284 = gm_l23;
                    void * t285 = gm_l0;
                    uint32_t t286 = gm_l2;
                    void * t287 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t288)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t288, gm_src1vqcngjdmom7, 166, 57);
                    uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)t287) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t9qkh0rsooc8d t290;
                    GM_ST(uint8_t, ((uint8_t *)&t290 + 0), ((uint8_t)7ULL));
                    uint32_t t291 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t285, t286, t289);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t292 = gm_l0;
                    uint32_t t293 = gm_l25;
                    gm_t9qkh0rsooc8d t294;
                    GM_ST(uint8_t, ((uint8_t *)&t294 + 0), ((uint8_t)7ULL));
                    uint32_t t295 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t292, t294, t293, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t296 = gm_f_mix_at_r3ejh26((void *)NULL, cx, NULL, t283, t284, t291, t295, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t297 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t281, t290, t282, t296, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t298 = gm_l0;
                    uint32_t t299 = gm_l27;
                    gm_b0_1 t300 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t298, t299);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t301 = gm_l0;
                    uint32_t t302 = gm_l27;
                    gm_b0_1 t303 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t301, t302);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t304 = gm_l0;
                    uint32_t t305 = gm_l25;
                    gm_t9qkh0rsooc8d t306;
                    GM_ST(uint8_t, ((uint8_t *)&t306 + 0), ((uint8_t)7ULL));
                    uint32_t t307 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t304, t306, t305, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t307;
                    goto gm_fret;
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t308 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t309 = (uint8_t)(t308 == ((uint8_t)17ULL));
                    if (!t309) {
                        goto gm_lb27;
                    }
                    uint32_t t310 = GM_LD(uint32_t, (((uint8_t *)&gm_l53) + 8));
                    gm_l28 = t310;
                    void * t311 = gm_l5;
                    void * t312 = GM_LD(void *, (((uint8_t *)t311) + 8));
                    void * t313 = GM_LD(void *, (((uint8_t *)t312) + 1200));
                    uint64_t t314 = GM_LD(uint64_t, ((((uint8_t *)t312) + 1200) + 8));
                    uint32_t t315 = gm_l28;
                    if ((uintptr_t)t315 >= (uintptr_t)(t314)) gm_trap_index((uintptr_t)t315, t314, gm_src1vqcngjdmom7, 171, 30);
                    {
                        {
                            uint8_t t316 = GM_LD(uint8_t, (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 0));
                            uint8_t t317 = (uint8_t)(t316 == ((uint8_t)0ULL));
                            if (!t317) {
                                goto gm_lb29;
                            }
                            memmove(((uint8_t *)&F.l29), (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 8), 48);
                            {
                                {
                                    uint8_t t318 = (uint8_t)(((((uint8_t *)&F.l29) + 40))[4] != 0);
                                    if (!t318) {
                                        goto gm_lb31;
                                    }
                                    gm_t88rcucg1b7uk t319 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l29) + 40));
                                    gm_l30 = t319;
                                    void * t320 = gm_l0;
                                    gm_t88rcucg1b7uk t321 = gm_l30;
                                    uint32_t t322 = gm_l2;
                                    uint32_t t323 = gm_l8;
                                    uint32_t t324 = gm_f_mix_at_r3ejh26((void *)NULL, cx, NULL, t320, t321, t322, t323, ((uint8_t)0));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t324;
                                    goto gm_fret;
                                }
gm_lb31:;
                            }
gm_lb30:;
                            gm_b16_8 t325 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                            gm_b16_8 t326 = GM_LD(gm_b16_8, ((uint8_t *)&t325));
                            gm_l31 = t326;
                            gm_l32 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t327 = gm_l32;
                                    uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint8_t t329 = (t327 < t328);
                                    if (!t329) {
                                        goto gm_lb32;
                                    }
                                    {
                                        {
                                            uint64_t t330 = gm_l32;
                                            void * t331 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                            uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                            uint64_t t333 = gm_l32;
                                            gm_t0mglksrkfa5e t334 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t331) + (uintptr_t)t333 * 40));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l55 + 0), t330);
                                            GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l55 + 8), t334);
                                        }
                                        {
                                            {
                                                uint64_t t335 = GM_LD(uint64_t, ((uint8_t *)&gm_l55));
                                                gm_l33 = t335;
                                                memmove(((uint8_t *)&F.l34), (((uint8_t *)&gm_l55) + 8), 40);
                                                void * t336 = gm_l0;
                                                gm_t88rcucg1b7uk t337 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l34) + 16));
                                                void * t338 = gm_l0;
                                                uint32_t t339 = gm_l2;
                                                void * t340 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                uint64_t t341 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                uint64_t t342 = gm_l33;
                                                if ((uintptr_t)t342 >= (uintptr_t)(t341)) gm_trap_index((uintptr_t)t342, t341, gm_src1vqcngjdmom7, 174, 84);
                                                uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)t340) + (uintptr_t)t342 * 8));
                                                uint32_t t344 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t338, t339, t343);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint32_t t345 = gm_l8;
                                                uint32_t t346 = gm_f_mix_at_r3ejh26((void *)NULL, cx, NULL, t336, t337, t344, t345, ((uint8_t)0));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l8 = t346;
                                                goto gm_lb35;
                                            }
gm_lb36:;
                                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 174, 17);
                                        }
gm_lb35:;
                                    }
gm_lb34:;
                                    uint64_t t347 = gm_l32;
                                    uint64_t t348 = (uint64_t)((uint64_t)t347 + (uint64_t)((uint64_t)1ULL));
                                    gm_l32 = t348;
                                }
                            }
gm_lb32:;
                            goto gm_lb28;
                        }
gm_lb29:;
                        {
                            uint8_t t349 = GM_LD(uint8_t, (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 0));
                            uint8_t t350 = (uint8_t)(t349 == ((uint8_t)1ULL));
                            if (!t350) {
                                goto gm_lb37;
                            }
                            gm_t88rcucg1b7uk t351 = GM_LD(gm_t88rcucg1b7uk, (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 8));
                            gm_l35 = t351;
                            gm_b16_8 t352 = GM_LD(gm_b16_8, ((((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 8) + 8));
                            gm_l36 = t352;
                            void * t353 = gm_l0;
                            uint32_t t354 = gm_f_slot_bytes_lhh2p0m((void *)NULL, cx, NULL, t353, ((uint64_t)8ULL), ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l37 = t354;
                            void * t355 = gm_l0;
                            uint32_t t356 = gm_l37;
                            uint32_t t357 = gm_l8;
                            gm_t9qkh0rsooc8d t358;
                            GM_ST(uint8_t, ((uint8_t *)&t358 + 0), ((uint8_t)7ULL));
                            gm_b0_1 t359 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t355, t358, t356, t357, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t360 = gm_l0;
                            gm_t88rcucg1b7uk t361 = gm_l35;
                            uint32_t t362 = gm_l2;
                            void * t363 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t364)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t364, gm_src1vqcngjdmom7, 179, 42);
                            uint64_t t365 = GM_LD(uint64_t, (((uint8_t *)t363) + (uintptr_t)((uint64_t)0ULL) * 8));
                            gm_tj2m9dbh1ekv6 t366 = gm_f_value_at_22le8av((void *)NULL, cx, NULL, t360, t361, t362, t365);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l38 = t366;
                            void * t367 = gm_l0;
                            uint32_t t368 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t367);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l39 = t368;
                            gm_b16_8 t369 = gm_l36;
                            gm_b16_8 t370 = GM_LD(gm_b16_8, ((uint8_t *)&t369));
                            gm_l40 = t370;
                            gm_l41 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t371 = gm_l41;
                                    uint64_t t372 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                    uint8_t t373 = (t371 < t372);
                                    if (!t373) {
                                        goto gm_lb38;
                                    }
                                    {
                                        {
                                            uint64_t t374 = gm_l41;
                                            void * t375 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                            uint64_t t376 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                            uint64_t t377 = gm_l41;
                                            gm_tn8h8p6g79tcs t378 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t375) + (uintptr_t)t377 * 72));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l56 + 0), t374);
                                            GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l56 + 8), t378);
                                        }
                                        {
                                            {
                                                uint64_t t379 = GM_LD(uint64_t, ((uint8_t *)&gm_l56));
                                                gm_l42 = t379;
                                                {
                                                    memmove(((uint8_t *)&F.l43), (((uint8_t *)&gm_l56) + 8), 72);
                                                }
                                                void * t380 = gm_l0;
                                                uint32_t t381 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t380);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l44 = t381;
                                                {
                                                    void * t382 = gm_l0;
                                                    void * t383 = gm_l0;
                                                    gm_t88rcucg1b7uk t384 = gm_l35;
                                                    gm_tj2m9dbh1ekv6 t385 = gm_l38;
                                                    void * t386 = gm_l0;
                                                    gm_t88rcucg1b7uk t387 = gm_l35;
                                                    gm_tj2m9dbh1ekv6 t388 = gm_f_int_const_fd4i42c((void *)NULL, cx, NULL, t386, t387, &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l43) + 24)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint32_t t389 = gm_f_equal_t2oo5et((void *)NULL, cx, NULL, t383, t384, t385, t388);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint32_t t390 = gm_l44;
                                                    gm_b0_1 t391 = gm_f_when_false_b3lgoa0((void *)NULL, cx, NULL, t382, t389, t390);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                void * t392 = gm_l0;
                                                uint32_t t393 = gm_l8;
                                                void * t394 = gm_l0;
                                                uint64_t t395 = gm_l42;
                                                if (!((uint64_t)(t395) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 184, 46);
                                                int64_t t396 = (int64_t)t395;
                                                uint32_t t397 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t394, t396);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint32_t t398 = gm_f_mix_word_8lslqu1((void *)NULL, cx, NULL, t392, t393, t397);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l45 = t398;
                                                {
                                                    {
                                                        uint8_t t399 = (uint8_t)(((((uint8_t *)&F.l43) + 16))[4] != 0);
                                                        if (!t399) {
                                                            goto gm_lb44;
                                                        }
                                                        gm_t88rcucg1b7uk t400 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l43) + 16));
                                                        gm_l46 = t400;
                                                        void * t401 = gm_l0;
                                                        gm_t88rcucg1b7uk t402 = gm_l46;
                                                        void * t403 = gm_l0;
                                                        uint32_t t404 = gm_l2;
                                                        void * t405 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                        uint64_t t406 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t406)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t406, gm_src1vqcngjdmom7, 185, 69);
                                                        uint64_t t407 = GM_LD(uint64_t, (((uint8_t *)t405) + (uintptr_t)((uint64_t)1ULL) * 8));
                                                        uint32_t t408 = gm_f_offset_8v9plgf((void *)NULL, cx, NULL, t403, t404, t407);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint32_t t409 = gm_l45;
                                                        uint32_t t410 = gm_f_mix_at_r3ejh26((void *)NULL, cx, NULL, t401, t402, t408, t409, ((uint8_t)0));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l45 = t410;
                                                        goto gm_lb43;
                                                    }
gm_lb44:;
                                                }
gm_lb43:;
                                                void * t411 = gm_l0;
                                                uint32_t t412 = gm_l37;
                                                uint32_t t413 = gm_l45;
                                                gm_t9qkh0rsooc8d t414;
                                                GM_ST(uint8_t, ((uint8_t *)&t414 + 0), ((uint8_t)7ULL));
                                                gm_b0_1 t415 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t411, t414, t412, t413, ((uint64_t)0ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t416 = gm_l0;
                                                uint32_t t417 = gm_l39;
                                                gm_b0_1 t418 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t416, t417);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t419 = gm_l0;
                                                uint32_t t420 = gm_l44;
                                                gm_b0_1 t421 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t419, t420);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb41;
                                            }
gm_lb42:;
                                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 181, 17);
                                        }
gm_lb41:;
                                    }
gm_lb40:;
                                    uint64_t t422 = gm_l41;
                                    uint64_t t423 = (uint64_t)((uint64_t)t422 + (uint64_t)((uint64_t)1ULL));
                                    gm_l41 = t423;
                                }
                            }
gm_lb38:;
                            void * t424 = gm_l0;
                            uint32_t t425 = gm_l39;
                            gm_b0_1 t426 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t424, t425);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t427 = gm_l0;
                            uint32_t t428 = gm_l39;
                            gm_b0_1 t429 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t427, t428);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t430 = gm_l0;
                            uint32_t t431 = gm_l37;
                            gm_t9qkh0rsooc8d t432;
                            GM_ST(uint8_t, ((uint8_t *)&t432 + 0), ((uint8_t)7ULL));
                            uint32_t t433 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t430, t432, t431, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t433;
                            goto gm_fret;
                        }
gm_lb37:;
                        {
                            uint8_t t434 = GM_LD(uint8_t, (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 0));
                            uint8_t t435 = (uint8_t)(t434 == ((uint8_t)2ULL));
                            if (!t435) {
                                goto gm_lb45;
                            }
                            goto gm_lb28;
                        }
gm_lb45:;
                        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 171, 24);
                    }
gm_lb28:;
                    goto gm_lb15;
                }
gm_lb27:;
            }
            {
                {
                    goto gm_lb15;
                }
gm_lb46:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 137, 5);
            }
        }
gm_lb15:;
    }
    {
        uint32_t t436 = gm_l8;
        F.ret = t436;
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
__attribute__((aligned(4))) uint32_t gm_f_mix_at_r3ejh26_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint8_t a4) {
    struct gm_fr_mix_at_r3ejh26 F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* a */
    uint32_t gm_l3; /* h0 */
    uint8_t gm_l4; /* here */
    void * gm_l5; /* g */
    gm_ts570389m931o gm_l6; /* <temporary array> */
    gm_b16_8 gm_l7; /* offs */
    uint32_t gm_l8; /* h */
    gm_b16_8 gm_l9; /* elems */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_t88rcucg1b7uk gm_l13; /* e */
    uint64_t gm_l14; /* len */
    gm_t88rcucg1b7uk gm_l15; /* elem */
    gm_t88rcucg1b7uk gm_l16; /* elem */
    uint32_t gm_l17; /* n */
    gm_t88rcucg1b7uk gm_l18; /* inner */
    uint32_t gm_l19; /* some */
    uint32_t gm_l20; /* r */
    uint32_t gm_l21; /* done */
    gm_t88rcucg1b7uk gm_l22; /* err */
    gm_t88rcucg1b7uk gm_l23; /* ok */
    uint32_t gm_l24; /* e */
    uint32_t gm_l25; /* r */
    uint32_t gm_l26; /* good */
    uint32_t gm_l27; /* done */
    uint32_t gm_l28; /* id */
    gm_t88rcucg1b7uk gm_l30; /* u */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* k */
    gm_t88rcucg1b7uk gm_l35; /* tag */
    gm_b16_8 gm_l36; /* variants */
    uint32_t gm_l37; /* r */
    gm_tj2m9dbh1ekv6 gm_l38; /* tv */
    uint32_t gm_l39; /* done */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* k */
    uint32_t gm_l44; /* next */
    uint32_t gm_l45; /* x */
    gm_t88rcucg1b7uk gm_l46; /* p */
    GM_STACK_CHECK(&F, 2743u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tftb1odc739t5 gm_l47;
    uint8_t gm_l48;
    gm_t57euh612ligr gm_l49;
    uint8_t gm_l50;
    gm_tlehlk3mrhb8h gm_l51;
    gm_tbccvikg6b96e gm_l52;
    gm_tlehlk3mrhb8h gm_l53;
    gm_tlcm4lvu3g1a8 gm_l54;
    gm_t8ta482bl6be0 gm_l55;
    gm_tr07c0cocqm1g gm_l56;
    {
        void * t48 = gm_l0;
        void * t49 = GM_LD(void *, ((uint8_t *)t48));
        gm_l5 = t49;
        void * t50 = gm_l5;
        gm_t88rcucg1b7uk t51 = gm_l1;
        gm_tftb1odc739t5 t52 = gm_f_rep_of_t2rl79g_s8bq5vr((void *)NULL, cx, NULL, t50, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l47 = t52;
        {
            {
                uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                uint8_t t54 = (uint8_t)(t53 == ((uint8_t)0ULL));
                if (!t54) {
                    goto gm_lb2;
                }
                {
                    {
                        {
                            void * t55 = gm_l5;
                            gm_t88rcucg1b7uk t56 = gm_l1;
                            gm_f_union_of_rk4qb64((void *)&gm_l49, t55, GM_CONV(gm_csguankko4lmhd, t56));
                        }
                        {
                            {
                                uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l49))[24] != 0);
                                if (t57) {
                                    goto gm_lb6;
                                }
                                gm_l48 = ((uint8_t)1);
                                goto gm_lb5;
                            }
gm_lb6:;
                            {
                                gm_l48 = ((uint8_t)0);
                                goto gm_lb5;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 130, 21);
                        }
gm_lb5:;
                        uint8_t t58 = gm_l48;
                        if (!t58) {
                            goto gm_lb4;
                        }
                        {
                            void * t59 = gm_l5;
                            gm_t88rcucg1b7uk t60 = gm_l1;
                            gm_f_kind_of_3jjrs0s((void *)&gm_l51, t59, GM_CONV(gm_csguankko4lmhd, t60));
                        }
                        {
                            {
                                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                                uint8_t t62 = (uint8_t)(t61 == ((uint8_t)11ULL));
                                if (!t62) {
                                    goto gm_lb9;
                                }
                                gm_l50 = ((uint8_t)0);
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                gm_l50 = ((uint8_t)1);
                                goto gm_lb8;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 130, 47);
                        }
gm_lb8:;
                        uint8_t t63 = gm_l50;
                        if (!t63) {
                            goto gm_lb4;
                        }
                        uint32_t t64 = gm_l3;
                        F.ret = t64;
                        goto gm_fret;
                    }
gm_lb4:;
                }
gm_lb3:;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                uint8_t t66 = (uint8_t)(t65 == ((uint8_t)1ULL));
                if (!t66) {
                    goto gm_lb11;
                }
                void * t67 = gm_l0;
                gm_t88rcucg1b7uk t68 = gm_l1;
                void * t69 = gm_l0;
                gm_t88rcucg1b7uk t70 = gm_l1;
                uint32_t t71 = gm_l2;
                gm_tj2m9dbh1ekv6 t72 = gm_f_value_at_22le8av_s8bq5vr((void *)NULL, cx, NULL, t69, t70, t71, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t73 = gm_l3;
                uint32_t t74 = gm_f_mix_3o42n99_s8bq5vr((void *)NULL, cx, NULL, t67, t68, t72, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t74;
                goto gm_fret;
            }
gm_lb11:;
            {
                uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)2ULL));
                if (!t76) {
                    goto gm_lb12;
                }
                goto gm_lb1;
            }
gm_lb12:;
            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 129, 5);
        }
gm_lb1:;
    }
    {
        {
            {
                uint8_t t77 = gm_l4;
                uint8_t t78 = (uint8_t)!t77;
                if (!t78) {
                    goto gm_lb14;
                }
                void * t79 = gm_l5;
                gm_t88rcucg1b7uk t80 = gm_l1;
                uint32_t t81 = gm_f_compare_cost_h6jd25u_s8bq5vr((void *)NULL, cx, NULL, t79, t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t82 = (t81 > ((uint32_t)6ULL));
                if (!t82) {
                    goto gm_lb14;
                }
                void * t83 = gm_l0;
                void * t84 = gm_l5;
                gm_t88rcucg1b7uk t85 = gm_l1;
                uint32_t t86 = gm_f_type_fn_telp1ug_s8bq5vr((void *)NULL, cx, NULL, t84, ((uint8_t)2ULL), t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t87 = gm_l0;
                gm_t88rcucg1b7uk t88 = gm_l1;
                uint32_t t89 = gm_l2;
                gm_t9qkh0rsooc8d t90;
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)7ULL));
                uint32_t t91 = gm_f_canonical_2jfok37_s8bq5vr((void *)NULL, cx, NULL, t87, t88, t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t92 = gm_l3;
                gm_ts570389m931o t93;
                GM_ST(uint32_t, ((uint8_t *)&t93 + 0), t91);
                GM_ST(uint32_t, ((uint8_t *)&t93 + 4), t92);
                gm_l6 = t93;
                void * t94 = (void *)((uint8_t *)&gm_l6);
                uint64_t t95 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t96;
                GM_ST(void *, (uint8_t *)&t96, (void *)(((uint8_t *)t94 + (uintptr_t)((uint64_t)0ULL) * 4)));
                GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(t95));
                uint32_t t97 = gm_f_call_c_p9mo7vp_s8bq5vr((void *)NULL, cx, NULL, t83, t86, t90, t96);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t97;
                goto gm_fret;
            }
gm_lb14:;
        }
gm_lb13:;
        void * t98 = gm_l5;
        void * t99 = GM_LD(void *, (((uint8_t *)t98) + 8));
        gm_t88rcucg1b7uk t100 = gm_l1;
        gm_f_layout_a5ovnrm_s8bq5vr((void *)&gm_l52, (void *)NULL, cx, NULL, t99, t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 16));
        gm_l7 = t101;
        uint32_t t102 = gm_l3;
        gm_l8 = t102;
        void * t103 = gm_l5;
        gm_t88rcucg1b7uk t104 = gm_l1;
        gm_f_kind_of_3jjrs0s((void *)&gm_l53, t103, GM_CONV(gm_csguankko4lmhd, t104));
        {
            {
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)0ULL));
                    if (!t106) {
                        goto gm_lb16;
                    }
                    void * t107 = gm_l0;
                    void * t108 = gm_l0;
                    uint32_t t109 = gm_l8;
                    void * t110 = gm_l0;
                    uint32_t t111 = gm_l2;
                    gm_t9qkh0rsooc8d t112;
                    GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)7ULL));
                    uint32_t t113 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t110, t112, t111, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t114 = gm_f_mix_word_8lslqu1_s8bq5vr((void *)NULL, cx, NULL, t108, t109, t113);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t115 = gm_l0;
                    uint32_t t116 = gm_l2;
                    gm_t9qkh0rsooc8d t117;
                    GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)7ULL));
                    uint32_t t118 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t115, t117, t116, ((uint64_t)8ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t119 = gm_f_mix_word_8lslqu1_s8bq5vr((void *)NULL, cx, NULL, t107, t114, t118);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t119;
                    goto gm_fret;
                }
gm_lb16:;
                {
                    uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t121 = (uint8_t)(t120 == ((uint8_t)12ULL));
                    if (!t121) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t122 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                    gm_l9 = t122;
                    gm_b16_8 t123 = gm_l9;
                    gm_l10 = t123;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t124 = gm_l11;
                            uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t126 = (t124 < t125);
                            if (!t126) {
                                goto gm_lb18;
                            }
                            {
                                uint64_t t127 = gm_l11;
                                void * t128 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t130 = gm_l11;
                                gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t128) + (uintptr_t)t130 * 4));
                                gm_tlcm4lvu3g1a8 t132;
                                GM_ST(uint32_t, (uint8_t *)&t132 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t132 + 0), t127);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t132 + 8), t131);
                                gm_l54 = t132;
                                {
                                    {
                                        uint64_t t133 = GM_LD(uint64_t, ((uint8_t *)&gm_l54));
                                        gm_l12 = t133;
                                        gm_t88rcucg1b7uk t134 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l54) + 8));
                                        gm_l13 = t134;
                                        void * t135 = gm_l0;
                                        gm_t88rcucg1b7uk t136 = gm_l13;
                                        void * t137 = gm_l0;
                                        uint32_t t138 = gm_l2;
                                        void * t139 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                        uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint64_t t141 = gm_l12;
                                        if ((uintptr_t)t141 >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)t141, t140, gm_src1vqcngjdmom7, 139, 88);
                                        uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)t139) + (uintptr_t)t141 * 8));
                                        uint32_t t143 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t137, t138, t142);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint32_t t144 = gm_l8;
                                        uint32_t t145 = gm_f_mix_at_r3ejh26_s8bq5vr((void *)NULL, cx, NULL, t135, t136, t143, t144, ((uint8_t)0));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l8 = t145;
                                        goto gm_lb21;
                                    }
gm_lb22:;
                                    gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 139, 29);
                                }
gm_lb21:;
                            }
gm_lb20:;
                            uint64_t t146 = gm_l11;
                            uint64_t t147 = (uint64_t)((uint64_t)t146 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t147;
                        }
                    }
gm_lb18:;
                    goto gm_lb15;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)11ULL));
                    if (!t149) {
                        goto gm_lb23;
                    }
                    uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                    gm_l14 = t150;
                    gm_t88rcucg1b7uk t151 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l53) + 8) + 8));
                    gm_l15 = t151;
                    void * t152 = gm_l0;
                    gm_t88rcucg1b7uk t153 = gm_l15;
                    uint32_t t154 = gm_l2;
                    void * t155 = gm_l0;
                    uint64_t t156 = gm_l14;
                    if (!((uint64_t)(t156) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 140, 67);
                    int64_t t157 = (int64_t)t156;
                    uint32_t t158 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t155, t157);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t159 = gm_l8;
                    uint32_t t160 = gm_f_mix_elems_s9kfb6t_s8bq5vr((void *)NULL, cx, NULL, t152, t153, t154, t158, t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t160;
                    goto gm_fret;
                }
gm_lb23:;
                {
                    uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t162 = (uint8_t)(t161 == ((uint8_t)10ULL));
                    if (!t162) {
                        goto gm_lb24;
                    }
                    gm_t88rcucg1b7uk t163 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l53) + 8) + 4));
                    gm_l16 = t163;
                    void * t164 = gm_l0;
                    uint32_t t165 = gm_l2;
                    void * t166 = gm_l5;
                    uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)t166) + 496));
                    uint32_t t168 = gm_f_get_usize_5hmm8k3_s8bq5vr((void *)NULL, cx, NULL, t164, t165, t167);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l17 = t168;
                    void * t169 = gm_l0;
                    gm_t88rcucg1b7uk t170 = gm_l16;
                    void * t171 = gm_l0;
                    gm_t88rcucg1b7uk t172 = gm_l16;
                    void * t173 = gm_l0;
                    uint32_t t174 = gm_l2;
                    uint32_t t175 = gm_f_get_ptr_sr46ag2_s8bq5vr((void *)NULL, cx, NULL, t173, t174, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t176 = gm_l17;
                    uint32_t t177 = gm_f_readable_0bgpl0t_s8bq5vr((void *)NULL, cx, NULL, t171, t172, t175, t176);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t178 = gm_l17;
                    void * t179 = gm_l0;
                    uint32_t t180 = gm_l8;
                    uint32_t t181 = gm_l17;
                    uint32_t t182 = gm_f_mix_word_8lslqu1_s8bq5vr((void *)NULL, cx, NULL, t179, t180, t181);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t183 = gm_f_mix_elems_s9kfb6t_s8bq5vr((void *)NULL, cx, NULL, t169, t170, t177, t178, t182);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t183;
                    goto gm_fret;
                }
gm_lb24:;
                {
                    uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t185 = (uint8_t)(t184 == ((uint8_t)13ULL));
                    if (!t185) {
                        goto gm_lb25;
                    }
                    gm_t88rcucg1b7uk t186 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l53) + 8));
                    gm_l18 = t186;
                    void * t187 = gm_l0;
                    uint32_t t188 = gm_l2;
                    void * t189 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t190, gm_src1vqcngjdmom7, 146, 39);
                    uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)t189) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t9qkh0rsooc8d t192;
                    GM_ST(uint8_t, ((uint8_t *)&t192 + 0), ((uint8_t)1ULL));
                    uint32_t t193 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t187, t192, t188, t191);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t193;
                    void * t194 = gm_l0;
                    uint32_t t195 = gm_f_slot_bytes_lhh2p0m_s8bq5vr((void *)NULL, cx, NULL, t194, ((uint64_t)8ULL), ((uint64_t)8ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t195;
                    void * t196 = gm_l0;
                    uint32_t t197 = gm_l20;
                    void * t198 = gm_l0;
                    uint32_t t199 = gm_l8;
                    uint32_t t200 = gm_l19;
                    gm_t9qkh0rsooc8d t201;
                    GM_ST(uint8_t, ((uint8_t *)&t201 + 0), ((uint8_t)7ULL));
                    uint32_t t202 = gm_f_mix_word_8lslqu1_s8bq5vr((void *)NULL, cx, NULL, t198, t199, t200);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t203 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t196, t201, t197, t202, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t204 = gm_l0;
                    uint32_t t205 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t204);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l21 = t205;
                    void * t206 = gm_l0;
                    uint32_t t207 = gm_l19;
                    uint32_t t208 = gm_l21;
                    gm_b0_1 t209 = gm_f_when_false_b3lgoa0_s8bq5vr((void *)NULL, cx, NULL, t206, t207, t208);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t210 = gm_l0;
                    uint32_t t211 = gm_l20;
                    void * t212 = gm_l0;
                    gm_t88rcucg1b7uk t213 = gm_l18;
                    uint32_t t214 = gm_l2;
                    void * t215 = gm_l0;
                    uint32_t t216 = gm_l20;
                    gm_t9qkh0rsooc8d t217;
                    GM_ST(uint8_t, ((uint8_t *)&t217 + 0), ((uint8_t)7ULL));
                    gm_t9qkh0rsooc8d t218;
                    GM_ST(uint8_t, ((uint8_t *)&t218 + 0), ((uint8_t)7ULL));
                    uint32_t t219 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t215, t218, t216, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t220 = gm_f_mix_at_r3ejh26_s8bq5vr((void *)NULL, cx, NULL, t212, t213, t214, t219, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t221 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t210, t217, t211, t220, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t222 = gm_l0;
                    uint32_t t223 = gm_l21;
                    gm_b0_1 t224 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t222, t223);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t225 = gm_l0;
                    uint32_t t226 = gm_l21;
                    gm_b0_1 t227 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t225, t226);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t228 = gm_l0;
                    uint32_t t229 = gm_l20;
                    gm_t9qkh0rsooc8d t230;
                    GM_ST(uint8_t, ((uint8_t *)&t230 + 0), ((uint8_t)7ULL));
                    uint32_t t231 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t228, t230, t229, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t231;
                    goto gm_fret;
                }
gm_lb25:;
            }
            {
                {
                    uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t233 = (uint8_t)(t232 == ((uint8_t)14ULL));
                    if (!t233) {
                        goto gm_lb26;
                    }
                    gm_t88rcucg1b7uk t234 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l53) + 8));
                    gm_l22 = t234;
                    gm_t88rcucg1b7uk t235 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l53) + 8) + 4));
                    gm_l23 = t235;
                    void * t236 = gm_l0;
                    gm_t88rcucg1b7uk t237 = gm_l1;
                    uint32_t t238 = gm_l2;
                    uint32_t t239 = gm_f_is_error_85i1tl2_s8bq5vr((void *)NULL, cx, NULL, t236, t237, t238);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l24 = t239;
                    void * t240 = gm_l0;
                    uint32_t t241 = gm_f_slot_bytes_lhh2p0m_s8bq5vr((void *)NULL, cx, NULL, t240, ((uint64_t)8ULL), ((uint64_t)8ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l25 = t241;
                    void * t242 = gm_l0;
                    uint32_t t243 = gm_l25;
                    void * t244 = gm_l0;
                    uint32_t t245 = gm_l8;
                    uint32_t t246 = gm_l24;
                    gm_t9qkh0rsooc8d t247;
                    GM_ST(uint8_t, ((uint8_t *)&t247 + 0), ((uint8_t)7ULL));
                    uint32_t t248 = gm_f_mix_word_8lslqu1_s8bq5vr((void *)NULL, cx, NULL, t244, t245, t246);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t249 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t242, t247, t243, t248, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t250 = gm_l0;
                    uint32_t t251 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t250);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t251;
                    void * t252 = gm_l0;
                    uint32_t t253 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t252);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l27 = t253;
                    void * t254 = gm_l0;
                    uint32_t t255 = gm_l24;
                    uint32_t t256 = gm_l26;
                    gm_b0_1 t257 = gm_f_when_false_b3lgoa0_s8bq5vr((void *)NULL, cx, NULL, t254, t255, t256);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t258 = gm_l0;
                    uint32_t t259 = gm_l25;
                    void * t260 = gm_l0;
                    gm_t88rcucg1b7uk t261 = gm_l22;
                    void * t262 = gm_l0;
                    uint32_t t263 = gm_l2;
                    void * t264 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t265, gm_src1vqcngjdmom7, 163, 58);
                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)t264) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t9qkh0rsooc8d t267;
                    GM_ST(uint8_t, ((uint8_t *)&t267 + 0), ((uint8_t)7ULL));
                    uint32_t t268 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t262, t263, t266);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t269 = gm_l0;
                    uint32_t t270 = gm_l25;
                    gm_t9qkh0rsooc8d t271;
                    GM_ST(uint8_t, ((uint8_t *)&t271 + 0), ((uint8_t)7ULL));
                    uint32_t t272 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t269, t271, t270, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t273 = gm_f_mix_at_r3ejh26_s8bq5vr((void *)NULL, cx, NULL, t260, t261, t268, t272, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t274 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t258, t267, t259, t273, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t275 = gm_l0;
                    uint32_t t276 = gm_l27;
                    gm_b0_1 t277 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t275, t276);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t278 = gm_l0;
                    uint32_t t279 = gm_l26;
                    gm_b0_1 t280 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t278, t279);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t281 = gm_l0;
                    uint32_t t282 = gm_l25;
                    void * t283 = gm_l0;
                    gm_t88rcucg1b7uk t284 = gm_l23;
                    void * t285 = gm_l0;
                    uint32_t t286 = gm_l2;
                    void * t287 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t288)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t288, gm_src1vqcngjdmom7, 166, 57);
                    uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)t287) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t9qkh0rsooc8d t290;
                    GM_ST(uint8_t, ((uint8_t *)&t290 + 0), ((uint8_t)7ULL));
                    uint32_t t291 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t285, t286, t289);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t292 = gm_l0;
                    uint32_t t293 = gm_l25;
                    gm_t9qkh0rsooc8d t294;
                    GM_ST(uint8_t, ((uint8_t *)&t294 + 0), ((uint8_t)7ULL));
                    uint32_t t295 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t292, t294, t293, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t296 = gm_f_mix_at_r3ejh26_s8bq5vr((void *)NULL, cx, NULL, t283, t284, t291, t295, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t297 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t281, t290, t282, t296, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t298 = gm_l0;
                    uint32_t t299 = gm_l27;
                    gm_b0_1 t300 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t298, t299);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t301 = gm_l0;
                    uint32_t t302 = gm_l27;
                    gm_b0_1 t303 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t301, t302);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t304 = gm_l0;
                    uint32_t t305 = gm_l25;
                    gm_t9qkh0rsooc8d t306;
                    GM_ST(uint8_t, ((uint8_t *)&t306 + 0), ((uint8_t)7ULL));
                    uint32_t t307 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t304, t306, t305, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t307;
                    goto gm_fret;
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t308 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t309 = (uint8_t)(t308 == ((uint8_t)17ULL));
                    if (!t309) {
                        goto gm_lb27;
                    }
                    uint32_t t310 = GM_LD(uint32_t, (((uint8_t *)&gm_l53) + 8));
                    gm_l28 = t310;
                    void * t311 = gm_l5;
                    void * t312 = GM_LD(void *, (((uint8_t *)t311) + 8));
                    void * t313 = GM_LD(void *, (((uint8_t *)t312) + 1200));
                    uint64_t t314 = GM_LD(uint64_t, ((((uint8_t *)t312) + 1200) + 8));
                    uint32_t t315 = gm_l28;
                    if ((uintptr_t)t315 >= (uintptr_t)(t314)) gm_trap_index((uintptr_t)t315, t314, gm_src1vqcngjdmom7, 171, 30);
                    {
                        {
                            uint8_t t316 = GM_LD(uint8_t, (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 0));
                            uint8_t t317 = (uint8_t)(t316 == ((uint8_t)0ULL));
                            if (!t317) {
                                goto gm_lb29;
                            }
                            memmove(((uint8_t *)&F.l29), (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 8), 48);
                            {
                                {
                                    uint8_t t318 = (uint8_t)(((((uint8_t *)&F.l29) + 40))[4] != 0);
                                    if (!t318) {
                                        goto gm_lb31;
                                    }
                                    gm_t88rcucg1b7uk t319 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l29) + 40));
                                    gm_l30 = t319;
                                    void * t320 = gm_l0;
                                    gm_t88rcucg1b7uk t321 = gm_l30;
                                    uint32_t t322 = gm_l2;
                                    uint32_t t323 = gm_l8;
                                    uint32_t t324 = gm_f_mix_at_r3ejh26_s8bq5vr((void *)NULL, cx, NULL, t320, t321, t322, t323, ((uint8_t)0));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t324;
                                    goto gm_fret;
                                }
gm_lb31:;
                            }
gm_lb30:;
                            gm_b16_8 t325 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                            gm_b16_8 t326 = GM_LD(gm_b16_8, ((uint8_t *)&t325));
                            gm_l31 = t326;
                            gm_l32 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t327 = gm_l32;
                                    uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint8_t t329 = (t327 < t328);
                                    if (!t329) {
                                        goto gm_lb32;
                                    }
                                    {
                                        {
                                            uint64_t t330 = gm_l32;
                                            void * t331 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                            uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                            uint64_t t333 = gm_l32;
                                            gm_t0mglksrkfa5e t334 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t331) + (uintptr_t)t333 * 40));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l55 + 0), t330);
                                            GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l55 + 8), t334);
                                        }
                                        {
                                            {
                                                uint64_t t335 = GM_LD(uint64_t, ((uint8_t *)&gm_l55));
                                                gm_l33 = t335;
                                                memmove(((uint8_t *)&F.l34), (((uint8_t *)&gm_l55) + 8), 40);
                                                void * t336 = gm_l0;
                                                gm_t88rcucg1b7uk t337 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l34) + 16));
                                                void * t338 = gm_l0;
                                                uint32_t t339 = gm_l2;
                                                void * t340 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                uint64_t t341 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                uint64_t t342 = gm_l33;
                                                if ((uintptr_t)t342 >= (uintptr_t)(t341)) gm_trap_index((uintptr_t)t342, t341, gm_src1vqcngjdmom7, 174, 84);
                                                uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)t340) + (uintptr_t)t342 * 8));
                                                uint32_t t344 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t338, t339, t343);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint32_t t345 = gm_l8;
                                                uint32_t t346 = gm_f_mix_at_r3ejh26_s8bq5vr((void *)NULL, cx, NULL, t336, t337, t344, t345, ((uint8_t)0));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l8 = t346;
                                                goto gm_lb35;
                                            }
gm_lb36:;
                                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 174, 17);
                                        }
gm_lb35:;
                                    }
gm_lb34:;
                                    uint64_t t347 = gm_l32;
                                    uint64_t t348 = (uint64_t)((uint64_t)t347 + (uint64_t)((uint64_t)1ULL));
                                    gm_l32 = t348;
                                }
                            }
gm_lb32:;
                            goto gm_lb28;
                        }
gm_lb29:;
                        {
                            uint8_t t349 = GM_LD(uint8_t, (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 0));
                            uint8_t t350 = (uint8_t)(t349 == ((uint8_t)1ULL));
                            if (!t350) {
                                goto gm_lb37;
                            }
                            gm_t88rcucg1b7uk t351 = GM_LD(gm_t88rcucg1b7uk, (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 8));
                            gm_l35 = t351;
                            gm_b16_8 t352 = GM_LD(gm_b16_8, ((((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 8) + 8));
                            gm_l36 = t352;
                            void * t353 = gm_l0;
                            uint32_t t354 = gm_f_slot_bytes_lhh2p0m_s8bq5vr((void *)NULL, cx, NULL, t353, ((uint64_t)8ULL), ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l37 = t354;
                            void * t355 = gm_l0;
                            uint32_t t356 = gm_l37;
                            uint32_t t357 = gm_l8;
                            gm_t9qkh0rsooc8d t358;
                            GM_ST(uint8_t, ((uint8_t *)&t358 + 0), ((uint8_t)7ULL));
                            gm_b0_1 t359 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t355, t358, t356, t357, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t360 = gm_l0;
                            gm_t88rcucg1b7uk t361 = gm_l35;
                            uint32_t t362 = gm_l2;
                            void * t363 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t364)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t364, gm_src1vqcngjdmom7, 179, 42);
                            uint64_t t365 = GM_LD(uint64_t, (((uint8_t *)t363) + (uintptr_t)((uint64_t)0ULL) * 8));
                            gm_tj2m9dbh1ekv6 t366 = gm_f_value_at_22le8av_s8bq5vr((void *)NULL, cx, NULL, t360, t361, t362, t365);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l38 = t366;
                            void * t367 = gm_l0;
                            uint32_t t368 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t367);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l39 = t368;
                            gm_b16_8 t369 = gm_l36;
                            gm_b16_8 t370 = GM_LD(gm_b16_8, ((uint8_t *)&t369));
                            gm_l40 = t370;
                            gm_l41 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t371 = gm_l41;
                                    uint64_t t372 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                    uint8_t t373 = (t371 < t372);
                                    if (!t373) {
                                        goto gm_lb38;
                                    }
                                    {
                                        {
                                            uint64_t t374 = gm_l41;
                                            void * t375 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                            uint64_t t376 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                            uint64_t t377 = gm_l41;
                                            gm_tn8h8p6g79tcs t378 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t375) + (uintptr_t)t377 * 72));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l56 + 0), t374);
                                            GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l56 + 8), t378);
                                        }
                                        {
                                            {
                                                uint64_t t379 = GM_LD(uint64_t, ((uint8_t *)&gm_l56));
                                                gm_l42 = t379;
                                                {
                                                    memmove(((uint8_t *)&F.l43), (((uint8_t *)&gm_l56) + 8), 72);
                                                }
                                                void * t380 = gm_l0;
                                                uint32_t t381 = gm_f_fresh_0dpu8tg_s8bq5vr((void *)NULL, cx, NULL, t380);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l44 = t381;
                                                {
                                                    void * t382 = gm_l0;
                                                    void * t383 = gm_l0;
                                                    gm_t88rcucg1b7uk t384 = gm_l35;
                                                    gm_tj2m9dbh1ekv6 t385 = gm_l38;
                                                    void * t386 = gm_l0;
                                                    gm_t88rcucg1b7uk t387 = gm_l35;
                                                    gm_tj2m9dbh1ekv6 t388 = gm_f_int_const_fd4i42c_s8bq5vr((void *)NULL, cx, NULL, t386, t387, &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l43) + 24)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint32_t t389 = gm_f_equal_t2oo5et_s8bq5vr((void *)NULL, cx, NULL, t383, t384, t385, t388);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint32_t t390 = gm_l44;
                                                    gm_b0_1 t391 = gm_f_when_false_b3lgoa0_s8bq5vr((void *)NULL, cx, NULL, t382, t389, t390);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                void * t392 = gm_l0;
                                                uint32_t t393 = gm_l8;
                                                void * t394 = gm_l0;
                                                uint64_t t395 = gm_l42;
                                                if (!((uint64_t)(t395) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 184, 46);
                                                int64_t t396 = (int64_t)t395;
                                                uint32_t t397 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t394, t396);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint32_t t398 = gm_f_mix_word_8lslqu1_s8bq5vr((void *)NULL, cx, NULL, t392, t393, t397);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l45 = t398;
                                                {
                                                    {
                                                        uint8_t t399 = (uint8_t)(((((uint8_t *)&F.l43) + 16))[4] != 0);
                                                        if (!t399) {
                                                            goto gm_lb44;
                                                        }
                                                        gm_t88rcucg1b7uk t400 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l43) + 16));
                                                        gm_l46 = t400;
                                                        void * t401 = gm_l0;
                                                        gm_t88rcucg1b7uk t402 = gm_l46;
                                                        void * t403 = gm_l0;
                                                        uint32_t t404 = gm_l2;
                                                        void * t405 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                        uint64_t t406 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t406)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t406, gm_src1vqcngjdmom7, 185, 69);
                                                        uint64_t t407 = GM_LD(uint64_t, (((uint8_t *)t405) + (uintptr_t)((uint64_t)1ULL) * 8));
                                                        uint32_t t408 = gm_f_offset_8v9plgf_s8bq5vr((void *)NULL, cx, NULL, t403, t404, t407);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint32_t t409 = gm_l45;
                                                        uint32_t t410 = gm_f_mix_at_r3ejh26_s8bq5vr((void *)NULL, cx, NULL, t401, t402, t408, t409, ((uint8_t)0));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l45 = t410;
                                                        goto gm_lb43;
                                                    }
gm_lb44:;
                                                }
gm_lb43:;
                                                void * t411 = gm_l0;
                                                uint32_t t412 = gm_l37;
                                                uint32_t t413 = gm_l45;
                                                gm_t9qkh0rsooc8d t414;
                                                GM_ST(uint8_t, ((uint8_t *)&t414 + 0), ((uint8_t)7ULL));
                                                gm_b0_1 t415 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t411, t414, t412, t413, ((uint64_t)0ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t416 = gm_l0;
                                                uint32_t t417 = gm_l39;
                                                gm_b0_1 t418 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t416, t417);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t419 = gm_l0;
                                                uint32_t t420 = gm_l44;
                                                gm_b0_1 t421 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t419, t420);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb41;
                                            }
gm_lb42:;
                                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 181, 17);
                                        }
gm_lb41:;
                                    }
gm_lb40:;
                                    uint64_t t422 = gm_l41;
                                    uint64_t t423 = (uint64_t)((uint64_t)t422 + (uint64_t)((uint64_t)1ULL));
                                    gm_l41 = t423;
                                }
                            }
gm_lb38:;
                            void * t424 = gm_l0;
                            uint32_t t425 = gm_l39;
                            gm_b0_1 t426 = gm_f_goto_7ergjtc_s8bq5vr((void *)NULL, cx, NULL, t424, t425);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t427 = gm_l0;
                            uint32_t t428 = gm_l39;
                            gm_b0_1 t429 = gm_f_start_0o17kvs_s8bq5vr((void *)NULL, cx, NULL, t427, t428);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t430 = gm_l0;
                            uint32_t t431 = gm_l37;
                            gm_t9qkh0rsooc8d t432;
                            GM_ST(uint8_t, ((uint8_t *)&t432 + 0), ((uint8_t)7ULL));
                            uint32_t t433 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t430, t432, t431, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t433;
                            goto gm_fret;
                        }
gm_lb37:;
                        {
                            uint8_t t434 = GM_LD(uint8_t, (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 0));
                            uint8_t t435 = (uint8_t)(t434 == ((uint8_t)2ULL));
                            if (!t435) {
                                goto gm_lb45;
                            }
                            goto gm_lb28;
                        }
gm_lb45:;
                        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 171, 24);
                    }
gm_lb28:;
                    goto gm_lb15;
                }
gm_lb27:;
            }
            {
                {
                    goto gm_lb15;
                }
gm_lb46:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 137, 5);
            }
        }
gm_lb15:;
    }
    {
        uint32_t t436 = gm_l8;
        F.ret = t436;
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
__attribute__((aligned(4))) uint32_t gm_f_mix_at_r3ejh26_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint8_t a4) {
    struct gm_fr_mix_at_r3ejh26 F;
    void * gm_l0; /* b */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* a */
    uint32_t gm_l3; /* h0 */
    uint8_t gm_l4; /* here */
    void * gm_l5; /* g */
    gm_ts570389m931o gm_l6; /* <temporary array> */
    gm_b16_8 gm_l7; /* offs */
    uint32_t gm_l8; /* h */
    gm_b16_8 gm_l9; /* elems */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_t88rcucg1b7uk gm_l13; /* e */
    uint64_t gm_l14; /* len */
    gm_t88rcucg1b7uk gm_l15; /* elem */
    gm_t88rcucg1b7uk gm_l16; /* elem */
    uint32_t gm_l17; /* n */
    gm_t88rcucg1b7uk gm_l18; /* inner */
    uint32_t gm_l19; /* some */
    uint32_t gm_l20; /* r */
    uint32_t gm_l21; /* done */
    gm_t88rcucg1b7uk gm_l22; /* err */
    gm_t88rcucg1b7uk gm_l23; /* ok */
    uint32_t gm_l24; /* e */
    uint32_t gm_l25; /* r */
    uint32_t gm_l26; /* good */
    uint32_t gm_l27; /* done */
    uint32_t gm_l28; /* id */
    gm_t88rcucg1b7uk gm_l30; /* u */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* k */
    gm_t88rcucg1b7uk gm_l35; /* tag */
    gm_b16_8 gm_l36; /* variants */
    uint32_t gm_l37; /* r */
    gm_tj2m9dbh1ekv6 gm_l38; /* tv */
    uint32_t gm_l39; /* done */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* k */
    uint32_t gm_l44; /* next */
    uint32_t gm_l45; /* x */
    gm_t88rcucg1b7uk gm_l46; /* p */
    GM_STACK_CHECK(&F, 2743u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tftb1odc739t5 gm_l47;
    uint8_t gm_l48;
    gm_t57euh612ligr gm_l49;
    uint8_t gm_l50;
    gm_tlehlk3mrhb8h gm_l51;
    gm_tbccvikg6b96e gm_l52;
    gm_tlehlk3mrhb8h gm_l53;
    gm_tlcm4lvu3g1a8 gm_l54;
    gm_t8ta482bl6be0 gm_l55;
    gm_tr07c0cocqm1g gm_l56;
    {
        void * t48 = gm_l0;
        void * t49 = GM_LD(void *, ((uint8_t *)t48));
        gm_l5 = t49;
        void * t50 = gm_l5;
        gm_t88rcucg1b7uk t51 = gm_l1;
        gm_tftb1odc739t5 t52 = gm_f_rep_of_t2rl79g_sso7d0d((void *)NULL, cx, NULL, t50, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l47 = t52;
        {
            {
                uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                uint8_t t54 = (uint8_t)(t53 == ((uint8_t)0ULL));
                if (!t54) {
                    goto gm_lb2;
                }
                {
                    {
                        {
                            void * t55 = gm_l5;
                            gm_t88rcucg1b7uk t56 = gm_l1;
                            gm_f_union_of_rk4qb64((void *)&gm_l49, t55, GM_CONV(gm_csguankko4lmhd, t56));
                        }
                        {
                            {
                                uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l49))[24] != 0);
                                if (t57) {
                                    goto gm_lb6;
                                }
                                gm_l48 = ((uint8_t)1);
                                goto gm_lb5;
                            }
gm_lb6:;
                            {
                                gm_l48 = ((uint8_t)0);
                                goto gm_lb5;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 130, 21);
                        }
gm_lb5:;
                        uint8_t t58 = gm_l48;
                        if (!t58) {
                            goto gm_lb4;
                        }
                        {
                            void * t59 = gm_l5;
                            gm_t88rcucg1b7uk t60 = gm_l1;
                            gm_f_kind_of_3jjrs0s((void *)&gm_l51, t59, GM_CONV(gm_csguankko4lmhd, t60));
                        }
                        {
                            {
                                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                                uint8_t t62 = (uint8_t)(t61 == ((uint8_t)11ULL));
                                if (!t62) {
                                    goto gm_lb9;
                                }
                                gm_l50 = ((uint8_t)0);
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                gm_l50 = ((uint8_t)1);
                                goto gm_lb8;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 130, 47);
                        }
gm_lb8:;
                        uint8_t t63 = gm_l50;
                        if (!t63) {
                            goto gm_lb4;
                        }
                        uint32_t t64 = gm_l3;
                        F.ret = t64;
                        goto gm_fret;
                    }
gm_lb4:;
                }
gm_lb3:;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                uint8_t t66 = (uint8_t)(t65 == ((uint8_t)1ULL));
                if (!t66) {
                    goto gm_lb11;
                }
                void * t67 = gm_l0;
                gm_t88rcucg1b7uk t68 = gm_l1;
                void * t69 = gm_l0;
                gm_t88rcucg1b7uk t70 = gm_l1;
                uint32_t t71 = gm_l2;
                gm_tj2m9dbh1ekv6 t72 = gm_f_value_at_22le8av_sso7d0d((void *)NULL, cx, NULL, t69, t70, t71, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t73 = gm_l3;
                uint32_t t74 = gm_f_mix_3o42n99_sso7d0d((void *)NULL, cx, NULL, t67, t68, t72, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t74;
                goto gm_fret;
            }
gm_lb11:;
            {
                uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 0));
                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)2ULL));
                if (!t76) {
                    goto gm_lb12;
                }
                goto gm_lb1;
            }
gm_lb12:;
            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 129, 5);
        }
gm_lb1:;
    }
    {
        {
            {
                uint8_t t77 = gm_l4;
                uint8_t t78 = (uint8_t)!t77;
                if (!t78) {
                    goto gm_lb14;
                }
                void * t79 = gm_l5;
                gm_t88rcucg1b7uk t80 = gm_l1;
                uint32_t t81 = gm_f_compare_cost_h6jd25u_sso7d0d((void *)NULL, cx, NULL, t79, t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t82 = (t81 > ((uint32_t)6ULL));
                if (!t82) {
                    goto gm_lb14;
                }
                void * t83 = gm_l0;
                void * t84 = gm_l5;
                gm_t88rcucg1b7uk t85 = gm_l1;
                uint32_t t86 = gm_f_type_fn_telp1ug_sso7d0d((void *)NULL, cx, NULL, t84, ((uint8_t)2ULL), t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t87 = gm_l0;
                gm_t88rcucg1b7uk t88 = gm_l1;
                uint32_t t89 = gm_l2;
                gm_t9qkh0rsooc8d t90;
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)7ULL));
                uint32_t t91 = gm_f_canonical_2jfok37_sso7d0d((void *)NULL, cx, NULL, t87, t88, t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t92 = gm_l3;
                gm_ts570389m931o t93;
                GM_ST(uint32_t, ((uint8_t *)&t93 + 0), t91);
                GM_ST(uint32_t, ((uint8_t *)&t93 + 4), t92);
                gm_l6 = t93;
                void * t94 = (void *)((uint8_t *)&gm_l6);
                uint64_t t95 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t96;
                GM_ST(void *, (uint8_t *)&t96, (void *)(((uint8_t *)t94 + (uintptr_t)((uint64_t)0ULL) * 4)));
                GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(t95));
                uint32_t t97 = gm_f_call_c_p9mo7vp_sso7d0d((void *)NULL, cx, NULL, t83, t86, t90, t96);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t97;
                goto gm_fret;
            }
gm_lb14:;
        }
gm_lb13:;
        void * t98 = gm_l5;
        void * t99 = GM_LD(void *, (((uint8_t *)t98) + 8));
        gm_t88rcucg1b7uk t100 = gm_l1;
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l52, (void *)NULL, cx, NULL, t99, t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 16));
        gm_l7 = t101;
        uint32_t t102 = gm_l3;
        gm_l8 = t102;
        void * t103 = gm_l5;
        gm_t88rcucg1b7uk t104 = gm_l1;
        gm_f_kind_of_3jjrs0s((void *)&gm_l53, t103, GM_CONV(gm_csguankko4lmhd, t104));
        {
            {
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)0ULL));
                    if (!t106) {
                        goto gm_lb16;
                    }
                    void * t107 = gm_l0;
                    void * t108 = gm_l0;
                    uint32_t t109 = gm_l8;
                    void * t110 = gm_l0;
                    uint32_t t111 = gm_l2;
                    gm_t9qkh0rsooc8d t112;
                    GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)7ULL));
                    uint32_t t113 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t110, t112, t111, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t114 = gm_f_mix_word_8lslqu1_sso7d0d((void *)NULL, cx, NULL, t108, t109, t113);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t115 = gm_l0;
                    uint32_t t116 = gm_l2;
                    gm_t9qkh0rsooc8d t117;
                    GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)7ULL));
                    uint32_t t118 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t115, t117, t116, ((uint64_t)8ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t119 = gm_f_mix_word_8lslqu1_sso7d0d((void *)NULL, cx, NULL, t107, t114, t118);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t119;
                    goto gm_fret;
                }
gm_lb16:;
                {
                    uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t121 = (uint8_t)(t120 == ((uint8_t)12ULL));
                    if (!t121) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t122 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                    gm_l9 = t122;
                    gm_b16_8 t123 = gm_l9;
                    gm_l10 = t123;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t124 = gm_l11;
                            uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t126 = (t124 < t125);
                            if (!t126) {
                                goto gm_lb18;
                            }
                            {
                                uint64_t t127 = gm_l11;
                                void * t128 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t130 = gm_l11;
                                gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t128) + (uintptr_t)t130 * 4));
                                gm_tlcm4lvu3g1a8 t132;
                                GM_ST(uint32_t, (uint8_t *)&t132 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t132 + 0), t127);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t132 + 8), t131);
                                gm_l54 = t132;
                                {
                                    {
                                        uint64_t t133 = GM_LD(uint64_t, ((uint8_t *)&gm_l54));
                                        gm_l12 = t133;
                                        gm_t88rcucg1b7uk t134 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l54) + 8));
                                        gm_l13 = t134;
                                        void * t135 = gm_l0;
                                        gm_t88rcucg1b7uk t136 = gm_l13;
                                        void * t137 = gm_l0;
                                        uint32_t t138 = gm_l2;
                                        void * t139 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                        uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint64_t t141 = gm_l12;
                                        if ((uintptr_t)t141 >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)t141, t140, gm_src1vqcngjdmom7, 139, 88);
                                        uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)t139) + (uintptr_t)t141 * 8));
                                        uint32_t t143 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t137, t138, t142);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint32_t t144 = gm_l8;
                                        uint32_t t145 = gm_f_mix_at_r3ejh26_sso7d0d((void *)NULL, cx, NULL, t135, t136, t143, t144, ((uint8_t)0));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l8 = t145;
                                        goto gm_lb21;
                                    }
gm_lb22:;
                                    gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 139, 29);
                                }
gm_lb21:;
                            }
gm_lb20:;
                            uint64_t t146 = gm_l11;
                            uint64_t t147 = (uint64_t)((uint64_t)t146 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t147;
                        }
                    }
gm_lb18:;
                    goto gm_lb15;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)11ULL));
                    if (!t149) {
                        goto gm_lb23;
                    }
                    uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                    gm_l14 = t150;
                    gm_t88rcucg1b7uk t151 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l53) + 8) + 8));
                    gm_l15 = t151;
                    void * t152 = gm_l0;
                    gm_t88rcucg1b7uk t153 = gm_l15;
                    uint32_t t154 = gm_l2;
                    void * t155 = gm_l0;
                    uint64_t t156 = gm_l14;
                    if (!((uint64_t)(t156) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 140, 67);
                    int64_t t157 = (int64_t)t156;
                    uint32_t t158 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t155, t157);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t159 = gm_l8;
                    uint32_t t160 = gm_f_mix_elems_s9kfb6t_sso7d0d((void *)NULL, cx, NULL, t152, t153, t154, t158, t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t160;
                    goto gm_fret;
                }
gm_lb23:;
                {
                    uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t162 = (uint8_t)(t161 == ((uint8_t)10ULL));
                    if (!t162) {
                        goto gm_lb24;
                    }
                    gm_t88rcucg1b7uk t163 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l53) + 8) + 4));
                    gm_l16 = t163;
                    void * t164 = gm_l0;
                    uint32_t t165 = gm_l2;
                    void * t166 = gm_l5;
                    uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)t166) + 496));
                    uint32_t t168 = gm_f_get_usize_5hmm8k3_sso7d0d((void *)NULL, cx, NULL, t164, t165, t167);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l17 = t168;
                    void * t169 = gm_l0;
                    gm_t88rcucg1b7uk t170 = gm_l16;
                    void * t171 = gm_l0;
                    gm_t88rcucg1b7uk t172 = gm_l16;
                    void * t173 = gm_l0;
                    uint32_t t174 = gm_l2;
                    uint32_t t175 = gm_f_get_ptr_sr46ag2_sso7d0d((void *)NULL, cx, NULL, t173, t174, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t176 = gm_l17;
                    uint32_t t177 = gm_f_readable_0bgpl0t_sso7d0d((void *)NULL, cx, NULL, t171, t172, t175, t176);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t178 = gm_l17;
                    void * t179 = gm_l0;
                    uint32_t t180 = gm_l8;
                    uint32_t t181 = gm_l17;
                    uint32_t t182 = gm_f_mix_word_8lslqu1_sso7d0d((void *)NULL, cx, NULL, t179, t180, t181);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t183 = gm_f_mix_elems_s9kfb6t_sso7d0d((void *)NULL, cx, NULL, t169, t170, t177, t178, t182);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t183;
                    goto gm_fret;
                }
gm_lb24:;
                {
                    uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t185 = (uint8_t)(t184 == ((uint8_t)13ULL));
                    if (!t185) {
                        goto gm_lb25;
                    }
                    gm_t88rcucg1b7uk t186 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l53) + 8));
                    gm_l18 = t186;
                    void * t187 = gm_l0;
                    uint32_t t188 = gm_l2;
                    void * t189 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t190, gm_src1vqcngjdmom7, 146, 39);
                    uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)t189) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t9qkh0rsooc8d t192;
                    GM_ST(uint8_t, ((uint8_t *)&t192 + 0), ((uint8_t)1ULL));
                    uint32_t t193 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t187, t192, t188, t191);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t193;
                    void * t194 = gm_l0;
                    uint32_t t195 = gm_f_slot_bytes_lhh2p0m_sso7d0d((void *)NULL, cx, NULL, t194, ((uint64_t)8ULL), ((uint64_t)8ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t195;
                    void * t196 = gm_l0;
                    uint32_t t197 = gm_l20;
                    void * t198 = gm_l0;
                    uint32_t t199 = gm_l8;
                    uint32_t t200 = gm_l19;
                    gm_t9qkh0rsooc8d t201;
                    GM_ST(uint8_t, ((uint8_t *)&t201 + 0), ((uint8_t)7ULL));
                    uint32_t t202 = gm_f_mix_word_8lslqu1_sso7d0d((void *)NULL, cx, NULL, t198, t199, t200);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t203 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t196, t201, t197, t202, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t204 = gm_l0;
                    uint32_t t205 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t204);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l21 = t205;
                    void * t206 = gm_l0;
                    uint32_t t207 = gm_l19;
                    uint32_t t208 = gm_l21;
                    gm_b0_1 t209 = gm_f_when_false_b3lgoa0_sso7d0d((void *)NULL, cx, NULL, t206, t207, t208);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t210 = gm_l0;
                    uint32_t t211 = gm_l20;
                    void * t212 = gm_l0;
                    gm_t88rcucg1b7uk t213 = gm_l18;
                    uint32_t t214 = gm_l2;
                    void * t215 = gm_l0;
                    uint32_t t216 = gm_l20;
                    gm_t9qkh0rsooc8d t217;
                    GM_ST(uint8_t, ((uint8_t *)&t217 + 0), ((uint8_t)7ULL));
                    gm_t9qkh0rsooc8d t218;
                    GM_ST(uint8_t, ((uint8_t *)&t218 + 0), ((uint8_t)7ULL));
                    uint32_t t219 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t215, t218, t216, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t220 = gm_f_mix_at_r3ejh26_sso7d0d((void *)NULL, cx, NULL, t212, t213, t214, t219, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t221 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t210, t217, t211, t220, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t222 = gm_l0;
                    uint32_t t223 = gm_l21;
                    gm_b0_1 t224 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t222, t223);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t225 = gm_l0;
                    uint32_t t226 = gm_l21;
                    gm_b0_1 t227 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t225, t226);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t228 = gm_l0;
                    uint32_t t229 = gm_l20;
                    gm_t9qkh0rsooc8d t230;
                    GM_ST(uint8_t, ((uint8_t *)&t230 + 0), ((uint8_t)7ULL));
                    uint32_t t231 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t228, t230, t229, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t231;
                    goto gm_fret;
                }
gm_lb25:;
            }
            {
                {
                    uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t233 = (uint8_t)(t232 == ((uint8_t)14ULL));
                    if (!t233) {
                        goto gm_lb26;
                    }
                    gm_t88rcucg1b7uk t234 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l53) + 8));
                    gm_l22 = t234;
                    gm_t88rcucg1b7uk t235 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l53) + 8) + 4));
                    gm_l23 = t235;
                    void * t236 = gm_l0;
                    gm_t88rcucg1b7uk t237 = gm_l1;
                    uint32_t t238 = gm_l2;
                    uint32_t t239 = gm_f_is_error_85i1tl2_sso7d0d((void *)NULL, cx, NULL, t236, t237, t238);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l24 = t239;
                    void * t240 = gm_l0;
                    uint32_t t241 = gm_f_slot_bytes_lhh2p0m_sso7d0d((void *)NULL, cx, NULL, t240, ((uint64_t)8ULL), ((uint64_t)8ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l25 = t241;
                    void * t242 = gm_l0;
                    uint32_t t243 = gm_l25;
                    void * t244 = gm_l0;
                    uint32_t t245 = gm_l8;
                    uint32_t t246 = gm_l24;
                    gm_t9qkh0rsooc8d t247;
                    GM_ST(uint8_t, ((uint8_t *)&t247 + 0), ((uint8_t)7ULL));
                    uint32_t t248 = gm_f_mix_word_8lslqu1_sso7d0d((void *)NULL, cx, NULL, t244, t245, t246);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t249 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t242, t247, t243, t248, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t250 = gm_l0;
                    uint32_t t251 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t250);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t251;
                    void * t252 = gm_l0;
                    uint32_t t253 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t252);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l27 = t253;
                    void * t254 = gm_l0;
                    uint32_t t255 = gm_l24;
                    uint32_t t256 = gm_l26;
                    gm_b0_1 t257 = gm_f_when_false_b3lgoa0_sso7d0d((void *)NULL, cx, NULL, t254, t255, t256);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t258 = gm_l0;
                    uint32_t t259 = gm_l25;
                    void * t260 = gm_l0;
                    gm_t88rcucg1b7uk t261 = gm_l22;
                    void * t262 = gm_l0;
                    uint32_t t263 = gm_l2;
                    void * t264 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t265, gm_src1vqcngjdmom7, 163, 58);
                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)t264) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t9qkh0rsooc8d t267;
                    GM_ST(uint8_t, ((uint8_t *)&t267 + 0), ((uint8_t)7ULL));
                    uint32_t t268 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t262, t263, t266);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t269 = gm_l0;
                    uint32_t t270 = gm_l25;
                    gm_t9qkh0rsooc8d t271;
                    GM_ST(uint8_t, ((uint8_t *)&t271 + 0), ((uint8_t)7ULL));
                    uint32_t t272 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t269, t271, t270, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t273 = gm_f_mix_at_r3ejh26_sso7d0d((void *)NULL, cx, NULL, t260, t261, t268, t272, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t274 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t258, t267, t259, t273, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t275 = gm_l0;
                    uint32_t t276 = gm_l27;
                    gm_b0_1 t277 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t275, t276);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t278 = gm_l0;
                    uint32_t t279 = gm_l26;
                    gm_b0_1 t280 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t278, t279);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t281 = gm_l0;
                    uint32_t t282 = gm_l25;
                    void * t283 = gm_l0;
                    gm_t88rcucg1b7uk t284 = gm_l23;
                    void * t285 = gm_l0;
                    uint32_t t286 = gm_l2;
                    void * t287 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t288)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t288, gm_src1vqcngjdmom7, 166, 57);
                    uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)t287) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t9qkh0rsooc8d t290;
                    GM_ST(uint8_t, ((uint8_t *)&t290 + 0), ((uint8_t)7ULL));
                    uint32_t t291 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t285, t286, t289);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t292 = gm_l0;
                    uint32_t t293 = gm_l25;
                    gm_t9qkh0rsooc8d t294;
                    GM_ST(uint8_t, ((uint8_t *)&t294 + 0), ((uint8_t)7ULL));
                    uint32_t t295 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t292, t294, t293, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t296 = gm_f_mix_at_r3ejh26_sso7d0d((void *)NULL, cx, NULL, t283, t284, t291, t295, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t297 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t281, t290, t282, t296, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t298 = gm_l0;
                    uint32_t t299 = gm_l27;
                    gm_b0_1 t300 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t298, t299);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t301 = gm_l0;
                    uint32_t t302 = gm_l27;
                    gm_b0_1 t303 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t301, t302);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t304 = gm_l0;
                    uint32_t t305 = gm_l25;
                    gm_t9qkh0rsooc8d t306;
                    GM_ST(uint8_t, ((uint8_t *)&t306 + 0), ((uint8_t)7ULL));
                    uint32_t t307 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t304, t306, t305, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t307;
                    goto gm_fret;
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t308 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                    uint8_t t309 = (uint8_t)(t308 == ((uint8_t)17ULL));
                    if (!t309) {
                        goto gm_lb27;
                    }
                    uint32_t t310 = GM_LD(uint32_t, (((uint8_t *)&gm_l53) + 8));
                    gm_l28 = t310;
                    void * t311 = gm_l5;
                    void * t312 = GM_LD(void *, (((uint8_t *)t311) + 8));
                    void * t313 = GM_LD(void *, (((uint8_t *)t312) + 1200));
                    uint64_t t314 = GM_LD(uint64_t, ((((uint8_t *)t312) + 1200) + 8));
                    uint32_t t315 = gm_l28;
                    if ((uintptr_t)t315 >= (uintptr_t)(t314)) gm_trap_index((uintptr_t)t315, t314, gm_src1vqcngjdmom7, 171, 30);
                    {
                        {
                            uint8_t t316 = GM_LD(uint8_t, (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 0));
                            uint8_t t317 = (uint8_t)(t316 == ((uint8_t)0ULL));
                            if (!t317) {
                                goto gm_lb29;
                            }
                            memmove(((uint8_t *)&F.l29), (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 8), 48);
                            {
                                {
                                    uint8_t t318 = (uint8_t)(((((uint8_t *)&F.l29) + 40))[4] != 0);
                                    if (!t318) {
                                        goto gm_lb31;
                                    }
                                    gm_t88rcucg1b7uk t319 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l29) + 40));
                                    gm_l30 = t319;
                                    void * t320 = gm_l0;
                                    gm_t88rcucg1b7uk t321 = gm_l30;
                                    uint32_t t322 = gm_l2;
                                    uint32_t t323 = gm_l8;
                                    uint32_t t324 = gm_f_mix_at_r3ejh26_sso7d0d((void *)NULL, cx, NULL, t320, t321, t322, t323, ((uint8_t)0));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t324;
                                    goto gm_fret;
                                }
gm_lb31:;
                            }
gm_lb30:;
                            gm_b16_8 t325 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                            gm_b16_8 t326 = GM_LD(gm_b16_8, ((uint8_t *)&t325));
                            gm_l31 = t326;
                            gm_l32 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t327 = gm_l32;
                                    uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint8_t t329 = (t327 < t328);
                                    if (!t329) {
                                        goto gm_lb32;
                                    }
                                    {
                                        {
                                            uint64_t t330 = gm_l32;
                                            void * t331 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                            uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                            uint64_t t333 = gm_l32;
                                            gm_t0mglksrkfa5e t334 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t331) + (uintptr_t)t333 * 40));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l55 + 0), t330);
                                            GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l55 + 8), t334);
                                        }
                                        {
                                            {
                                                uint64_t t335 = GM_LD(uint64_t, ((uint8_t *)&gm_l55));
                                                gm_l33 = t335;
                                                memmove(((uint8_t *)&F.l34), (((uint8_t *)&gm_l55) + 8), 40);
                                                void * t336 = gm_l0;
                                                gm_t88rcucg1b7uk t337 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l34) + 16));
                                                void * t338 = gm_l0;
                                                uint32_t t339 = gm_l2;
                                                void * t340 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                uint64_t t341 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                uint64_t t342 = gm_l33;
                                                if ((uintptr_t)t342 >= (uintptr_t)(t341)) gm_trap_index((uintptr_t)t342, t341, gm_src1vqcngjdmom7, 174, 84);
                                                uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)t340) + (uintptr_t)t342 * 8));
                                                uint32_t t344 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t338, t339, t343);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint32_t t345 = gm_l8;
                                                uint32_t t346 = gm_f_mix_at_r3ejh26_sso7d0d((void *)NULL, cx, NULL, t336, t337, t344, t345, ((uint8_t)0));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l8 = t346;
                                                goto gm_lb35;
                                            }
gm_lb36:;
                                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 174, 17);
                                        }
gm_lb35:;
                                    }
gm_lb34:;
                                    uint64_t t347 = gm_l32;
                                    uint64_t t348 = (uint64_t)((uint64_t)t347 + (uint64_t)((uint64_t)1ULL));
                                    gm_l32 = t348;
                                }
                            }
gm_lb32:;
                            goto gm_lb28;
                        }
gm_lb29:;
                        {
                            uint8_t t349 = GM_LD(uint8_t, (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 0));
                            uint8_t t350 = (uint8_t)(t349 == ((uint8_t)1ULL));
                            if (!t350) {
                                goto gm_lb37;
                            }
                            gm_t88rcucg1b7uk t351 = GM_LD(gm_t88rcucg1b7uk, (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 8));
                            gm_l35 = t351;
                            gm_b16_8 t352 = GM_LD(gm_b16_8, ((((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 8) + 8));
                            gm_l36 = t352;
                            void * t353 = gm_l0;
                            uint32_t t354 = gm_f_slot_bytes_lhh2p0m_sso7d0d((void *)NULL, cx, NULL, t353, ((uint64_t)8ULL), ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l37 = t354;
                            void * t355 = gm_l0;
                            uint32_t t356 = gm_l37;
                            uint32_t t357 = gm_l8;
                            gm_t9qkh0rsooc8d t358;
                            GM_ST(uint8_t, ((uint8_t *)&t358 + 0), ((uint8_t)7ULL));
                            gm_b0_1 t359 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t355, t358, t356, t357, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t360 = gm_l0;
                            gm_t88rcucg1b7uk t361 = gm_l35;
                            uint32_t t362 = gm_l2;
                            void * t363 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t364)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t364, gm_src1vqcngjdmom7, 179, 42);
                            uint64_t t365 = GM_LD(uint64_t, (((uint8_t *)t363) + (uintptr_t)((uint64_t)0ULL) * 8));
                            gm_tj2m9dbh1ekv6 t366 = gm_f_value_at_22le8av_sso7d0d((void *)NULL, cx, NULL, t360, t361, t362, t365);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l38 = t366;
                            void * t367 = gm_l0;
                            uint32_t t368 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t367);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l39 = t368;
                            gm_b16_8 t369 = gm_l36;
                            gm_b16_8 t370 = GM_LD(gm_b16_8, ((uint8_t *)&t369));
                            gm_l40 = t370;
                            gm_l41 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t371 = gm_l41;
                                    uint64_t t372 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                    uint8_t t373 = (t371 < t372);
                                    if (!t373) {
                                        goto gm_lb38;
                                    }
                                    {
                                        {
                                            uint64_t t374 = gm_l41;
                                            void * t375 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                            uint64_t t376 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                            uint64_t t377 = gm_l41;
                                            gm_tn8h8p6g79tcs t378 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t375) + (uintptr_t)t377 * 72));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l56 + 0), t374);
                                            GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l56 + 8), t378);
                                        }
                                        {
                                            {
                                                uint64_t t379 = GM_LD(uint64_t, ((uint8_t *)&gm_l56));
                                                gm_l42 = t379;
                                                {
                                                    memmove(((uint8_t *)&F.l43), (((uint8_t *)&gm_l56) + 8), 72);
                                                }
                                                void * t380 = gm_l0;
                                                uint32_t t381 = gm_f_fresh_0dpu8tg_sso7d0d((void *)NULL, cx, NULL, t380);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l44 = t381;
                                                {
                                                    void * t382 = gm_l0;
                                                    void * t383 = gm_l0;
                                                    gm_t88rcucg1b7uk t384 = gm_l35;
                                                    gm_tj2m9dbh1ekv6 t385 = gm_l38;
                                                    void * t386 = gm_l0;
                                                    gm_t88rcucg1b7uk t387 = gm_l35;
                                                    gm_tj2m9dbh1ekv6 t388 = gm_f_int_const_fd4i42c_sso7d0d((void *)NULL, cx, NULL, t386, t387, &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l43) + 24)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint32_t t389 = gm_f_equal_t2oo5et_sso7d0d((void *)NULL, cx, NULL, t383, t384, t385, t388);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint32_t t390 = gm_l44;
                                                    gm_b0_1 t391 = gm_f_when_false_b3lgoa0_sso7d0d((void *)NULL, cx, NULL, t382, t389, t390);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                void * t392 = gm_l0;
                                                uint32_t t393 = gm_l8;
                                                void * t394 = gm_l0;
                                                uint64_t t395 = gm_l42;
                                                if (!((uint64_t)(t395) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_src1vqcngjdmom7, 184, 46);
                                                int64_t t396 = (int64_t)t395;
                                                uint32_t t397 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t394, t396);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint32_t t398 = gm_f_mix_word_8lslqu1_sso7d0d((void *)NULL, cx, NULL, t392, t393, t397);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l45 = t398;
                                                {
                                                    {
                                                        uint8_t t399 = (uint8_t)(((((uint8_t *)&F.l43) + 16))[4] != 0);
                                                        if (!t399) {
                                                            goto gm_lb44;
                                                        }
                                                        gm_t88rcucg1b7uk t400 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l43) + 16));
                                                        gm_l46 = t400;
                                                        void * t401 = gm_l0;
                                                        gm_t88rcucg1b7uk t402 = gm_l46;
                                                        void * t403 = gm_l0;
                                                        uint32_t t404 = gm_l2;
                                                        void * t405 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                        uint64_t t406 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t406)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t406, gm_src1vqcngjdmom7, 185, 69);
                                                        uint64_t t407 = GM_LD(uint64_t, (((uint8_t *)t405) + (uintptr_t)((uint64_t)1ULL) * 8));
                                                        uint32_t t408 = gm_f_offset_8v9plgf_sso7d0d((void *)NULL, cx, NULL, t403, t404, t407);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint32_t t409 = gm_l45;
                                                        uint32_t t410 = gm_f_mix_at_r3ejh26_sso7d0d((void *)NULL, cx, NULL, t401, t402, t408, t409, ((uint8_t)0));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l45 = t410;
                                                        goto gm_lb43;
                                                    }
gm_lb44:;
                                                }
gm_lb43:;
                                                void * t411 = gm_l0;
                                                uint32_t t412 = gm_l37;
                                                uint32_t t413 = gm_l45;
                                                gm_t9qkh0rsooc8d t414;
                                                GM_ST(uint8_t, ((uint8_t *)&t414 + 0), ((uint8_t)7ULL));
                                                gm_b0_1 t415 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t411, t414, t412, t413, ((uint64_t)0ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t416 = gm_l0;
                                                uint32_t t417 = gm_l39;
                                                gm_b0_1 t418 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t416, t417);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t419 = gm_l0;
                                                uint32_t t420 = gm_l44;
                                                gm_b0_1 t421 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t419, t420);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb41;
                                            }
gm_lb42:;
                                            gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 181, 17);
                                        }
gm_lb41:;
                                    }
gm_lb40:;
                                    uint64_t t422 = gm_l41;
                                    uint64_t t423 = (uint64_t)((uint64_t)t422 + (uint64_t)((uint64_t)1ULL));
                                    gm_l41 = t423;
                                }
                            }
gm_lb38:;
                            void * t424 = gm_l0;
                            uint32_t t425 = gm_l39;
                            gm_b0_1 t426 = gm_f_goto_7ergjtc_sso7d0d((void *)NULL, cx, NULL, t424, t425);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t427 = gm_l0;
                            uint32_t t428 = gm_l39;
                            gm_b0_1 t429 = gm_f_start_0o17kvs_sso7d0d((void *)NULL, cx, NULL, t427, t428);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t430 = gm_l0;
                            uint32_t t431 = gm_l37;
                            gm_t9qkh0rsooc8d t432;
                            GM_ST(uint8_t, ((uint8_t *)&t432 + 0), ((uint8_t)7ULL));
                            uint32_t t433 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t430, t432, t431, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t433;
                            goto gm_fret;
                        }
gm_lb37:;
                        {
                            uint8_t t434 = GM_LD(uint8_t, (((((uint8_t *)t313) + (uintptr_t)t315 * 208) + 24) + 0));
                            uint8_t t435 = (uint8_t)(t434 == ((uint8_t)2ULL));
                            if (!t435) {
                                goto gm_lb45;
                            }
                            goto gm_lb28;
                        }
gm_lb45:;
                        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 171, 24);
                    }
gm_lb28:;
                    goto gm_lb15;
                }
gm_lb27:;
            }
            {
                {
                    goto gm_lb15;
                }
gm_lb46:;
                gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 137, 5);
            }
        }
gm_lb15:;
    }
    {
        uint32_t t436 = gm_l8;
        F.ret = t436;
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
inline __attribute__((aligned(4))) uint32_t gm_f_mix_elems_s9kfb6t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_mix_elems_s9kfb6t F;
    uint32_t gm_l3; /* n */
    uint32_t gm_l4; /* h */
    gm_tnvjvq9sj1ue3 gm_l5; /* <temporary array> */
    GM_STACK_CHECK(&F, 366u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    {
        void * t2 = F.l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        gm_t88rcucg1b7uk t4 = F.l1;
        gm_tlehlk3mrhb8h t5;
        gm_f_kind_of_3jjrs0s((void *)&t5, t3, GM_CONV(gm_csguankko4lmhd, t4));
        gm_tjcj4j2gbh6c8 t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0));
        GM_ST(uint16_t, ((uint8_t *)&t6 + 2), ((uint16_t)8ULL));
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t5) + 0));
        uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
        if (t8) {
            gm_tjcj4j2gbh6c8 t9 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t5) + 8));
            t8 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t9), ((uint8_t *)&t6));
        }
        uint8_t t10 = (uint8_t)(t8);
        gm_tlehlk3mrhb8h t11;
        memset(&t11, 0, sizeof t11);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t11 + 8), t6);
        if (t10) {
            void * t12 = F.l0;
            gm_b16_8 t13;
            GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s7f20jcvi8b21));
            GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(15));
            uint32_t t14 = gm_l4;
            uint32_t t15 = F.l2;
            uint32_t t16 = gm_l3;
            gm_tnvjvq9sj1ue3 t17;
            GM_ST(uint32_t, ((uint8_t *)&t17 + 0), t14);
            GM_ST(uint32_t, ((uint8_t *)&t17 + 4), t15);
            GM_ST(uint32_t, ((uint8_t *)&t17 + 8), t16);
            gm_t9qkh0rsooc8d t18;
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)7ULL));
            gm_l5 = t17;
            void * t19 = (void *)((uint8_t *)&gm_l5);
            uint64_t t20 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t21;
            GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t19 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
            uint32_t t22 = gm_f_call_rt_7ejf901((void *)NULL, cx, NULL, t12, t13, t18, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t22;
            goto gm_fret;
        }
    }
    void * t23 = F.l0;
    uint32_t t24 = gm_f_slot_bytes_lhh2p0m((void *)NULL, cx, NULL, t23, ((uint64_t)8ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t24;
    void * t25 = F.l0;
    uint32_t t26 = F.l6;
    uint32_t t27 = gm_l4;
    gm_t9qkh0rsooc8d t28;
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)7ULL));
    gm_b0_1 t29 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t25, t28, t26, t27, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t30 = F.l0;
    void * t31 = GM_LD(void *, ((uint8_t *)t30));
    gm_t88rcucg1b7uk t32 = F.l1;
    uint64_t t33 = gm_f_size_of_na7dscb((void *)NULL, cx, NULL, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t33;
    void * t34 = F.l0;
    uint32_t t35 = gm_l3;
    gm_closure t36 = ((gm_closure){(void *)gm_f_fn_lga9onm, (void *)&F.h, cx});
    gm_b0_1 t37 = gm_f_count_loop_ine1hnr((void *)NULL, cx, NULL, t34, t35, t36);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t38 = F.l0;
    uint32_t t39 = F.l6;
    gm_t9qkh0rsooc8d t40;
    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)7ULL));
    uint32_t t41 = gm_f_get_mem_0eoode2((void *)NULL, cx, NULL, t38, t40, t39, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t41;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_mix_elems_s9kfb6t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_mix_elems_s9kfb6t F;
    uint32_t gm_l3; /* n */
    uint32_t gm_l4; /* h */
    gm_tnvjvq9sj1ue3 gm_l5; /* <temporary array> */
    GM_STACK_CHECK(&F, 366u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    {
        void * t2 = F.l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        gm_t88rcucg1b7uk t4 = F.l1;
        gm_tlehlk3mrhb8h t5;
        gm_f_kind_of_3jjrs0s((void *)&t5, t3, GM_CONV(gm_csguankko4lmhd, t4));
        gm_tjcj4j2gbh6c8 t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0));
        GM_ST(uint16_t, ((uint8_t *)&t6 + 2), ((uint16_t)8ULL));
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t5) + 0));
        uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
        if (t8) {
            gm_tjcj4j2gbh6c8 t9 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t5) + 8));
            t8 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t9), ((uint8_t *)&t6));
        }
        uint8_t t10 = (uint8_t)(t8);
        gm_tlehlk3mrhb8h t11;
        memset(&t11, 0, sizeof t11);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t11 + 8), t6);
        if (t10) {
            void * t12 = F.l0;
            gm_b16_8 t13;
            GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s7f20jcvi8b21));
            GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(15));
            uint32_t t14 = gm_l4;
            uint32_t t15 = F.l2;
            uint32_t t16 = gm_l3;
            gm_tnvjvq9sj1ue3 t17;
            GM_ST(uint32_t, ((uint8_t *)&t17 + 0), t14);
            GM_ST(uint32_t, ((uint8_t *)&t17 + 4), t15);
            GM_ST(uint32_t, ((uint8_t *)&t17 + 8), t16);
            gm_t9qkh0rsooc8d t18;
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)7ULL));
            gm_l5 = t17;
            void * t19 = (void *)((uint8_t *)&gm_l5);
            uint64_t t20 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t21;
            GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t19 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
            uint32_t t22 = gm_f_call_rt_7ejf901_s8bq5vr((void *)NULL, cx, NULL, t12, t13, t18, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t22;
            goto gm_fret;
        }
    }
    void * t23 = F.l0;
    uint32_t t24 = gm_f_slot_bytes_lhh2p0m_s8bq5vr((void *)NULL, cx, NULL, t23, ((uint64_t)8ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t24;
    void * t25 = F.l0;
    uint32_t t26 = F.l6;
    uint32_t t27 = gm_l4;
    gm_t9qkh0rsooc8d t28;
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)7ULL));
    gm_b0_1 t29 = gm_f_set_mem_ki6qrhr_s8bq5vr((void *)NULL, cx, NULL, t25, t28, t26, t27, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t30 = F.l0;
    void * t31 = GM_LD(void *, ((uint8_t *)t30));
    gm_t88rcucg1b7uk t32 = F.l1;
    uint64_t t33 = gm_f_size_of_na7dscb_s8bq5vr((void *)NULL, cx, NULL, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t33;
    void * t34 = F.l0;
    uint32_t t35 = gm_l3;
    gm_closure t36 = ((gm_closure){(void *)gm_f_fn_lga9onm, (void *)&F.h, cx});
    gm_b0_1 t37 = gm_f_count_loop_ine1hnr_s8bq5vr((void *)NULL, cx, NULL, t34, t35, t36);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t38 = F.l0;
    uint32_t t39 = F.l6;
    gm_t9qkh0rsooc8d t40;
    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)7ULL));
    uint32_t t41 = gm_f_get_mem_0eoode2_s8bq5vr((void *)NULL, cx, NULL, t38, t40, t39, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t41;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_mix_elems_s9kfb6t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, uint32_t a3, uint32_t a4) {
    struct gm_fr_mix_elems_s9kfb6t F;
    uint32_t gm_l3; /* n */
    uint32_t gm_l4; /* h */
    gm_tnvjvq9sj1ue3 gm_l5; /* <temporary array> */
    GM_STACK_CHECK(&F, 366u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    {
        void * t2 = F.l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        gm_t88rcucg1b7uk t4 = F.l1;
        gm_tlehlk3mrhb8h t5;
        gm_f_kind_of_3jjrs0s((void *)&t5, t3, GM_CONV(gm_csguankko4lmhd, t4));
        gm_tjcj4j2gbh6c8 t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0));
        GM_ST(uint16_t, ((uint8_t *)&t6 + 2), ((uint16_t)8ULL));
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t5) + 0));
        uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
        if (t8) {
            gm_tjcj4j2gbh6c8 t9 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t5) + 8));
            t8 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t9), ((uint8_t *)&t6));
        }
        uint8_t t10 = (uint8_t)(t8);
        gm_tlehlk3mrhb8h t11;
        memset(&t11, 0, sizeof t11);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t11 + 8), t6);
        if (t10) {
            void * t12 = F.l0;
            gm_b16_8 t13;
            GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s7f20jcvi8b21));
            GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(15));
            uint32_t t14 = gm_l4;
            uint32_t t15 = F.l2;
            uint32_t t16 = gm_l3;
            gm_tnvjvq9sj1ue3 t17;
            GM_ST(uint32_t, ((uint8_t *)&t17 + 0), t14);
            GM_ST(uint32_t, ((uint8_t *)&t17 + 4), t15);
            GM_ST(uint32_t, ((uint8_t *)&t17 + 8), t16);
            gm_t9qkh0rsooc8d t18;
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)7ULL));
            gm_l5 = t17;
            void * t19 = (void *)((uint8_t *)&gm_l5);
            uint64_t t20 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t21;
            GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t19 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
            uint32_t t22 = gm_f_call_rt_7ejf901_sso7d0d((void *)NULL, cx, NULL, t12, t13, t18, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t22;
            goto gm_fret;
        }
    }
    void * t23 = F.l0;
    uint32_t t24 = gm_f_slot_bytes_lhh2p0m_sso7d0d((void *)NULL, cx, NULL, t23, ((uint64_t)8ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t24;
    void * t25 = F.l0;
    uint32_t t26 = F.l6;
    uint32_t t27 = gm_l4;
    gm_t9qkh0rsooc8d t28;
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)7ULL));
    gm_b0_1 t29 = gm_f_set_mem_ki6qrhr_sso7d0d((void *)NULL, cx, NULL, t25, t28, t26, t27, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t30 = F.l0;
    void * t31 = GM_LD(void *, ((uint8_t *)t30));
    gm_t88rcucg1b7uk t32 = F.l1;
    uint64_t t33 = gm_f_size_of_na7dscb_sso7d0d((void *)NULL, cx, NULL, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t33;
    void * t34 = F.l0;
    uint32_t t35 = gm_l3;
    gm_closure t36 = ((gm_closure){(void *)gm_f_fn_lga9onm, (void *)&F.h, cx});
    gm_b0_1 t37 = gm_f_count_loop_ine1hnr_sso7d0d((void *)NULL, cx, NULL, t34, t35, t36);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t38 = F.l0;
    uint32_t t39 = F.l6;
    gm_t9qkh0rsooc8d t40;
    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)7ULL));
    uint32_t t41 = gm_f_get_mem_0eoode2_sso7d0d((void *)NULL, cx, NULL, t38, t40, t39, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t41;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_mix_word_8lslqu1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_mix_word_8lslqu1 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* h */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* k */
    uint32_t gm_l4; /* y */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    int64_t t3;
    uint64_t t4 = ((uint64_t)11400714819323198485ULL);
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t4), sizeof t3 < 8 ? sizeof t3 : 8);
    uint32_t t5 = gm_f_int_8pufbas((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t5;
    void * t6 = gm_l0;
    uint32_t t7 = gm_l1;
    uint32_t t8 = gm_l2;
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)14ULL));
    uint32_t t10 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t6, t9, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t10;
    void * t11 = gm_l0;
    void * t12 = gm_l0;
    uint32_t t13 = gm_l4;
    uint32_t t14 = gm_l3;
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)14ULL));
    gm_t9qkh0rsooc8d t16;
    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)11ULL));
    uint32_t t17 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t12, t16, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = gm_l0;
    uint32_t t19 = gm_l4;
    uint32_t t20 = gm_l3;
    gm_t9qkh0rsooc8d t21;
    GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)21ULL));
    uint32_t t22 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t18, t21, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t23 = gm_f_op2_b8ruras((void *)NULL, cx, NULL, t11, t15, t17, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) uint32_t gm_f_mix_word_8lslqu1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_mix_word_8lslqu1 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* h */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* k */
    uint32_t gm_l4; /* y */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    int64_t t3;
    uint64_t t4 = ((uint64_t)11400714819323198485ULL);
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t4), sizeof t3 < 8 ? sizeof t3 : 8);
    uint32_t t5 = gm_f_int_8pufbas_s8bq5vr((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t5;
    void * t6 = gm_l0;
    uint32_t t7 = gm_l1;
    uint32_t t8 = gm_l2;
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)14ULL));
    uint32_t t10 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t6, t9, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t10;
    void * t11 = gm_l0;
    void * t12 = gm_l0;
    uint32_t t13 = gm_l4;
    uint32_t t14 = gm_l3;
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)14ULL));
    gm_t9qkh0rsooc8d t16;
    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)11ULL));
    uint32_t t17 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t12, t16, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = gm_l0;
    uint32_t t19 = gm_l4;
    uint32_t t20 = gm_l3;
    gm_t9qkh0rsooc8d t21;
    GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)21ULL));
    uint32_t t22 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t18, t21, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t23 = gm_f_op2_b8ruras_s8bq5vr((void *)NULL, cx, NULL, t11, t15, t17, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) uint32_t gm_f_mix_word_8lslqu1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_mix_word_8lslqu1 F;
    void * gm_l0; /* b */
    uint32_t gm_l1; /* h */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* k */
    uint32_t gm_l4; /* y */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    int64_t t3;
    uint64_t t4 = ((uint64_t)11400714819323198485ULL);
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t4), sizeof t3 < 8 ? sizeof t3 : 8);
    uint32_t t5 = gm_f_int_8pufbas_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t5;
    void * t6 = gm_l0;
    uint32_t t7 = gm_l1;
    uint32_t t8 = gm_l2;
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)14ULL));
    uint32_t t10 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t6, t9, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t10;
    void * t11 = gm_l0;
    void * t12 = gm_l0;
    uint32_t t13 = gm_l4;
    uint32_t t14 = gm_l3;
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)14ULL));
    gm_t9qkh0rsooc8d t16;
    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)11ULL));
    uint32_t t17 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t12, t16, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = gm_l0;
    uint32_t t19 = gm_l4;
    uint32_t t20 = gm_l3;
    gm_t9qkh0rsooc8d t21;
    GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)21ULL));
    uint32_t t22 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t18, t21, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t23 = gm_f_op2_b8ruras_sso7d0d((void *)NULL, cx, NULL, t11, t15, t17, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_part_j8b0ok8(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_part_j8b0ok8 F;
    gm_t88rcucg1b7uk gm_l0; /* pt */
    uint32_t gm_l1; /* p */
    uint32_t gm_l2; /* q */
    uint32_t gm_l3; /* next */
    gm_tj2m9dbh1ekv6 gm_l4; /* pv */
    gm_tj2m9dbh1ekv6 gm_l5; /* qv */
    GM_STACK_CHECK(&F, 207u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    uint32_t t3 = gm_f_fresh_0dpu8tg((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t5 = gm_l0;
    uint32_t t6 = gm_l1;
    gm_tj2m9dbh1ekv6 t7 = gm_f_value_at_22le8av((void *)NULL, cx, NULL, t4, t5, t6, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t7;
    void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t9 = gm_l0;
    uint32_t t10 = gm_l2;
    gm_tj2m9dbh1ekv6 t11 = gm_f_value_at_22le8av((void *)NULL, cx, NULL, t8, t9, t10, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t11;
    void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t14 = gm_l0;
    gm_tj2m9dbh1ekv6 t15 = gm_l4;
    gm_tj2m9dbh1ekv6 t16 = gm_l5;
    uint32_t t17 = gm_f_equal_t2oo5et((void *)NULL, cx, NULL, t13, t14, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t18 = gm_l3;
    gm_b0_1 t19 = gm_f_when_true_i5i48vj((void *)NULL, cx, NULL, t12, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t20 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l5));
    void * t22 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t23 = gm_l0;
    gm_tj2m9dbh1ekv6 t24 = gm_l4;
    gm_tj2m9dbh1ekv6 t25 = gm_l5;
    gm_t9qkh0rsooc8d t26;
    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)7ULL));
    gm_ts6oqppjh0ba3 t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)10ULL));
    uint32_t t28 = gm_f_ordered_a3lh63c((void *)NULL, cx, NULL, t22, t23, t27, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t29 = gm_f_set_mem_ki6qrhr((void *)NULL, cx, NULL, t20, t26, t21, t28, ((uint64_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t30 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l6));
    gm_b0_1 t32 = gm_f_goto_7ergjtc((void *)NULL, cx, NULL, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t33 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_less_at_l7si69t *)((&F.h)->up))->l0));
    uint32_t t34 = gm_l3;
    gm_b0_1 t35 = gm_f_start_0o17kvs((void *)NULL, cx, NULL, t33, t34);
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
inline __attribute__((aligned(4))) uint32_t gm_f_type_fn_telp1ug(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_type_fn_telp1ug F;
    void * gm_l0; /* g */
    uint8_t gm_l1; /* kind */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* s */
    uint8_t gm_l4; /* k */
    uint8_t gm_l5; /* k */
    gm_b16_8 gm_l6; /* what */
    uint32_t gm_l7; /* s */
    GM_STACK_CHECK(&F, 477u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l8;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)(((uint8_t *)t8) + 1496);
            uint8_t t10 = gm_l1;
            uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_ttovhfee8mf28 t12;
            GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t12 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), t10);
            GM_ST(uint32_t, ((uint8_t *)&t12 + 4), t11);
            gm_t9805qtonbsag t13 = gm_f_get_b80lfmq(t9, t12);
            gm_l8 = t13;
            uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
            if (!t14) {
                goto gm_lb2;
            }
            uint32_t t15 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
            gm_l3 = t15;
            uint32_t t16 = gm_l3;
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t17 = gm_l1;
            gm_l4 = t17;
            uint8_t t18 = gm_l4;
            uint8_t t19 = ((t18 == ((uint8_t)0ULL)));
            if (!t19) {
                goto gm_lb4;
            }
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sqiv5mfo3419m));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(5));
            gm_l6 = t20;
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t21 = gm_l1;
            gm_l5 = t21;
            uint8_t t22 = gm_l5;
            uint8_t t23 = ((t22 == ((uint8_t)1ULL)));
            if (!t23) {
                goto gm_lb5;
            }
            gm_b16_8 t24;
            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sgsb1qicsvim1));
            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(4));
            gm_l6 = t24;
            goto gm_lb3;
        }
gm_lb5:;
        {
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_s9iu5gsqog7uc));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(4));
            gm_l6 = t25;
            goto gm_lb3;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 11, 13);
    }
gm_lb3:;
    {
        void * t26 = gm_l0;
        void * t27 = (void *)(((uint8_t *)t26) + 16);
        gm_b16_8 t28 = gm_l6;
        void * t29 = gm_l0;
        void * t30 = GM_LD(void *, (((uint8_t *)t29) + 8));
        void * t31 = (void *)(((uint8_t *)t30) + 8);
        gm_t88rcucg1b7uk t32 = gm_l2;
        gm_b16_8 t33 = gm_f_show_kmjeh8s((void *)NULL, cx, NULL, t31, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t34;
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 16), t33);
        gm_b16_8 t35 = gm_f_format_2lgoflc((void *)NULL, cx, NULL, &t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3ie6k8k763_4));
        gm_tmn7n0n9raou5 t38;
        GM_ST(uint8_t, (uint8_t *)&t38 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t38 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)0ULL));
        gm_t72botj6mlufl t39;
        GM_ST(uint16_t, (uint8_t *)&t39 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&t39 + 28, 0);
        GM_ST(uint8_t, (uint8_t *)&t39 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t39 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t39 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t36);
        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t39 + 16), t38);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 24), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t39 + 25), ((uint8_t)0));
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 32), t37);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 48), ((uint8_t)0));
        uint32_t t40 = gm_f_add_sym_fieqf8c((void *)NULL, cx, NULL, t27, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t40;
    }
    void * t41 = gm_l0;
    void * t42 = (void *)(((uint8_t *)t41) + 1496);
    uint8_t t43 = gm_l1;
    uint32_t t44 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
    gm_ttovhfee8mf28 t45;
    GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t45 + 0), t43);
    GM_ST(uint32_t, ((uint8_t *)&t45 + 4), t44);
    uint32_t t46 = gm_l7;
    gm_b0_1 t47 = gm_f_put_ebdk3sp((void *)NULL, cx, NULL, t42, t45, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t48 = gm_l0;
        void * t49 = (void *)(((uint8_t *)t48) + 1064);
        uint8_t t50 = gm_l1;
        gm_t88rcucg1b7uk t51 = gm_l2;
        uint32_t t52 = gm_l7;
        gm_tv4c1lhro13ed t53;
        GM_ST(uint8_t, (uint8_t *)&t53 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), t50);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t53 + 4), t51);
        GM_ST(uint32_t, ((uint8_t *)&t53 + 8), t52);
        gm_t59653503skif t54;
        GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t54 + 20, 0);
        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)2ULL));
        GM_ST(gm_tv4c1lhro13ed, ((uint8_t *)&t54 + 8), t53);
        gm_b0_1 t55 = gm_f_push_e52p2vo((void *)NULL, cx, NULL, t49, &t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t56 = gm_l7;
    F.ret = t56;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_type_fn_telp1ug_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_type_fn_telp1ug F;
    void * gm_l0; /* g */
    uint8_t gm_l1; /* kind */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* s */
    uint8_t gm_l4; /* k */
    uint8_t gm_l5; /* k */
    gm_b16_8 gm_l6; /* what */
    uint32_t gm_l7; /* s */
    GM_STACK_CHECK(&F, 477u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l8;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)(((uint8_t *)t8) + 1496);
            uint8_t t10 = gm_l1;
            uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_ttovhfee8mf28 t12;
            GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t12 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), t10);
            GM_ST(uint32_t, ((uint8_t *)&t12 + 4), t11);
            gm_t9805qtonbsag t13 = gm_f_get_b80lfmq(t9, t12);
            gm_l8 = t13;
            uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
            if (!t14) {
                goto gm_lb2;
            }
            uint32_t t15 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
            gm_l3 = t15;
            uint32_t t16 = gm_l3;
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t17 = gm_l1;
            gm_l4 = t17;
            uint8_t t18 = gm_l4;
            uint8_t t19 = ((t18 == ((uint8_t)0ULL)));
            if (!t19) {
                goto gm_lb4;
            }
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sqiv5mfo3419m));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(5));
            gm_l6 = t20;
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t21 = gm_l1;
            gm_l5 = t21;
            uint8_t t22 = gm_l5;
            uint8_t t23 = ((t22 == ((uint8_t)1ULL)));
            if (!t23) {
                goto gm_lb5;
            }
            gm_b16_8 t24;
            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sgsb1qicsvim1));
            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(4));
            gm_l6 = t24;
            goto gm_lb3;
        }
gm_lb5:;
        {
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_s9iu5gsqog7uc));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(4));
            gm_l6 = t25;
            goto gm_lb3;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 11, 13);
    }
gm_lb3:;
    {
        void * t26 = gm_l0;
        void * t27 = (void *)(((uint8_t *)t26) + 16);
        gm_b16_8 t28 = gm_l6;
        void * t29 = gm_l0;
        void * t30 = GM_LD(void *, (((uint8_t *)t29) + 8));
        void * t31 = (void *)(((uint8_t *)t30) + 8);
        gm_t88rcucg1b7uk t32 = gm_l2;
        gm_b16_8 t33 = gm_f_show_kmjeh8s_s8bq5vr((void *)NULL, cx, NULL, t31, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t34;
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 16), t33);
        gm_b16_8 t35 = gm_f_format_2lgoflc_s8bq5vr((void *)NULL, cx, NULL, &t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3ie6k8k763_4));
        gm_tmn7n0n9raou5 t38;
        GM_ST(uint8_t, (uint8_t *)&t38 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t38 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)0ULL));
        gm_t72botj6mlufl t39;
        GM_ST(uint16_t, (uint8_t *)&t39 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&t39 + 28, 0);
        GM_ST(uint8_t, (uint8_t *)&t39 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t39 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t39 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t36);
        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t39 + 16), t38);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 24), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t39 + 25), ((uint8_t)0));
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 32), t37);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 48), ((uint8_t)0));
        uint32_t t40 = gm_f_add_sym_fieqf8c_s8bq5vr((void *)NULL, cx, NULL, t27, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t40;
    }
    void * t41 = gm_l0;
    void * t42 = (void *)(((uint8_t *)t41) + 1496);
    uint8_t t43 = gm_l1;
    uint32_t t44 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
    gm_ttovhfee8mf28 t45;
    GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t45 + 0), t43);
    GM_ST(uint32_t, ((uint8_t *)&t45 + 4), t44);
    uint32_t t46 = gm_l7;
    gm_b0_1 t47 = gm_f_put_ebdk3sp_s8bq5vr((void *)NULL, cx, NULL, t42, t45, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t48 = gm_l0;
        void * t49 = (void *)(((uint8_t *)t48) + 1064);
        uint8_t t50 = gm_l1;
        gm_t88rcucg1b7uk t51 = gm_l2;
        uint32_t t52 = gm_l7;
        gm_tv4c1lhro13ed t53;
        GM_ST(uint8_t, (uint8_t *)&t53 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), t50);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t53 + 4), t51);
        GM_ST(uint32_t, ((uint8_t *)&t53 + 8), t52);
        gm_t59653503skif t54;
        GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t54 + 20, 0);
        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)2ULL));
        GM_ST(gm_tv4c1lhro13ed, ((uint8_t *)&t54 + 8), t53);
        gm_b0_1 t55 = gm_f_push_e52p2vo_s8bq5vr((void *)NULL, cx, NULL, t49, &t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t56 = gm_l7;
    F.ret = t56;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_type_fn_telp1ug_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_type_fn_telp1ug F;
    void * gm_l0; /* g */
    uint8_t gm_l1; /* kind */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* s */
    uint8_t gm_l4; /* k */
    uint8_t gm_l5; /* k */
    gm_b16_8 gm_l6; /* what */
    uint32_t gm_l7; /* s */
    GM_STACK_CHECK(&F, 477u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l8;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)(((uint8_t *)t8) + 1496);
            uint8_t t10 = gm_l1;
            uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_ttovhfee8mf28 t12;
            GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t12 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), t10);
            GM_ST(uint32_t, ((uint8_t *)&t12 + 4), t11);
            gm_t9805qtonbsag t13 = gm_f_get_b80lfmq(t9, t12);
            gm_l8 = t13;
            uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
            if (!t14) {
                goto gm_lb2;
            }
            uint32_t t15 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
            gm_l3 = t15;
            uint32_t t16 = gm_l3;
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t17 = gm_l1;
            gm_l4 = t17;
            uint8_t t18 = gm_l4;
            uint8_t t19 = ((t18 == ((uint8_t)0ULL)));
            if (!t19) {
                goto gm_lb4;
            }
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sqiv5mfo3419m));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(5));
            gm_l6 = t20;
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t21 = gm_l1;
            gm_l5 = t21;
            uint8_t t22 = gm_l5;
            uint8_t t23 = ((t22 == ((uint8_t)1ULL)));
            if (!t23) {
                goto gm_lb5;
            }
            gm_b16_8 t24;
            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sgsb1qicsvim1));
            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(4));
            gm_l6 = t24;
            goto gm_lb3;
        }
gm_lb5:;
        {
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_s9iu5gsqog7uc));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(4));
            gm_l6 = t25;
            goto gm_lb3;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_src1vqcngjdmom7, 11, 13);
    }
gm_lb3:;
    {
        void * t26 = gm_l0;
        void * t27 = (void *)(((uint8_t *)t26) + 16);
        gm_b16_8 t28 = gm_l6;
        void * t29 = gm_l0;
        void * t30 = GM_LD(void *, (((uint8_t *)t29) + 8));
        void * t31 = (void *)(((uint8_t *)t30) + 8);
        gm_t88rcucg1b7uk t32 = gm_l2;
        gm_b16_8 t33 = gm_f_show_kmjeh8s_sso7d0d((void *)NULL, cx, NULL, t31, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t34;
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 16), t33);
        gm_b16_8 t35 = gm_f_format_2lgoflc_sso7d0d((void *)NULL, cx, NULL, &t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3ie6k8k763_4));
        gm_tmn7n0n9raou5 t38;
        GM_ST(uint8_t, (uint8_t *)&t38 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t38 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)0ULL));
        gm_t72botj6mlufl t39;
        GM_ST(uint16_t, (uint8_t *)&t39 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&t39 + 28, 0);
        GM_ST(uint8_t, (uint8_t *)&t39 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t39 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t39 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t36);
        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t39 + 16), t38);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 24), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t39 + 25), ((uint8_t)0));
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 32), t37);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 48), ((uint8_t)0));
        uint32_t t40 = gm_f_add_sym_fieqf8c_sso7d0d((void *)NULL, cx, NULL, t27, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t40;
    }
    void * t41 = gm_l0;
    void * t42 = (void *)(((uint8_t *)t41) + 1496);
    uint8_t t43 = gm_l1;
    uint32_t t44 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
    gm_ttovhfee8mf28 t45;
    GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t45 + 0), t43);
    GM_ST(uint32_t, ((uint8_t *)&t45 + 4), t44);
    uint32_t t46 = gm_l7;
    gm_b0_1 t47 = gm_f_put_ebdk3sp_sso7d0d((void *)NULL, cx, NULL, t42, t45, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t48 = gm_l0;
        void * t49 = (void *)(((uint8_t *)t48) + 1064);
        uint8_t t50 = gm_l1;
        gm_t88rcucg1b7uk t51 = gm_l2;
        uint32_t t52 = gm_l7;
        gm_tv4c1lhro13ed t53;
        GM_ST(uint8_t, (uint8_t *)&t53 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), t50);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t53 + 4), t51);
        GM_ST(uint32_t, ((uint8_t *)&t53 + 8), t52);
        gm_t59653503skif t54;
        GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t54 + 20, 0);
        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)2ULL));
        GM_ST(gm_tv4c1lhro13ed, ((uint8_t *)&t54 + 8), t53);
        gm_b0_1 t55 = gm_f_push_e52p2vo_sso7d0d((void *)NULL, cx, NULL, t49, &t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t56 = gm_l7;
    F.ret = t56;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
