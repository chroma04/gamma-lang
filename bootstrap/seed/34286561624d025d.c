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
typedef struct { const void *f0; uint8_t f1[8]; } gm_ccmgjp6th6r_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_csu9mkbsfpo_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f1; } gm_ttsm01t0d8srg;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint8_t f3; uint8_t p4[3]; uint32_t f4; } gm_t84tkl8vf34ko;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttsm01t0d8srg) == 1 && _Alignof(gm_ttsm01t0d8srg) == 1 && offsetof(gm_ttsm01t0d8srg, f1) == 0, "layout of `?()`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t84tkl8vf34ko) == 56 && _Alignof(gm_t84tkl8vf34ko) == 8 && offsetof(gm_t84tkl8vf34ko, f0) == 0 && offsetof(gm_t84tkl8vf34ko, f1) == 16 && offsetof(gm_t84tkl8vf34ko, f2) == 32 && offsetof(gm_t84tkl8vf34ko, f3) == 48 && offsetof(gm_t84tkl8vf34ko, f4) == 52, "layout of `Decl`");
typedef struct { uint64_t f0; gm_t84tkl8vf34ko f1; } gm_t9re6l0g6jicn;
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
typedef struct { uint64_t f0; gm_trqfvmjtt4sij f1; } gm_tmupb6k0asuti;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
_Static_assert(sizeof(gm_t9re6l0g6jicn) == 64 && _Alignof(gm_t9re6l0g6jicn) == 8 && offsetof(gm_t9re6l0g6jicn, f0) == 0 && offsetof(gm_t9re6l0g6jicn, f1) == 8, "layout of `(usize, Decl)`");
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
_Static_assert(sizeof(gm_tmupb6k0asuti) == 48 && _Alignof(gm_tmupb6k0asuti) == 8 && offsetof(gm_tmupb6k0asuti, f0) == 0 && offsetof(gm_tmupb6k0asuti, f1) == 8, "layout of `(usize, List((name: string, def: string)))`");
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
struct gm_fr_brace_balance_aofv41t {
    gm_frame h;
    int32_t ret;
};
struct gm_fr_c_fn_name_77uspqp {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_code_bytes_u2ir6qv {
    gm_frame h;
    uint64_t l1; /* n */
    uint64_t ret;
    gm_b0_1 w0;
};
struct gm_fr_contains_gkki4kq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_ctrl_offset_tk909k8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_decl_before_fp800ft {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_decl_items_l330ksi {
    gm_frame h;
    gm_b16_8 l0; /* text */
    gm_trqfvmjtt4sij l1; /* items */
    uint64_t l2; /* start */
    int32_t l3; /* depth */
    uint64_t l4; /* i */
    gm_b16_8 ret;
    gm_b0_1 w0;
};
struct gm_fr_declared_name_hovvm2b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_decls_of_srep9du {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_lehld1n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_nvuvq05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_vtu6170 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_1di25gg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_465e48m {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_73v4ttb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_7hq6cu2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jckt05t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n7sb6c8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_tatvtbf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_tklonjv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vt6lar6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_elph4do {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_kf95d7o {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_nepqg3d {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* default */
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_k51ik07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_vogsd72 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_external_f65nm8q {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_find_hashed_6bb8uhk {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_itbqi6o {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_teeh1mt {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_heobcrg {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_ovslcai {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_sktqt7b {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_4i8p31t {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_4nfao5j {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_700i3dl {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_b1hf3tu {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_2 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_3 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_for_body_377ce2f {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_4t65pq2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_6ngvuvq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_bqaplsh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_mjh4l2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_piee3rm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_vlsplip {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_69nn7l3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8l8mb6d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8n626pi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8vk4qi0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c2lphrf {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_dg0m8l8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_dsta2ql {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_q8i7gsb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rse2efa {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_stmnn5h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_uaq30dv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_free_table_r4iacrc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_function_o2lv8g6 {
    gm_frame h;
    gm_ttu09lij36f8c ret;
};
struct gm_fr_get_ece4opn {
    gm_frame h;
    gm_ttsm01t0d8srg ret;
};
struct gm_fr_get_espvf96 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_get_ptr_53uc4fm {
    gm_frame h;
    void * ret;
};
struct gm_fr_gm_names_6ner0lu {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_ti1pf1a08scv7 l2; /* seen */
    gm_b16_8 ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_0h22sl8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_aqcfk8r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_ci6cs98 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_has_word_l11ltcj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_hash_map_dklib0j {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_lljdp3h {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_m04clhi {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_ident_char_pmpasvq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_ident_set_9ajalpn {
    gm_frame h;
    gm_ti1pf1a08scv7 l1; /* set */
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_inline_definition_6aokb9d {
    gm_frame h;
    gm_ttu09lij36f8c ret;
};
struct gm_fr_is_alnum_n81ervr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_alpha_12215ga {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_digit_2hoggnj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_ident_cont_317fpdb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_inline_aqdknmj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_lower_4ebokoh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_upper_iekrftp {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_items_of_q103oiv {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* items */
    gm_th2lqbo77pvsc ret;
    gm_b0_1 w5;
};
struct gm_fr_key_eq_7nhp7gb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_line_reset_73tgnor {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_list_016fo30 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_1g734tk {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_b7l80f8 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_c8kt75n {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_lj5vg1g {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s83jn2q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_optimized_unit_count_5mur81l {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_pop_vr08sii {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_proto_inline_pair_2n1pla4 {
    gm_frame h;
    gm_t6j6smj7qoctu ret;
};
struct gm_fr_push_0ek3ea4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_97b8r3k {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_rda4o9n {
    gm_frame h;
    gm_t84tkl8vf34ko l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_rlpbnuq {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vd1290p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vnejmrp {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_put_7o5vpta {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* v */
    gm_b0_1 ret;
};
struct gm_fr_put_drsjd1t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_qoojoqv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_46rs2i6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_7c10m5i {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_e4d8f0p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_qpqf461 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_vefhvf2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_set_depths_1781b1p {
    gm_frame h;
    gm_t84tkl8vf34ko l5; /* d */
    gm_trqfvmjtt4sij l10; /* l */
    gm_b0_1 ret;
};
struct gm_fr_skip_directives_n5af81d {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_skip_literal_17lq2p8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_sort_by_08k4kf2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sort_by_4j6ktaf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sort_name_ro82p6b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_sort_skeree7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_split_by_file_hgjqgsp {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* decls */
    gm_ti1pf1a08scv7 l2; /* inline_names */
    gm_trqfvmjtt4sij l3; /* bodies */
    gm_trqfvmjtt4sij l7; /* fns */
    gm_trqfvmjtt4sij l15; /* externs */
    gm_trqfvmjtt4sij l19; /* groups */
    gm_ti1pf1a08scv7 l23; /* by_name */
    gm_trqfvmjtt4sij l24; /* nameless */
    gm_t84tkl8vf34ko l28; /* d */
    gm_trqfvmjtt4sij l30; /* l */
    gm_trqfvmjtt4sij l31; /* units */
    gm_trqfvmjtt4sij l35; /* g */
    gm_trqfvmjtt4sij l36; /* text */
    gm_trqfvmjtt4sij l43; /* fns */
    gm_trqfvmjtt4sij l44; /* ext */
    gm_trqfvmjtt4sij l45; /* all */
    gm_trqfvmjtt4sij l46; /* body */
    gm_ttu09lij36f8c ret;
    gm_b0_1 w3;
    gm_b0_1 w5;
};
struct gm_fr_split_jendjdm {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_split_shared_a91530r {
    gm_frame h;
    gm_ti1pf1a08scv7 l3; /* inline_names */
    gm_trqfvmjtt4sij l4; /* inline_defs */
    gm_trqfvmjtt4sij l9; /* decls */
    gm_trqfvmjtt4sij l10; /* defs */
    gm_trqfvmjtt4sij l11; /* externs */
    gm_trqfvmjtt4sij l14; /* items */
    gm_trqfvmjtt4sij l25; /* units */
    gm_trqfvmjtt4sij l26; /* first */
    gm_trqfvmjtt4sij l31; /* out */
    gm_trqfvmjtt4sij l34; /* u */
    gm_ttu09lij36f8c ret;
    gm_b0_1 w1;
    gm_b0_1 w2;
};
struct gm_fr_split_static_data_pn7mpmr {
    gm_frame h;
    gm_ttu09lij36f8c ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_table_bytes_tjlmgh5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_trim_fdrfe6i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unit_count_dk0d2e4 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_unit_text_mmejmp8 {
    gm_frame h;
    gm_b16_8 l0; /* decls */
    gm_trqfvmjtt4sij l5; /* taken */
    gm_ti1pf1a08scv7 l8; /* defined */
    gm_trqfvmjtt4sij l9; /* work */
    gm_trqfvmjtt4sij l11; /* l */
    gm_trqfvmjtt4sij l26; /* chosen */
    gm_trqfvmjtt4sij l31; /* text */
    gm_ti1pf1a08scv7 l32; /* seen */
    gm_trqfvmjtt4sij l36; /* used */
    gm_ti1pf1a08scv7 l37; /* idents */
    gm_b16_8 ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_write_cdouvhd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_qm3m7a0 {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) int32_t gm_f_brace_balance_aofv41t(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_c_fn_name_77uspqp(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_c_fn_name_77uspqp_c(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint64_t gm_f_code_bytes_u2ir6qv(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ctrl_offset_tk909k8(uint64_t a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) uint8_t gm_f_decl_before_fp800ft(void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_decl_items_l330ksi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_decl_items_l330ksi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_declared_name_hovvm2b(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_decls_of_srep9du(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_decls_of_srep9du_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
inline __attribute__((aligned(4))) void gm_f_deinit_lehld1n(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_nvuvq05(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_vtu6170(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1di25gg(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_465e48m(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7hq6cu2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jckt05t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n7sb6c8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tatvtbf(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tklonjv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vt6lar6(void);
__attribute__((aligned(4))) uint8_t gm_f_ends_with_biriu5l(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_elph4do(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b0_1 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_elph4do_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b0_1 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_kf95d7o(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_kf95d7o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_nepqg3d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_nepqg3d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_k51ik07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_k51ik07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_external_f65nm8q(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_external_f65nm8q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_6bb8uhk(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_itbqi6o(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_teeh1mt(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_heobcrg(void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ovslcai(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_sktqt7b(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_4i8p31t(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_4nfao5j(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_700i3dl(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_2(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_3(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_377ce2f(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_377ce2f_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_4t65pq2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_4t65pq2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_6ngvuvq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_6ngvuvq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_bqaplsh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_bqaplsh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_mjh4l2m(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_piee3rm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_piee3rm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vlsplip(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_69nn7l3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_69nn7l3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8l8mb6d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8l8mb6d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8vk4qi0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8vk4qi0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c2lphrf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c2lphrf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dg0m8l8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dg0m8l8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq39vq2(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq39vq2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q8i7gsb(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q8i7gsb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rse2efa(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rse2efa_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_stmnn5h(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_stmnn5h_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uaq30dv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uaq30dv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_free_table_r4iacrc(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) void gm_f_function_o2lv8g6(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_function_o2lv8g6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_ttsm01t0d8srg gm_f_get_ece4opn(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_get_ohh8mo3(void *gm_out, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_get_ptr_53uc4fm(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_gm_names_6ner0lu(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_gm_names_6ner0lu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_0h22sl8(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_0h22sl8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_aqcfk8r(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_aqcfk8r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ci6cs98(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ci6cs98_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_guard_o7k9a0e(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_guard_o7k9a0e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_has_word_l11ltcj(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint64_t gm_f_hash64_apkb7bo(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_hash_map_dklib0j(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_dklib0j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_lljdp3h(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_lljdp3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_m04clhi(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_m04clhi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_ident_char_pmpasvq(uint8_t a0);
__attribute__((aligned(4))) void gm_f_ident_set_9ajalpn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_ident_set_9ajalpn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_inline_definition_6aokb9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_inline_definition_6aokb9d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_introsort_3q5sbn1(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_introsort_6k4m7ds(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_introsort_r6p6ckl(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_alnum_n81ervr(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_alpha_12215ga(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_digit_2hoggnj(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_cont_317fpdb(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_inline_aqdknmj(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_lower_4ebokoh(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_upper_iekrftp(uint8_t a0);
__attribute__((aligned(4))) void gm_f_items_of_q103oiv(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_items_of_q103oiv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_line_reset_73tgnor(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_line_reset_73tgnor_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s409s0j(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s6i0ef0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s7i85j0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s961clf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sc0p6ie(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_scha0pm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_shot6ee(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_shtnols(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_slrgj9r(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sqcrol3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sutnp4f(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_svfnvj3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_list_016fo30(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_016fo30_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_1g734tk(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_1g734tk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_b7l80f8(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_b7l80f8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_c8kt75n(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_c8kt75n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_lj5vg1g(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_lj5vg1g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
inline __attribute__((aligned(4))) uint64_t gm_f_optimized_unit_count_5mur81l(void * a0, uint64_t a1, gm_tf5srh4mp4b3i a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_vr08sii(void *gm_out, void * a0);
__attribute__((aligned(4))) void gm_f_proto_inline_pair_2n1pla4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_proto_inline_pair_2n1pla4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ek3ea4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ek3ea4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_97b8r3k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_97b8r3k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rda4o9n(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rda4o9n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rlpbnuq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rlpbnuq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vnejmrp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vnejmrp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_7o5vpta(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_7o5vpta_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_drsjd1t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b0_1 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_drsjd1t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b0_1 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_qoojoqv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_qoojoqv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_quicksort_8s8kkp8(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_46rs2i6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_46rs2i6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7c10m5i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7c10m5i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_e4d8f0p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_e4d8f0p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qpqf461(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qpqf461_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vefhvf2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vefhvf2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_replace_alloc_t7hndlq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_replace_alloc_t7hndlq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_depths_1781b1p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_depths_1781b1p_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) uint64_t gm_f_skip_directives_n5af81d(gm_b16_8 a0);
__attribute__((aligned(4))) uint64_t gm_f_skip_literal_17lq2p8(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_sort_by_08k4kf2(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) void gm_f_sort_by_4j6ktaf(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_sort_name_ro82p6b(void * a0);
inline __attribute__((aligned(4))) void gm_f_sort_skeree7(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_split_by_file_hgjqgsp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_split_by_file_hgjqgsp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_split_jendjdm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_split_jendjdm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_split_once_mqcu1ce(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_split_shared_a91530r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_split_shared_a91530r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_split_static_data_pn7mpmr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_split_static_data_pn7mpmr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_strip_prefix_b4949s8(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_strip_suffix_8155gbi(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_table_bytes_tjlmgh5(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint64_t gm_f_unit_count_dk0d2e4(void * a0, uint64_t a1, gm_tf5srh4mp4b3i a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_unit_text_mmejmp8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_unit_text_mmejmp8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5um95qj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5um95qj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cdouvhd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cdouvhd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qm3m7a0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qm3m7a0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
inline bool gm_lt0iqiubfm7e(const uint8_t *a, const uint8_t *b);
extern const gm_ccmgjp6th6r_t gm_ccmgjp6th6r[1] __attribute__((aligned(8)));
extern const gm_csu9mkbsfpo_t gm_csu9mkbsfpo[1] __attribute__((aligned(8)));
extern void *const gm_hl0rv6t1kjg3[];
extern void *const gm_hl0rv6t1kjg3_sso7d0d[];
extern void *const gm_hl3eohg13ts7[];
extern void *const gm_hl3eohg13ts7_sso7d0d[];
extern void *const gm_hl461s7lla90[];
extern void *const gm_hl7d1ngb2j81[];
extern void *const gm_hl7d1ngb2j81_sso7d0d[];
extern void *const gm_hl9njjuoe6v6[];
extern void *const gm_hl9njjuoe6v6_sso7d0d[];
extern void *const gm_hlep9qnc6thc[];
extern void *const gm_hlep9qnc6thc_sso7d0d[];
extern void *const gm_hlu5s3smv1dg[];
extern const uint8_t gm_s1oiqt105ulvb[20];
extern const uint8_t gm_s24mra5tninbk[15];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s41hgnc3bjqnb[10];
extern const uint8_t gm_s7ipvt5onv6ht[4];
extern const uint8_t gm_saalafjdd3tnp[9];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_sasea0sobfkrs[8];
extern const uint8_t gm_sb2k9e71jsraf[7];
extern const uint8_t gm_sd1uj6gf5v8qh[8];
extern const uint8_t gm_seccpktgmrevt[2];
extern const uint8_t gm_shv3ttlq9l359[15];
extern const uint8_t gm_si731m8b0sr6s[4];
extern const uint8_t gm_sk04qg20jmac0[4];
extern const uint8_t gm_skr2kn3pd8es7[11];
extern const uint8_t gm_sl5h9isb3bijl[5];
extern const uint8_t gm_sm7oa350rtqnm[12];
extern const uint8_t gm_snmrruc88a739[10];
extern const uint8_t gm_so0h0lkl6bp4l[39];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so7qmna0fo4so[6];
extern const uint8_t gm_soa9mnl4ahjud[8];
extern const uint8_t gm_spkrf9e7cr6h4[7];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srccfhjr4r9mdef[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssi4rrma2q00g[7];
extern const uint8_t gm_summega2vonc9[6];
extern const gm_tmpl gm_tpl5o8dcpa0ctot;
extern const gm_tmpl gm_tpl78lk9ugsmc0b;
extern const gm_tmpl gm_tpla1fscog446dv;
extern const gm_tmpl gm_tplei8v65ors6jc;
extern const gm_tmpl gm_tplfqr816g9de0k;
extern const gm_tmpl gm_tplhjefu2ek0n21;
extern const gm_tmpl gm_tplhkjcpttbsqt0;
extern const gm_tmpl gm_tpli3v24a6u14sa;
extern const gm_tmpl gm_tpllcp48j1qim70;
extern const gm_tmpl gm_tpllfhth9mee4q8;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline __attribute__((aligned(4))) uint64_t gm_f_code_bytes_u2ir6qv(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_code_bytes_u2ir6qv F;
    gm_b16_8 gm_l0; /* item */
    gm_b16_8 gm_l2; /* <tmp> */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = ((uint64_t)0ULL);
    gm_b16_8 t3 = gm_l0;
    gm_l2 = t3;
    {
        gm_node wn4 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlu5s3smv1dg, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t7 = gm_l2;
        gm_b0_1 t8 = gm_f_lines_9uns0k2_shot6ee((void *)NULL, (&wn4), NULL, t7);
    }
gm_lb1:;
we5:;
    uint64_t t9 = F.l1;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ctrl_offset_tk909k8(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ctrl_offset_tk909k8 F;
    uint64_t gm_l0; /* size */
    uint64_t gm_l1; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint64_t r4; bool o5 = __builtin_mul_overflow(t2, t3, &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 145, 48);
    uint64_t t6 = r4;
    uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)7ULL), &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 145, 48);
    uint64_t t9 = r7;
    uint64_t t10 = (uint64_t)~((uint64_t)7ULL);
    uint64_t t11 = (uint64_t)(t9 & t10);
    F.ret = t11;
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
inline __attribute__((aligned(4))) void gm_f_deinit_lehld1n(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_lehld1n F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 48);
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = t8;
        void * t10 = gm_l0;
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 8));
        gm_f_free_table_r4iacrc(t6, t9, ((uint64_t)16ULL), ((uint64_t)8ULL), t11);
    }
    void * t12 = gm_l0;
    gm_b16_8 t13 = gm_f_empty_slice_jckt05t();
    GM_ST(gm_b16_8, ((uint8_t *)t12), t13);
    void * t14 = gm_l0;
    GM_ST(uint64_t, (((uint8_t *)t14) + 24), ((uint64_t)0ULL));
    void * t15 = gm_l0;
    GM_ST(uint64_t, (((uint8_t *)t15) + 32), ((uint64_t)0ULL));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_nvuvq05(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_nvuvq05 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 48);
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = t8;
        void * t10 = gm_l0;
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 8));
        gm_f_free_table_r4iacrc(t6, t9, ((uint64_t)24ULL), ((uint64_t)8ULL), t11);
    }
    void * t12 = gm_l0;
    gm_b16_8 t13 = gm_f_empty_slice_7hq6cu2();
    GM_ST(gm_b16_8, ((uint8_t *)t12), t13);
    void * t14 = gm_l0;
    GM_ST(uint64_t, (((uint8_t *)t14) + 24), ((uint64_t)0ULL));
    void * t15 = gm_l0;
    GM_ST(uint64_t, (((uint8_t *)t15) + 32), ((uint64_t)0ULL));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_vtu6170(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_vtu6170 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 48);
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = t8;
        void * t10 = gm_l0;
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 8));
        gm_f_free_table_r4iacrc(t6, t9, ((uint64_t)56ULL), ((uint64_t)8ULL), t11);
    }
    void * t12 = gm_l0;
    gm_b16_8 t13 = gm_f_empty_slice_tklonjv();
    GM_ST(gm_b16_8, ((uint8_t *)t12), t13);
    void * t14 = gm_l0;
    GM_ST(uint64_t, (((uint8_t *)t14) + 24), ((uint64_t)0ULL));
    void * t15 = gm_l0;
    GM_ST(uint64_t, (((uint8_t *)t15) + 32), ((uint64_t)0ULL));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1di25gg(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_1di25gg F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_465e48m(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_465e48m F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7hq6cu2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7hq6cu2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jckt05t(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jckt05t F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n7sb6c8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_n7sb6c8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s1lbe5s F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tatvtbf(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_tatvtbf F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tklonjv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_tklonjv F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_elph4do(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b0_1 a2) {
    struct gm_fr_entry_elph4do F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    gm_b0_1 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 541u);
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
    uint64_t t7 = gm_f_key_hash_odgtuo9(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_6bb8uhk(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 16) + 16);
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
        gm_b0_1 t29 = gm_f_grow_aqcfk8r((void *)NULL, cx, NULL, t28);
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
    gm_b16_8 t63 = gm_l1;
    gm_tnpifv20irnph t64;
    GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t63);
    GM_ST(gm_b0_1, ((uint8_t *)&t64 + 16), GM_ZERO(gm_b0_1));
    GM_ST(gm_tnpifv20irnph, ((uint8_t *)t62), t64);
    void * t65 = gm_l6;
    void * t66 = (void *)((uint8_t *)t65);
    void * t67 = gm_l6;
    void * t68 = (void *)(((uint8_t *)t67) + 16);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t66);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t68);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_elph4do_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b0_1 a2) {
    struct gm_fr_entry_elph4do F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    gm_b0_1 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 541u);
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
    uint64_t t7 = gm_f_key_hash_odgtuo9(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_6bb8uhk(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 16) + 16);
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
        gm_b0_1 t29 = gm_f_grow_aqcfk8r_sso7d0d((void *)NULL, cx, NULL, t28);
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
    gm_b16_8 t63 = gm_l1;
    gm_tnpifv20irnph t64;
    GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t63);
    GM_ST(gm_b0_1, ((uint8_t *)&t64 + 16), GM_ZERO(gm_b0_1));
    GM_ST(gm_tnpifv20irnph, ((uint8_t *)t62), t64);
    void * t65 = gm_l6;
    void * t66 = (void *)((uint8_t *)t65);
    void * t67 = gm_l6;
    void * t68 = (void *)(((uint8_t *)t67) + 16);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t66);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t68);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_kf95d7o(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_entry_kf95d7o F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 565u);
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
    uint64_t t7 = gm_f_key_hash_odgtuo9(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_teeh1mt(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 16);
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
        gm_b0_1 t29 = gm_f_grow_ci6cs98((void *)NULL, cx, NULL, t28);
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
        gm_b16_8 t63 = gm_l1;
        uint64_t t64 = gm_l2;
        gm_t3877pk7lv748 t65;
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(uint64_t, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_t3877pk7lv748, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 16);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_kf95d7o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_entry_kf95d7o F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 565u);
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
    uint64_t t7 = gm_f_key_hash_odgtuo9(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_teeh1mt(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 24) + 16);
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
        gm_b0_1 t29 = gm_f_grow_ci6cs98_sso7d0d((void *)NULL, cx, NULL, t28);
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
        gm_b16_8 t63 = gm_l1;
        uint64_t t64 = gm_l2;
        gm_t3877pk7lv748 t65;
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(uint64_t, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_t3877pk7lv748, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 16);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_nepqg3d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_entry_nepqg3d F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 621u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_odgtuo9(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_itbqi6o(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 56);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 56) + 16);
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
        gm_b0_1 t29 = gm_f_grow_0h22sl8((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 56);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_b16_8 t63 = gm_l1;
        gm_trqfvmjtt4sij t64 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)a2));
        gm_tl7hpf5nlilqq t65;
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_tl7hpf5nlilqq, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 16);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_nepqg3d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_entry_nepqg3d F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 621u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_odgtuo9(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_itbqi6o(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 56);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 56) + 16);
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
        gm_b0_1 t29 = gm_f_grow_0h22sl8_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 56);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_b16_8 t63 = gm_l1;
        gm_trqfvmjtt4sij t64 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)a2));
        gm_tl7hpf5nlilqq t65;
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_tl7hpf5nlilqq, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 16);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_k51ik07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_k51ik07 F;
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
        gm_b0_1 t16 = gm_f_regrow_e4d8f0p((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 32);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_k51ik07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_k51ik07 F;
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
        gm_b0_1 t16 = gm_f_regrow_e4d8f0p_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 32);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_6bb8uhk(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_6bb8uhk F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_itbqi6o(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_itbqi6o F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 56);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_heobcrg(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_heobcrg F;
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
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_itbqi6o(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_sktqt7b(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_sktqt7b F;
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
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_6bb8uhk(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_4i8p31t(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_4i8p31t F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    void * t4 = gm_l1;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)t4));
    uint8_t t6 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t3), ((uint8_t *)&t5));
    if (t6) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
        void * t9 = gm_l1;
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)t9));
        uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t8), ((uint8_t *)&t10)));
        if (t11) {
            void * t12 = gm_l0;
            gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 16));
            void * t14 = gm_l1;
            gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 16));
            uint8_t t16 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t13), ((uint8_t *)&t15));
            gm_l3 = t16;
        } else {
            gm_l3 = ((uint8_t)0);
        }
        uint8_t t17 = gm_l3;
        gm_l2 = t17;
    }
    uint8_t t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_4nfao5j(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_4nfao5j F;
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
inline __attribute__((aligned(4))) uint8_t gm_f_fn_700i3dl(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_700i3dl F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 99u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_unit_text_mmejmp8 *)((&F.h)->up))->l0));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_unit_text_mmejmp8 *)((&F.h)->up))->l0) + 8));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)t4));
    if ((uintptr_t)t5 >= (uintptr_t)(t3)) gm_trap_index((uintptr_t)t5, t3, gm_srccfhjr4r9mdef, 695, 73);
    void * t6 = (void *)(((uint8_t *)t2) + (uintptr_t)t5 * 56);
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_unit_text_mmejmp8 *)((&F.h)->up))->l0));
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_unit_text_mmejmp8 *)((&F.h)->up))->l0) + 8));
    void * t9 = gm_l1;
    uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)t9));
    if ((uintptr_t)t10 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t10, t8, gm_srccfhjr4r9mdef, 695, 85);
    void * t11 = (void *)(((uint8_t *)t7) + (uintptr_t)t10 * 56);
    uint8_t t12 = gm_f_decl_before_fp800ft(t6, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu F;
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
    uint64_t t6 = gm_f_key_hash_odgtuo9(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_2(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_2 F;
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
    uint64_t t6 = gm_f_key_hash_odgtuo9(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_3(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_3 F;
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
    uint64_t t6 = gm_f_key_hash_odgtuo9(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_69nn7l3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_69nn7l3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s24mra5tninbk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl78lk9ugsmc0b), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_69nn7l3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_69nn7l3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s24mra5tninbk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl78lk9ugsmc0b), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8l8mb6d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8l8mb6d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skr2kn3pd8es7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli3v24a6u14sa), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8l8mb6d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8l8mb6d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skr2kn3pd8es7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli3v24a6u14sa), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8n626pi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(4));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplei8v65ors6jc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8n626pi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(4));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplei8v65ors6jc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8vk4qi0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8vk4qi0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s41hgnc3bjqnb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhjefu2ek0n21), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8vk4qi0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8vk4qi0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s41hgnc3bjqnb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhjefu2ek0n21), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c2lphrf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c2lphrf F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb2k9e71jsraf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_dq39vq2((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfqr816g9de0k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c2lphrf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c2lphrf F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb2k9e71jsraf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_dq39vq2_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfqr816g9de0k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dg0m8l8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dg0m8l8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_si731m8b0sr6s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpla1fscog446dv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dg0m8l8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dg0m8l8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_si731m8b0sr6s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpla1fscog446dv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_dsta2ql F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb2k9e71jsraf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfqr816g9de0k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_dsta2ql F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb2k9e71jsraf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfqr816g9de0k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q8i7gsb(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_q8i7gsb F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_summega2vonc9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllfhth9mee4q8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q8i7gsb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_q8i7gsb F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_summega2vonc9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllfhth9mee4q8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rse2efa(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_rse2efa F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snmrruc88a739));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllcp48j1qim70), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rse2efa_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_rse2efa F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snmrruc88a739));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllcp48j1qim70), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_stmnn5h(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_stmnn5h F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm7oa350rtqnm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5o8dcpa0ctot), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_stmnn5h_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_stmnn5h F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm7oa350rtqnm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5o8dcpa0ctot), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uaq30dv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uaq30dv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk04qg20jmac0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhkjcpttbsqt0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uaq30dv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uaq30dv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk04qg20jmac0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhkjcpttbsqt0), t3);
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
inline __attribute__((aligned(4))) void gm_f_free_table_r4iacrc(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_free_table_r4iacrc F;
    void * gm_l0; /* alloc */
    void * gm_l1; /* slots */
    uint64_t gm_l2; /* size */
    uint64_t gm_l3; /* align */
    uint64_t gm_l4; /* n */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 16));
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    void * t7 = gm_l1;
    uint64_t t8 = gm_l2;
    uint64_t t9 = gm_l4;
    uint64_t t10 = gm_f_table_bytes_tjlmgh5(t8, t9);
    uint64_t t11 = gm_l3;
    uint64_t t12 = (t11 > ((uint64_t)8ULL) ? t11 : ((uint64_t)8ULL));
    void * t13 = t4;
    gm_b0_1 t14;
    ((void (*)(void *, void *, uint64_t, uint64_t))t13)(t6, t7, t10, t12);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_ttsm01t0d8srg gm_f_get_ece4opn(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_ece4opn F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 125u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_sktqt7b(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_ttsm01t0d8srg t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    gm_ttsm01t0d8srg t12;
    GM_ST(gm_b0_1, ((uint8_t *)&t12), GM_ZERO(gm_b0_1));
    ((uint8_t *)&t12)[0] = 1;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void * gm_f_get_ptr_53uc4fm(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_ptr_53uc4fm F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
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
    gm_tf5srh4mp4b3i t4 = gm_f_find_heobcrg(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint64_t t10 = gm_l2;
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcbsc23is03ttm, 199, 13);
    void * t11 = (void *)((((uint8_t *)t8) + (uintptr_t)t10 * 56) + 16);
    F.ret = t11;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_0h22sl8(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_0h22sl8 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)56ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_2));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_0h22sl8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_0h22sl8 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)56ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_2));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_aqcfk8r(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_aqcfk8r F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_aqcfk8r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_aqcfk8r F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ci6cs98(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ci6cs98 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_3));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ci6cs98_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ci6cs98 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_3));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_dklib0j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_dklib0j F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_tklonjv();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_lljdp3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_lljdp3h F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_7hq6cu2();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_m04clhi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_m04clhi F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_jckt05t();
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
inline __attribute__((aligned(4))) uint8_t gm_f_ident_char_pmpasvq(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ident_char_pmpasvq F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK(&F, 5u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_ident_cont_317fpdb(t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_alnum_n81ervr(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_alnum_n81ervr F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_alpha_12215ga(t2);
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = gm_f_is_digit_2hoggnj(t4);
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_alpha_12215ga(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_alpha_12215ga F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_upper_iekrftp(t2);
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = gm_f_is_lower_4ebokoh(t4);
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_digit_2hoggnj(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_digit_2hoggnj F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint8_t)48ULL));
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (t4 <= ((uint8_t)57ULL));
        gm_l1 = t5;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_cont_317fpdb(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_ident_cont_317fpdb F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_alnum_n81ervr(t2);
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = ((t4 == ((uint8_t)95ULL)));
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_inline_aqdknmj(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_inline_aqdknmj F;
    gm_b16_8 gm_l0; /* line */
    GM_STACK_CHECK(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soa9mnl4ahjud));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    uint8_t t4 = gm_f_starts_with_6vvt01e(t2, t3);
    if (t4) {
        gm_b16_8 t5 = gm_l0;
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_so0h0lkl6bp4l));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(38));
        uint8_t t7 = gm_f_contains_gkki4kq(t5, t6);
        gm_l1 = t7;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t8 = gm_l1;
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_lower_4ebokoh(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_lower_4ebokoh F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint8_t)97ULL));
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (t4 <= ((uint8_t)122ULL));
        gm_l1 = t5;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_upper_iekrftp(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_upper_iekrftp F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint8_t)65ULL));
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (t4 <= ((uint8_t)90ULL));
        gm_l1 = t5;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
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
inline __attribute__((aligned(4))) void gm_f_list_016fo30(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_016fo30 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n7sb6c8();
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
inline __attribute__((aligned(4))) void gm_f_list_016fo30_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_016fo30 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n7sb6c8();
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
inline __attribute__((aligned(4))) void gm_f_list_1g734tk(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1g734tk F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1di25gg();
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
inline __attribute__((aligned(4))) void gm_f_list_1g734tk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1g734tk F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1di25gg();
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
inline __attribute__((aligned(4))) void gm_f_list_c8kt75n(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_c8kt75n F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_tatvtbf();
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
inline __attribute__((aligned(4))) void gm_f_list_c8kt75n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_c8kt75n F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_tatvtbf();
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
inline __attribute__((aligned(4))) void gm_f_list_lj5vg1g(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_lj5vg1g F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_465e48m();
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
inline __attribute__((aligned(4))) void gm_f_list_lj5vg1g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_lj5vg1g F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_465e48m();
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) uint64_t gm_f_optimized_unit_count_5mur81l(void * a0, uint64_t a1, gm_tf5srh4mp4b3i a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_optimized_unit_count_5mur81l F;
    void * gm_l0; /* parts */
    uint64_t gm_l1; /* cpus */
    gm_tf5srh4mp4b3i gm_l2; /* forced */
    uint64_t gm_l3; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l2))[8] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
            gm_l3 = t5;
            uint64_t t6 = gm_l3;
            uint64_t t7 = (t6 < ((uint64_t)1ULL) ? ((uint64_t)1ULL) : (t6 > ((uint64_t)8ULL) ? ((uint64_t)8ULL) : t6));
            F.ret = t7;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 64) + 8));
    if (((uint64_t)4194304ULL) == 0) gm_trap("division by zero", gm_srccfhjr4r9mdef, 74, 6);
    uint64_t t10 = (uint64_t)(t9 / ((uint64_t)4194304ULL));
    uint64_t t11 = gm_l1;
    uint64_t t12 = (t11 < ((uint64_t)1ULL) ? ((uint64_t)1ULL) : (t11 > ((uint64_t)8ULL) ? ((uint64_t)8ULL) : t11));
    uint64_t t13 = (t10 < ((uint64_t)1ULL) ? ((uint64_t)1ULL) : (t10 > t12 ? t12 : t10));
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ek3ea4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0ek3ea4 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_tatvtbf();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_e4d8f0p((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ek3ea4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0ek3ea4 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_tatvtbf();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_e4d8f0p_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_97b8r3k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_97b8r3k F;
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
        gm_b16_8 t9 = gm_f_empty_slice_465e48m();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vefhvf2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_97b8r3k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_97b8r3k F;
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
        gm_b16_8 t9 = gm_f_empty_slice_465e48m();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vefhvf2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rda4o9n(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rda4o9n F;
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
        gm_b16_8 t9 = gm_f_empty_slice_n7sb6c8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_46rs2i6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rda4o9n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rda4o9n F;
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
        gm_b16_8 t9 = gm_f_empty_slice_n7sb6c8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_46rs2i6_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rlpbnuq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rlpbnuq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1di25gg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_qpqf461((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rlpbnuq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rlpbnuq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1di25gg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_qpqf461_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_7o5vpta(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_put_7o5vpta F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        void * t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_trqfvmjtt4sij t4 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_entry_nepqg3d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)&F.l2), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_7o5vpta_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_put_7o5vpta F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        void * t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_trqfvmjtt4sij t4 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_entry_nepqg3d_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        memmove(((uint8_t *)t6), ((uint8_t *)&F.l2), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_drsjd1t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b0_1 a2) {
    struct gm_fr_put_drsjd1t F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    gm_b0_1 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_f_entry_elph4do((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, GM_ZERO(gm_b0_1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t4) {
        void * t5 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_drsjd1t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b0_1 a2) {
    struct gm_fr_put_drsjd1t F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    gm_b0_1 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_f_entry_elph4do_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, GM_ZERO(gm_b0_1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t4) {
        void * t5 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_qoojoqv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_put_qoojoqv F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint64_t t4 = gm_l2;
    gm_f_entry_kf95d7o((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_qoojoqv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_put_qoojoqv F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint64_t t4 = gm_l2;
    gm_f_entry_kf95d7o_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_46rs2i6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_46rs2i6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_46rs2i6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_46rs2i6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_e4d8f0p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_e4d8f0p F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_e4d8f0p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_e4d8f0p F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qpqf461(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_qpqf461 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qpqf461_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_qpqf461 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vefhvf2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vefhvf2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vefhvf2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vefhvf2 F;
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
inline __attribute__((aligned(4))) void gm_f_sort_by_08k4kf2(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_08k4kf2 F;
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
    gm_f_introsort_6k4m7ds(t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_sort_by_4j6ktaf(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_4j6ktaf F;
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
    gm_f_introsort_3q5sbn1(t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_sort_name_ro82p6b(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_name_ro82p6b F;
    void * gm_l0; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 154u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 16) + 8));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t5) + 16));
        F.ret = t6;
        goto gm_fret;
    }
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 32) + 8));
    uint8_t t9 = (t8 > ((uint64_t)0ULL));
    if (t9) {
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, (((uint8_t *)t10) + 32));
        uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 32) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t12, gm_srccfhjr4r9mdef, 728, 32);
        gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 16));
        F.ret = t13;
        goto gm_fret;
    }
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(0));
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_sort_skeree7(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_skeree7 F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK(&F, 73u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = (((uint64_t)16ULL) <= ((uint64_t)64ULL));
    if (t2) {
        gm_b16_8 t3 = gm_l0;
        gm_f_quicksort_8s8kkp8(t3);
    } else {
        gm_b16_8 t4 = gm_l0;
        gm_closure t5 = ((gm_closure){GM_PTR_TAG(gm_f_fn_4nfao5j), NULL, cx});
        gm_f_introsort_r6p6ckl(t4, t5);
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
    return;
gm_fprop:
    return;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_table_bytes_tjlmgh5(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_table_bytes_tjlmgh5 F;
    uint64_t gm_l0; /* size */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint64_t t4 = gm_f_ctrl_offset_tk909k8(t2, t3);
    uint64_t t5 = gm_l1;
    uint64_t t6 = (t5 > ((uint64_t)16ULL) ? t5 : ((uint64_t)16ULL));
    uint64_t r7; bool o8 = __builtin_add_overflow(t4, t6, &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 149, 47);
    uint64_t t9 = r7;
    F.ret = t9;
    goto gm_fret;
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
inline __attribute__((aligned(4))) uint64_t gm_f_unit_count_dk0d2e4(void * a0, uint64_t a1, gm_tf5srh4mp4b3i a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unit_count_dk0d2e4 F;
    void * gm_l0; /* parts */
    uint64_t gm_l1; /* cpus */
    gm_tf5srh4mp4b3i gm_l2; /* forced */
    uint64_t gm_l3; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l2))[8] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
            gm_l3 = t5;
            uint64_t t6 = gm_l3;
            uint64_t t7 = (t6 < ((uint64_t)1ULL) ? ((uint64_t)1ULL) : (t6 > ((uint64_t)8ULL) ? ((uint64_t)8ULL) : t6));
            F.ret = t7;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 64) + 8));
    if (((uint64_t)98304ULL) == 0) gm_trap("division by zero", gm_srccfhjr4r9mdef, 82, 6);
    uint64_t t10 = (uint64_t)(t9 / ((uint64_t)98304ULL));
    uint64_t t11 = gm_l1;
    uint64_t t12 = (t11 < ((uint64_t)1ULL) ? ((uint64_t)1ULL) : (t11 > ((uint64_t)8ULL) ? ((uint64_t)8ULL) : t11));
    uint64_t t13 = (t10 < ((uint64_t)1ULL) ? ((uint64_t)1ULL) : (t10 > t12 ? t12 : t10));
    F.ret = t13;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qm3m7a0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_qm3m7a0 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb2k9e71jsraf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b0_1 t4 = gm_f_write_5um95qj((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplfqr816g9de0k), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qm3m7a0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_qm3m7a0 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb2k9e71jsraf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b0_1 t4 = gm_f_write_5um95qj_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplfqr816g9de0k), t3);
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
inline bool gm_lt0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t na = GM_LD(uintptr_t, a + 8), nb = GM_LD(uintptr_t, b + 8);
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    uintptr_t m = na < nb ? na : nb;
    int c = m == 0 ? 0 : memcmp(pa, pb, m);
    return c != 0 ? c < 0 : na < nb;
}
inline __attribute__((aligned(4))) int32_t gm_f_brace_balance_aofv41t(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_brace_balance_aofv41t F;
    gm_b16_8 gm_l0; /* line */
    int32_t gm_l1; /* d */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    gm_l1 = ((int32_t)0LL);
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t5 = gm_l2;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t7 = (t5 < t6);
            if (!t7) {
                goto gm_lb1;
            }
            {
                void * t8 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t10 = gm_l2;
                uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t8) + (uintptr_t)t10 * 1));
                gm_l3 = t11;
                uint8_t t12 = gm_l3;
                uint8_t t13 = ((t12 == ((uint8_t)34ULL)));
                if (t13) {
                    gm_l4 = ((uint8_t)1);
                } else {
                    uint8_t t14 = gm_l3;
                    uint8_t t15 = ((t14 == ((uint8_t)39ULL)));
                    gm_l4 = t15;
                }
                uint8_t t16 = gm_l4;
                if (t16) {
                    gm_b16_8 t17 = gm_l0;
                    uint64_t t18 = gm_l2;
                    uint64_t t19 = gm_f_skip_literal_17lq2p8(t17, t18);
                    gm_l2 = t19;
                    goto gm_lb3;
                }
                uint8_t t20 = gm_l3;
                uint8_t t21 = ((t20 == ((uint8_t)123ULL)));
                if (t21) {
                    int32_t t22 = gm_l1;
                    int32_t r23; bool o24 = __builtin_add_overflow(t22, ((int32_t)1LL), &r23);
                    if (o24) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 430, 23);
                    int32_t t25 = r23;
                    gm_l1 = t25;
                } else {
                    uint8_t t26 = gm_l3;
                    uint8_t t27 = ((t26 == ((uint8_t)125ULL)));
                    if (t27) {
                        int32_t t28 = gm_l1;
                        int32_t r29; bool o30 = __builtin_sub_overflow(t28, ((int32_t)1LL), &r29);
                        if (o30) gm_trap("integer overflow in `-`", gm_srccfhjr4r9mdef, 430, 51);
                        int32_t t31 = r29;
                        gm_l1 = t31;
                    }
                }
                uint64_t t32 = gm_l2;
                uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                if (o34) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 431, 9);
                uint64_t t35 = r33;
                gm_l2 = t35;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    int32_t t36 = gm_l1;
    F.ret = t36;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_c_fn_name_77uspqp(void *gm_out, gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_c_fn_name_77uspqp F;
    gm_b16_8 gm_l0; /* line */
    uint64_t gm_l1; /* i */
    uint64_t gm_l2; /* j */
    GM_STACK_CHECK(&F, 406u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l1;
            uint64_t r13; bool o14 = __builtin_add_overflow(t12, ((uint64_t)3ULL), &r13);
            if (o14) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 195, 11);
            uint64_t t15 = r13;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t17 = (t15 <= t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t20 = gm_l1;
                        uint64_t t21 = gm_l1;
                        uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)3ULL), &r22);
                        if (o23) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 196, 20);
                        uint64_t t24 = r22;
                        uint64_t t25 = (uintptr_t)t20;
                        uint64_t t26 = (uintptr_t)t24;
                        if (t25 > t26 || t26 > (uintptr_t)t19) gm_trap_slice(t25, t26, t19, gm_srccfhjr4r9mdef, 196, 12);
                        uint64_t t27 = ((uintptr_t)t24) - (uintptr_t)t20;
                        gm_b16_8 t28;
                        GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t18 + (uintptr_t)t20 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
                        gm_b16_8 t29;
                        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_s7ipvt5onv6ht));
                        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(3));
                        uint8_t t30 = (gm_eq0iqiubfm7e(((uint8_t *)&t28), ((uint8_t *)&t29)));
                        if (!t30) {
                            goto gm_lb5;
                        }
                        uint64_t t31 = gm_l1;
                        uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
                        if (t32) {
                            gm_l3 = ((uint8_t)1);
                        } else {
                            void * t33 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t35 = gm_l1;
                            uint64_t x38 = t35;
                            uint64_t r36 = (uint64_t)(x38 - ((uint64_t)1ULL)); bool o37 = r36 > x38;
                            if (o37) gm_trap("integer overflow in `-`", gm_srccfhjr4r9mdef, 196, 81);
                            uint64_t t39 = r36;
                            if ((uintptr_t)t39 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t39, t34, gm_srccfhjr4r9mdef, 196, 76);
                            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t39 * 1));
                            uint8_t t41 = gm_f_is_ident_cont_317fpdb(t40);
                            uint8_t t42 = (uint8_t)!t41;
                            gm_l3 = t42;
                        }
                        uint8_t t43 = gm_l3;
                        if (!t43) {
                            goto gm_lb5;
                        }
                        uint64_t t44 = gm_l1;
                        gm_l2 = t44;
                        {
                            for (;;) {
                                uint64_t t45 = gm_l2;
                                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint8_t t47 = (t45 < t46);
                                if (!t47) {
                                    goto gm_lb6;
                                }
                                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t50 = gm_l2;
                                uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)t48) + (uintptr_t)t50 * 1));
                                uint8_t t52 = gm_f_is_ident_cont_317fpdb(t51);
                                if (!t52) {
                                    goto gm_lb6;
                                }
                                {
                                    uint64_t t53 = gm_l2;
                                    uint64_t r54; bool o55 = __builtin_add_overflow(t53, ((uint64_t)1ULL), &r54);
                                    if (o55) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 198, 68);
                                    uint64_t t56 = r54;
                                    gm_l2 = t56;
                                }
gm_lb8:;
                            }
                        }
gm_lb6:;
                        {
                            {
                                uint64_t t57 = gm_l2;
                                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint8_t t59 = (t57 < t58);
                                if (!t59) {
                                    goto gm_lb10;
                                }
                                void * t60 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t62 = gm_l2;
                                uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)t60) + (uintptr_t)t62 * 1));
                                uint8_t t64 = ((t63 == ((uint8_t)40ULL)));
                                if (!t64) {
                                    goto gm_lb10;
                                }
                                void * t65 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t67 = gm_l1;
                                uint64_t t68 = gm_l2;
                                uint64_t t69 = (uintptr_t)t67;
                                uint64_t t70 = (uintptr_t)t68;
                                if (t69 > t70 || t70 > (uintptr_t)t66) gm_trap_slice(t69, t70, t66, gm_srccfhjr4r9mdef, 199, 57);
                                uint64_t t71 = ((uintptr_t)t68) - (uintptr_t)t67;
                                gm_b16_8 t72;
                                GM_ST(void *, (uint8_t *)&t72, (void *)(((uint8_t *)t65 + (uintptr_t)t67 * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(t71));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t72);
                                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                                goto gm_fdone;
                            }
gm_lb10:;
                        }
gm_lb9:;
                        uint64_t t73 = gm_l2;
                        gm_l1 = t73;
                        goto gm_lb4;
                    }
gm_lb5:;
                    uint64_t t74 = gm_l1;
                    uint64_t r75; bool o76 = __builtin_add_overflow(t74, ((uint64_t)1ULL), &r75);
                    if (o76) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 202, 13);
                    uint64_t t77 = r75;
                    gm_l1 = t77;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_c_fn_name_77uspqp_c(gm_b16_8 a0) { gm_th2lqbo77pvsc gm_r; gm_f_c_fn_name_77uspqp(&gm_r, a0); return gm_r; }
extern __attribute__((aligned(4))) uint64_t gm_f_code_bytes_u2ir6qv(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_decl_before_fp800ft(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_decl_before_fp800ft F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    gm_b16_8 gm_l2; /* an */
    gm_b16_8 gm_l3; /* bn */
    GM_STACK_CHECK_SHALLOW(&F, 353u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 48));
    void * t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)t4) + 48));
    uint8_t t6 = (!(t3 == t5));
    if (t6) {
        void * t7 = gm_l0;
        uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t7) + 48));
        void * t9 = gm_l1;
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 48));
        uint8_t t11 = (t8 < t10);
        F.ret = t11;
        goto gm_fret;
    }
    void * t12 = gm_l0;
    uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)t12) + 52));
    void * t14 = gm_l1;
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t14) + 52));
    uint8_t t16 = (!(t13 == t15));
    if (t16) {
        void * t17 = gm_l0;
        uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t17) + 52));
        void * t19 = gm_l1;
        uint32_t t20 = GM_LD(uint32_t, (((uint8_t *)t19) + 52));
        uint8_t t21 = (t18 < t20);
        F.ret = t21;
        goto gm_fret;
    }
    void * t22 = gm_l0;
    gm_b16_8 t23 = gm_f_sort_name_ro82p6b(t22);
    gm_l2 = t23;
    void * t24 = gm_l1;
    gm_b16_8 t25 = gm_f_sort_name_ro82p6b(t24);
    gm_l3 = t25;
    gm_b16_8 t26 = gm_l2;
    gm_b16_8 t27 = gm_l3;
    uint8_t t28 = (!gm_eq0iqiubfm7e(((uint8_t *)&t26), ((uint8_t *)&t27)));
    if (t28) {
        gm_b16_8 t29 = gm_l2;
        gm_b16_8 t30 = gm_l3;
        uint8_t t31 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t29), ((uint8_t *)&t30));
        F.ret = t31;
        goto gm_fret;
    }
    void * t32 = gm_l0;
    uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t32) + 16) + 8));
    uint8_t t34 = ((t33 == ((uint64_t)0ULL)));
    void * t35 = gm_l1;
    uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t35) + 16) + 8));
    uint8_t t37 = ((t36 == ((uint64_t)0ULL)));
    uint8_t t38 = (!(t34 == t37));
    if (t38) {
        void * t39 = gm_l1;
        uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t39) + 16) + 8));
        uint8_t t41 = ((t40 == ((uint64_t)0ULL)));
        F.ret = t41;
        goto gm_fret;
    }
    void * t42 = gm_l0;
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)t42));
    void * t44 = gm_l1;
    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)t44));
    uint8_t t46 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t43), ((uint8_t *)&t45));
    F.ret = t46;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_decl_items_l330ksi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_decl_items_l330ksi F;
    gm_b16_8 gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 346u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_b16_8 gm_l6;
    gm_trqfvmjtt4sij t5;
    gm_f_list_epvducg((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t5;
    F.l2 = ((uint64_t)0ULL);
    F.l3 = ((int32_t)0LL);
    F.l4 = ((uint64_t)0ULL);
    gm_b16_8 t6 = F.l0;
    gm_l5 = t6;
    {
        gm_node wn7 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl9njjuoe6v6, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t10 = gm_l5;
        gm_b0_1 t11 = gm_f_lines_9uns0k2_shtnols((void *)NULL, (&wn7), NULL, t10);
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
    {
        {
            uint64_t t13 = F.l2;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb3;
            }
            void * t16 = GM_LD(void *, ((uint8_t *)&F.l0));
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
            uint64_t t18 = F.l2;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
            uint64_t t20 = (uintptr_t)t18;
            uint64_t t21 = (uintptr_t)t19;
            if (t20 > t21 || t21 > (uintptr_t)t17) gm_trap_slice(t20, t21, t17, gm_srccfhjr4r9mdef, 416, 38);
            uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)t18;
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t16 + (uintptr_t)t18 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
            gm_b16_8 t24 = gm_f_trim_fdrfe6i(t23);
            gm_l6 = t24;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t26 = (t25 > ((uint64_t)0ULL));
            if (!t26) {
                goto gm_lb3;
            }
            void * t27 = (void *)((uint8_t *)&F.l1);
            void * t28 = GM_LD(void *, ((uint8_t *)&F.l0));
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
            uint64_t t30 = F.l2;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
            uint64_t t32 = (uintptr_t)t30;
            uint64_t t33 = (uintptr_t)t31;
            if (t32 > t33 || t33 > (uintptr_t)t29) gm_trap_slice(t32, t33, t29, gm_srccfhjr4r9mdef, 416, 82);
            uint64_t t34 = ((uintptr_t)t31) - (uintptr_t)t30;
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(((uint8_t *)t28 + (uintptr_t)t30 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(t34));
            gm_b0_1 t36 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t27, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb2;
        }
gm_lb3:;
    }
gm_lb2:;
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_decl_items_l330ksi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_decl_items_l330ksi F;
    gm_b16_8 gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 346u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_b16_8 gm_l6;
    gm_trqfvmjtt4sij t5;
    gm_f_list_epvducg_sso7d0d((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t5;
    F.l2 = ((uint64_t)0ULL);
    F.l3 = ((int32_t)0LL);
    F.l4 = ((uint64_t)0ULL);
    gm_b16_8 t6 = F.l0;
    gm_l5 = t6;
    {
        gm_node wn7 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl9njjuoe6v6_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t10 = gm_l5;
        gm_b0_1 t11 = gm_f_lines_9uns0k2_sqcrol3((void *)NULL, (&wn7), NULL, t10);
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
    {
        {
            uint64_t t13 = F.l2;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb3;
            }
            void * t16 = GM_LD(void *, ((uint8_t *)&F.l0));
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
            uint64_t t18 = F.l2;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
            uint64_t t20 = (uintptr_t)t18;
            uint64_t t21 = (uintptr_t)t19;
            if (t20 > t21 || t21 > (uintptr_t)t17) gm_trap_slice(t20, t21, t17, gm_srccfhjr4r9mdef, 416, 38);
            uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)t18;
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t16 + (uintptr_t)t18 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
            gm_b16_8 t24 = gm_f_trim_fdrfe6i(t23);
            gm_l6 = t24;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t26 = (t25 > ((uint64_t)0ULL));
            if (!t26) {
                goto gm_lb3;
            }
            void * t27 = (void *)((uint8_t *)&F.l1);
            void * t28 = GM_LD(void *, ((uint8_t *)&F.l0));
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
            uint64_t t30 = F.l2;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
            uint64_t t32 = (uintptr_t)t30;
            uint64_t t33 = (uintptr_t)t31;
            if (t32 > t33 || t33 > (uintptr_t)t29) gm_trap_slice(t32, t33, t29, gm_srccfhjr4r9mdef, 416, 82);
            uint64_t t34 = ((uintptr_t)t31) - (uintptr_t)t30;
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(((uint8_t *)t28 + (uintptr_t)t30 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(t34));
            gm_b0_1 t36 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t27, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb2;
        }
gm_lb3:;
    }
gm_lb2:;
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
__attribute__((aligned(4))) gm_b16_8 gm_f_declared_name_hovvm2b(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_declared_name_hovvm2b F;
    gm_b16_8 gm_l0; /* item */
    gm_b16_8 gm_l1; /* text */
    uint64_t gm_l2; /* nl */
    gm_b16_8 gm_l3; /* rest */
    uint64_t gm_l4; /* j */
    gm_b16_8 gm_l5; /* name */
    int32_t gm_l6; /* depth */
    uint64_t gm_l7; /* i */
    uint8_t gm_l8; /* c */
    uint64_t gm_l9; /* j */
    GM_STACK_CHECK(&F, 1066u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l10;
    gm_b16_8 gm_l11;
    uint8_t gm_l12;
    gm_b16_8 t18 = gm_l0;
    gm_l1 = t18;
    {
        for (;;) {
            gm_b16_8 t19 = gm_l1;
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_so7qmna0fo4so));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(5));
            uint8_t t21 = gm_f_starts_with_6vvt01e(t19, t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t22 = gm_l1;
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_so514oj5nbhcu));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(1));
                gm_tf5srh4mp4b3i t24 = gm_f_find_nab29co(t22, t23);
                gm_l10 = t24;
                uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
                if (t25) {
                    uint64_t t26 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                    gm_l2 = t26;
                } else {
                    gm_b16_8 t27;
                    GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(0));
                    F.ret = t27;
                    goto gm_fret;
                }
                void * t28 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t30 = gm_l2;
                uint64_t r31; bool o32 = __builtin_add_overflow(t30, ((uint64_t)1ULL), &r31);
                if (o32) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 484, 21);
                uint64_t t33 = r31;
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t35 = (uintptr_t)t33;
                uint64_t t36 = (uintptr_t)t34;
                if (t35 > t36 || t36 > (uintptr_t)t29) gm_trap_slice(t35, t36, t29, gm_srccfhjr4r9mdef, 484, 16);
                uint64_t t37 = ((uintptr_t)t34) - (uintptr_t)t33;
                gm_b16_8 t38;
                GM_ST(void *, (uint8_t *)&t38, (void *)(((uint8_t *)t28 + (uintptr_t)t33 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(t37));
                gm_l1 = t38;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_b16_8 t39 = gm_l1;
    gm_b16_8 t40;
    GM_ST(void *, (uint8_t *)&t40, (void *)(gm_saalafjdd3tnp));
    GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(8));
    uint8_t t41 = gm_f_starts_with_6vvt01e(t39, t40);
    if (t41) {
        void * t42 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t44;
        GM_ST(void *, (uint8_t *)&t44, (void *)(gm_saalafjdd3tnp));
        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(8));
        gm_l11 = t44;
        uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t47 = (uintptr_t)t45;
        uint64_t t48 = (uintptr_t)t46;
        if (t47 > t48 || t48 > (uintptr_t)t43) gm_trap_slice(t47, t48, t43, gm_srccfhjr4r9mdef, 487, 17);
        uint64_t t49 = ((uintptr_t)t46) - (uintptr_t)t45;
        gm_b16_8 t50;
        GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t42 + (uintptr_t)t45 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
        gm_l3 = t50;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t51 = gm_l4;
                uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t53 = (t51 < t52);
                if (!t53) {
                    goto gm_lb4;
                }
                void * t54 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t56 = gm_l4;
                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)t54) + (uintptr_t)t56 * 1));
                uint8_t t58 = gm_f_ident_char_pmpasvq(t57);
                if (!t58) {
                    goto gm_lb4;
                }
                {
                    uint64_t t59 = gm_l4;
                    uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
                    if (o61) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 489, 54);
                    uint64_t t62 = r60;
                    gm_l4 = t62;
                }
gm_lb6:;
            }
        }
gm_lb4:;
        void * t63 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t65 = gm_l4;
        uint64_t t66 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t67 = (uintptr_t)t65;
        if (t66 > t67 || t67 > (uintptr_t)t64) gm_trap_slice(t66, t67, t64, gm_srccfhjr4r9mdef, 490, 16);
        uint64_t t68 = ((uintptr_t)t65) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t69;
        GM_ST(void *, (uint8_t *)&t69, (void *)(((uint8_t *)t63 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(t68));
        F.ret = t69;
        goto gm_fret;
    }
    gm_b16_8 t70 = gm_l1;
    gm_b16_8 t71;
    GM_ST(void *, (uint8_t *)&t71, (void *)(gm_seccpktgmrevt));
    GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(1));
    uint8_t t72 = gm_f_starts_with_6vvt01e(t70, t71);
    if (t72) {
        gm_b16_8 t73;
        GM_ST(void *, (uint8_t *)&t73, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(0));
        F.ret = t73;
        goto gm_fret;
    }
    gm_b16_8 t74;
    GM_ST(void *, (uint8_t *)&t74, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(0));
    gm_l5 = t74;
    gm_l6 = ((int32_t)0LL);
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t75 = gm_l7;
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t77 = (t75 < t76);
            if (!t77) {
                goto gm_lb7;
            }
            {
                void * t78 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t80 = gm_l7;
                uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t78) + (uintptr_t)t80 * 1));
                gm_l8 = t81;
                uint8_t t82 = gm_l8;
                uint8_t t83 = ((t82 == ((uint8_t)34ULL)));
                if (t83) {
                    gm_l12 = ((uint8_t)1);
                } else {
                    uint8_t t84 = gm_l8;
                    uint8_t t85 = ((t84 == ((uint8_t)39ULL)));
                    gm_l12 = t85;
                }
                uint8_t t86 = gm_l12;
                if (t86) {
                    gm_b16_8 t87 = gm_l1;
                    uint64_t t88 = gm_l7;
                    uint64_t t89 = gm_f_skip_literal_17lq2p8(t87, t88);
                    gm_l7 = t89;
                    goto gm_lb9;
                }
                uint8_t t90 = gm_l8;
                gm_toh0ootodhjue t91;
                GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)40ULL));
                GM_ST(uint8_t, ((uint8_t *)&t91 + 1), ((uint8_t)91ULL));
                GM_ST(uint8_t, ((uint8_t *)&t91 + 2), ((uint8_t)123ULL));
                uint8_t t92 = 0;
                if (gm_eqjmccqdb90f(((uint8_t *)&t91) + 0, ((uint8_t *)&t90))) t92 = 1;
                if (gm_eqjmccqdb90f(((uint8_t *)&t91) + 1, ((uint8_t *)&t90))) t92 = 1;
                if (gm_eqjmccqdb90f(((uint8_t *)&t91) + 2, ((uint8_t *)&t90))) t92 = 1;
                uint8_t t93 = (uint8_t)(t92);
                if (t93) {
                    int32_t t94 = gm_l6;
                    int32_t r95; bool o96 = __builtin_add_overflow(t94, ((int32_t)1LL), &r95);
                    if (o96) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 503, 13);
                    int32_t t97 = r95;
                    gm_l6 = t97;
                } else {
                    uint8_t t98 = gm_l8;
                    gm_toh0ootodhjue t99;
                    GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)41ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t99 + 1), ((uint8_t)93ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t99 + 2), ((uint8_t)125ULL));
                    uint8_t t100 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t99) + 0, ((uint8_t *)&t98))) t100 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t99) + 1, ((uint8_t *)&t98))) t100 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t99) + 2, ((uint8_t *)&t98))) t100 = 1;
                    uint8_t t101 = (uint8_t)(t100);
                    if (t101) {
                        int32_t t102 = gm_l6;
                        int32_t r103; bool o104 = __builtin_sub_overflow(t102, ((int32_t)1LL), &r103);
                        if (o104) gm_trap("integer overflow in `-`", gm_srccfhjr4r9mdef, 505, 13);
                        int32_t t105 = r103;
                        gm_l6 = t105;
                    } else {
                        {
                            {
                                uint8_t t106 = gm_l8;
                                uint8_t t107 = ((t106 == ((uint8_t)61ULL)));
                                if (!t107) {
                                    goto gm_lb11;
                                }
                                int32_t t108 = gm_l6;
                                uint8_t t109 = ((t108 == ((int32_t)0LL)));
                                if (!t109) {
                                    goto gm_lb11;
                                }
                                goto gm_lb7;
                            }
gm_lb11:;
                            uint8_t t110 = gm_l8;
                            uint8_t t111 = gm_f_ident_char_pmpasvq(t110);
                            if (t111) {
                                uint64_t t112 = gm_l7;
                                gm_l9 = t112;
                                {
                                    for (;;) {
                                        uint64_t t113 = gm_l9;
                                        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                        uint8_t t115 = (t113 < t114);
                                        if (!t115) {
                                            goto gm_lb12;
                                        }
                                        void * t116 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                        uint64_t t118 = gm_l9;
                                        uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)t116) + (uintptr_t)t118 * 1));
                                        uint8_t t120 = gm_f_ident_char_pmpasvq(t119);
                                        if (!t120) {
                                            goto gm_lb12;
                                        }
                                        {
                                            uint64_t t121 = gm_l9;
                                            uint64_t r122; bool o123 = __builtin_add_overflow(t121, ((uint64_t)1ULL), &r122);
                                            if (o123) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 510, 58);
                                            uint64_t t124 = r122;
                                            gm_l9 = t124;
                                        }
gm_lb14:;
                                    }
                                }
gm_lb12:;
                                {
                                    {
                                        int32_t t125 = gm_l6;
                                        uint8_t t126 = ((t125 == ((int32_t)0LL)));
                                        if (!t126) {
                                            goto gm_lb16;
                                        }
                                        void * t127 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                        uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                        uint64_t t129 = gm_l7;
                                        uint64_t t130 = gm_l9;
                                        uint64_t t131 = (uintptr_t)t129;
                                        uint64_t t132 = (uintptr_t)t130;
                                        if (t131 > t132 || t132 > (uintptr_t)t128) gm_trap_slice(t131, t132, t128, gm_srccfhjr4r9mdef, 511, 31);
                                        uint64_t t133 = ((uintptr_t)t130) - (uintptr_t)t129;
                                        gm_b16_8 t134;
                                        GM_ST(void *, (uint8_t *)&t134, (void *)(((uint8_t *)t127 + (uintptr_t)t129 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t134 + 8, (uintptr_t)(t133));
                                        gm_b16_8 t135;
                                        GM_ST(void *, (uint8_t *)&t135, (void *)(gm_s7ipvt5onv6ht));
                                        GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(3));
                                        uint8_t t136 = gm_f_starts_with_6vvt01e(t134, t135);
                                        if (!t136) {
                                            goto gm_lb16;
                                        }
                                        void * t137 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                        uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                        uint64_t t139 = gm_l7;
                                        uint64_t t140 = gm_l9;
                                        uint64_t t141 = (uintptr_t)t139;
                                        uint64_t t142 = (uintptr_t)t140;
                                        if (t141 > t142 || t142 > (uintptr_t)t138) gm_trap_slice(t141, t142, t138, gm_srccfhjr4r9mdef, 511, 70);
                                        uint64_t t143 = ((uintptr_t)t140) - (uintptr_t)t139;
                                        gm_b16_8 t144;
                                        GM_ST(void *, (uint8_t *)&t144, (void *)(((uint8_t *)t137 + (uintptr_t)t139 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(t143));
                                        gm_l5 = t144;
                                        goto gm_lb15;
                                    }
gm_lb16:;
                                }
gm_lb15:;
                                uint64_t t145 = gm_l9;
                                gm_l7 = t145;
                                goto gm_lb9;
                            }
                        }
gm_lb10:;
                    }
                }
                uint64_t t146 = gm_l7;
                uint64_t r147; bool o148 = __builtin_add_overflow(t146, ((uint64_t)1ULL), &r147);
                if (o148) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 515, 9);
                uint64_t t149 = r147;
                gm_l7 = t149;
            }
gm_lb9:;
        }
    }
gm_lb7:;
    gm_b16_8 t150 = gm_l5;
    F.ret = t150;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_decls_of_srep9du(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_decls_of_srep9du F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* text */
    uint8_t gm_l2; /* rank */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* item */
    GM_STACK_CHECK(&F, 315u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t7 = gm_l1;
    gm_b16_8 t8 = gm_f_decl_items_l330ksi((void *)NULL, cx, NULL, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t8;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t14 = gm_l4;
                {
                    {
                        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t12) + (uintptr_t)t14 * 16));
                        gm_l5 = t15;
                        void * t16 = gm_l0;
                        gm_b16_8 t17 = gm_l5;
                        gm_b16_8 t18 = gm_l5;
                        gm_b16_8 t19 = gm_f_declared_name_hovvm2b(t18);
                        gm_b16_8 t20 = gm_l5;
                        gm_b16_8 t21 = gm_f_gm_names_6ner0lu((void *)NULL, cx, NULL, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t22 = gm_l2;
                        gm_t84tkl8vf34ko t23;
                        GM_ST(uint8_t, (uint8_t *)&t23 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t23 + 50, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t17);
                        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t19);
                        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 32), t21);
                        GM_ST(uint8_t, ((uint8_t *)&t23 + 48), t22);
                        GM_ST(uint32_t, ((uint8_t *)&t23 + 52), ((uint32_t)0ULL));
                        gm_b0_1 t24 = gm_f_push_rda4o9n((void *)NULL, cx, NULL, t16, &t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 386, 5);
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_decls_of_srep9du_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_decls_of_srep9du F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* text */
    uint8_t gm_l2; /* rank */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* item */
    GM_STACK_CHECK(&F, 315u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t7 = gm_l1;
    gm_b16_8 t8 = gm_f_decl_items_l330ksi_sso7d0d((void *)NULL, cx, NULL, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t8;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t14 = gm_l4;
                {
                    {
                        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t12) + (uintptr_t)t14 * 16));
                        gm_l5 = t15;
                        void * t16 = gm_l0;
                        gm_b16_8 t17 = gm_l5;
                        gm_b16_8 t18 = gm_l5;
                        gm_b16_8 t19 = gm_f_declared_name_hovvm2b(t18);
                        gm_b16_8 t20 = gm_l5;
                        gm_b16_8 t21 = gm_f_gm_names_6ner0lu_sso7d0d((void *)NULL, cx, NULL, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t22 = gm_l2;
                        gm_t84tkl8vf34ko t23;
                        GM_ST(uint8_t, (uint8_t *)&t23 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t23 + 50, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t17);
                        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t19);
                        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 32), t21);
                        GM_ST(uint8_t, ((uint8_t *)&t23 + 48), t22);
                        GM_ST(uint32_t, ((uint8_t *)&t23 + 52), ((uint32_t)0ULL));
                        gm_b0_1 t24 = gm_f_push_rda4o9n_sso7d0d((void *)NULL, cx, NULL, t16, &t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 386, 5);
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_external_f65nm8q(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_external_f65nm8q F;
    gm_b16_8 gm_l0; /* line */
    gm_b16_8 gm_l1; /* r */
    gm_b16_8 gm_l2; /* rest */
    gm_b16_8 gm_l3; /* r */
    gm_b16_8 gm_l4; /* r */
    GM_STACK_CHECK(&F, 491u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    {
        {
            {
                gm_b16_8 t6 = gm_l0;
                gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)gm_csu9mkbsfpo));
                gm_f_strip_prefix_b4949s8((void *)&gm_l5, t6, t7);
            }
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
            gm_l1 = t9;
            {
                gm_b16_8 t10 = gm_l1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t10);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(0));
    gm_l2 = t11;
    {
        {
            gm_b16_8 t12 = gm_l0;
            gm_b16_8 t13;
            GM_ST(void *, (uint8_t *)&t13, (void *)(gm_soa9mnl4ahjud));
            GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(7));
            gm_f_strip_prefix_b4949s8((void *)&gm_l6, t12, t13);
            uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
            if (!t14) {
                goto gm_lb4;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
            gm_l3 = t15;
            gm_b16_8 t16 = gm_l3;
            gm_l2 = t16;
            goto gm_lb3;
        }
gm_lb4:;
        gm_b16_8 t17 = gm_l0;
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s1oiqt105ulvb));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(19));
        gm_f_strip_prefix_b4949s8((void *)&gm_l7, t17, t18);
        uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
        if (t19) {
            gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
            gm_l4 = t20;
        } else {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
        gm_b16_8 t21 = gm_l4;
        gm_tnpifv20irnph t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t21);
        gm_b16_8 t23 = gm_f_format_69nn7l3((void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        gm_l2 = t24;
    }
gm_lb3:;
    gm_b16_8 t25 = gm_l2;
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_so0h0lkl6bp4l));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(38));
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(0));
    gm_b16_8 t28 = gm_f_replace_alloc_t7hndlq((void *)NULL, cx, NULL, t25, t26, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t29);
    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
inline __attribute__((aligned(4))) void gm_f_external_f65nm8q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_external_f65nm8q F;
    gm_b16_8 gm_l0; /* line */
    gm_b16_8 gm_l1; /* r */
    gm_b16_8 gm_l2; /* rest */
    gm_b16_8 gm_l3; /* r */
    gm_b16_8 gm_l4; /* r */
    GM_STACK_CHECK(&F, 491u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    {
        {
            {
                gm_b16_8 t6 = gm_l0;
                gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)gm_csu9mkbsfpo));
                gm_f_strip_prefix_b4949s8((void *)&gm_l5, t6, t7);
            }
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
            gm_l1 = t9;
            {
                gm_b16_8 t10 = gm_l1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t10);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(0));
    gm_l2 = t11;
    {
        {
            gm_b16_8 t12 = gm_l0;
            gm_b16_8 t13;
            GM_ST(void *, (uint8_t *)&t13, (void *)(gm_soa9mnl4ahjud));
            GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(7));
            gm_f_strip_prefix_b4949s8((void *)&gm_l6, t12, t13);
            uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
            if (!t14) {
                goto gm_lb4;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
            gm_l3 = t15;
            gm_b16_8 t16 = gm_l3;
            gm_l2 = t16;
            goto gm_lb3;
        }
gm_lb4:;
        gm_b16_8 t17 = gm_l0;
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s1oiqt105ulvb));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(19));
        gm_f_strip_prefix_b4949s8((void *)&gm_l7, t17, t18);
        uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
        if (t19) {
            gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
            gm_l4 = t20;
        } else {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
        gm_b16_8 t21 = gm_l4;
        gm_tnpifv20irnph t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t21);
        gm_b16_8 t23 = gm_f_format_69nn7l3_sso7d0d((void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        gm_l2 = t24;
    }
gm_lb3:;
    gm_b16_8 t25 = gm_l2;
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_so0h0lkl6bp4l));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(38));
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(0));
    gm_b16_8 t28 = gm_f_replace_alloc_t7hndlq_sso7d0d((void *)NULL, cx, NULL, t25, t26, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t29);
    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
extern __attribute__((aligned(4))) uint8_t gm_f_fn_4i8p31t(void * a0, void * a1);
extern __attribute__((aligned(4))) uint8_t gm_f_fn_700i3dl(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_377ce2f(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_377ce2f F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    gm_t6j6smj7qoctu gm_l2; /* sd */
    GM_STACK_CHECK(&F, 412u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_ttu09lij36f8c gm_l6;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t6 = ((t5 == ((uint64_t)0ULL)));
            if (t6) {
                gm_l5 = ((uint8_t)1);
            } else {
                gm_b16_8 t7 = gm_l1;
                gm_b16_8 t8;
                GM_ST(void *, (uint8_t *)&t8, (void *)(gm_seccpktgmrevt));
                GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(1));
                uint8_t t9 = gm_f_starts_with_6vvt01e(t7, t8);
                gm_l5 = t9;
            }
            uint8_t t10 = gm_l5;
            if (t10) {
                gm_l4 = ((uint8_t)1);
            } else {
                gm_b16_8 t11 = gm_l1;
                gm_b16_8 t12;
                GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sasea0sobfkrs));
                GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(7));
                uint8_t t13 = gm_f_starts_with_6vvt01e(t11, t12);
                gm_l4 = t13;
            }
            uint8_t t14 = gm_l4;
            if (t14) {
                gm_l3 = ((uint8_t)1);
            } else {
                gm_b16_8 t15 = gm_l1;
                gm_b16_8 t16;
                GM_ST(void *, (uint8_t *)&t16, (void *)(gm_shv3ttlq9l359));
                GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(14));
                uint8_t t17 = gm_f_starts_with_6vvt01e(t15, t16);
                gm_l3 = t17;
            }
            uint8_t t18 = gm_l3;
            if (t18) {
                void * t19 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l9);
                gm_b16_8 t20 = gm_l1;
                gm_tnpifv20irnph t21;
                GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
                gm_b0_1 t22 = gm_f_write_cdouvhd((void *)NULL, cx, NULL, t19, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            gm_b16_8 t23 = gm_l1;
            gm_f_split_static_data_pn7mpmr((void *)&gm_l6, (void *)NULL, cx, NULL, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l6))[32] != 0);
            if (t24) {
                memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l6), 32);
            } else {
                gm_ttu09lij36f8c t25;
                memset(&t25, 0, sizeof t25);
                uint8_t t26 = 0;
                ((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->ret = t25;
                gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t26;
                goto gm_lad;
            }
            void * t27 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l9);
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_tnpifv20irnph t29;
            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t28);
            gm_b0_1 t30 = gm_f_write_cdouvhd((void *)NULL, cx, NULL, t27, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t31 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l10);
            gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 16));
            gm_tnpifv20irnph t33;
            GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t32);
            gm_b0_1 t34 = gm_f_write_cdouvhd((void *)NULL, cx, NULL, t31, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 152, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_377ce2f_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_377ce2f F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    gm_t6j6smj7qoctu gm_l2; /* sd */
    GM_STACK_CHECK(&F, 412u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_ttu09lij36f8c gm_l6;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t6 = ((t5 == ((uint64_t)0ULL)));
            if (t6) {
                gm_l5 = ((uint8_t)1);
            } else {
                gm_b16_8 t7 = gm_l1;
                gm_b16_8 t8;
                GM_ST(void *, (uint8_t *)&t8, (void *)(gm_seccpktgmrevt));
                GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(1));
                uint8_t t9 = gm_f_starts_with_6vvt01e(t7, t8);
                gm_l5 = t9;
            }
            uint8_t t10 = gm_l5;
            if (t10) {
                gm_l4 = ((uint8_t)1);
            } else {
                gm_b16_8 t11 = gm_l1;
                gm_b16_8 t12;
                GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sasea0sobfkrs));
                GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(7));
                uint8_t t13 = gm_f_starts_with_6vvt01e(t11, t12);
                gm_l4 = t13;
            }
            uint8_t t14 = gm_l4;
            if (t14) {
                gm_l3 = ((uint8_t)1);
            } else {
                gm_b16_8 t15 = gm_l1;
                gm_b16_8 t16;
                GM_ST(void *, (uint8_t *)&t16, (void *)(gm_shv3ttlq9l359));
                GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(14));
                uint8_t t17 = gm_f_starts_with_6vvt01e(t15, t16);
                gm_l3 = t17;
            }
            uint8_t t18 = gm_l3;
            if (t18) {
                void * t19 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l9);
                gm_b16_8 t20 = gm_l1;
                gm_tnpifv20irnph t21;
                GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
                gm_b0_1 t22 = gm_f_write_cdouvhd_sso7d0d((void *)NULL, cx, NULL, t19, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            gm_b16_8 t23 = gm_l1;
            gm_f_split_static_data_pn7mpmr_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l6))[32] != 0);
            if (t24) {
                memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l6), 32);
            } else {
                gm_ttu09lij36f8c t25;
                memset(&t25, 0, sizeof t25);
                uint8_t t26 = 0;
                ((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->ret = t25;
                gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t26;
                goto gm_lad;
            }
            void * t27 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l9);
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_tnpifv20irnph t29;
            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t28);
            gm_b0_1 t30 = gm_f_write_cdouvhd_sso7d0d((void *)NULL, cx, NULL, t27, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t31 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l10);
            gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 16));
            gm_tnpifv20irnph t33;
            GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t32);
            gm_b0_1 t34 = gm_f_write_cdouvhd_sso7d0d((void *)NULL, cx, NULL, t31, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 152, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_4t65pq2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_4t65pq2 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    gm_b16_8 gm_l2; /* name */
    gm_t6j6smj7qoctu gm_l3; /* p */
    GM_STACK_CHECK(&F, 407u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    uint8_t gm_l5;
    gm_ttsm01t0d8srg gm_l6;
    gm_b16_8 gm_l7;
    gm_th2lqbo77pvsc gm_l8;
    {
        {
            gm_b16_8 t9 = gm_l0;
            gm_l1 = t9;
            {
                {
                    {
                        gm_b16_8 t10 = gm_l1;
                        gm_f_c_fn_name_77uspqp((void *)&gm_l4, t10);
                    }
                    uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
                    if (!t11) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                    gm_l2 = t12;
                    void * t13 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l3);
                    gm_b16_8 t14 = gm_l2;
                    gm_ttsm01t0d8srg t15 = gm_f_get_ece4opn(t13, t14);
                    gm_l6 = t15;
                    {
                        {
                            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l6))[0] != 0);
                            if (t16) {
                                goto gm_lb6;
                            }
                            gm_l5 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            gm_l5 = ((uint8_t)1);
                            goto gm_lb5;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 144, 40);
                    }
gm_lb5:;
                    uint8_t t17 = gm_l5;
                    if (!t17) {
                        goto gm_lb4;
                    }
                    {
                        gm_b16_8 t18 = gm_l1;
                        gm_f_proto_inline_pair_2n1pla4((void *)&gm_l3, (void *)NULL, cx, NULL, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t19 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l9);
                    gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_tnpifv20irnph t21;
                    GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
                    gm_b0_1 t22 = gm_f_write_cdouvhd((void *)NULL, cx, NULL, t19, t21);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t23 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l11);
                    gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 16));
                    gm_tnpifv20irnph t25;
                    GM_ST(gm_b16_8, ((uint8_t *)&t25 + 0), t24);
                    gm_b0_1 t26 = gm_f_write_cdouvhd((void *)NULL, cx, NULL, t23, t25);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            void * t27 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l9);
            gm_b16_8 t28 = gm_l1;
            gm_f_external_f65nm8q((void *)&gm_l8, (void *)NULL, cx, NULL, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
            if (t29) {
                gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                gm_l7 = t30;
            } else {
                gm_b16_8 t31 = gm_l1;
                gm_l7 = t31;
            }
            gm_b16_8 t32 = gm_l7;
            gm_tnpifv20irnph t33;
            GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t32);
            gm_b0_1 t34 = gm_f_write_cdouvhd((void *)NULL, cx, NULL, t27, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 143, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_4t65pq2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_4t65pq2 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    gm_b16_8 gm_l2; /* name */
    gm_t6j6smj7qoctu gm_l3; /* p */
    GM_STACK_CHECK(&F, 407u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    uint8_t gm_l5;
    gm_ttsm01t0d8srg gm_l6;
    gm_b16_8 gm_l7;
    gm_th2lqbo77pvsc gm_l8;
    {
        {
            gm_b16_8 t9 = gm_l0;
            gm_l1 = t9;
            {
                {
                    {
                        gm_b16_8 t10 = gm_l1;
                        gm_f_c_fn_name_77uspqp((void *)&gm_l4, t10);
                    }
                    uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
                    if (!t11) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                    gm_l2 = t12;
                    void * t13 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l3);
                    gm_b16_8 t14 = gm_l2;
                    gm_ttsm01t0d8srg t15 = gm_f_get_ece4opn(t13, t14);
                    gm_l6 = t15;
                    {
                        {
                            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l6))[0] != 0);
                            if (t16) {
                                goto gm_lb6;
                            }
                            gm_l5 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            gm_l5 = ((uint8_t)1);
                            goto gm_lb5;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 144, 40);
                    }
gm_lb5:;
                    uint8_t t17 = gm_l5;
                    if (!t17) {
                        goto gm_lb4;
                    }
                    {
                        gm_b16_8 t18 = gm_l1;
                        gm_f_proto_inline_pair_2n1pla4_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t19 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l9);
                    gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_tnpifv20irnph t21;
                    GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
                    gm_b0_1 t22 = gm_f_write_cdouvhd_sso7d0d((void *)NULL, cx, NULL, t19, t21);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t23 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l11);
                    gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 16));
                    gm_tnpifv20irnph t25;
                    GM_ST(gm_b16_8, ((uint8_t *)&t25 + 0), t24);
                    gm_b0_1 t26 = gm_f_write_cdouvhd_sso7d0d((void *)NULL, cx, NULL, t23, t25);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            void * t27 = (void *)((uint8_t *)&((struct gm_fr_split_shared_a91530r *)((&F.h)->up))->l9);
            gm_b16_8 t28 = gm_l1;
            gm_f_external_f65nm8q_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
            if (t29) {
                gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                gm_l7 = t30;
            } else {
                gm_b16_8 t31 = gm_l1;
                gm_l7 = t31;
            }
            gm_b16_8 t32 = gm_l7;
            gm_tnpifv20irnph t33;
            GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t32);
            gm_b0_1 t34 = gm_f_write_cdouvhd_sso7d0d((void *)NULL, cx, NULL, t27, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 143, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_6ngvuvq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_6ngvuvq F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    uint64_t gm_l2; /* end */
    gm_b16_8 gm_l3; /* t */
    GM_STACK_CHECK(&F, 492u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    {
        {
            gm_b16_8 t8 = gm_l0;
            gm_l1 = t8;
            uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l4));
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t r11; bool o12 = __builtin_add_overflow(t9, t10, &r11);
            if (o12) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 399, 16);
            uint64_t t13 = r11;
            gm_l2 = t13;
            uint64_t t14 = gm_l2;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l0) + 8));
            uint8_t t16 = (t14 < t15);
            if (t16) {
                uint64_t t17 = gm_l2;
                uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
                if (o19) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 400, 29);
                uint64_t t20 = r18;
                gm_l2 = t20;
            }
            {
                {
                    int32_t t21 = GM_LD(int32_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l3));
                    uint8_t t22 = ((t21 == ((int32_t)0LL)));
                    if (!t22) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t23 = gm_l1;
                    gm_b16_8 t24;
                    GM_ST(void *, (uint8_t *)&t24, (void *)(gm_seccpktgmrevt));
                    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(1));
                    uint8_t t25 = gm_f_starts_with_6vvt01e(t23, t24);
                    if (!t25) {
                        goto gm_lb4;
                    }
                    void * t26 = (void *)((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l1);
                    void * t27 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l0));
                    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l0) + 8));
                    uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l2));
                    uint64_t t30 = gm_l2;
                    uint64_t t31 = (uintptr_t)t29;
                    uint64_t t32 = (uintptr_t)t30;
                    if (t31 > t32 || t32 > (uintptr_t)t28) gm_trap_slice(t31, t32, t28, gm_srccfhjr4r9mdef, 402, 24);
                    uint64_t t33 = ((uintptr_t)t30) - (uintptr_t)t29;
                    gm_b16_8 t34;
                    GM_ST(void *, (uint8_t *)&t34, (void *)(((uint8_t *)t27 + (uintptr_t)t29 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(t33));
                    gm_b0_1 t35 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t26, t34);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t36 = gm_l2;
                    GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l2), t36);
                    uint64_t t37 = gm_l2;
                    GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l4), t37);
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            int32_t t38 = GM_LD(int32_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l3));
            gm_b16_8 t39 = gm_l1;
            int32_t t40 = gm_f_brace_balance_aofv41t(t39);
            int32_t r41; bool o42 = __builtin_add_overflow(t38, t40, &r41);
            if (o42) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 407, 9);
            int32_t t43 = r41;
            GM_ST(int32_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l3), t43);
            gm_b16_8 t44 = gm_l1;
            gm_b16_8 t45 = gm_f_trim_end_6sjv6rg(t44);
            gm_l3 = t45;
            {
                {
                    int32_t t46 = GM_LD(int32_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l3));
                    uint8_t t47 = (t46 <= ((int32_t)0LL));
                    if (!t47) {
                        goto gm_lb6;
                    }
                    gm_b16_8 t48 = gm_l3;
                    gm_b16_8 t49;
                    GM_ST(void *, (uint8_t *)&t49, (void *)(gm_spod3tmkh25up));
                    GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(1));
                    uint8_t t50 = gm_f_ends_with_biriu5l(t48, t49);
                    if (t50) {
                        gm_l4 = ((uint8_t)1);
                    } else {
                        gm_b16_8 t51 = gm_l3;
                        gm_b16_8 t52;
                        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s2cuflhqkkuaq));
                        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(1));
                        uint8_t t53 = gm_f_ends_with_biriu5l(t51, t52);
                        gm_l4 = t53;
                    }
                    uint8_t t54 = gm_l4;
                    if (!t54) {
                        goto gm_lb6;
                    }
                    void * t55 = (void *)((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l1);
                    void * t56 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l0));
                    uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l0) + 8));
                    uint64_t t58 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l2));
                    uint64_t t59 = gm_l2;
                    uint64_t t60 = (uintptr_t)t58;
                    uint64_t t61 = (uintptr_t)t59;
                    if (t60 > t61 || t61 > (uintptr_t)t57) gm_trap_slice(t60, t61, t57, gm_srccfhjr4r9mdef, 410, 24);
                    uint64_t t62 = ((uintptr_t)t59) - (uintptr_t)t58;
                    gm_b16_8 t63;
                    GM_ST(void *, (uint8_t *)&t63, (void *)(((uint8_t *)t56 + (uintptr_t)t58 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(t62));
                    gm_b0_1 t64 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t55, t63);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t65 = gm_l2;
                    GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l2), t65);
                    GM_ST(int32_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l3), ((int32_t)0LL));
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t66 = gm_l2;
            GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l4), t66);
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 398, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_6ngvuvq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_6ngvuvq F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    uint64_t gm_l2; /* end */
    gm_b16_8 gm_l3; /* t */
    GM_STACK_CHECK(&F, 492u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    {
        {
            gm_b16_8 t8 = gm_l0;
            gm_l1 = t8;
            uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l4));
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t r11; bool o12 = __builtin_add_overflow(t9, t10, &r11);
            if (o12) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 399, 16);
            uint64_t t13 = r11;
            gm_l2 = t13;
            uint64_t t14 = gm_l2;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l0) + 8));
            uint8_t t16 = (t14 < t15);
            if (t16) {
                uint64_t t17 = gm_l2;
                uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
                if (o19) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 400, 29);
                uint64_t t20 = r18;
                gm_l2 = t20;
            }
            {
                {
                    int32_t t21 = GM_LD(int32_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l3));
                    uint8_t t22 = ((t21 == ((int32_t)0LL)));
                    if (!t22) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t23 = gm_l1;
                    gm_b16_8 t24;
                    GM_ST(void *, (uint8_t *)&t24, (void *)(gm_seccpktgmrevt));
                    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(1));
                    uint8_t t25 = gm_f_starts_with_6vvt01e(t23, t24);
                    if (!t25) {
                        goto gm_lb4;
                    }
                    void * t26 = (void *)((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l1);
                    void * t27 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l0));
                    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l0) + 8));
                    uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l2));
                    uint64_t t30 = gm_l2;
                    uint64_t t31 = (uintptr_t)t29;
                    uint64_t t32 = (uintptr_t)t30;
                    if (t31 > t32 || t32 > (uintptr_t)t28) gm_trap_slice(t31, t32, t28, gm_srccfhjr4r9mdef, 402, 24);
                    uint64_t t33 = ((uintptr_t)t30) - (uintptr_t)t29;
                    gm_b16_8 t34;
                    GM_ST(void *, (uint8_t *)&t34, (void *)(((uint8_t *)t27 + (uintptr_t)t29 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(t33));
                    gm_b0_1 t35 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t26, t34);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t36 = gm_l2;
                    GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l2), t36);
                    uint64_t t37 = gm_l2;
                    GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l4), t37);
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            int32_t t38 = GM_LD(int32_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l3));
            gm_b16_8 t39 = gm_l1;
            int32_t t40 = gm_f_brace_balance_aofv41t(t39);
            int32_t r41; bool o42 = __builtin_add_overflow(t38, t40, &r41);
            if (o42) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 407, 9);
            int32_t t43 = r41;
            GM_ST(int32_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l3), t43);
            gm_b16_8 t44 = gm_l1;
            gm_b16_8 t45 = gm_f_trim_end_6sjv6rg(t44);
            gm_l3 = t45;
            {
                {
                    int32_t t46 = GM_LD(int32_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l3));
                    uint8_t t47 = (t46 <= ((int32_t)0LL));
                    if (!t47) {
                        goto gm_lb6;
                    }
                    gm_b16_8 t48 = gm_l3;
                    gm_b16_8 t49;
                    GM_ST(void *, (uint8_t *)&t49, (void *)(gm_spod3tmkh25up));
                    GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(1));
                    uint8_t t50 = gm_f_ends_with_biriu5l(t48, t49);
                    if (t50) {
                        gm_l4 = ((uint8_t)1);
                    } else {
                        gm_b16_8 t51 = gm_l3;
                        gm_b16_8 t52;
                        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s2cuflhqkkuaq));
                        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(1));
                        uint8_t t53 = gm_f_ends_with_biriu5l(t51, t52);
                        gm_l4 = t53;
                    }
                    uint8_t t54 = gm_l4;
                    if (!t54) {
                        goto gm_lb6;
                    }
                    void * t55 = (void *)((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l1);
                    void * t56 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l0));
                    uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l0) + 8));
                    uint64_t t58 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l2));
                    uint64_t t59 = gm_l2;
                    uint64_t t60 = (uintptr_t)t58;
                    uint64_t t61 = (uintptr_t)t59;
                    if (t60 > t61 || t61 > (uintptr_t)t57) gm_trap_slice(t60, t61, t57, gm_srccfhjr4r9mdef, 410, 24);
                    uint64_t t62 = ((uintptr_t)t59) - (uintptr_t)t58;
                    gm_b16_8 t63;
                    GM_ST(void *, (uint8_t *)&t63, (void *)(((uint8_t *)t56 + (uintptr_t)t58 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(t62));
                    gm_b0_1 t64 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t55, t63);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t65 = gm_l2;
                    GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l2), t65);
                    GM_ST(int32_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l3), ((int32_t)0LL));
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t66 = gm_l2;
            GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_decl_items_l330ksi *)((&F.h)->up))->l4), t66);
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 398, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_bqaplsh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_bqaplsh F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    gm_b16_8 gm_l2; /* name */
    gm_t6j6smj7qoctu gm_l3; /* p */
    uint64_t gm_l4; /* k */
    gm_b16_8 gm_l5; /* d */
    GM_STACK_CHECK(&F, 911u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l6;
    uint8_t gm_l7;
    gm_tf5srh4mp4b3i gm_l8;
    gm_tf5srh4mp4b3i gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    {
        {
            gm_b16_8 t9 = gm_l0;
            gm_l1 = t9;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
            if (t11) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l1;
                        gm_f_c_fn_name_77uspqp((void *)&gm_l6, t12);
                    }
                    uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
                    if (!t13) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                    gm_l2 = t14;
                    void * t15 = (void *)((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l2);
                    gm_b16_8 t16 = gm_l2;
                    gm_tf5srh4mp4b3i t17 = gm_f_get_espvf96(t15, t16);
                    gm_l8 = t17;
                    {
                        {
                            uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                            if (t18) {
                                goto gm_lb6;
                            }
                            gm_l7 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            gm_l7 = ((uint8_t)1);
                            goto gm_lb5;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 571, 40);
                    }
gm_lb5:;
                    uint8_t t19 = gm_l7;
                    if (!t19) {
                        goto gm_lb4;
                    }
                    {
                        gm_b16_8 t20 = gm_l1;
                        gm_f_proto_inline_pair_2n1pla4((void *)&gm_l3, (void *)NULL, cx, NULL, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t21 = (void *)((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l1);
                        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                        gm_tnpifv20irnph t23;
                        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t22);
                        gm_b16_8 t24 = gm_f_format_uaq30dv((void *)NULL, cx, NULL, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
                        gm_b16_8 t26 = gm_l2;
                        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                        gm_b16_8 t28 = gm_f_gm_names_6ner0lu((void *)NULL, cx, NULL, t27);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t84tkl8vf34ko t29;
                        GM_ST(uint8_t, (uint8_t *)&t29 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t29 + 50, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t25);
                        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 16), t26);
                        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 32), t28);
                        GM_ST(uint8_t, ((uint8_t *)&t29 + 48), ((uint8_t)2ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t29 + 52), ((uint32_t)0ULL));
                        gm_b0_1 t30 = gm_f_push_rda4o9n((void *)NULL, cx, NULL, t21, &t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t31 = (void *)((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l2);
                    gm_b16_8 t32 = gm_l2;
                    gm_tf5srh4mp4b3i t33 = gm_f_get_espvf96(t31, t32);
                    gm_l9 = t33;
                    uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
                    if (t34) {
                        uint64_t t35 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                        gm_l4 = t35;
                    } else {
                        gm_trap("reached `@unreachable()`", gm_srccfhjr4r9mdef, 574, 44);
                    }
                    {
                        void * t36 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l15));
                        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l15) + 8));
                        uint64_t t38 = gm_l4;
                        if ((uintptr_t)t38 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t38, t37, gm_srccfhjr4r9mdef, 575, 13);
                        void * t39 = (void *)(((uint8_t *)t36) + (uintptr_t)t38 * 40);
                        gm_b16_8 t40 = gm_l2;
                        gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 16));
                        gm_tnpifv20irnph t42;
                        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t41);
                        gm_b16_8 t43 = gm_f_format_uaq30dv((void *)NULL, cx, NULL, t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
                        gm_t6j6smj7qoctu t45;
                        GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t40);
                        GM_ST(gm_b16_8, ((uint8_t *)&t45 + 16), t44);
                        gm_b0_1 t46 = gm_f_push_0ek3ea4((void *)NULL, cx, NULL, t39, &t45);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                gm_b16_8 t47 = gm_l1;
                gm_f_external_f65nm8q((void *)&gm_l10, (void *)NULL, cx, NULL, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (t48) {
                gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l5 = t49;
            } else {
                gm_b16_8 t50 = gm_l1;
                gm_l5 = t50;
            }
            {
                void * t51 = (void *)((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l1);
                gm_b16_8 t52 = gm_l5;
                gm_tnpifv20irnph t53;
                GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t52);
                gm_b16_8 t54 = gm_f_format_uaq30dv((void *)NULL, cx, NULL, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
                gm_b16_8 t56 = gm_l5;
                gm_b16_8 t57 = gm_f_declared_name_hovvm2b(t56);
                gm_b16_8 t58 = gm_l5;
                gm_b16_8 t59 = gm_f_gm_names_6ner0lu((void *)NULL, cx, NULL, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t84tkl8vf34ko t60;
                GM_ST(uint8_t, (uint8_t *)&t60 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t60 + 50, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t55);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 16), t57);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 32), t59);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 48), ((uint8_t)2ULL));
                GM_ST(uint32_t, ((uint8_t *)&t60 + 52), ((uint32_t)0ULL));
                gm_b0_1 t61 = gm_f_push_rda4o9n((void *)NULL, cx, NULL, t51, &t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 569, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_bqaplsh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_bqaplsh F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    gm_b16_8 gm_l2; /* name */
    gm_t6j6smj7qoctu gm_l3; /* p */
    uint64_t gm_l4; /* k */
    gm_b16_8 gm_l5; /* d */
    GM_STACK_CHECK(&F, 911u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l6;
    uint8_t gm_l7;
    gm_tf5srh4mp4b3i gm_l8;
    gm_tf5srh4mp4b3i gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    {
        {
            gm_b16_8 t9 = gm_l0;
            gm_l1 = t9;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
            if (t11) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                {
                    {
                        gm_b16_8 t12 = gm_l1;
                        gm_f_c_fn_name_77uspqp((void *)&gm_l6, t12);
                    }
                    uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
                    if (!t13) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                    gm_l2 = t14;
                    void * t15 = (void *)((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l2);
                    gm_b16_8 t16 = gm_l2;
                    gm_tf5srh4mp4b3i t17 = gm_f_get_espvf96(t15, t16);
                    gm_l8 = t17;
                    {
                        {
                            uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                            if (t18) {
                                goto gm_lb6;
                            }
                            gm_l7 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            gm_l7 = ((uint8_t)1);
                            goto gm_lb5;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 571, 40);
                    }
gm_lb5:;
                    uint8_t t19 = gm_l7;
                    if (!t19) {
                        goto gm_lb4;
                    }
                    {
                        gm_b16_8 t20 = gm_l1;
                        gm_f_proto_inline_pair_2n1pla4_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t21 = (void *)((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l1);
                        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                        gm_tnpifv20irnph t23;
                        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t22);
                        gm_b16_8 t24 = gm_f_format_uaq30dv_sso7d0d((void *)NULL, cx, NULL, t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
                        gm_b16_8 t26 = gm_l2;
                        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                        gm_b16_8 t28 = gm_f_gm_names_6ner0lu_sso7d0d((void *)NULL, cx, NULL, t27);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t84tkl8vf34ko t29;
                        GM_ST(uint8_t, (uint8_t *)&t29 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t29 + 50, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t25);
                        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 16), t26);
                        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 32), t28);
                        GM_ST(uint8_t, ((uint8_t *)&t29 + 48), ((uint8_t)2ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t29 + 52), ((uint32_t)0ULL));
                        gm_b0_1 t30 = gm_f_push_rda4o9n_sso7d0d((void *)NULL, cx, NULL, t21, &t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t31 = (void *)((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l2);
                    gm_b16_8 t32 = gm_l2;
                    gm_tf5srh4mp4b3i t33 = gm_f_get_espvf96(t31, t32);
                    gm_l9 = t33;
                    uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
                    if (t34) {
                        uint64_t t35 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                        gm_l4 = t35;
                    } else {
                        gm_trap("reached `@unreachable()`", gm_srccfhjr4r9mdef, 574, 44);
                    }
                    {
                        void * t36 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l15));
                        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l15) + 8));
                        uint64_t t38 = gm_l4;
                        if ((uintptr_t)t38 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t38, t37, gm_srccfhjr4r9mdef, 575, 13);
                        void * t39 = (void *)(((uint8_t *)t36) + (uintptr_t)t38 * 40);
                        gm_b16_8 t40 = gm_l2;
                        gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 16));
                        gm_tnpifv20irnph t42;
                        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t41);
                        gm_b16_8 t43 = gm_f_format_uaq30dv_sso7d0d((void *)NULL, cx, NULL, t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
                        gm_t6j6smj7qoctu t45;
                        GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t40);
                        GM_ST(gm_b16_8, ((uint8_t *)&t45 + 16), t44);
                        gm_b0_1 t46 = gm_f_push_0ek3ea4_sso7d0d((void *)NULL, cx, NULL, t39, &t45);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                gm_b16_8 t47 = gm_l1;
                gm_f_external_f65nm8q_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (t48) {
                gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l5 = t49;
            } else {
                gm_b16_8 t50 = gm_l1;
                gm_l5 = t50;
            }
            {
                void * t51 = (void *)((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l1);
                gm_b16_8 t52 = gm_l5;
                gm_tnpifv20irnph t53;
                GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t52);
                gm_b16_8 t54 = gm_f_format_uaq30dv_sso7d0d((void *)NULL, cx, NULL, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
                gm_b16_8 t56 = gm_l5;
                gm_b16_8 t57 = gm_f_declared_name_hovvm2b(t56);
                gm_b16_8 t58 = gm_l5;
                gm_b16_8 t59 = gm_f_gm_names_6ner0lu_sso7d0d((void *)NULL, cx, NULL, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t84tkl8vf34ko t60;
                GM_ST(uint8_t, (uint8_t *)&t60 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t60 + 50, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t55);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 16), t57);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 32), t59);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 48), ((uint8_t)2ULL));
                GM_ST(uint32_t, ((uint8_t *)&t60 + 52), ((uint32_t)0ULL));
                gm_b0_1 t61 = gm_f_push_rda4o9n_sso7d0d((void *)NULL, cx, NULL, t51, &t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 569, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_mjh4l2m(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_mjh4l2m F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    GM_STACK_CHECK_SHALLOW(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            gm_b16_8 t6;
            GM_ST(void *, (uint8_t *)&t6, (void *)(gm_seccpktgmrevt));
            GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(1));
            uint8_t t7 = gm_f_starts_with_6vvt01e(t5, t6);
            uint8_t t8 = (uint8_t)!t7;
            if (t8) {
                uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_code_bytes_u2ir6qv *)((&F.h)->up))->l1));
                uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
                if (o12) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 227, 45);
                uint64_t t13 = r11;
                uint64_t r14; bool o15 = __builtin_add_overflow(t9, t13, &r14);
                if (o15) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 227, 40);
                uint64_t t16 = r14;
                GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_code_bytes_u2ir6qv *)((&F.h)->up))->l1), t16);
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 226, 5);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_piee3rm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_piee3rm F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    uint8_t gm_l2; /* rank */
    gm_t6j6smj7qoctu gm_l3; /* sd */
    gm_b16_8 gm_l4; /* name */
    GM_STACK_CHECK(&F, 821u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    uint8_t gm_l6;
    gm_ttu09lij36f8c gm_l7;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t6 = ((t5 == ((uint64_t)0ULL)));
            if (t6) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            gm_b16_8 t7 = gm_l1;
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_seccpktgmrevt));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(1));
            uint8_t t9 = gm_f_starts_with_6vvt01e(t7, t8);
            if (t9) {
                gm_l6 = ((uint8_t)1);
            } else {
                gm_b16_8 t10 = gm_l1;
                gm_b16_8 t11;
                GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sasea0sobfkrs));
                GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(7));
                uint8_t t12 = gm_f_starts_with_6vvt01e(t10, t11);
                gm_l6 = t12;
            }
            uint8_t t13 = gm_l6;
            if (t13) {
                gm_l5 = ((uint8_t)1);
            } else {
                gm_b16_8 t14 = gm_l1;
                gm_b16_8 t15;
                GM_ST(void *, (uint8_t *)&t15, (void *)(gm_shv3ttlq9l359));
                GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(14));
                uint8_t t16 = gm_f_starts_with_6vvt01e(t14, t15);
                gm_l5 = t16;
            }
            uint8_t t17 = gm_l5;
            if (t17) {
                gm_b16_8 t18 = gm_l1;
                gm_b16_8 t19;
                GM_ST(void *, (uint8_t *)&t19, (void *)(gm_shv3ttlq9l359));
                GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(14));
                uint8_t t20 = gm_f_starts_with_6vvt01e(t18, t19);
                if (t20) {
                    gm_l2 = ((uint8_t)4ULL);
                } else {
                    gm_l2 = ((uint8_t)3ULL);
                }
                void * t21 = (void *)((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l1);
                gm_b16_8 t22 = gm_l1;
                gm_tnpifv20irnph t23;
                GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t22);
                gm_b16_8 t24 = gm_f_format_uaq30dv((void *)NULL, cx, NULL, t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
                gm_b16_8 t26 = gm_l1;
                gm_b16_8 t27 = gm_f_declared_name_hovvm2b(t26);
                gm_b16_8 t28 = gm_l1;
                gm_b16_8 t29 = gm_f_gm_names_6ner0lu((void *)NULL, cx, NULL, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t30 = gm_l2;
                gm_t84tkl8vf34ko t31;
                GM_ST(uint8_t, (uint8_t *)&t31 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t31 + 50, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t25);
                GM_ST(gm_b16_8, ((uint8_t *)&t31 + 16), t27);
                GM_ST(gm_b16_8, ((uint8_t *)&t31 + 32), t29);
                GM_ST(uint8_t, ((uint8_t *)&t31 + 48), t30);
                GM_ST(uint32_t, ((uint8_t *)&t31 + 52), ((uint32_t)0ULL));
                gm_b0_1 t32 = gm_f_push_rda4o9n((void *)NULL, cx, NULL, t21, &t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                gm_b16_8 t33 = gm_l1;
                gm_f_split_static_data_pn7mpmr((void *)&gm_l7, (void *)NULL, cx, NULL, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l7))[32] != 0);
            if (t34) {
                memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l7), 32);
            } else {
                gm_ttu09lij36f8c t35;
                memset(&t35, 0, sizeof t35);
                uint8_t t36 = 0;
                ((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->ret = t35;
                gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t36;
                goto gm_lad;
            }
            gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_b16_8 t38 = gm_f_declared_name_hovvm2b(t37);
            gm_l4 = t38;
            {
                void * t39 = (void *)((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l1);
                gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_tnpifv20irnph t41;
                GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t40);
                gm_b16_8 t42 = gm_f_format_uaq30dv((void *)NULL, cx, NULL, t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                gm_b16_8 t44 = gm_l4;
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_b16_8 t46 = gm_f_gm_names_6ner0lu((void *)NULL, cx, NULL, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t84tkl8vf34ko t47;
                GM_ST(uint8_t, (uint8_t *)&t47 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t47 + 50, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t43);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 16), t44);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 32), t46);
                GM_ST(uint8_t, ((uint8_t *)&t47 + 48), ((uint8_t)3ULL));
                GM_ST(uint32_t, ((uint8_t *)&t47 + 52), ((uint32_t)0ULL));
                gm_b0_1 t48 = gm_f_push_rda4o9n((void *)NULL, cx, NULL, t39, &t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t49 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l19));
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l19) + 8));
            gm_b16_8 t51 = gm_l4;
            uint64_t t52 = gm_f_hash64_apkb7bo(t51);
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srccfhjr4r9mdef, 595, 17);
            uint64_t t53 = (uint64_t)(t52 % ((uint64_t)16ULL));
            uint64_t t54 = (uint64_t)t53;
            if ((uintptr_t)t54 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t54, t50, gm_srccfhjr4r9mdef, 595, 9);
            void * t55 = (void *)(((uint8_t *)t49) + (uintptr_t)t54 * 40);
            gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 16));
            gm_b0_1 t57 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t55, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 585, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_piee3rm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_piee3rm F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    uint8_t gm_l2; /* rank */
    gm_t6j6smj7qoctu gm_l3; /* sd */
    gm_b16_8 gm_l4; /* name */
    GM_STACK_CHECK(&F, 821u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    uint8_t gm_l6;
    gm_ttu09lij36f8c gm_l7;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t6 = ((t5 == ((uint64_t)0ULL)));
            if (t6) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            gm_b16_8 t7 = gm_l1;
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_seccpktgmrevt));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(1));
            uint8_t t9 = gm_f_starts_with_6vvt01e(t7, t8);
            if (t9) {
                gm_l6 = ((uint8_t)1);
            } else {
                gm_b16_8 t10 = gm_l1;
                gm_b16_8 t11;
                GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sasea0sobfkrs));
                GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(7));
                uint8_t t12 = gm_f_starts_with_6vvt01e(t10, t11);
                gm_l6 = t12;
            }
            uint8_t t13 = gm_l6;
            if (t13) {
                gm_l5 = ((uint8_t)1);
            } else {
                gm_b16_8 t14 = gm_l1;
                gm_b16_8 t15;
                GM_ST(void *, (uint8_t *)&t15, (void *)(gm_shv3ttlq9l359));
                GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(14));
                uint8_t t16 = gm_f_starts_with_6vvt01e(t14, t15);
                gm_l5 = t16;
            }
            uint8_t t17 = gm_l5;
            if (t17) {
                gm_b16_8 t18 = gm_l1;
                gm_b16_8 t19;
                GM_ST(void *, (uint8_t *)&t19, (void *)(gm_shv3ttlq9l359));
                GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(14));
                uint8_t t20 = gm_f_starts_with_6vvt01e(t18, t19);
                if (t20) {
                    gm_l2 = ((uint8_t)4ULL);
                } else {
                    gm_l2 = ((uint8_t)3ULL);
                }
                void * t21 = (void *)((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l1);
                gm_b16_8 t22 = gm_l1;
                gm_tnpifv20irnph t23;
                GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t22);
                gm_b16_8 t24 = gm_f_format_uaq30dv_sso7d0d((void *)NULL, cx, NULL, t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
                gm_b16_8 t26 = gm_l1;
                gm_b16_8 t27 = gm_f_declared_name_hovvm2b(t26);
                gm_b16_8 t28 = gm_l1;
                gm_b16_8 t29 = gm_f_gm_names_6ner0lu_sso7d0d((void *)NULL, cx, NULL, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t30 = gm_l2;
                gm_t84tkl8vf34ko t31;
                GM_ST(uint8_t, (uint8_t *)&t31 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t31 + 50, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t25);
                GM_ST(gm_b16_8, ((uint8_t *)&t31 + 16), t27);
                GM_ST(gm_b16_8, ((uint8_t *)&t31 + 32), t29);
                GM_ST(uint8_t, ((uint8_t *)&t31 + 48), t30);
                GM_ST(uint32_t, ((uint8_t *)&t31 + 52), ((uint32_t)0ULL));
                gm_b0_1 t32 = gm_f_push_rda4o9n_sso7d0d((void *)NULL, cx, NULL, t21, &t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            {
                gm_b16_8 t33 = gm_l1;
                gm_f_split_static_data_pn7mpmr_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l7))[32] != 0);
            if (t34) {
                memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l7), 32);
            } else {
                gm_ttu09lij36f8c t35;
                memset(&t35, 0, sizeof t35);
                uint8_t t36 = 0;
                ((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->ret = t35;
                gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t36;
                goto gm_lad;
            }
            gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_b16_8 t38 = gm_f_declared_name_hovvm2b(t37);
            gm_l4 = t38;
            {
                void * t39 = (void *)((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l1);
                gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_tnpifv20irnph t41;
                GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t40);
                gm_b16_8 t42 = gm_f_format_uaq30dv_sso7d0d((void *)NULL, cx, NULL, t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                gm_b16_8 t44 = gm_l4;
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_b16_8 t46 = gm_f_gm_names_6ner0lu_sso7d0d((void *)NULL, cx, NULL, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t84tkl8vf34ko t47;
                GM_ST(uint8_t, (uint8_t *)&t47 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t47 + 50, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t43);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 16), t44);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 32), t46);
                GM_ST(uint8_t, ((uint8_t *)&t47 + 48), ((uint8_t)3ULL));
                GM_ST(uint32_t, ((uint8_t *)&t47 + 52), ((uint32_t)0ULL));
                gm_b0_1 t48 = gm_f_push_rda4o9n_sso7d0d((void *)NULL, cx, NULL, t39, &t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t49 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l19));
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_split_by_file_hgjqgsp *)((&F.h)->up))->l19) + 8));
            gm_b16_8 t51 = gm_l4;
            uint64_t t52 = gm_f_hash64_apkb7bo(t51);
            if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srccfhjr4r9mdef, 595, 17);
            uint64_t t53 = (uint64_t)(t52 % ((uint64_t)16ULL));
            uint64_t t54 = (uint64_t)t53;
            if ((uintptr_t)t54 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t54, t50, gm_srccfhjr4r9mdef, 595, 9);
            void * t55 = (void *)(((uint8_t *)t49) + (uintptr_t)t54 * 40);
            gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 16));
            gm_b0_1 t57 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t55, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 585, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vlsplip(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_vlsplip F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 164u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l2;
    {
        {
            gm_b16_8 t6 = gm_l0;
            gm_l1 = t6;
            {
                {
                    gm_b16_8 t7 = gm_l1;
                    gm_b16_8 t8 = gm_f_trim_fdrfe6i(t7);
                    gm_l2 = t8;
                    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint8_t t10 = (t9 > ((uint64_t)0ULL));
                    if (!t10) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t11 = gm_l1;
                    gm_b16_8 t12;
                    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_seccpktgmrevt));
                    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(1));
                    uint8_t t13 = gm_f_starts_with_6vvt01e(t11, t12);
                    uint8_t t14 = (uint8_t)!t13;
                    if (!t14) {
                        goto gm_lb4;
                    }
                    gm_th2lqbo77pvsc t15;
                    memset(&t15, 0, sizeof t15);
                    uint8_t t16 = 0;
                    ((struct gm_fr_items_of_q103oiv *)((&F.h)->up))->ret = t15;
                    gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t16;
                    goto gm_lad;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 362, 5);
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
__attribute__((aligned(4))) void gm_f_function_o2lv8g6(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_function_o2lv8g6 F;
    gm_b16_8 gm_l0; /* item */
    uint64_t gm_l1; /* start */
    gm_b16_8 gm_l2; /* pre */
    gm_b16_8 gm_l3; /* text */
    uint64_t gm_l4; /* first_end */
    gm_b16_8 gm_l5; /* first */
    gm_b16_8 gm_l6; /* def */
    gm_b16_8 gm_l7; /* ext */
    gm_b16_8 gm_l8; /* body */
    int32_t gm_l9; /* depth */
    gm_tf5srh4mp4b3i gm_l10; /* open */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    uint8_t gm_l14; /* c */
    uint64_t gm_l15; /* at */
    gm_b16_8 gm_l16; /* header */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint8_t gm_l19; /* c */
    GM_STACK_CHECK(&F, 1621u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    uint8_t gm_l22;
    gm_tf5srh4mp4b3i gm_l23;
    gm_b16_8 t16 = gm_l0;
    uint64_t t17 = gm_f_skip_directives_n5af81d(t16);
    gm_l1 = t17;
    void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t20 = gm_l1;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t19) gm_trap_slice(t21, t22, t19, gm_srccfhjr4r9mdef, 266, 12);
    uint64_t t23 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    gm_l2 = t24;
    void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t27 = gm_l1;
    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t29 = (uintptr_t)t27;
    uint64_t t30 = (uintptr_t)t28;
    if (t29 > t30 || t30 > (uintptr_t)t26) gm_trap_slice(t29, t30, t26, gm_srccfhjr4r9mdef, 267, 13);
    uint64_t t31 = ((uintptr_t)t28) - (uintptr_t)t27;
    gm_b16_8 t32;
    GM_ST(void *, (uint8_t *)&t32, (void *)(((uint8_t *)t25 + (uintptr_t)t27 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(t31));
    gm_l3 = t32;
    gm_b16_8 t33 = gm_l3;
    gm_b16_8 t34;
    GM_ST(void *, (uint8_t *)&t34, (void *)(gm_so514oj5nbhcu));
    GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(1));
    gm_tf5srh4mp4b3i t35 = gm_f_find_nab29co(t33, t34);
    gm_l20 = t35;
    uint8_t t36 = (uint8_t)((((uint8_t *)&gm_l20))[8] != 0);
    if (t36) {
        uint64_t t37 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
        gm_l4 = t37;
    } else {
        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        gm_l4 = t38;
    }
    void * t39 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t41 = gm_l4;
    uint64_t t42 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t43 = (uintptr_t)t41;
    if (t42 > t43 || t43 > (uintptr_t)t40) gm_trap_slice(t42, t43, t40, gm_srccfhjr4r9mdef, 269, 14);
    uint64_t t44 = ((uintptr_t)t41) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t45;
    GM_ST(void *, (uint8_t *)&t45, (void *)(((uint8_t *)t39 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(t44));
    gm_l5 = t45;
    gm_b16_8 t46 = gm_l0;
    gm_l6 = t46;
    {
        {
            {
                gm_b16_8 t47 = gm_l5;
                gm_f_external_f65nm8q((void *)&gm_l21, (void *)NULL, cx, NULL, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
            if (!t48) {
                goto gm_lb2;
            }
            gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
            gm_l7 = t49;
            {
                gm_b16_8 t50 = gm_l2;
                gm_b16_8 t51 = gm_l7;
                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t54 = gm_l4;
                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t56 = (uintptr_t)t54;
                uint64_t t57 = (uintptr_t)t55;
                if (t56 > t57 || t57 > (uintptr_t)t53) gm_trap_slice(t56, t57, t53, gm_srccfhjr4r9mdef, 272, 46);
                uint64_t t58 = ((uintptr_t)t55) - (uintptr_t)t54;
                gm_b16_8 t59;
                GM_ST(void *, (uint8_t *)&t59, (void *)(((uint8_t *)t52 + (uintptr_t)t54 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(t58));
                gm_tfeab279c16rr t60;
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t50);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 16), t51);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 32), t59);
                gm_b16_8 t61 = gm_f_format_dsta2ql((void *)NULL, cx, NULL, &t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
                gm_l6 = t62;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_b16_8 t63 = gm_l5;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_soa9mnl4ahjud));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(7));
        uint8_t t65 = gm_f_starts_with_6vvt01e(t63, t64);
        if (t65) {
            gm_l22 = ((uint8_t)1);
        } else {
            gm_b16_8 t66 = gm_l5;
            gm_b16_8 t67;
            GM_ST(void *, (uint8_t *)&t67, (void *)(gm_s1oiqt105ulvb));
            GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(19));
            uint8_t t68 = gm_f_starts_with_6vvt01e(t66, t67);
            gm_l22 = t68;
        }
        uint8_t t69 = gm_l22;
        if (t69) {
            memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
            goto gm_fdone;
        }
    }
gm_lb1:;
    void * t70 = GM_LD(void *, ((uint8_t *)&gm_l6));
    uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint64_t t74 = (uintptr_t)t72;
    uint64_t t75 = (uintptr_t)t73;
    if (t74 > t75 || t75 > (uintptr_t)t71) gm_trap_slice(t74, t75, t71, gm_srccfhjr4r9mdef, 277, 13);
    uint64_t t76 = ((uintptr_t)t73) - (uintptr_t)t72;
    gm_b16_8 t77;
    GM_ST(void *, (uint8_t *)&t77, (void *)(((uint8_t *)t70 + (uintptr_t)t72 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(t76));
    gm_l8 = t77;
    gm_l9 = ((int32_t)0LL);
    gm_tf5srh4mp4b3i t78;
    memset(&t78, 0, sizeof t78);
    gm_l10 = t78;
    gm_b16_8 t79 = gm_l8;
    gm_l11 = t79;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t80 = gm_l12;
            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t82 = (t80 < t81);
            if (!t82) {
                goto gm_lb3;
            }
            {
                uint64_t t83 = gm_l12;
                void * t84 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t86 = gm_l12;
                uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)t84) + (uintptr_t)t86 * 1));
                gm_tf5srh4mp4b3i t88;
                GM_ST(uint8_t, (uint8_t *)&t88 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t88 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t88 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t88 + 0), t83);
                GM_ST(uint8_t, ((uint8_t *)&t88 + 8), t87);
                gm_l23 = t88;
                {
                    {
                        uint64_t t89 = GM_LD(uint64_t, ((uint8_t *)&gm_l23));
                        gm_l13 = t89;
                        uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 8));
                        gm_l14 = t90;
                        uint8_t t91 = gm_l14;
                        uint8_t t92 = ((t91 == ((uint8_t)40ULL)));
                        if (t92) {
                            int32_t t93 = gm_l9;
                            int32_t r94; bool o95 = __builtin_add_overflow(t93, ((int32_t)1LL), &r94);
                            if (o95) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 282, 13);
                            int32_t t96 = r94;
                            gm_l9 = t96;
                        } else {
                            uint8_t t97 = gm_l14;
                            uint8_t t98 = ((t97 == ((uint8_t)41ULL)));
                            if (t98) {
                                int32_t t99 = gm_l9;
                                int32_t r100; bool o101 = __builtin_sub_overflow(t99, ((int32_t)1LL), &r100);
                                if (o101) gm_trap("integer overflow in `-`", gm_srccfhjr4r9mdef, 284, 13);
                                int32_t t102 = r100;
                                gm_l9 = t102;
                            } else {
                                {
                                    {
                                        uint8_t t103 = gm_l14;
                                        uint8_t t104 = ((t103 == ((uint8_t)123ULL)));
                                        if (!t104) {
                                            goto gm_lb9;
                                        }
                                        int32_t t105 = gm_l9;
                                        uint8_t t106 = ((t105 == ((int32_t)0LL)));
                                        if (!t106) {
                                            goto gm_lb9;
                                        }
                                        uint64_t t107 = gm_l13;
                                        gm_tf5srh4mp4b3i t108;
                                        GM_ST(uint8_t, (uint8_t *)&t108 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t108 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t108 + 12, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t108), t107);
                                        ((uint8_t *)&t108)[8] = 1;
                                        gm_l10 = t108;
                                        goto gm_lb3;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 280, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t109 = gm_l12;
            uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t110;
        }
    }
gm_lb3:;
    uint8_t t111 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
    if (t111) {
        uint64_t t112 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
        gm_l15 = t112;
    } else {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    void * t113 = GM_LD(void *, ((uint8_t *)&gm_l8));
    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
    uint64_t t115 = gm_l15;
    uint64_t t116 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t117 = (uintptr_t)t115;
    if (t116 > t117 || t117 > (uintptr_t)t114) gm_trap_slice(t116, t117, t114, gm_srccfhjr4r9mdef, 291, 28);
    uint64_t t118 = ((uintptr_t)t115) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t119;
    GM_ST(void *, (uint8_t *)&t119, (void *)(((uint8_t *)t113 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(t118));
    gm_b16_8 t120 = gm_f_trim_end_6sjv6rg(t119);
    gm_l16 = t120;
    gm_b16_8 t121 = gm_l16;
    gm_l17 = t121;
    gm_l18 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t122 = gm_l18;
            uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint8_t t124 = (t122 < t123);
            if (!t124) {
                goto gm_lb10;
            }
            {
                void * t125 = GM_LD(void *, ((uint8_t *)&gm_l17));
                uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint64_t t127 = gm_l18;
                {
                    {
                        uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)t125) + (uintptr_t)t127 * 1));
                        gm_l19 = t128;
                        uint8_t t129 = gm_l19;
                        gm_toh0ootodhjue t130;
                        GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)10ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t130 + 1), ((uint8_t)34ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t130 + 2), ((uint8_t)39ULL));
                        uint8_t t131 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 0, ((uint8_t *)&t129))) t131 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 1, ((uint8_t *)&t129))) t131 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 2, ((uint8_t *)&t129))) t131 = 1;
                        uint8_t t132 = (uint8_t)(t131);
                        if (t132) {
                            memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
                            goto gm_fdone;
                        }
                        goto gm_lb13;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 292, 5);
                }
gm_lb13:;
            }
gm_lb12:;
            uint64_t t133 = gm_l18;
            uint64_t t134 = (uint64_t)((uint64_t)t133 + (uint64_t)((uint64_t)1ULL));
            gm_l18 = t134;
        }
    }
gm_lb10:;
    gm_b16_8 t135 = gm_l16;
    gm_b16_8 t136;
    GM_ST(void *, (uint8_t *)&t136, (void *)(gm_ssi4rrma2q00g));
    GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(6));
    uint8_t t137 = gm_f_has_word_l11ltcj(t135, t136);
    if (t137) {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    gm_b16_8 t138 = gm_l5;
    gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)gm_csu9mkbsfpo));
    uint8_t t140 = gm_f_starts_with_6vvt01e(t138, t139);
    if (t140) {
        gm_b16_8 t141 = gm_l2;
        void * t142 = GM_LD(void *, ((uint8_t *)&gm_l6));
        uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint64_t t146 = (uintptr_t)t144;
        uint64_t t147 = (uintptr_t)t145;
        if (t146 > t147 || t147 > (uintptr_t)t143) gm_trap_slice(t146, t147, t143, gm_srccfhjr4r9mdef, 300, 46);
        uint64_t t148 = ((uintptr_t)t145) - (uintptr_t)t144;
        gm_b16_8 t149;
        GM_ST(void *, (uint8_t *)&t149, (void *)(((uint8_t *)t142 + (uintptr_t)t144 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(t148));
        gm_t6j6smj7qoctu t150;
        GM_ST(gm_b16_8, ((uint8_t *)&t150 + 0), t141);
        GM_ST(gm_b16_8, ((uint8_t *)&t150 + 16), t149);
        gm_b16_8 t151 = gm_f_format_stmnn5h((void *)NULL, cx, NULL, &t150);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&t151));
        gm_l6 = t152;
    }
    {
        gm_b16_8 t153 = gm_l16;
        gm_tnpifv20irnph t154;
        GM_ST(gm_b16_8, ((uint8_t *)&t154 + 0), t153);
        gm_b16_8 t155 = gm_f_format_dg0m8l8((void *)NULL, cx, NULL, t154);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&t155));
        gm_b16_8 t157 = gm_l6;
        gm_t6j6smj7qoctu t158;
        GM_ST(gm_b16_8, ((uint8_t *)&t158 + 0), t156);
        GM_ST(gm_b16_8, ((uint8_t *)&t158 + 16), t157);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t158);
        ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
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
__attribute__((aligned(4))) void gm_f_function_o2lv8g6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_function_o2lv8g6 F;
    gm_b16_8 gm_l0; /* item */
    uint64_t gm_l1; /* start */
    gm_b16_8 gm_l2; /* pre */
    gm_b16_8 gm_l3; /* text */
    uint64_t gm_l4; /* first_end */
    gm_b16_8 gm_l5; /* first */
    gm_b16_8 gm_l6; /* def */
    gm_b16_8 gm_l7; /* ext */
    gm_b16_8 gm_l8; /* body */
    int32_t gm_l9; /* depth */
    gm_tf5srh4mp4b3i gm_l10; /* open */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    uint8_t gm_l14; /* c */
    uint64_t gm_l15; /* at */
    gm_b16_8 gm_l16; /* header */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint8_t gm_l19; /* c */
    GM_STACK_CHECK(&F, 1621u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    uint8_t gm_l22;
    gm_tf5srh4mp4b3i gm_l23;
    gm_b16_8 t16 = gm_l0;
    uint64_t t17 = gm_f_skip_directives_n5af81d(t16);
    gm_l1 = t17;
    void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t20 = gm_l1;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t19) gm_trap_slice(t21, t22, t19, gm_srccfhjr4r9mdef, 266, 12);
    uint64_t t23 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    gm_l2 = t24;
    void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t27 = gm_l1;
    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t29 = (uintptr_t)t27;
    uint64_t t30 = (uintptr_t)t28;
    if (t29 > t30 || t30 > (uintptr_t)t26) gm_trap_slice(t29, t30, t26, gm_srccfhjr4r9mdef, 267, 13);
    uint64_t t31 = ((uintptr_t)t28) - (uintptr_t)t27;
    gm_b16_8 t32;
    GM_ST(void *, (uint8_t *)&t32, (void *)(((uint8_t *)t25 + (uintptr_t)t27 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(t31));
    gm_l3 = t32;
    gm_b16_8 t33 = gm_l3;
    gm_b16_8 t34;
    GM_ST(void *, (uint8_t *)&t34, (void *)(gm_so514oj5nbhcu));
    GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(1));
    gm_tf5srh4mp4b3i t35 = gm_f_find_nab29co(t33, t34);
    gm_l20 = t35;
    uint8_t t36 = (uint8_t)((((uint8_t *)&gm_l20))[8] != 0);
    if (t36) {
        uint64_t t37 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
        gm_l4 = t37;
    } else {
        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        gm_l4 = t38;
    }
    void * t39 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t41 = gm_l4;
    uint64_t t42 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t43 = (uintptr_t)t41;
    if (t42 > t43 || t43 > (uintptr_t)t40) gm_trap_slice(t42, t43, t40, gm_srccfhjr4r9mdef, 269, 14);
    uint64_t t44 = ((uintptr_t)t41) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t45;
    GM_ST(void *, (uint8_t *)&t45, (void *)(((uint8_t *)t39 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(t44));
    gm_l5 = t45;
    gm_b16_8 t46 = gm_l0;
    gm_l6 = t46;
    {
        {
            {
                gm_b16_8 t47 = gm_l5;
                gm_f_external_f65nm8q_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
            if (!t48) {
                goto gm_lb2;
            }
            gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
            gm_l7 = t49;
            {
                gm_b16_8 t50 = gm_l2;
                gm_b16_8 t51 = gm_l7;
                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t54 = gm_l4;
                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t56 = (uintptr_t)t54;
                uint64_t t57 = (uintptr_t)t55;
                if (t56 > t57 || t57 > (uintptr_t)t53) gm_trap_slice(t56, t57, t53, gm_srccfhjr4r9mdef, 272, 46);
                uint64_t t58 = ((uintptr_t)t55) - (uintptr_t)t54;
                gm_b16_8 t59;
                GM_ST(void *, (uint8_t *)&t59, (void *)(((uint8_t *)t52 + (uintptr_t)t54 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(t58));
                gm_tfeab279c16rr t60;
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t50);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 16), t51);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 32), t59);
                gm_b16_8 t61 = gm_f_format_dsta2ql_sso7d0d((void *)NULL, cx, NULL, &t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
                gm_l6 = t62;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_b16_8 t63 = gm_l5;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_soa9mnl4ahjud));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(7));
        uint8_t t65 = gm_f_starts_with_6vvt01e(t63, t64);
        if (t65) {
            gm_l22 = ((uint8_t)1);
        } else {
            gm_b16_8 t66 = gm_l5;
            gm_b16_8 t67;
            GM_ST(void *, (uint8_t *)&t67, (void *)(gm_s1oiqt105ulvb));
            GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(19));
            uint8_t t68 = gm_f_starts_with_6vvt01e(t66, t67);
            gm_l22 = t68;
        }
        uint8_t t69 = gm_l22;
        if (t69) {
            memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
            goto gm_fdone;
        }
    }
gm_lb1:;
    void * t70 = GM_LD(void *, ((uint8_t *)&gm_l6));
    uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint64_t t74 = (uintptr_t)t72;
    uint64_t t75 = (uintptr_t)t73;
    if (t74 > t75 || t75 > (uintptr_t)t71) gm_trap_slice(t74, t75, t71, gm_srccfhjr4r9mdef, 277, 13);
    uint64_t t76 = ((uintptr_t)t73) - (uintptr_t)t72;
    gm_b16_8 t77;
    GM_ST(void *, (uint8_t *)&t77, (void *)(((uint8_t *)t70 + (uintptr_t)t72 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(t76));
    gm_l8 = t77;
    gm_l9 = ((int32_t)0LL);
    gm_tf5srh4mp4b3i t78;
    memset(&t78, 0, sizeof t78);
    gm_l10 = t78;
    gm_b16_8 t79 = gm_l8;
    gm_l11 = t79;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t80 = gm_l12;
            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t82 = (t80 < t81);
            if (!t82) {
                goto gm_lb3;
            }
            {
                uint64_t t83 = gm_l12;
                void * t84 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t86 = gm_l12;
                uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)t84) + (uintptr_t)t86 * 1));
                gm_tf5srh4mp4b3i t88;
                GM_ST(uint8_t, (uint8_t *)&t88 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t88 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t88 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t88 + 0), t83);
                GM_ST(uint8_t, ((uint8_t *)&t88 + 8), t87);
                gm_l23 = t88;
                {
                    {
                        uint64_t t89 = GM_LD(uint64_t, ((uint8_t *)&gm_l23));
                        gm_l13 = t89;
                        uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 8));
                        gm_l14 = t90;
                        uint8_t t91 = gm_l14;
                        uint8_t t92 = ((t91 == ((uint8_t)40ULL)));
                        if (t92) {
                            int32_t t93 = gm_l9;
                            int32_t r94; bool o95 = __builtin_add_overflow(t93, ((int32_t)1LL), &r94);
                            if (o95) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 282, 13);
                            int32_t t96 = r94;
                            gm_l9 = t96;
                        } else {
                            uint8_t t97 = gm_l14;
                            uint8_t t98 = ((t97 == ((uint8_t)41ULL)));
                            if (t98) {
                                int32_t t99 = gm_l9;
                                int32_t r100; bool o101 = __builtin_sub_overflow(t99, ((int32_t)1LL), &r100);
                                if (o101) gm_trap("integer overflow in `-`", gm_srccfhjr4r9mdef, 284, 13);
                                int32_t t102 = r100;
                                gm_l9 = t102;
                            } else {
                                {
                                    {
                                        uint8_t t103 = gm_l14;
                                        uint8_t t104 = ((t103 == ((uint8_t)123ULL)));
                                        if (!t104) {
                                            goto gm_lb9;
                                        }
                                        int32_t t105 = gm_l9;
                                        uint8_t t106 = ((t105 == ((int32_t)0LL)));
                                        if (!t106) {
                                            goto gm_lb9;
                                        }
                                        uint64_t t107 = gm_l13;
                                        gm_tf5srh4mp4b3i t108;
                                        GM_ST(uint8_t, (uint8_t *)&t108 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t108 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t108 + 12, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t108), t107);
                                        ((uint8_t *)&t108)[8] = 1;
                                        gm_l10 = t108;
                                        goto gm_lb3;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 280, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t109 = gm_l12;
            uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t110;
        }
    }
gm_lb3:;
    uint8_t t111 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
    if (t111) {
        uint64_t t112 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
        gm_l15 = t112;
    } else {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    void * t113 = GM_LD(void *, ((uint8_t *)&gm_l8));
    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
    uint64_t t115 = gm_l15;
    uint64_t t116 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t117 = (uintptr_t)t115;
    if (t116 > t117 || t117 > (uintptr_t)t114) gm_trap_slice(t116, t117, t114, gm_srccfhjr4r9mdef, 291, 28);
    uint64_t t118 = ((uintptr_t)t115) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t119;
    GM_ST(void *, (uint8_t *)&t119, (void *)(((uint8_t *)t113 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(t118));
    gm_b16_8 t120 = gm_f_trim_end_6sjv6rg(t119);
    gm_l16 = t120;
    gm_b16_8 t121 = gm_l16;
    gm_l17 = t121;
    gm_l18 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t122 = gm_l18;
            uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint8_t t124 = (t122 < t123);
            if (!t124) {
                goto gm_lb10;
            }
            {
                void * t125 = GM_LD(void *, ((uint8_t *)&gm_l17));
                uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint64_t t127 = gm_l18;
                {
                    {
                        uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)t125) + (uintptr_t)t127 * 1));
                        gm_l19 = t128;
                        uint8_t t129 = gm_l19;
                        gm_toh0ootodhjue t130;
                        GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)10ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t130 + 1), ((uint8_t)34ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t130 + 2), ((uint8_t)39ULL));
                        uint8_t t131 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 0, ((uint8_t *)&t129))) t131 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 1, ((uint8_t *)&t129))) t131 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 2, ((uint8_t *)&t129))) t131 = 1;
                        uint8_t t132 = (uint8_t)(t131);
                        if (t132) {
                            memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
                            goto gm_fdone;
                        }
                        goto gm_lb13;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 292, 5);
                }
gm_lb13:;
            }
gm_lb12:;
            uint64_t t133 = gm_l18;
            uint64_t t134 = (uint64_t)((uint64_t)t133 + (uint64_t)((uint64_t)1ULL));
            gm_l18 = t134;
        }
    }
gm_lb10:;
    gm_b16_8 t135 = gm_l16;
    gm_b16_8 t136;
    GM_ST(void *, (uint8_t *)&t136, (void *)(gm_ssi4rrma2q00g));
    GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(6));
    uint8_t t137 = gm_f_has_word_l11ltcj(t135, t136);
    if (t137) {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    gm_b16_8 t138 = gm_l5;
    gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)gm_csu9mkbsfpo));
    uint8_t t140 = gm_f_starts_with_6vvt01e(t138, t139);
    if (t140) {
        gm_b16_8 t141 = gm_l2;
        void * t142 = GM_LD(void *, ((uint8_t *)&gm_l6));
        uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint64_t t146 = (uintptr_t)t144;
        uint64_t t147 = (uintptr_t)t145;
        if (t146 > t147 || t147 > (uintptr_t)t143) gm_trap_slice(t146, t147, t143, gm_srccfhjr4r9mdef, 300, 46);
        uint64_t t148 = ((uintptr_t)t145) - (uintptr_t)t144;
        gm_b16_8 t149;
        GM_ST(void *, (uint8_t *)&t149, (void *)(((uint8_t *)t142 + (uintptr_t)t144 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(t148));
        gm_t6j6smj7qoctu t150;
        GM_ST(gm_b16_8, ((uint8_t *)&t150 + 0), t141);
        GM_ST(gm_b16_8, ((uint8_t *)&t150 + 16), t149);
        gm_b16_8 t151 = gm_f_format_stmnn5h_sso7d0d((void *)NULL, cx, NULL, &t150);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&t151));
        gm_l6 = t152;
    }
    {
        gm_b16_8 t153 = gm_l16;
        gm_tnpifv20irnph t154;
        GM_ST(gm_b16_8, ((uint8_t *)&t154 + 0), t153);
        gm_b16_8 t155 = gm_f_format_dg0m8l8_sso7d0d((void *)NULL, cx, NULL, t154);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&t155));
        gm_b16_8 t157 = gm_l6;
        gm_t6j6smj7qoctu t158;
        GM_ST(gm_b16_8, ((uint8_t *)&t158 + 0), t156);
        GM_ST(gm_b16_8, ((uint8_t *)&t158 + 16), t157);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t158);
        ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_gm_names_6ner0lu(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_gm_names_6ner0lu F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* c */
    uint64_t gm_l5; /* j */
    gm_b16_8 gm_l6; /* id */
    GM_STACK_CHECK(&F, 627u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_ttsm01t0d8srg gm_l11;
    {
        {
            gm_trqfvmjtt4sij t15;
            gm_f_list_epvducg((void *)&t15, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t15;
        }
        {
            gm_ti1pf1a08scv7 t16;
            gm_f_hash_map_m04clhi((void *)&t16, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l2 = t16;
        }
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t17 = gm_l3;
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t19 = (t17 < t18);
                if (!t19) {
                    goto gm_lb2;
                }
                {
                    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t22 = gm_l3;
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t22 * 1));
                    gm_l4 = t23;
                    uint8_t t24 = gm_l4;
                    uint8_t t25 = ((t24 == ((uint8_t)34ULL)));
                    if (t25) {
                        gm_l8 = ((uint8_t)1);
                    } else {
                        uint8_t t26 = gm_l4;
                        uint8_t t27 = ((t26 == ((uint8_t)39ULL)));
                        gm_l8 = t27;
                    }
                    uint8_t t28 = gm_l8;
                    if (t28) {
                        gm_b16_8 t29 = gm_l0;
                        uint64_t t30 = gm_l3;
                        uint64_t t31 = gm_f_skip_literal_17lq2p8(t29, t30);
                        gm_l3 = t31;
                        goto gm_lb4;
                    }
                    uint8_t t32 = gm_l4;
                    uint8_t t33 = gm_f_ident_char_pmpasvq(t32);
                    if (t33) {
                        uint64_t t34 = gm_l3;
                        gm_l5 = t34;
                        {
                            for (;;) {
                                uint64_t t35 = gm_l5;
                                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint8_t t37 = (t35 < t36);
                                if (!t37) {
                                    goto gm_lb5;
                                }
                                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t40 = gm_l5;
                                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t38) + (uintptr_t)t40 * 1));
                                uint8_t t42 = gm_f_ident_char_pmpasvq(t41);
                                if (!t42) {
                                    goto gm_lb5;
                                }
                                {
                                    uint64_t t43 = gm_l5;
                                    uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
                                    if (o45) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 463, 58);
                                    uint64_t t46 = r44;
                                    gm_l5 = t46;
                                }
gm_lb7:;
                            }
                        }
gm_lb5:;
                        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t49 = gm_l3;
                        uint64_t t50 = gm_l5;
                        uint64_t t51 = (uintptr_t)t49;
                        uint64_t t52 = (uintptr_t)t50;
                        if (t51 > t52 || t52 > (uintptr_t)t48) gm_trap_slice(t51, t52, t48, gm_srccfhjr4r9mdef, 464, 19);
                        uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t49;
                        gm_b16_8 t54;
                        GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t47 + (uintptr_t)t49 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
                        gm_l6 = t54;
                        {
                            {
                                gm_b16_8 t55 = gm_l6;
                                gm_b16_8 t56;
                                GM_ST(void *, (uint8_t *)&t56, (void *)(gm_s7ipvt5onv6ht));
                                GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(3));
                                uint8_t t57 = gm_f_starts_with_6vvt01e(t55, t56);
                                if (!t57) {
                                    goto gm_lb9;
                                }
                                uint8_t t58 = gm_l4;
                                uint8_t t59 = (t58 >= ((uint8_t)48ULL));
                                if (t59) {
                                    uint8_t t60 = gm_l4;
                                    uint8_t t61 = (t60 <= ((uint8_t)57ULL));
                                    gm_l9 = t61;
                                } else {
                                    gm_l9 = ((uint8_t)0);
                                }
                                uint8_t t62 = gm_l9;
                                uint8_t t63 = (uint8_t)!t62;
                                if (!t63) {
                                    goto gm_lb9;
                                }
                                void * t64 = (void *)((uint8_t *)&F.l2);
                                gm_b16_8 t65 = gm_l6;
                                gm_ttsm01t0d8srg t66 = gm_f_get_ece4opn(t64, t65);
                                gm_l11 = t66;
                                {
                                    {
                                        uint8_t t67 = (uint8_t)((((uint8_t *)&gm_l11))[0] != 0);
                                        if (t67) {
                                            goto gm_lb11;
                                        }
                                        gm_l10 = ((uint8_t)1);
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    {
                                        gm_l10 = ((uint8_t)0);
                                        goto gm_lb10;
                                    }
gm_lb12:;
                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 465, 74);
                                }
gm_lb10:;
                                uint8_t t68 = gm_l10;
                                if (!t68) {
                                    goto gm_lb9;
                                }
                                void * t69 = (void *)((uint8_t *)&F.l2);
                                gm_b16_8 t70 = gm_l6;
                                gm_b0_1 t71 = gm_f_put_drsjd1t((void *)NULL, cx, NULL, t69, t70, GM_ZERO(gm_b0_1));
                                if (gm_unw.kind) {
                                    goto gm_ld14_1;
                                }
                                void * t72 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t73 = gm_l6;
                                gm_b0_1 t74 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t72, t73);
                                if (gm_unw.kind) {
                                    goto gm_ld14_1;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                        }
gm_lb8:;
                        uint64_t t75 = gm_l5;
                        gm_l3 = t75;
                        goto gm_lb4;
                    }
                    uint64_t t76 = gm_l3;
                    uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
                    if (o78) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 472, 9);
                    uint64_t t79 = r77;
                    gm_l3 = t79;
                }
gm_lb4:;
            }
        }
gm_lb2:;
        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        gm_l7 = t80;
    }
    {
        void * t82 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_lehld1n(t82);
    }
    goto gm_ls83;
gm_ld14_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t85 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_lehld1n(t85);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls83:;
gm_lb1:;
    gm_b16_8 t86 = gm_l7;
    gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&t86));
    F.ret = t87;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_gm_names_6ner0lu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_gm_names_6ner0lu F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* c */
    uint64_t gm_l5; /* j */
    gm_b16_8 gm_l6; /* id */
    GM_STACK_CHECK(&F, 627u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_ttsm01t0d8srg gm_l11;
    {
        {
            gm_trqfvmjtt4sij t15;
            gm_f_list_epvducg_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t15;
        }
        {
            gm_ti1pf1a08scv7 t16;
            gm_f_hash_map_m04clhi_sso7d0d((void *)&t16, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l2 = t16;
        }
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t17 = gm_l3;
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t19 = (t17 < t18);
                if (!t19) {
                    goto gm_lb2;
                }
                {
                    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t22 = gm_l3;
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t22 * 1));
                    gm_l4 = t23;
                    uint8_t t24 = gm_l4;
                    uint8_t t25 = ((t24 == ((uint8_t)34ULL)));
                    if (t25) {
                        gm_l8 = ((uint8_t)1);
                    } else {
                        uint8_t t26 = gm_l4;
                        uint8_t t27 = ((t26 == ((uint8_t)39ULL)));
                        gm_l8 = t27;
                    }
                    uint8_t t28 = gm_l8;
                    if (t28) {
                        gm_b16_8 t29 = gm_l0;
                        uint64_t t30 = gm_l3;
                        uint64_t t31 = gm_f_skip_literal_17lq2p8(t29, t30);
                        gm_l3 = t31;
                        goto gm_lb4;
                    }
                    uint8_t t32 = gm_l4;
                    uint8_t t33 = gm_f_ident_char_pmpasvq(t32);
                    if (t33) {
                        uint64_t t34 = gm_l3;
                        gm_l5 = t34;
                        {
                            for (;;) {
                                uint64_t t35 = gm_l5;
                                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint8_t t37 = (t35 < t36);
                                if (!t37) {
                                    goto gm_lb5;
                                }
                                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t40 = gm_l5;
                                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t38) + (uintptr_t)t40 * 1));
                                uint8_t t42 = gm_f_ident_char_pmpasvq(t41);
                                if (!t42) {
                                    goto gm_lb5;
                                }
                                {
                                    uint64_t t43 = gm_l5;
                                    uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
                                    if (o45) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 463, 58);
                                    uint64_t t46 = r44;
                                    gm_l5 = t46;
                                }
gm_lb7:;
                            }
                        }
gm_lb5:;
                        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t49 = gm_l3;
                        uint64_t t50 = gm_l5;
                        uint64_t t51 = (uintptr_t)t49;
                        uint64_t t52 = (uintptr_t)t50;
                        if (t51 > t52 || t52 > (uintptr_t)t48) gm_trap_slice(t51, t52, t48, gm_srccfhjr4r9mdef, 464, 19);
                        uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t49;
                        gm_b16_8 t54;
                        GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t47 + (uintptr_t)t49 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
                        gm_l6 = t54;
                        {
                            {
                                gm_b16_8 t55 = gm_l6;
                                gm_b16_8 t56;
                                GM_ST(void *, (uint8_t *)&t56, (void *)(gm_s7ipvt5onv6ht));
                                GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(3));
                                uint8_t t57 = gm_f_starts_with_6vvt01e(t55, t56);
                                if (!t57) {
                                    goto gm_lb9;
                                }
                                uint8_t t58 = gm_l4;
                                uint8_t t59 = (t58 >= ((uint8_t)48ULL));
                                if (t59) {
                                    uint8_t t60 = gm_l4;
                                    uint8_t t61 = (t60 <= ((uint8_t)57ULL));
                                    gm_l9 = t61;
                                } else {
                                    gm_l9 = ((uint8_t)0);
                                }
                                uint8_t t62 = gm_l9;
                                uint8_t t63 = (uint8_t)!t62;
                                if (!t63) {
                                    goto gm_lb9;
                                }
                                void * t64 = (void *)((uint8_t *)&F.l2);
                                gm_b16_8 t65 = gm_l6;
                                gm_ttsm01t0d8srg t66 = gm_f_get_ece4opn(t64, t65);
                                gm_l11 = t66;
                                {
                                    {
                                        uint8_t t67 = (uint8_t)((((uint8_t *)&gm_l11))[0] != 0);
                                        if (t67) {
                                            goto gm_lb11;
                                        }
                                        gm_l10 = ((uint8_t)1);
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    {
                                        gm_l10 = ((uint8_t)0);
                                        goto gm_lb10;
                                    }
gm_lb12:;
                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 465, 74);
                                }
gm_lb10:;
                                uint8_t t68 = gm_l10;
                                if (!t68) {
                                    goto gm_lb9;
                                }
                                void * t69 = (void *)((uint8_t *)&F.l2);
                                gm_b16_8 t70 = gm_l6;
                                gm_b0_1 t71 = gm_f_put_drsjd1t_sso7d0d((void *)NULL, cx, NULL, t69, t70, GM_ZERO(gm_b0_1));
                                if (gm_unw.kind) {
                                    goto gm_ld14_1;
                                }
                                void * t72 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t73 = gm_l6;
                                gm_b0_1 t74 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t72, t73);
                                if (gm_unw.kind) {
                                    goto gm_ld14_1;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                        }
gm_lb8:;
                        uint64_t t75 = gm_l5;
                        gm_l3 = t75;
                        goto gm_lb4;
                    }
                    uint64_t t76 = gm_l3;
                    uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
                    if (o78) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 472, 9);
                    uint64_t t79 = r77;
                    gm_l3 = t79;
                }
gm_lb4:;
            }
        }
gm_lb2:;
        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        gm_l7 = t80;
    }
    {
        void * t82 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_lehld1n(t82);
    }
    goto gm_ls83;
gm_ld14_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t85 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_lehld1n(t85);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls83:;
gm_lb1:;
    gm_b16_8 t86 = gm_l7;
    gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&t86));
    F.ret = t87;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_has_word_l11ltcj(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_word_l11ltcj F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* word */
    uint64_t gm_l2; /* from */
    uint64_t gm_l3; /* i */
    uint64_t gm_l4; /* at */
    uint64_t gm_l5; /* end */
    GM_STACK_CHECK(&F, 352u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t7 = gm_l2;
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t9 = (t7 < t8);
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t12 = gm_l2;
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t14 = ((uintptr_t)t13) - (uintptr_t)t12;
                gm_b16_8 t15;
                GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t10 + (uintptr_t)t12 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
                gm_b16_8 t16 = gm_l1;
                gm_tf5srh4mp4b3i t17 = gm_f_find_nab29co(t15, t16);
                gm_l6 = t17;
                uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                if (t18) {
                    uint64_t t19 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                    gm_l3 = t19;
                } else {
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
                uint64_t t20 = gm_l2;
                uint64_t t21 = gm_l3;
                uint64_t r22; bool o23 = __builtin_add_overflow(t20, t21, &r22);
                if (o23) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 310, 15);
                uint64_t t24 = r22;
                gm_l4 = t24;
                uint64_t t25 = gm_l4;
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t r27; bool o28 = __builtin_add_overflow(t25, t26, &r27);
                if (o28) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 311, 16);
                uint64_t t29 = r27;
                gm_l5 = t29;
                {
                    {
                        uint64_t t30 = gm_l4;
                        uint8_t t31 = ((t30 == ((uint64_t)0ULL)));
                        if (t31) {
                            gm_l7 = ((uint8_t)1);
                        } else {
                            void * t32 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t34 = gm_l4;
                            uint64_t x37 = t34;
                            uint64_t r35 = (uint64_t)(x37 - ((uint64_t)1ULL)); bool o36 = r35 > x37;
                            if (o36) gm_trap("integer overflow in `-`", gm_srccfhjr4r9mdef, 312, 54);
                            uint64_t t38 = r35;
                            if ((uintptr_t)t38 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t38, t33, gm_srccfhjr4r9mdef, 312, 49);
                            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t32) + (uintptr_t)t38 * 1));
                            uint8_t t40 = gm_f_is_ident_cont_317fpdb(t39);
                            uint8_t t41 = (uint8_t)!t40;
                            gm_l7 = t41;
                        }
                        uint8_t t42 = gm_l7;
                        if (!t42) {
                            goto gm_lb5;
                        }
                        uint64_t t43 = gm_l5;
                        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t45 = (t43 >= t44);
                        if (t45) {
                            gm_l8 = ((uint8_t)1);
                        } else {
                            void * t46 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t48 = gm_l5;
                            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)t46) + (uintptr_t)t48 * 1));
                            uint8_t t50 = gm_f_is_ident_cont_317fpdb(t49);
                            uint8_t t51 = (uint8_t)!t50;
                            gm_l8 = t51;
                        }
                        uint8_t t52 = gm_l8;
                        if (!t52) {
                            goto gm_lb5;
                        }
                        F.ret = ((uint8_t)1);
                        goto gm_fret;
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t53 = gm_l4;
                uint64_t r54; bool o55 = __builtin_add_overflow(t53, ((uint64_t)1ULL), &r54);
                if (o55) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 313, 16);
                uint64_t t56 = r54;
                gm_l2 = t56;
            }
gm_lb3:;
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
extern __attribute__((aligned(4))) uint8_t gm_f_ident_char_pmpasvq(uint8_t a0);
inline __attribute__((aligned(4))) void gm_f_ident_set_9ajalpn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_ident_set_9ajalpn F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l2; /* i */
    uint64_t gm_l3; /* j */
    GM_STACK_CHECK(&F, 310u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_ti1pf1a08scv7 t8;
        gm_f_hash_map_m04clhi((void *)&t8, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t8;
    }
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l2;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t14 = gm_l2;
                uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t12) + (uintptr_t)t14 * 1));
                uint8_t t16 = gm_f_ident_char_pmpasvq(t15);
                if (t16) {
                    uint64_t t17 = gm_l2;
                    gm_l3 = t17;
                    {
                        for (;;) {
                            uint64_t t18 = gm_l3;
                            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t20 = (t18 < t19);
                            if (!t20) {
                                goto gm_lb4;
                            }
                            void * t21 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t23 = gm_l3;
                            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1));
                            uint8_t t25 = gm_f_ident_char_pmpasvq(t24);
                            if (!t25) {
                                goto gm_lb4;
                            }
                            {
                                uint64_t t26 = gm_l3;
                                uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
                                if (o28) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 739, 58);
                                uint64_t t29 = r27;
                                gm_l3 = t29;
                            }
gm_lb6:;
                        }
                    }
gm_lb4:;
                    void * t30 = (void *)((uint8_t *)&F.l1);
                    void * t31 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t33 = gm_l2;
                    uint64_t t34 = gm_l3;
                    uint64_t t35 = (uintptr_t)t33;
                    uint64_t t36 = (uintptr_t)t34;
                    if (t35 > t36 || t36 > (uintptr_t)t32) gm_trap_slice(t35, t36, t32, gm_srccfhjr4r9mdef, 740, 21);
                    uint64_t t37 = ((uintptr_t)t34) - (uintptr_t)t33;
                    gm_b16_8 t38;
                    GM_ST(void *, (uint8_t *)&t38, (void *)(((uint8_t *)t31 + (uintptr_t)t33 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(t37));
                    gm_b0_1 t39 = gm_f_put_drsjd1t((void *)NULL, cx, NULL, t30, t38, GM_ZERO(gm_b0_1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t40 = gm_l3;
                    gm_l2 = t40;
                } else {
                    uint64_t t41 = gm_l2;
                    uint64_t r42; bool o43 = __builtin_add_overflow(t41, ((uint64_t)1ULL), &r42);
                    if (o43) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 743, 13);
                    uint64_t t44 = r42;
                    gm_l2 = t44;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 64);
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
inline __attribute__((aligned(4))) void gm_f_ident_set_9ajalpn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_ident_set_9ajalpn F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l2; /* i */
    uint64_t gm_l3; /* j */
    GM_STACK_CHECK(&F, 310u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_ti1pf1a08scv7 t8;
        gm_f_hash_map_m04clhi_sso7d0d((void *)&t8, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t8;
    }
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l2;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t14 = gm_l2;
                uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t12) + (uintptr_t)t14 * 1));
                uint8_t t16 = gm_f_ident_char_pmpasvq(t15);
                if (t16) {
                    uint64_t t17 = gm_l2;
                    gm_l3 = t17;
                    {
                        for (;;) {
                            uint64_t t18 = gm_l3;
                            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t20 = (t18 < t19);
                            if (!t20) {
                                goto gm_lb4;
                            }
                            void * t21 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t23 = gm_l3;
                            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1));
                            uint8_t t25 = gm_f_ident_char_pmpasvq(t24);
                            if (!t25) {
                                goto gm_lb4;
                            }
                            {
                                uint64_t t26 = gm_l3;
                                uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
                                if (o28) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 739, 58);
                                uint64_t t29 = r27;
                                gm_l3 = t29;
                            }
gm_lb6:;
                        }
                    }
gm_lb4:;
                    void * t30 = (void *)((uint8_t *)&F.l1);
                    void * t31 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t33 = gm_l2;
                    uint64_t t34 = gm_l3;
                    uint64_t t35 = (uintptr_t)t33;
                    uint64_t t36 = (uintptr_t)t34;
                    if (t35 > t36 || t36 > (uintptr_t)t32) gm_trap_slice(t35, t36, t32, gm_srccfhjr4r9mdef, 740, 21);
                    uint64_t t37 = ((uintptr_t)t34) - (uintptr_t)t33;
                    gm_b16_8 t38;
                    GM_ST(void *, (uint8_t *)&t38, (void *)(((uint8_t *)t31 + (uintptr_t)t33 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(t37));
                    gm_b0_1 t39 = gm_f_put_drsjd1t_sso7d0d((void *)NULL, cx, NULL, t30, t38, GM_ZERO(gm_b0_1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t40 = gm_l3;
                    gm_l2 = t40;
                } else {
                    uint64_t t41 = gm_l2;
                    uint64_t r42; bool o43 = __builtin_add_overflow(t41, ((uint64_t)1ULL), &r42);
                    if (o43) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 743, 13);
                    uint64_t t44 = r42;
                    gm_l2 = t44;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 64);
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
inline __attribute__((aligned(4))) void gm_f_inline_definition_6aokb9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_inline_definition_6aokb9d F;
    gm_b16_8 gm_l0; /* item */
    uint64_t gm_l1; /* small_bytes */
    uint64_t gm_l2; /* start */
    gm_b16_8 gm_l3; /* text */
    uint64_t gm_l4; /* first_end */
    gm_b16_8 gm_l5; /* first */
    gm_b16_8 gm_l6; /* name */
    GM_STACK_CHECK(&F, 764u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    gm_b16_8 gm_l11;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = gm_f_skip_directives_n5af81d(t2);
    gm_l2 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t6 = gm_l2;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t8 = (uintptr_t)t6;
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t5) gm_trap_slice(t8, t9, t5, gm_srccfhjr4r9mdef, 236, 13);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)t6;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t4 + (uintptr_t)t6 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    gm_l3 = t11;
    gm_b16_8 t12 = gm_l3;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_so514oj5nbhcu));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(1));
    gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
    gm_l7 = t14;
    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
    if (t15) {
        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
        gm_l4 = t16;
    } else {
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        gm_l4 = t17;
    }
    void * t18 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t20 = gm_l4;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t19) gm_trap_slice(t21, t22, t19, gm_srccfhjr4r9mdef, 238, 14);
    uint64_t t23 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    gm_l5 = t24;
    gm_b16_8 t25 = gm_l5;
    uint8_t t26 = gm_f_is_inline_aqdknmj(t25);
    uint8_t t27 = (uint8_t)!t26;
    if (t27) {
        uint64_t t28 = gm_l1;
        uint8_t t29 = ((t28 == ((uint64_t)0ULL)));
        if (t29) {
            gm_l9 = ((uint8_t)1);
        } else {
            gm_b16_8 t30 = gm_l5;
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)gm_csu9mkbsfpo));
            uint8_t t32 = gm_f_starts_with_6vvt01e(t30, t31);
            uint8_t t33 = (uint8_t)!t32;
            gm_l9 = t33;
        }
        uint8_t t34 = gm_l9;
        if (t34) {
            gm_l8 = ((uint8_t)1);
        } else {
            gm_b16_8 t35 = gm_l0;
            uint64_t t36 = gm_f_code_bytes_u2ir6qv(t35);
            uint64_t t37 = gm_l1;
            uint8_t t38 = (t36 > t37);
            gm_l8 = t38;
        }
        uint8_t t39 = gm_l8;
        if (t39) {
            memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
            goto gm_fdone;
        }
    }
    {
        gm_b16_8 t40 = gm_l5;
        gm_f_c_fn_name_77uspqp((void *)&gm_l10, t40);
    }
    uint8_t t41 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
    if (t41) {
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
        gm_l6 = t42;
    } else {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    {
        void * t43 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t45 = gm_l2;
        uint64_t t46 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t47 = (uintptr_t)t45;
        if (t46 > t47 || t47 > (uintptr_t)t44) gm_trap_slice(t46, t47, t44, gm_srccfhjr4r9mdef, 243, 30);
        uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t49;
        GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t43 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
        void * t50 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t52;
        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_soa9mnl4ahjud));
        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(7));
        gm_l11 = t52;
        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t55 = (uintptr_t)t53;
        uint64_t t56 = (uintptr_t)t54;
        if (t55 > t56 || t56 > (uintptr_t)t51) gm_trap_slice(t55, t56, t51, gm_srccfhjr4r9mdef, 243, 46);
        uint64_t t57 = ((uintptr_t)t54) - (uintptr_t)t53;
        gm_b16_8 t58;
        GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t50 + (uintptr_t)t53 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
        gm_t6j6smj7qoctu t59;
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 0), t49);
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 16), t58);
        gm_b16_8 t60 = gm_f_format_8n626pi((void *)NULL, cx, NULL, &t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
        gm_b16_8 t62 = gm_l6;
        gm_t6j6smj7qoctu t63;
        GM_ST(gm_b16_8, ((uint8_t *)&t63 + 0), t61);
        GM_ST(gm_b16_8, ((uint8_t *)&t63 + 16), t62);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t63);
        ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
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
inline __attribute__((aligned(4))) void gm_f_inline_definition_6aokb9d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_inline_definition_6aokb9d F;
    gm_b16_8 gm_l0; /* item */
    uint64_t gm_l1; /* small_bytes */
    uint64_t gm_l2; /* start */
    gm_b16_8 gm_l3; /* text */
    uint64_t gm_l4; /* first_end */
    gm_b16_8 gm_l5; /* first */
    gm_b16_8 gm_l6; /* name */
    GM_STACK_CHECK(&F, 764u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    gm_b16_8 gm_l11;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = gm_f_skip_directives_n5af81d(t2);
    gm_l2 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t6 = gm_l2;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t8 = (uintptr_t)t6;
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t5) gm_trap_slice(t8, t9, t5, gm_srccfhjr4r9mdef, 236, 13);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)t6;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t4 + (uintptr_t)t6 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    gm_l3 = t11;
    gm_b16_8 t12 = gm_l3;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_so514oj5nbhcu));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(1));
    gm_tf5srh4mp4b3i t14 = gm_f_find_nab29co(t12, t13);
    gm_l7 = t14;
    uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
    if (t15) {
        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
        gm_l4 = t16;
    } else {
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        gm_l4 = t17;
    }
    void * t18 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t20 = gm_l4;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t19) gm_trap_slice(t21, t22, t19, gm_srccfhjr4r9mdef, 238, 14);
    uint64_t t23 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    gm_l5 = t24;
    gm_b16_8 t25 = gm_l5;
    uint8_t t26 = gm_f_is_inline_aqdknmj(t25);
    uint8_t t27 = (uint8_t)!t26;
    if (t27) {
        uint64_t t28 = gm_l1;
        uint8_t t29 = ((t28 == ((uint64_t)0ULL)));
        if (t29) {
            gm_l9 = ((uint8_t)1);
        } else {
            gm_b16_8 t30 = gm_l5;
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)gm_csu9mkbsfpo));
            uint8_t t32 = gm_f_starts_with_6vvt01e(t30, t31);
            uint8_t t33 = (uint8_t)!t32;
            gm_l9 = t33;
        }
        uint8_t t34 = gm_l9;
        if (t34) {
            gm_l8 = ((uint8_t)1);
        } else {
            gm_b16_8 t35 = gm_l0;
            uint64_t t36 = gm_f_code_bytes_u2ir6qv(t35);
            uint64_t t37 = gm_l1;
            uint8_t t38 = (t36 > t37);
            gm_l8 = t38;
        }
        uint8_t t39 = gm_l8;
        if (t39) {
            memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
            goto gm_fdone;
        }
    }
    {
        gm_b16_8 t40 = gm_l5;
        gm_f_c_fn_name_77uspqp((void *)&gm_l10, t40);
    }
    uint8_t t41 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
    if (t41) {
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
        gm_l6 = t42;
    } else {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    {
        void * t43 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t45 = gm_l2;
        uint64_t t46 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t47 = (uintptr_t)t45;
        if (t46 > t47 || t47 > (uintptr_t)t44) gm_trap_slice(t46, t47, t44, gm_srccfhjr4r9mdef, 243, 30);
        uint64_t t48 = ((uintptr_t)t45) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t49;
        GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t43 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
        void * t50 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t52;
        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_soa9mnl4ahjud));
        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(7));
        gm_l11 = t52;
        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t55 = (uintptr_t)t53;
        uint64_t t56 = (uintptr_t)t54;
        if (t55 > t56 || t56 > (uintptr_t)t51) gm_trap_slice(t55, t56, t51, gm_srccfhjr4r9mdef, 243, 46);
        uint64_t t57 = ((uintptr_t)t54) - (uintptr_t)t53;
        gm_b16_8 t58;
        GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t50 + (uintptr_t)t53 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
        gm_t6j6smj7qoctu t59;
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 0), t49);
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 16), t58);
        gm_b16_8 t60 = gm_f_format_8n626pi_sso7d0d((void *)NULL, cx, NULL, &t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
        gm_b16_8 t62 = gm_l6;
        gm_t6j6smj7qoctu t63;
        GM_ST(gm_b16_8, ((uint8_t *)&t63 + 0), t61);
        GM_ST(gm_b16_8, ((uint8_t *)&t63 + 16), t62);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t63);
        ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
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
extern __attribute__((aligned(4))) uint8_t gm_f_is_inline_aqdknmj(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_items_of_q103oiv(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_items_of_q103oiv F;
    gm_b16_8 gm_l0; /* code */
    uint64_t gm_l2; /* start */
    int32_t gm_l3; /* depth */
    uint64_t gm_l4; /* i */
    uint8_t gm_l5; /* line_start */
    uint8_t gm_l6; /* c */
    gm_b16_8 gm_l7; /* <tmp> */
    GM_STACK_CHECK(&F, 995u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l8;
    uint64_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    {
        gm_trqfvmjtt4sij t28;
        gm_f_list_epvducg((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t28;
        gm_l2 = ((uint64_t)0ULL);
        gm_l3 = ((int32_t)0LL);
        gm_l4 = ((uint64_t)0ULL);
        gm_l5 = ((uint8_t)1);
        {
            for (;;) {
                uint64_t t30 = gm_l4;
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t32 = (t30 < t31);
                if (!t32) {
                    goto gm_lb1;
                }
                {
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t35 = gm_l4;
                    uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                    gm_l6 = t36;
                    {
                        {
                            uint8_t t37 = gm_l6;
                            uint8_t t38 = ((t37 == ((uint8_t)35ULL)));
                            if (!t38) {
                                goto gm_lb5;
                            }
                            uint8_t t39 = gm_l5;
                            if (!t39) {
                                goto gm_lb5;
                            }
                            {
                                for (;;) {
                                    uint64_t t41 = gm_l4;
                                    uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint8_t t43 = (t41 < t42);
                                    if (!t43) {
                                        goto gm_lb6;
                                    }
                                    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t46 = gm_l4;
                                    uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t44) + (uintptr_t)t46 * 1));
                                    uint8_t t48 = (!(t47 == ((uint8_t)10ULL)));
                                    if (!t48) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t49 = gm_l4;
                                        uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
                                        if (o51) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 329, 58);
                                        uint64_t t52 = r50;
                                        gm_l4 = t52;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            goto gm_lb3;
                        }
gm_lb5:;
                    }
gm_lb4:;
                    uint8_t t53 = gm_l6;
                    uint8_t t54 = ((t53 == ((uint8_t)34ULL)));
                    if (t54) {
                        gm_l8 = ((uint8_t)1);
                    } else {
                        uint8_t t55 = gm_l6;
                        uint8_t t56 = ((t55 == ((uint8_t)39ULL)));
                        gm_l8 = t56;
                    }
                    uint8_t t57 = gm_l8;
                    if (t57) {
                        uint64_t t58 = gm_l4;
                        uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                        if (o60) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 333, 13);
                        uint64_t t61 = r59;
                        gm_l4 = t61;
                        {
                            for (;;) {
                                uint64_t t63 = gm_l4;
                                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint8_t t65 = (t63 < t64);
                                if (!t65) {
                                    goto gm_lb9;
                                }
                                void * t66 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t68 = gm_l4;
                                uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t66) + (uintptr_t)t68 * 1));
                                uint8_t t70 = gm_l6;
                                uint8_t t71 = (!(t69 == t70));
                                if (!t71) {
                                    goto gm_lb9;
                                }
                                {
                                    uint64_t t72 = gm_l4;
                                    void * t73 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t75 = gm_l4;
                                    uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)t73) + (uintptr_t)t75 * 1));
                                    uint8_t t77 = ((t76 == ((uint8_t)92ULL)));
                                    if (t77) {
                                        gm_l9 = ((uint64_t)2ULL);
                                    } else {
                                        gm_l9 = ((uint64_t)1ULL);
                                    }
                                    uint64_t t78 = gm_l9;
                                    uint64_t r79; bool o80 = __builtin_add_overflow(t72, t78, &r79);
                                    if (o80) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 335, 17);
                                    uint64_t t81 = r79;
                                    gm_l4 = t81;
                                }
gm_lb11:;
                            }
                        }
gm_lb9:;
                    } else {
                        {
                            {
                                uint8_t t82 = gm_l6;
                                uint8_t t83 = ((t82 == ((uint8_t)47ULL)));
                                if (!t83) {
                                    goto gm_lb13;
                                }
                                uint64_t t84 = gm_l4;
                                uint64_t r85; bool o86 = __builtin_add_overflow(t84, ((uint64_t)1ULL), &r85);
                                if (o86) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 337, 32);
                                uint64_t t87 = r85;
                                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint8_t t89 = (t87 < t88);
                                if (!t89) {
                                    goto gm_lb13;
                                }
                                void * t90 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t92 = gm_l4;
                                uint64_t r93; bool o94 = __builtin_add_overflow(t92, ((uint64_t)1ULL), &r93);
                                if (o94) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 337, 58);
                                uint64_t t95 = r93;
                                if ((uintptr_t)t95 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t95, t91, gm_srccfhjr4r9mdef, 337, 53);
                                uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)t90) + (uintptr_t)t95 * 1));
                                uint8_t t97 = ((t96 == ((uint8_t)42ULL)));
                                if (!t97) {
                                    goto gm_lb13;
                                }
                                uint64_t t98 = gm_l4;
                                uint64_t r99; bool o100 = __builtin_add_overflow(t98, ((uint64_t)2ULL), &r99);
                                if (o100) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 338, 13);
                                uint64_t t101 = r99;
                                gm_l4 = t101;
                                {
                                    for (;;) {
                                        uint64_t t103 = gm_l4;
                                        uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
                                        if (o105) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 339, 19);
                                        uint64_t t106 = r104;
                                        uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                        uint8_t t108 = (t106 < t107);
                                        if (!t108) {
                                            goto gm_lb14;
                                        }
                                        void * t109 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                        uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                        uint64_t t111 = gm_l4;
                                        if ((uintptr_t)t111 >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)t111, t110, gm_srccfhjr4r9mdef, 339, 45);
                                        uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)t109) + (uintptr_t)t111 * 1));
                                        uint8_t t113 = ((t112 == ((uint8_t)42ULL)));
                                        if (t113) {
                                            void * t114 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                            uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint64_t t116 = gm_l4;
                                            uint64_t r117; bool o118 = __builtin_add_overflow(t116, ((uint64_t)1ULL), &r117);
                                            if (o118) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 339, 69);
                                            uint64_t t119 = r117;
                                            if ((uintptr_t)t119 >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)t119, t115, gm_srccfhjr4r9mdef, 339, 64);
                                            uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t114) + (uintptr_t)t119 * 1));
                                            uint8_t t121 = ((t120 == ((uint8_t)47ULL)));
                                            gm_l10 = t121;
                                        } else {
                                            gm_l10 = ((uint8_t)0);
                                        }
                                        uint8_t t122 = gm_l10;
                                        uint8_t t123 = (uint8_t)!t122;
                                        if (!t123) {
                                            goto gm_lb14;
                                        }
                                        {
                                            uint64_t t124 = gm_l4;
                                            uint64_t r125; bool o126 = __builtin_add_overflow(t124, ((uint64_t)1ULL), &r125);
                                            if (o126) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 339, 86);
                                            uint64_t t127 = r125;
                                            gm_l4 = t127;
                                        }
gm_lb16:;
                                    }
                                }
gm_lb14:;
                                uint64_t t128 = gm_l4;
                                uint64_t r129; bool o130 = __builtin_add_overflow(t128, ((uint64_t)1ULL), &r129);
                                if (o130) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 340, 13);
                                uint64_t t131 = r129;
                                gm_l4 = t131;
                                goto gm_lb12;
                            }
gm_lb13:;
                            {
                                {
                                    uint8_t t132 = gm_l6;
                                    uint8_t t133 = ((t132 == ((uint8_t)47ULL)));
                                    if (!t133) {
                                        goto gm_lb18;
                                    }
                                    uint64_t t134 = gm_l4;
                                    uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)1ULL), &r135);
                                    if (o136) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 341, 32);
                                    uint64_t t137 = r135;
                                    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint8_t t139 = (t137 < t138);
                                    if (!t139) {
                                        goto gm_lb18;
                                    }
                                    void * t140 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t142 = gm_l4;
                                    uint64_t r143; bool o144 = __builtin_add_overflow(t142, ((uint64_t)1ULL), &r143);
                                    if (o144) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 341, 58);
                                    uint64_t t145 = r143;
                                    if ((uintptr_t)t145 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t145, t141, gm_srccfhjr4r9mdef, 341, 53);
                                    uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)t140) + (uintptr_t)t145 * 1));
                                    uint8_t t147 = ((t146 == ((uint8_t)47ULL)));
                                    if (!t147) {
                                        goto gm_lb18;
                                    }
                                    {
                                        for (;;) {
                                            uint64_t t149 = gm_l4;
                                            uint64_t r150; bool o151 = __builtin_add_overflow(t149, ((uint64_t)1ULL), &r150);
                                            if (o151) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 342, 19);
                                            uint64_t t152 = r150;
                                            uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint8_t t154 = (t152 < t153);
                                            if (!t154) {
                                                goto gm_lb19;
                                            }
                                            void * t155 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                            uint64_t t156 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint64_t t157 = gm_l4;
                                            uint64_t r158; bool o159 = __builtin_add_overflow(t157, ((uint64_t)1ULL), &r158);
                                            if (o159) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 342, 45);
                                            uint64_t t160 = r158;
                                            if ((uintptr_t)t160 >= (uintptr_t)(t156)) gm_trap_index((uintptr_t)t160, t156, gm_srccfhjr4r9mdef, 342, 40);
                                            uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)t155) + (uintptr_t)t160 * 1));
                                            uint8_t t162 = (!(t161 == ((uint8_t)10ULL)));
                                            if (!t162) {
                                                goto gm_lb19;
                                            }
                                            {
                                                uint64_t t163 = gm_l4;
                                                uint64_t r164; bool o165 = __builtin_add_overflow(t163, ((uint64_t)1ULL), &r164);
                                                if (o165) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 342, 66);
                                                uint64_t t166 = r164;
                                                gm_l4 = t166;
                                            }
gm_lb21:;
                                        }
                                    }
gm_lb19:;
                                    goto gm_lb17;
                                }
gm_lb18:;
                                uint8_t t167 = gm_l6;
                                uint8_t t168 = ((t167 == ((uint8_t)123ULL)));
                                if (t168) {
                                    int32_t t169 = gm_l3;
                                    int32_t r170; bool o171 = __builtin_add_overflow(t169, ((int32_t)1LL), &r170);
                                    if (o171) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 344, 13);
                                    int32_t t172 = r170;
                                    gm_l3 = t172;
                                } else {
                                    uint8_t t173 = gm_l6;
                                    uint8_t t174 = ((t173 == ((uint8_t)125ULL)));
                                    if (t174) {
                                        int32_t t175 = gm_l3;
                                        int32_t r176; bool o177 = __builtin_sub_overflow(t175, ((int32_t)1LL), &r176);
                                        if (o177) gm_trap("integer overflow in `-`", gm_srccfhjr4r9mdef, 346, 13);
                                        int32_t t178 = r176;
                                        gm_l3 = t178;
                                        int32_t t179 = gm_l3;
                                        uint8_t t180 = (t179 < ((int32_t)0LL));
                                        if (t180) {
                                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                            goto gm_fdone;
                                        }
                                        {
                                            {
                                                int32_t t181 = gm_l3;
                                                uint8_t t182 = ((t181 == ((int32_t)0LL)));
                                                if (!t182) {
                                                    goto gm_lb23;
                                                }
                                                uint64_t t183 = gm_l4;
                                                uint64_t r184; bool o185 = __builtin_add_overflow(t183, ((uint64_t)1ULL), &r184);
                                                if (o185) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 348, 32);
                                                uint64_t t186 = r184;
                                                uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                uint8_t t188 = (t186 >= t187);
                                                if (t188) {
                                                    gm_l11 = ((uint8_t)1);
                                                } else {
                                                    void * t189 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                    uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint64_t t191 = gm_l4;
                                                    uint64_t r192; bool o193 = __builtin_add_overflow(t191, ((uint64_t)1ULL), &r192);
                                                    if (o193) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 348, 58);
                                                    uint64_t t194 = r192;
                                                    if ((uintptr_t)t194 >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)t194, t190, gm_srccfhjr4r9mdef, 348, 53);
                                                    uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)t189) + (uintptr_t)t194 * 1));
                                                    uint8_t t196 = ((t195 == ((uint8_t)10ULL)));
                                                    gm_l11 = t196;
                                                }
                                                uint8_t t197 = gm_l11;
                                                if (!t197) {
                                                    goto gm_lb23;
                                                }
                                                uint64_t t198 = gm_l4;
                                                uint64_t r199; bool o200 = __builtin_add_overflow(t198, ((uint64_t)2ULL), &r199);
                                                if (o200) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 349, 22);
                                                uint64_t t201 = r199;
                                                uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                uint64_t t203 = (t201 < t202 ? t201 : t202);
                                                gm_l4 = t203;
                                                void * t204 = (void *)((uint8_t *)&F.l1);
                                                void * t205 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                uint64_t t207 = gm_l2;
                                                uint64_t t208 = gm_l4;
                                                uint64_t t209 = (uintptr_t)t207;
                                                uint64_t t210 = (uintptr_t)t208;
                                                if (t209 > t210 || t210 > (uintptr_t)t206) gm_trap_slice(t209, t210, t206, gm_srccfhjr4r9mdef, 350, 28);
                                                uint64_t t211 = ((uintptr_t)t208) - (uintptr_t)t207;
                                                gm_b16_8 t212;
                                                GM_ST(void *, (uint8_t *)&t212, (void *)(((uint8_t *)t205 + (uintptr_t)t207 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(t211));
                                                gm_b0_1 t213 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t204, t212);
                                                if (gm_unw.kind) {
                                                    goto gm_ll29;
                                                }
                                                uint64_t t214 = gm_l4;
                                                gm_l2 = t214;
                                                gm_l5 = ((uint8_t)1);
                                                goto gm_lb3;
                                            }
gm_lb23:;
                                        }
gm_lb22:;
                                    } else {
                                        {
                                            {
                                                uint8_t t215 = gm_l6;
                                                uint8_t t216 = ((t215 == ((uint8_t)59ULL)));
                                                if (!t216) {
                                                    goto gm_lb25;
                                                }
                                                int32_t t217 = gm_l3;
                                                uint8_t t218 = ((t217 == ((int32_t)0LL)));
                                                if (!t218) {
                                                    goto gm_lb25;
                                                }
                                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                                goto gm_fdone;
                                            }
gm_lb25:;
                                        }
gm_lb24:;
                                    }
                                }
                            }
gm_lb17:;
                        }
gm_lb12:;
                    }
                    uint8_t t219 = gm_l6;
                    uint8_t t220 = ((t219 == ((uint8_t)10ULL)));
                    gm_l5 = t220;
                    uint64_t t221 = gm_l4;
                    uint64_t r222; bool o223 = __builtin_add_overflow(t221, ((uint64_t)1ULL), &r222);
                    if (o223) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 359, 9);
                    uint64_t t224 = r222;
                    gm_l4 = t224;
                }
gm_lb3:;
            }
        }
        goto gm_ls225;
gm_ll29:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls225:;
gm_lb1:;
    }
    {
        void * t226 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t228 = gm_l2;
        uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t230 = (uintptr_t)t228;
        uint64_t t231 = (uintptr_t)t229;
        if (t230 > t231 || t231 > (uintptr_t)t227) gm_trap_slice(t230, t231, t227, gm_srccfhjr4r9mdef, 362, 24);
        uint64_t t232 = ((uintptr_t)t229) - (uintptr_t)t228;
        gm_b16_8 t233;
        GM_ST(void *, (uint8_t *)&t233, (void *)(((uint8_t *)t226 + (uintptr_t)t228 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t233 + 8, (uintptr_t)(t232));
        gm_l7 = t233;
        {
            gm_node wn234 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl461s7lla90, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 5, .result = (void *)&F.w5, .fw = NULL, .next = cx};
            gm_b16_8 t237 = gm_l7;
            gm_b0_1 t238 = gm_f_lines_9uns0k2_slrgj9r((void *)NULL, (&wn234), NULL, t237);
            if (gm_unw.kind) {
                goto gm_ll236;
            }
        }
        goto gm_ls239;
gm_ll236:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 5) {
        gm_unw.kind = GM_NONE; goto we235; }
        goto gm_lad;
gm_ls239:;
gm_lb26:;
we235:;
        gm_b16_8 t240 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t240);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
__attribute__((aligned(4))) void gm_f_items_of_q103oiv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_items_of_q103oiv F;
    gm_b16_8 gm_l0; /* code */
    uint64_t gm_l2; /* start */
    int32_t gm_l3; /* depth */
    uint64_t gm_l4; /* i */
    uint8_t gm_l5; /* line_start */
    uint8_t gm_l6; /* c */
    gm_b16_8 gm_l7; /* <tmp> */
    GM_STACK_CHECK(&F, 995u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l8;
    uint64_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    {
        gm_trqfvmjtt4sij t28;
        gm_f_list_epvducg_sso7d0d((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t28;
        gm_l2 = ((uint64_t)0ULL);
        gm_l3 = ((int32_t)0LL);
        gm_l4 = ((uint64_t)0ULL);
        gm_l5 = ((uint8_t)1);
        {
            for (;;) {
                uint64_t t30 = gm_l4;
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t32 = (t30 < t31);
                if (!t32) {
                    goto gm_lb1;
                }
                {
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t35 = gm_l4;
                    uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                    gm_l6 = t36;
                    {
                        {
                            uint8_t t37 = gm_l6;
                            uint8_t t38 = ((t37 == ((uint8_t)35ULL)));
                            if (!t38) {
                                goto gm_lb5;
                            }
                            uint8_t t39 = gm_l5;
                            if (!t39) {
                                goto gm_lb5;
                            }
                            {
                                for (;;) {
                                    uint64_t t41 = gm_l4;
                                    uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint8_t t43 = (t41 < t42);
                                    if (!t43) {
                                        goto gm_lb6;
                                    }
                                    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t46 = gm_l4;
                                    uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t44) + (uintptr_t)t46 * 1));
                                    uint8_t t48 = (!(t47 == ((uint8_t)10ULL)));
                                    if (!t48) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t49 = gm_l4;
                                        uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
                                        if (o51) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 329, 58);
                                        uint64_t t52 = r50;
                                        gm_l4 = t52;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            goto gm_lb3;
                        }
gm_lb5:;
                    }
gm_lb4:;
                    uint8_t t53 = gm_l6;
                    uint8_t t54 = ((t53 == ((uint8_t)34ULL)));
                    if (t54) {
                        gm_l8 = ((uint8_t)1);
                    } else {
                        uint8_t t55 = gm_l6;
                        uint8_t t56 = ((t55 == ((uint8_t)39ULL)));
                        gm_l8 = t56;
                    }
                    uint8_t t57 = gm_l8;
                    if (t57) {
                        uint64_t t58 = gm_l4;
                        uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                        if (o60) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 333, 13);
                        uint64_t t61 = r59;
                        gm_l4 = t61;
                        {
                            for (;;) {
                                uint64_t t63 = gm_l4;
                                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint8_t t65 = (t63 < t64);
                                if (!t65) {
                                    goto gm_lb9;
                                }
                                void * t66 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t68 = gm_l4;
                                uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t66) + (uintptr_t)t68 * 1));
                                uint8_t t70 = gm_l6;
                                uint8_t t71 = (!(t69 == t70));
                                if (!t71) {
                                    goto gm_lb9;
                                }
                                {
                                    uint64_t t72 = gm_l4;
                                    void * t73 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t75 = gm_l4;
                                    uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)t73) + (uintptr_t)t75 * 1));
                                    uint8_t t77 = ((t76 == ((uint8_t)92ULL)));
                                    if (t77) {
                                        gm_l9 = ((uint64_t)2ULL);
                                    } else {
                                        gm_l9 = ((uint64_t)1ULL);
                                    }
                                    uint64_t t78 = gm_l9;
                                    uint64_t r79; bool o80 = __builtin_add_overflow(t72, t78, &r79);
                                    if (o80) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 335, 17);
                                    uint64_t t81 = r79;
                                    gm_l4 = t81;
                                }
gm_lb11:;
                            }
                        }
gm_lb9:;
                    } else {
                        {
                            {
                                uint8_t t82 = gm_l6;
                                uint8_t t83 = ((t82 == ((uint8_t)47ULL)));
                                if (!t83) {
                                    goto gm_lb13;
                                }
                                uint64_t t84 = gm_l4;
                                uint64_t r85; bool o86 = __builtin_add_overflow(t84, ((uint64_t)1ULL), &r85);
                                if (o86) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 337, 32);
                                uint64_t t87 = r85;
                                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint8_t t89 = (t87 < t88);
                                if (!t89) {
                                    goto gm_lb13;
                                }
                                void * t90 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t92 = gm_l4;
                                uint64_t r93; bool o94 = __builtin_add_overflow(t92, ((uint64_t)1ULL), &r93);
                                if (o94) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 337, 58);
                                uint64_t t95 = r93;
                                if ((uintptr_t)t95 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t95, t91, gm_srccfhjr4r9mdef, 337, 53);
                                uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)t90) + (uintptr_t)t95 * 1));
                                uint8_t t97 = ((t96 == ((uint8_t)42ULL)));
                                if (!t97) {
                                    goto gm_lb13;
                                }
                                uint64_t t98 = gm_l4;
                                uint64_t r99; bool o100 = __builtin_add_overflow(t98, ((uint64_t)2ULL), &r99);
                                if (o100) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 338, 13);
                                uint64_t t101 = r99;
                                gm_l4 = t101;
                                {
                                    for (;;) {
                                        uint64_t t103 = gm_l4;
                                        uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
                                        if (o105) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 339, 19);
                                        uint64_t t106 = r104;
                                        uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                        uint8_t t108 = (t106 < t107);
                                        if (!t108) {
                                            goto gm_lb14;
                                        }
                                        void * t109 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                        uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                        uint64_t t111 = gm_l4;
                                        if ((uintptr_t)t111 >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)t111, t110, gm_srccfhjr4r9mdef, 339, 45);
                                        uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)t109) + (uintptr_t)t111 * 1));
                                        uint8_t t113 = ((t112 == ((uint8_t)42ULL)));
                                        if (t113) {
                                            void * t114 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                            uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint64_t t116 = gm_l4;
                                            uint64_t r117; bool o118 = __builtin_add_overflow(t116, ((uint64_t)1ULL), &r117);
                                            if (o118) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 339, 69);
                                            uint64_t t119 = r117;
                                            if ((uintptr_t)t119 >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)t119, t115, gm_srccfhjr4r9mdef, 339, 64);
                                            uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t114) + (uintptr_t)t119 * 1));
                                            uint8_t t121 = ((t120 == ((uint8_t)47ULL)));
                                            gm_l10 = t121;
                                        } else {
                                            gm_l10 = ((uint8_t)0);
                                        }
                                        uint8_t t122 = gm_l10;
                                        uint8_t t123 = (uint8_t)!t122;
                                        if (!t123) {
                                            goto gm_lb14;
                                        }
                                        {
                                            uint64_t t124 = gm_l4;
                                            uint64_t r125; bool o126 = __builtin_add_overflow(t124, ((uint64_t)1ULL), &r125);
                                            if (o126) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 339, 86);
                                            uint64_t t127 = r125;
                                            gm_l4 = t127;
                                        }
gm_lb16:;
                                    }
                                }
gm_lb14:;
                                uint64_t t128 = gm_l4;
                                uint64_t r129; bool o130 = __builtin_add_overflow(t128, ((uint64_t)1ULL), &r129);
                                if (o130) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 340, 13);
                                uint64_t t131 = r129;
                                gm_l4 = t131;
                                goto gm_lb12;
                            }
gm_lb13:;
                            {
                                {
                                    uint8_t t132 = gm_l6;
                                    uint8_t t133 = ((t132 == ((uint8_t)47ULL)));
                                    if (!t133) {
                                        goto gm_lb18;
                                    }
                                    uint64_t t134 = gm_l4;
                                    uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)1ULL), &r135);
                                    if (o136) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 341, 32);
                                    uint64_t t137 = r135;
                                    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint8_t t139 = (t137 < t138);
                                    if (!t139) {
                                        goto gm_lb18;
                                    }
                                    void * t140 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t142 = gm_l4;
                                    uint64_t r143; bool o144 = __builtin_add_overflow(t142, ((uint64_t)1ULL), &r143);
                                    if (o144) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 341, 58);
                                    uint64_t t145 = r143;
                                    if ((uintptr_t)t145 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t145, t141, gm_srccfhjr4r9mdef, 341, 53);
                                    uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)t140) + (uintptr_t)t145 * 1));
                                    uint8_t t147 = ((t146 == ((uint8_t)47ULL)));
                                    if (!t147) {
                                        goto gm_lb18;
                                    }
                                    {
                                        for (;;) {
                                            uint64_t t149 = gm_l4;
                                            uint64_t r150; bool o151 = __builtin_add_overflow(t149, ((uint64_t)1ULL), &r150);
                                            if (o151) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 342, 19);
                                            uint64_t t152 = r150;
                                            uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint8_t t154 = (t152 < t153);
                                            if (!t154) {
                                                goto gm_lb19;
                                            }
                                            void * t155 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                            uint64_t t156 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint64_t t157 = gm_l4;
                                            uint64_t r158; bool o159 = __builtin_add_overflow(t157, ((uint64_t)1ULL), &r158);
                                            if (o159) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 342, 45);
                                            uint64_t t160 = r158;
                                            if ((uintptr_t)t160 >= (uintptr_t)(t156)) gm_trap_index((uintptr_t)t160, t156, gm_srccfhjr4r9mdef, 342, 40);
                                            uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)t155) + (uintptr_t)t160 * 1));
                                            uint8_t t162 = (!(t161 == ((uint8_t)10ULL)));
                                            if (!t162) {
                                                goto gm_lb19;
                                            }
                                            {
                                                uint64_t t163 = gm_l4;
                                                uint64_t r164; bool o165 = __builtin_add_overflow(t163, ((uint64_t)1ULL), &r164);
                                                if (o165) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 342, 66);
                                                uint64_t t166 = r164;
                                                gm_l4 = t166;
                                            }
gm_lb21:;
                                        }
                                    }
gm_lb19:;
                                    goto gm_lb17;
                                }
gm_lb18:;
                                uint8_t t167 = gm_l6;
                                uint8_t t168 = ((t167 == ((uint8_t)123ULL)));
                                if (t168) {
                                    int32_t t169 = gm_l3;
                                    int32_t r170; bool o171 = __builtin_add_overflow(t169, ((int32_t)1LL), &r170);
                                    if (o171) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 344, 13);
                                    int32_t t172 = r170;
                                    gm_l3 = t172;
                                } else {
                                    uint8_t t173 = gm_l6;
                                    uint8_t t174 = ((t173 == ((uint8_t)125ULL)));
                                    if (t174) {
                                        int32_t t175 = gm_l3;
                                        int32_t r176; bool o177 = __builtin_sub_overflow(t175, ((int32_t)1LL), &r176);
                                        if (o177) gm_trap("integer overflow in `-`", gm_srccfhjr4r9mdef, 346, 13);
                                        int32_t t178 = r176;
                                        gm_l3 = t178;
                                        int32_t t179 = gm_l3;
                                        uint8_t t180 = (t179 < ((int32_t)0LL));
                                        if (t180) {
                                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                            goto gm_fdone;
                                        }
                                        {
                                            {
                                                int32_t t181 = gm_l3;
                                                uint8_t t182 = ((t181 == ((int32_t)0LL)));
                                                if (!t182) {
                                                    goto gm_lb23;
                                                }
                                                uint64_t t183 = gm_l4;
                                                uint64_t r184; bool o185 = __builtin_add_overflow(t183, ((uint64_t)1ULL), &r184);
                                                if (o185) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 348, 32);
                                                uint64_t t186 = r184;
                                                uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                uint8_t t188 = (t186 >= t187);
                                                if (t188) {
                                                    gm_l11 = ((uint8_t)1);
                                                } else {
                                                    void * t189 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                    uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint64_t t191 = gm_l4;
                                                    uint64_t r192; bool o193 = __builtin_add_overflow(t191, ((uint64_t)1ULL), &r192);
                                                    if (o193) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 348, 58);
                                                    uint64_t t194 = r192;
                                                    if ((uintptr_t)t194 >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)t194, t190, gm_srccfhjr4r9mdef, 348, 53);
                                                    uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)t189) + (uintptr_t)t194 * 1));
                                                    uint8_t t196 = ((t195 == ((uint8_t)10ULL)));
                                                    gm_l11 = t196;
                                                }
                                                uint8_t t197 = gm_l11;
                                                if (!t197) {
                                                    goto gm_lb23;
                                                }
                                                uint64_t t198 = gm_l4;
                                                uint64_t r199; bool o200 = __builtin_add_overflow(t198, ((uint64_t)2ULL), &r199);
                                                if (o200) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 349, 22);
                                                uint64_t t201 = r199;
                                                uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                uint64_t t203 = (t201 < t202 ? t201 : t202);
                                                gm_l4 = t203;
                                                void * t204 = (void *)((uint8_t *)&F.l1);
                                                void * t205 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                uint64_t t207 = gm_l2;
                                                uint64_t t208 = gm_l4;
                                                uint64_t t209 = (uintptr_t)t207;
                                                uint64_t t210 = (uintptr_t)t208;
                                                if (t209 > t210 || t210 > (uintptr_t)t206) gm_trap_slice(t209, t210, t206, gm_srccfhjr4r9mdef, 350, 28);
                                                uint64_t t211 = ((uintptr_t)t208) - (uintptr_t)t207;
                                                gm_b16_8 t212;
                                                GM_ST(void *, (uint8_t *)&t212, (void *)(((uint8_t *)t205 + (uintptr_t)t207 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(t211));
                                                gm_b0_1 t213 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t204, t212);
                                                if (gm_unw.kind) {
                                                    goto gm_ll29;
                                                }
                                                uint64_t t214 = gm_l4;
                                                gm_l2 = t214;
                                                gm_l5 = ((uint8_t)1);
                                                goto gm_lb3;
                                            }
gm_lb23:;
                                        }
gm_lb22:;
                                    } else {
                                        {
                                            {
                                                uint8_t t215 = gm_l6;
                                                uint8_t t216 = ((t215 == ((uint8_t)59ULL)));
                                                if (!t216) {
                                                    goto gm_lb25;
                                                }
                                                int32_t t217 = gm_l3;
                                                uint8_t t218 = ((t217 == ((int32_t)0LL)));
                                                if (!t218) {
                                                    goto gm_lb25;
                                                }
                                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                                goto gm_fdone;
                                            }
gm_lb25:;
                                        }
gm_lb24:;
                                    }
                                }
                            }
gm_lb17:;
                        }
gm_lb12:;
                    }
                    uint8_t t219 = gm_l6;
                    uint8_t t220 = ((t219 == ((uint8_t)10ULL)));
                    gm_l5 = t220;
                    uint64_t t221 = gm_l4;
                    uint64_t r222; bool o223 = __builtin_add_overflow(t221, ((uint64_t)1ULL), &r222);
                    if (o223) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 359, 9);
                    uint64_t t224 = r222;
                    gm_l4 = t224;
                }
gm_lb3:;
            }
        }
        goto gm_ls225;
gm_ll29:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls225:;
gm_lb1:;
    }
    {
        void * t226 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t228 = gm_l2;
        uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t230 = (uintptr_t)t228;
        uint64_t t231 = (uintptr_t)t229;
        if (t230 > t231 || t231 > (uintptr_t)t227) gm_trap_slice(t230, t231, t227, gm_srccfhjr4r9mdef, 362, 24);
        uint64_t t232 = ((uintptr_t)t229) - (uintptr_t)t228;
        gm_b16_8 t233;
        GM_ST(void *, (uint8_t *)&t233, (void *)(((uint8_t *)t226 + (uintptr_t)t228 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t233 + 8, (uintptr_t)(t232));
        gm_l7 = t233;
        {
            gm_node wn234 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl461s7lla90, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 5, .result = (void *)&F.w5, .fw = NULL, .next = cx};
            gm_b16_8 t237 = gm_l7;
            gm_b0_1 t238 = gm_f_lines_9uns0k2_slrgj9r((void *)NULL, (&wn234), NULL, t237);
            if (gm_unw.kind) {
                goto gm_ll236;
            }
        }
        goto gm_ls239;
gm_ll236:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 5) {
        gm_unw.kind = GM_NONE; goto we235; }
        goto gm_lad;
gm_ls239:;
gm_lb26:;
we235:;
        gm_b16_8 t240 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t240);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_line_reset_73tgnor(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_line_reset_73tgnor F;
    gm_b16_8 gm_l0; /* def */
    GM_STACK_CHECK(&F, 277u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spkrf9e7cr6h4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    uint8_t t4 = gm_f_contains_gkki4kq(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        gm_l1 = ((uint8_t)1);
    } else {
        gm_b16_8 t6 = gm_l0;
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)gm_ccmgjp6th6r));
        gm_tnpifv20irnph t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t7);
        gm_b16_8 t9 = gm_f_format_uaq30dv((void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        uint8_t t11 = gm_f_ends_with_biriu5l(t6, t10);
        gm_l1 = t11;
    }
    uint8_t t12 = gm_l1;
    if (t12) {
        gm_b16_8 t13 = gm_l0;
        F.ret = t13;
        goto gm_fret;
    }
    gm_b16_8 t14 = gm_l0;
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)gm_ccmgjp6th6r));
    gm_t6j6smj7qoctu t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t14);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t15);
    gm_b16_8 t17 = gm_f_format_q8i7gsb((void *)NULL, cx, NULL, &t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
    F.ret = t18;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_line_reset_73tgnor_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_line_reset_73tgnor F;
    gm_b16_8 gm_l0; /* def */
    GM_STACK_CHECK(&F, 277u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spkrf9e7cr6h4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    uint8_t t4 = gm_f_contains_gkki4kq(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        gm_l1 = ((uint8_t)1);
    } else {
        gm_b16_8 t6 = gm_l0;
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)gm_ccmgjp6th6r));
        gm_tnpifv20irnph t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t7);
        gm_b16_8 t9 = gm_f_format_uaq30dv_sso7d0d((void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        uint8_t t11 = gm_f_ends_with_biriu5l(t6, t10);
        gm_l1 = t11;
    }
    uint8_t t12 = gm_l1;
    if (t12) {
        gm_b16_8 t13 = gm_l0;
        F.ret = t13;
        goto gm_fret;
    }
    gm_b16_8 t14 = gm_l0;
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)gm_ccmgjp6th6r));
    gm_t6j6smj7qoctu t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t14);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t15);
    gm_b16_8 t17 = gm_f_format_q8i7gsb_sso7d0d((void *)NULL, cx, NULL, &t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
    F.ret = t18;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_optimized_unit_count_5mur81l(void * a0, uint64_t a1, gm_tf5srh4mp4b3i a2);
inline __attribute__((aligned(4))) void gm_f_proto_inline_pair_2n1pla4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_proto_inline_pair_2n1pla4 F;
    gm_b16_8 gm_l0; /* line */
    gm_b16_8 gm_l1; /* d */
    GM_STACK_CHECK(&F, 388u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l2;
    gm_b16_8 gm_l3;
    gm_th2lqbo77pvsc gm_l4;
    {
        gm_b16_8 t2 = gm_l0;
        gm_b16_8 t3;
        GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soa9mnl4ahjud));
        GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
        gm_f_strip_prefix_b4949s8((void *)&gm_l2, t2, t3);
    }
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t4) {
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        gm_l1 = t5;
    } else {
        gm_b16_8 t6 = gm_l0;
        gm_l1 = t6;
    }
    gm_b16_8 t7 = gm_l1;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sd1uj6gf5v8qh));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(7));
    uint8_t t9 = gm_f_contains_gkki4kq(t7, t8);
    uint8_t t10 = (uint8_t)!t9;
    if (t10) {
        gm_b16_8 t11 = gm_l1;
        gm_tnpifv20irnph t12;
        GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t11);
        gm_b16_8 t13 = gm_f_format_rse2efa((void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
        gm_l1 = t14;
    }
    {
        gm_b16_8 t15 = gm_l1;
        gm_b16_8 t16 = gm_l0;
        gm_f_external_f65nm8q((void *)&gm_l4, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
        if (t17) {
            gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            gm_l3 = t18;
        } else {
            gm_b16_8 t19 = gm_l0;
            gm_l3 = t19;
        }
        gm_b16_8 t20 = gm_l3;
        gm_tnpifv20irnph t21;
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
        gm_b16_8 t22 = gm_f_format_8vk4qi0((void *)NULL, cx, NULL, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6j6smj7qoctu *)gm_out) + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6j6smj7qoctu *)gm_out) + 16), t23);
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
inline __attribute__((aligned(4))) void gm_f_proto_inline_pair_2n1pla4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_proto_inline_pair_2n1pla4 F;
    gm_b16_8 gm_l0; /* line */
    gm_b16_8 gm_l1; /* d */
    GM_STACK_CHECK(&F, 388u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l2;
    gm_b16_8 gm_l3;
    gm_th2lqbo77pvsc gm_l4;
    {
        gm_b16_8 t2 = gm_l0;
        gm_b16_8 t3;
        GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soa9mnl4ahjud));
        GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
        gm_f_strip_prefix_b4949s8((void *)&gm_l2, t2, t3);
    }
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t4) {
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        gm_l1 = t5;
    } else {
        gm_b16_8 t6 = gm_l0;
        gm_l1 = t6;
    }
    gm_b16_8 t7 = gm_l1;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sd1uj6gf5v8qh));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(7));
    uint8_t t9 = gm_f_contains_gkki4kq(t7, t8);
    uint8_t t10 = (uint8_t)!t9;
    if (t10) {
        gm_b16_8 t11 = gm_l1;
        gm_tnpifv20irnph t12;
        GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t11);
        gm_b16_8 t13 = gm_f_format_rse2efa_sso7d0d((void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
        gm_l1 = t14;
    }
    {
        gm_b16_8 t15 = gm_l1;
        gm_b16_8 t16 = gm_l0;
        gm_f_external_f65nm8q_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
        if (t17) {
            gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            gm_l3 = t18;
        } else {
            gm_b16_8 t19 = gm_l0;
            gm_l3 = t19;
        }
        gm_b16_8 t20 = gm_l3;
        gm_tnpifv20irnph t21;
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
        gm_b16_8 t22 = gm_f_format_8vk4qi0_sso7d0d((void *)NULL, cx, NULL, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6j6smj7qoctu *)gm_out) + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6j6smj7qoctu *)gm_out) + 16), t23);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_set_depths_1781b1p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_set_depths_1781b1p F;
    gm_b16_8 gm_l0; /* decls */
    void * gm_l1; /* by_name */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    uint32_t gm_l6; /* depth */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l9; /* r */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    GM_STACK_CHECK(&F, 746u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9re6l0g6jicn gm_l14;
    gm_tqetrgo0q24b5 gm_l15;
    gm_b16_8 t19 = gm_l0;
    gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
    gm_l2 = t20;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t21 = gm_l3;
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t23 = (t21 < t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t24 = gm_l3;
                    void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t27 = gm_l3;
                    gm_t84tkl8vf34ko t28 = GM_LD(gm_t84tkl8vf34ko, (((uint8_t *)t25) + (uintptr_t)t27 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l14 + 0), t24);
                    GM_ST(gm_t84tkl8vf34ko, ((uint8_t *)&gm_l14 + 8), t28);
                }
                {
                    {
                        uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                        gm_l4 = t29;
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l14) + 8), 56);
                        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 48));
                        uint8_t t31 = (!(t30 == ((uint8_t)0ULL)));
                        if (t31) {
                            goto gm_lb3;
                        }
                        gm_l6 = ((uint32_t)0ULL);
                        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 32));
                        gm_l7 = t32;
                        gm_l8 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t33 = gm_l8;
                                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint8_t t35 = (t33 < t34);
                                if (!t35) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t38 = gm_l8;
                                    {
                                        {
                                            gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t36) + (uintptr_t)t38 * 16));
                                            gm_l9 = t39;
                                            gm_b16_8 t40 = gm_l9;
                                            gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
                                            uint8_t t42 = (gm_eq0iqiubfm7e(((uint8_t *)&t40), ((uint8_t *)&t41)));
                                            if (t42) {
                                                goto gm_lb8;
                                            }
                                            void * t43 = gm_l1;
                                            gm_b16_8 t44 = gm_l9;
                                            gm_f_get_ohh8mo3((void *)&gm_l15, t43, t44);
                                            uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l15))[40] != 0);
                                            if (t45) {
                                                memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l15), 40);
                                            } else {
                                                goto gm_lb8;
                                            }
                                            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                            gm_l11 = t46;
                                            gm_l12 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t47 = gm_l12;
                                                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                    uint8_t t49 = (t47 < t48);
                                                    if (!t49) {
                                                        goto gm_lb11;
                                                    }
                                                    {
                                                        void * t50 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                        uint64_t t52 = gm_l12;
                                                        {
                                                            {
                                                                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                                                                gm_l13 = t53;
                                                                {
                                                                    {
                                                                        uint64_t t54 = gm_l13;
                                                                        uint64_t t55 = gm_l4;
                                                                        uint8_t t56 = (t54 < t55);
                                                                        if (!t56) {
                                                                            goto gm_lb17;
                                                                        }
                                                                        void * t57 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                        uint64_t t59 = gm_l13;
                                                                        if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_srccfhjr4r9mdef, 657, 30);
                                                                        uint8_t t60 = GM_LD(uint8_t, ((((uint8_t *)t57) + (uintptr_t)t59 * 56) + 48));
                                                                        uint8_t t61 = ((t60 == ((uint8_t)0ULL)));
                                                                        if (!t61) {
                                                                            goto gm_lb17;
                                                                        }
                                                                        uint32_t t62 = gm_l6;
                                                                        void * t63 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                        uint64_t t65 = gm_l13;
                                                                        if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_srccfhjr4r9mdef, 657, 77);
                                                                        uint32_t t66 = GM_LD(uint32_t, ((((uint8_t *)t63) + (uintptr_t)t65 * 56) + 52));
                                                                        uint32_t r67; bool o68 = __builtin_add_overflow(t66, ((uint32_t)1ULL), &r67);
                                                                        if (o68) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 657, 77);
                                                                        uint32_t t69 = r67;
                                                                        uint32_t t70 = (t62 > t69 ? t62 : t69);
                                                                        gm_l6 = t70;
                                                                        goto gm_lb16;
                                                                    }
gm_lb17:;
                                                                }
gm_lb16:;
                                                                goto gm_lb14;
                                                            }
gm_lb15:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 656, 13);
                                                        }
gm_lb14:;
                                                    }
gm_lb13:;
                                                    uint64_t t71 = gm_l12;
                                                    uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l12 = t72;
                                                }
                                            }
gm_lb11:;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 653, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t73 = gm_l8;
                                uint64_t t74 = (uint64_t)((uint64_t)t73 + (uint64_t)((uint64_t)1ULL));
                                gm_l8 = t74;
                            }
                        }
gm_lb6:;
                        void * t75 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t77 = gm_l4;
                        if ((uintptr_t)t77 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t77, t76, gm_srccfhjr4r9mdef, 660, 9);
                        uint32_t t78 = gm_l6;
                        GM_ST(uint32_t, ((((uint8_t *)t75) + (uintptr_t)t77 * 56) + 52), t78);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 650, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t79 = gm_l3;
            uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t80;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_set_depths_1781b1p_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_set_depths_1781b1p F;
    gm_b16_8 gm_l0; /* decls */
    void * gm_l1; /* by_name */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    uint32_t gm_l6; /* depth */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l9; /* r */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    GM_STACK_CHECK(&F, 746u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9re6l0g6jicn gm_l14;
    gm_tqetrgo0q24b5 gm_l15;
    gm_b16_8 t19 = gm_l0;
    gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
    gm_l2 = t20;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t21 = gm_l3;
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t23 = (t21 < t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t24 = gm_l3;
                    void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t27 = gm_l3;
                    gm_t84tkl8vf34ko t28 = GM_LD(gm_t84tkl8vf34ko, (((uint8_t *)t25) + (uintptr_t)t27 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l14 + 0), t24);
                    GM_ST(gm_t84tkl8vf34ko, ((uint8_t *)&gm_l14 + 8), t28);
                }
                {
                    {
                        uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                        gm_l4 = t29;
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l14) + 8), 56);
                        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 48));
                        uint8_t t31 = (!(t30 == ((uint8_t)0ULL)));
                        if (t31) {
                            goto gm_lb3;
                        }
                        gm_l6 = ((uint32_t)0ULL);
                        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 32));
                        gm_l7 = t32;
                        gm_l8 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t33 = gm_l8;
                                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint8_t t35 = (t33 < t34);
                                if (!t35) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t38 = gm_l8;
                                    {
                                        {
                                            gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t36) + (uintptr_t)t38 * 16));
                                            gm_l9 = t39;
                                            gm_b16_8 t40 = gm_l9;
                                            gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
                                            uint8_t t42 = (gm_eq0iqiubfm7e(((uint8_t *)&t40), ((uint8_t *)&t41)));
                                            if (t42) {
                                                goto gm_lb8;
                                            }
                                            void * t43 = gm_l1;
                                            gm_b16_8 t44 = gm_l9;
                                            gm_f_get_ohh8mo3((void *)&gm_l15, t43, t44);
                                            uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l15))[40] != 0);
                                            if (t45) {
                                                memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l15), 40);
                                            } else {
                                                goto gm_lb8;
                                            }
                                            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                            gm_l11 = t46;
                                            gm_l12 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t47 = gm_l12;
                                                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                    uint8_t t49 = (t47 < t48);
                                                    if (!t49) {
                                                        goto gm_lb11;
                                                    }
                                                    {
                                                        void * t50 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                        uint64_t t52 = gm_l12;
                                                        {
                                                            {
                                                                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                                                                gm_l13 = t53;
                                                                {
                                                                    {
                                                                        uint64_t t54 = gm_l13;
                                                                        uint64_t t55 = gm_l4;
                                                                        uint8_t t56 = (t54 < t55);
                                                                        if (!t56) {
                                                                            goto gm_lb17;
                                                                        }
                                                                        void * t57 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                        uint64_t t59 = gm_l13;
                                                                        if ((uintptr_t)t59 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t59, t58, gm_srccfhjr4r9mdef, 657, 30);
                                                                        uint8_t t60 = GM_LD(uint8_t, ((((uint8_t *)t57) + (uintptr_t)t59 * 56) + 48));
                                                                        uint8_t t61 = ((t60 == ((uint8_t)0ULL)));
                                                                        if (!t61) {
                                                                            goto gm_lb17;
                                                                        }
                                                                        uint32_t t62 = gm_l6;
                                                                        void * t63 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                        uint64_t t65 = gm_l13;
                                                                        if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_srccfhjr4r9mdef, 657, 77);
                                                                        uint32_t t66 = GM_LD(uint32_t, ((((uint8_t *)t63) + (uintptr_t)t65 * 56) + 52));
                                                                        uint32_t r67; bool o68 = __builtin_add_overflow(t66, ((uint32_t)1ULL), &r67);
                                                                        if (o68) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 657, 77);
                                                                        uint32_t t69 = r67;
                                                                        uint32_t t70 = (t62 > t69 ? t62 : t69);
                                                                        gm_l6 = t70;
                                                                        goto gm_lb16;
                                                                    }
gm_lb17:;
                                                                }
gm_lb16:;
                                                                goto gm_lb14;
                                                            }
gm_lb15:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 656, 13);
                                                        }
gm_lb14:;
                                                    }
gm_lb13:;
                                                    uint64_t t71 = gm_l12;
                                                    uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l12 = t72;
                                                }
                                            }
gm_lb11:;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 653, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t73 = gm_l8;
                                uint64_t t74 = (uint64_t)((uint64_t)t73 + (uint64_t)((uint64_t)1ULL));
                                gm_l8 = t74;
                            }
                        }
gm_lb6:;
                        void * t75 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t77 = gm_l4;
                        if ((uintptr_t)t77 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t77, t76, gm_srccfhjr4r9mdef, 660, 9);
                        uint32_t t78 = gm_l6;
                        GM_ST(uint32_t, ((((uint8_t *)t75) + (uintptr_t)t77 * 56) + 52), t78);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 650, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t79 = gm_l3;
            uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t80;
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
inline __attribute__((aligned(4))) uint64_t gm_f_skip_directives_n5af81d(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_skip_directives_n5af81d F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* end */
    GM_STACK_CHECK_SHALLOW(&F, 244u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l3;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t5 = gm_l1;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t7 = (t5 < t6);
            if (!t7) {
                goto gm_lb1;
            }
            void * t8 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t10 = gm_l1;
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t8) + (uintptr_t)t10 * 1));
            uint8_t t12 = ((t11 == ((uint8_t)35ULL)));
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t15 = gm_l1;
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t17 = ((uintptr_t)t16) - (uintptr_t)t15;
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(((uint8_t *)t13 + (uintptr_t)t15 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(t17));
                gm_b16_8 t19;
                GM_ST(void *, (uint8_t *)&t19, (void *)(gm_so514oj5nbhcu));
                GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(1));
                gm_tf5srh4mp4b3i t20 = gm_f_find_nab29co(t18, t19);
                gm_l3 = t20;
                uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
                if (t21) {
                    uint64_t t22 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
                    gm_l2 = t22;
                } else {
                    goto gm_lb1;
                }
                uint64_t t23 = gm_l1;
                uint64_t t24 = gm_l2;
                uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
                if (o26) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 105, 18);
                uint64_t t27 = r25;
                uint64_t r28; bool o29 = __builtin_add_overflow(t23, t27, &r28);
                if (o29) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 105, 9);
                uint64_t t30 = r28;
                gm_l1 = t30;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t31 = gm_l1;
    F.ret = t31;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_skip_literal_17lq2p8(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_skip_literal_17lq2p8 F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l1; /* i */
    uint8_t gm_l2; /* q */
    uint64_t gm_l3; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 224u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l4;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t7 = gm_l1;
    if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srccfhjr4r9mdef, 438, 10);
    uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)t7 * 1));
    gm_l2 = t8;
    uint64_t t9 = gm_l1;
    uint64_t r10; bool o11 = __builtin_add_overflow(t9, ((uint64_t)1ULL), &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 439, 10);
    uint64_t t12 = r10;
    gm_l3 = t12;
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            void * t16 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t18 = gm_l3;
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
            uint8_t t20 = gm_l2;
            uint8_t t21 = (!(t19 == t20));
            if (!t21) {
                goto gm_lb1;
            }
            {
                uint64_t t22 = gm_l3;
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t25 = gm_l3;
                uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t23) + (uintptr_t)t25 * 1));
                uint8_t t27 = ((t26 == ((uint8_t)92ULL)));
                if (t27) {
                    gm_l4 = ((uint64_t)2ULL);
                } else {
                    gm_l4 = ((uint64_t)1ULL);
                }
                uint64_t t28 = gm_l4;
                uint64_t r29; bool o30 = __builtin_add_overflow(t22, t28, &r29);
                if (o30) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 441, 9);
                uint64_t t31 = r29;
                gm_l3 = t31;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t32 = gm_l3;
    uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 443, 6);
    uint64_t t35 = r33;
    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t37 = (t35 < t36 ? t35 : t36);
    F.ret = t37;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_sort_name_ro82p6b(void * a0);
__attribute__((aligned(4))) void gm_f_split_by_file_hgjqgsp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_split_by_file_hgjqgsp F;
    void * gm_l0; /* parts */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t6j6smj7qoctu gm_l6; /* o */
    gm_b16_8 gm_l8; /* all */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l11; /* item */
    gm_t6j6smj7qoctu gm_l12; /* d */
    gm_t6j6smj7qoctu gm_l13; /* f */
    gm_b16_8 gm_l14; /* name */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    gm_b16_8 gm_l22; /* <tmp> */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* i */
    void * gm_l29; /* l */
    gm_b16_8 gm_l32; /* first */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    gm_b16_8 gm_l39; /* def */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* k */
    gm_b16_8 gm_l47; /* <tmp> */
    uint64_t gm_l48; /* <tmp> */
    gm_t6j6smj7qoctu gm_l49; /* f */
    GM_STACK_CHECK(&F, 4020u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t6j6smj7qoctu gm_l50;
    gm_th2lqbo77pvsc gm_l51;
    gm_ttu09lij36f8c gm_l52;
    gm_ttu09lij36f8c gm_l53;
    gm_th2lqbo77pvsc gm_l54;
    gm_t9re6l0g6jicn gm_l55;
    void * gm_l56;
    gm_tmupb6k0asuti gm_l57;
    {
        {
            {
                {
                    {
                        void * t59 = gm_l0;
                        uint64_t t60 = GM_LD(uint64_t, ((((uint8_t *)t59) + 96) + 8));
                        uint8_t t61 = ((t60 == ((uint64_t)0ULL)));
                        if (!t61) {
                            goto gm_lb3;
                        }
                        void * t62 = gm_l0;
                        uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t62) + 64) + 8));
                        uint8_t t64 = (t63 > ((uint64_t)0ULL));
                        if (!t64) {
                            goto gm_lb3;
                        }
                        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
                        goto gm_fdone;
                    }
gm_lb3:;
                }
gm_lb2:;
                gm_trqfvmjtt4sij t65;
                gm_f_list_016fo30((void *)&t65, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l1 = t65;
                void * t66 = (void *)((uint8_t *)&F.l1);
                void * t67 = gm_l0;
                gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)t67) + 128));
                gm_b0_1 t69 = gm_f_decls_of_srep9du((void *)NULL, cx, NULL, t66, t68, ((uint8_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t70 = (void *)((uint8_t *)&F.l1);
                void * t71 = gm_l0;
                gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 144));
                gm_b0_1 t73 = gm_f_decls_of_srep9du((void *)NULL, cx, NULL, t70, t72, ((uint8_t)1ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_ti1pf1a08scv7 t74;
                gm_f_hash_map_lljdp3h((void *)&t74, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t74;
                gm_trqfvmjtt4sij t75;
                gm_f_list_1g734tk((void *)&t75, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld58_1;
                }
                F.l3 = t75;
                void * t76 = gm_l0;
                gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)t76) + 96));
                gm_l4 = t77;
                gm_l5 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t79 = gm_l5;
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t81 = (t79 < t80);
                        if (!t81) {
                            goto gm_lb4;
                        }
                        {
                            void * t82 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t84 = gm_l5;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l6), (((uint8_t *)t82) + (uintptr_t)t84 * 32), 32);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t85;
                                        gm_f_list_c8kt75n((void *)&t85, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ll78;
                                        }
                                        F.l7 = t85;
                                    }
                                    {
                                        gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 16));
                                        gm_f_items_of_q103oiv((void *)&gm_l51, (void *)NULL, cx, NULL, t86);
                                        if (gm_unw.kind) {
                                            goto gm_ll78;
                                        }
                                    }
                                    uint8_t t87 = (uint8_t)((((uint8_t *)&gm_l51))[16] != 0);
                                    if (t87) {
                                        gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l51));
                                        gm_l8 = t88;
                                    } else {
                                        memset(&F.ret, 0, sizeof F.ret);
                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                        goto gm_ll78;
                                    }
                                    gm_b16_8 t89 = gm_l8;
                                    gm_l9 = t89;
                                    gm_l10 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t91 = gm_l10;
                                            uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                            uint8_t t93 = (t91 < t92);
                                            if (!t93) {
                                                goto gm_lb9;
                                            }
                                            {
                                                void * t94 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                                uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                                uint64_t t96 = gm_l10;
                                                {
                                                    {
                                                        gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)t94) + (uintptr_t)t96 * 16));
                                                        gm_l11 = t97;
                                                        {
                                                            {
                                                                {
                                                                    gm_b16_8 t98 = gm_l11;
                                                                    gm_f_inline_definition_6aokb9d((void *)&gm_l52, (void *)NULL, cx, NULL, t98, ((uint64_t)1600ULL));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll90;
                                                                    }
                                                                }
                                                                uint8_t t99 = (uint8_t)((((uint8_t *)&gm_l52))[32] != 0);
                                                                if (!t99) {
                                                                    goto gm_lb15;
                                                                }
                                                                {
                                                                    memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l52), 32);
                                                                }
                                                                void * t100 = (void *)((uint8_t *)&F.l2);
                                                                gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 16));
                                                                uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                                                gm_b0_1 t103 = gm_f_put_qoojoqv((void *)NULL, cx, NULL, t100, t101, t102);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll90;
                                                                }
                                                                {
                                                                    void * t104 = (void *)((uint8_t *)&F.l1);
                                                                    gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                                                                    gm_b16_8 t106 = gm_f_line_reset_73tgnor((void *)NULL, cx, NULL, t105);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll90;
                                                                    }
                                                                    gm_b16_8 t107 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 16));
                                                                    gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                                                                    gm_b16_8 t109 = gm_f_gm_names_6ner0lu((void *)NULL, cx, NULL, t108);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll90;
                                                                    }
                                                                    gm_t84tkl8vf34ko t110;
                                                                    GM_ST(uint8_t, (uint8_t *)&t110 + 49, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&t110 + 50, 0);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t110 + 0), t106);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t110 + 16), t107);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t110 + 32), t109);
                                                                    GM_ST(uint8_t, ((uint8_t *)&t110 + 48), ((uint8_t)5ULL));
                                                                    GM_ST(uint32_t, ((uint8_t *)&t110 + 52), ((uint32_t)0ULL));
                                                                    gm_b0_1 t111 = gm_f_push_rda4o9n((void *)NULL, cx, NULL, t104, &t110);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll90;
                                                                    }
                                                                }
                                                                goto gm_lb11;
                                                            }
gm_lb15:;
                                                        }
gm_lb14:;
                                                        {
                                                            gm_b16_8 t112 = gm_l11;
                                                            gm_f_function_o2lv8g6((void *)&gm_l53, (void *)NULL, cx, NULL, t112);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll90;
                                                            }
                                                        }
                                                        uint8_t t113 = (uint8_t)((((uint8_t *)&gm_l53))[32] != 0);
                                                        if (t113) {
                                                            memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l53), 32);
                                                        } else {
                                                            memset(&F.ret, 0, sizeof F.ret);
                                                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                                            goto gm_ll90;
                                                        }
                                                        {
                                                            gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                            gm_f_c_fn_name_77uspqp((void *)&gm_l54, t114);
                                                        }
                                                        uint8_t t115 = (uint8_t)((((uint8_t *)&gm_l54))[16] != 0);
                                                        if (t115) {
                                                            gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l54));
                                                            gm_l14 = t116;
                                                        } else {
                                                            memset(&F.ret, 0, sizeof F.ret);
                                                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                                            goto gm_ll90;
                                                        }
                                                        {
                                                            void * t117 = (void *)((uint8_t *)&F.l7);
                                                            gm_b16_8 t118 = gm_l14;
                                                            gm_b16_8 t119 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l13) + 16));
                                                            gm_b16_8 t120 = gm_f_line_reset_73tgnor((void *)NULL, cx, NULL, t119);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll90;
                                                            }
                                                            gm_t6j6smj7qoctu t121;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 0), t118);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 16), t120);
                                                            gm_b0_1 t122 = gm_f_push_0ek3ea4((void *)NULL, cx, NULL, t117, &t121);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll90;
                                                            }
                                                        }
                                                        {
                                                            void * t123 = (void *)((uint8_t *)&F.l1);
                                                            gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                            gm_tnpifv20irnph t125;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t125 + 0), t124);
                                                            gm_b16_8 t126 = gm_f_format_uaq30dv((void *)NULL, cx, NULL, t125);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll90;
                                                            }
                                                            gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&t126));
                                                            gm_b16_8 t128 = gm_l14;
                                                            gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                            gm_b16_8 t130 = gm_f_gm_names_6ner0lu((void *)NULL, cx, NULL, t129);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll90;
                                                            }
                                                            gm_t84tkl8vf34ko t131;
                                                            GM_ST(uint8_t, (uint8_t *)&t131 + 49, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t131 + 50, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t131 + 0), t127);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t131 + 16), t128);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t131 + 32), t130);
                                                            GM_ST(uint8_t, ((uint8_t *)&t131 + 48), ((uint8_t)2ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t131 + 52), ((uint32_t)0ULL));
                                                            gm_b0_1 t132 = gm_f_push_rda4o9n((void *)NULL, cx, NULL, t123, &t131);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll90;
                                                            }
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 554, 9);
                                                }
gm_lb12:;
                                            }
gm_lb11:;
                                            uint64_t t133 = gm_l10;
                                            uint64_t t134 = (uint64_t)((uint64_t)t133 + (uint64_t)((uint64_t)1ULL));
                                            gm_l10 = t134;
                                        }
                                    }
                                    goto gm_ls135;
gm_ll90:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb9; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb11; }
                                    }
                                    goto gm_ll78;
gm_ls135:;
gm_lb9:;
                                    {
                                        void * t136 = (void *)((uint8_t *)&F.l3);
                                        gm_b0_1 t137 = gm_f_push_rlpbnuq((void *)NULL, cx, NULL, t136, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l7)));
                                        if (gm_unw.kind) {
                                            goto gm_ll78;
                                        }
                                    }
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 551, 5);
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t138 = gm_l5;
                        uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
                        gm_l5 = t139;
                    }
                }
                goto gm_ls140;
gm_ll78:;
                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb4; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb6; }
                }
                goto gm_ld58_1;
gm_ls140:;
gm_lb4:;
            }
            {
                gm_trqfvmjtt4sij t141;
                gm_f_list_1g734tk((void *)&t141, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld58_1;
                }
                F.l15 = t141;
                gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_l16 = t142;
                gm_l17 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t144 = gm_l17;
                        uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                        uint8_t t146 = (t144 < t145);
                        if (!t146) {
                            goto gm_lb16;
                        }
                        {
                            void * t147 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t149 = gm_l17;
                            {
                                {
                                    void * t150 = (void *)((uint8_t *)&F.l15);
                                    gm_trqfvmjtt4sij t151;
                                    gm_f_list_c8kt75n((void *)&t151, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_ll143;
                                    }
                                    gm_b0_1 t152 = gm_f_push_rlpbnuq((void *)NULL, cx, NULL, t150, &t151);
                                    if (gm_unw.kind) {
                                        goto gm_ll143;
                                    }
                                    goto gm_lb19;
                                }
gm_lb20:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 568, 5);
                            }
gm_lb19:;
                        }
gm_lb18:;
                        uint64_t t153 = gm_l17;
                        uint64_t t154 = (uint64_t)((uint64_t)t153 + (uint64_t)((uint64_t)1ULL));
                        gm_l17 = t154;
                    }
                }
                goto gm_ls155;
gm_ll143:;
                if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb16; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb18; }
                }
                goto gm_ld58_1;
gm_ls155:;
gm_lb16:;
                void * t156 = gm_l0;
                gm_b16_8 t157 = GM_LD(gm_b16_8, (((uint8_t *)t156) + 16));
                gm_l18 = t157;
                {
                    gm_node wn158 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl3eohg13ts7, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 3, .result = (void *)&F.w3, .fw = NULL, .next = cx};
                    gm_b16_8 t161 = gm_l18;
                    gm_b0_1 t162 = gm_f_lines_9uns0k2_svfnvj3((void *)NULL, (&wn158), NULL, t161);
                    if (gm_unw.kind) {
                        goto gm_ll160;
                    }
                }
                goto gm_ls163;
gm_ll160:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 3) {
                gm_unw.kind = GM_NONE; goto we159; }
                goto gm_ld58_1;
gm_ls163:;
gm_lb21:;
we159:;
                gm_trqfvmjtt4sij t164;
                gm_f_list_b7l80f8((void *)&t164, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld58_1;
                }
                F.l19 = t164;
                gm_l21 = ((uint64_t)0ULL);
                gm_l20 = ((uint64_t)16ULL);
                {
                    for (;;) {
                        uint64_t t166 = gm_l21;
                        uint64_t t167 = gm_l20;
                        uint8_t t168 = (t166 < t167);
                        if (!t168) {
                            goto gm_lb22;
                        }
                        {
                            {
                                {
                                    void * t169 = (void *)((uint8_t *)&F.l19);
                                    gm_trqfvmjtt4sij t170;
                                    gm_f_list_epvducg((void *)&t170, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_ll165;
                                    }
                                    gm_b0_1 t171 = gm_f_push_vnejmrp((void *)NULL, cx, NULL, t169, &t170);
                                    if (gm_unw.kind) {
                                        goto gm_ll165;
                                    }
                                    goto gm_lb25;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 584, 5);
                            }
gm_lb25:;
                        }
gm_lb24:;
                        uint64_t t172 = gm_l21;
                        uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                        gm_l21 = t173;
                    }
                }
                goto gm_ls174;
gm_ll165:;
                if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb22; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb24; }
                }
                goto gm_ld58_1;
gm_ls174:;
gm_lb22:;
                void * t175 = gm_l0;
                gm_b16_8 t176 = GM_LD(gm_b16_8, (((uint8_t *)t175) + 32));
                gm_l22 = t176;
                {
                    gm_node wn177 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl0rv6t1kjg3, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 5, .result = (void *)&F.w5, .fw = NULL, .next = cx};
                    gm_b16_8 t180 = gm_l22;
                    gm_b0_1 t181 = gm_f_lines_9uns0k2_scha0pm((void *)NULL, (&wn177), NULL, t180);
                    if (gm_unw.kind) {
                        goto gm_ll179;
                    }
                }
                goto gm_ls182;
gm_ll179:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 5) {
                gm_unw.kind = GM_NONE; goto we178; }
                goto gm_ld58_1;
gm_ls182:;
gm_lb27:;
we178:;
                gm_ti1pf1a08scv7 t183;
                gm_f_hash_map_dklib0j((void *)&t183, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_ld58_1;
                }
                F.l23 = t183;
            }
            {
                gm_trqfvmjtt4sij t184;
                gm_f_list_5dhgg4i((void *)&t184, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld58_2;
                }
                F.l24 = t184;
                gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&t185));
                gm_l25 = t186;
                gm_l26 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t188 = gm_l26;
                        uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                        uint8_t t190 = (t188 < t189);
                        if (!t190) {
                            goto gm_lb28;
                        }
                        {
                            {
                                uint64_t t191 = gm_l26;
                                void * t192 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                uint64_t t194 = gm_l26;
                                gm_t84tkl8vf34ko t195 = GM_LD(gm_t84tkl8vf34ko, (((uint8_t *)t192) + (uintptr_t)t194 * 56));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l55 + 0), t191);
                                GM_ST(gm_t84tkl8vf34ko, ((uint8_t *)&gm_l55 + 8), t195);
                            }
                            {
                                {
                                    uint64_t t196 = GM_LD(uint64_t, ((uint8_t *)&gm_l55));
                                    gm_l27 = t196;
                                    memmove(((uint8_t *)&F.l28), (((uint8_t *)&gm_l55) + 8), 56);
                                    uint64_t t197 = GM_LD(uint64_t, ((((uint8_t *)&F.l28) + 16) + 8));
                                    uint8_t t198 = ((t197 == ((uint64_t)0ULL)));
                                    if (t198) {
                                        void * t199 = (void *)((uint8_t *)&F.l24);
                                        uint64_t t200 = gm_l27;
                                        gm_b0_1 t201 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t199, t200);
                                        if (gm_unw.kind) {
                                            goto gm_ll187;
                                        }
                                        goto gm_lb30;
                                    }
                                    {
                                        {
                                            void * t202 = (void *)((uint8_t *)&F.l23);
                                            gm_b16_8 t203 = GM_LD(gm_b16_8, (((uint8_t *)&F.l28) + 16));
                                            void * t204 = gm_f_get_ptr_53uc4fm(t202, t203);
                                            gm_l56 = t204;
                                            uint8_t t205 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l56)) != 0);
                                            if (!t205) {
                                                goto gm_lb34;
                                            }
                                            void * t206 = GM_LD(void *, ((uint8_t *)&gm_l56));
                                            gm_l29 = t206;
                                            void * t207 = gm_l29;
                                            uint64_t t208 = gm_l27;
                                            gm_b0_1 t209 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t207, t208);
                                            if (gm_unw.kind) {
                                                goto gm_ll187;
                                            }
                                            goto gm_lb33;
                                        }
gm_lb34:;
                                        {
                                            gm_trqfvmjtt4sij t210;
                                            gm_f_list_5dhgg4i((void *)&t210, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll187;
                                            }
                                            F.l30 = t210;
                                        }
                                        void * t211 = (void *)((uint8_t *)&F.l30);
                                        uint64_t t212 = gm_l27;
                                        gm_b0_1 t213 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t211, t212);
                                        if (gm_unw.kind) {
                                            goto gm_ll187;
                                        }
                                        {
                                            void * t214 = (void *)((uint8_t *)&F.l23);
                                            gm_b16_8 t215 = GM_LD(gm_b16_8, (((uint8_t *)&F.l28) + 16));
                                            gm_b0_1 t216 = gm_f_put_7o5vpta((void *)NULL, cx, NULL, t214, t215, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l30)));
                                            if (gm_unw.kind) {
                                                goto gm_ll187;
                                            }
                                        }
                                    }
gm_lb33:;
                                    goto gm_lb31;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 600, 5);
                            }
gm_lb31:;
                        }
gm_lb30:;
                        uint64_t t217 = gm_l26;
                        uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)1ULL));
                        gm_l26 = t218;
                    }
                }
                goto gm_ls219;
gm_ll187:;
                if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb28; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb30; }
                }
                goto gm_ld58_2;
gm_ls219:;
gm_lb28:;
                gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                void * t221 = (void *)((uint8_t *)&F.l23);
                gm_b0_1 t222 = gm_f_set_depths_1781b1p((void *)NULL, cx, NULL, t220, t221);
                if (gm_unw.kind) {
                    goto gm_ld58_2;
                }
            }
            {
                gm_trqfvmjtt4sij t223;
                gm_f_list_epvducg((void *)&t223, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld58_2;
                }
                F.l31 = t223;
                void * t224 = gm_l0;
                gm_b16_8 t225 = GM_LD(gm_b16_8, (((uint8_t *)t224) + 48));
                void * t226 = gm_l0;
                gm_b16_8 t227 = GM_LD(gm_b16_8, (((uint8_t *)t226) + 80));
                gm_t6j6smj7qoctu t228;
                GM_ST(gm_b16_8, ((uint8_t *)&t228 + 0), t225);
                GM_ST(gm_b16_8, ((uint8_t *)&t228 + 16), t227);
                gm_b16_8 t229 = gm_f_format_8n626pi((void *)NULL, cx, NULL, &t228);
                if (gm_unw.kind) {
                    goto gm_ld58_2;
                }
                gm_l32 = t229;
                void * t230 = (void *)((uint8_t *)&F.l31);
                gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                gm_b16_8 t232 = GM_LD(gm_b16_8, ((uint8_t *)&t231));
                void * t233 = (void *)((uint8_t *)&F.l23);
                gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                gm_b16_8 t235 = GM_LD(gm_b16_8, ((uint8_t *)&t234));
                gm_b16_8 t236 = gm_l32;
                gm_b16_8 t237 = GM_LD(gm_b16_8, ((uint8_t *)&t236));
                void * t238 = gm_l0;
                gm_b16_8 t239 = GM_LD(gm_b16_8, (((uint8_t *)t238) + 160));
                gm_b16_8 t240 = gm_f_unit_text_mmejmp8((void *)NULL, cx, NULL, t232, t233, t235, t237, t239);
                if (gm_unw.kind) {
                    goto gm_ld58_2;
                }
                gm_b0_1 t241 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t230, t240);
                if (gm_unw.kind) {
                    goto gm_ld58_2;
                }
                gm_b16_8 t242 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                gm_l33 = t242;
                gm_l34 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t244 = gm_l34;
                        uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint8_t t246 = (t244 < t245);
                        if (!t246) {
                            goto gm_lb35;
                        }
                        {
                            void * t247 = GM_LD(void *, ((uint8_t *)&gm_l33));
                            uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                            uint64_t t249 = gm_l34;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l35), (((uint8_t *)t247) + (uintptr_t)t249 * 40), 40);
                                    }
                                    uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
                                    uint8_t t251 = ((t250 == ((uint64_t)0ULL)));
                                    if (t251) {
                                        goto gm_lb37;
                                    }
                                    gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                    gm_f_sort_skeree7(t252);
                                    {
                                        gm_trqfvmjtt4sij t253;
                                        gm_f_list_uvfu1k1((void *)&t253, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ll243;
                                        }
                                        F.l36 = t253;
                                    }
                                    gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                    gm_l37 = t254;
                                    gm_l38 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t256 = gm_l38;
                                            uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                            uint8_t t258 = (t256 < t257);
                                            if (!t258) {
                                                goto gm_lb40;
                                            }
                                            {
                                                void * t259 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                uint64_t t261 = gm_l38;
                                                {
                                                    {
                                                        gm_b16_8 t262 = GM_LD(gm_b16_8, (((uint8_t *)t259) + (uintptr_t)t261 * 16));
                                                        gm_l39 = t262;
                                                        void * t263 = (void *)((uint8_t *)&F.l36);
                                                        gm_b16_8 t264 = gm_l39;
                                                        gm_tnpifv20irnph t265;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t265 + 0), t264);
                                                        gm_b0_1 t266 = gm_f_write_cdouvhd((void *)NULL, cx, NULL, t263, t265);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll255;
                                                        }
                                                        goto gm_lb43;
                                                    }
gm_lb44:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 622, 9);
                                                }
gm_lb43:;
                                            }
gm_lb42:;
                                            uint64_t t267 = gm_l38;
                                            uint64_t t268 = (uint64_t)((uint64_t)t267 + (uint64_t)((uint64_t)1ULL));
                                            gm_l38 = t268;
                                        }
                                    }
                                    goto gm_ls269;
gm_ll255:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb40; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb42; }
                                    }
                                    goto gm_ll243;
gm_ls269:;
gm_lb40:;
                                    void * t270 = (void *)((uint8_t *)&F.l31);
                                    gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                                    gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&t271));
                                    void * t273 = (void *)((uint8_t *)&F.l23);
                                    gm_b16_8 t274 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                    gm_b16_8 t275 = GM_LD(gm_b16_8, ((uint8_t *)&t274));
                                    gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                                    gm_b16_8 t277 = GM_LD(gm_b16_8, ((uint8_t *)&t276));
                                    void * t278 = gm_l0;
                                    gm_b16_8 t279 = GM_LD(gm_b16_8, (((uint8_t *)t278) + 160));
                                    gm_b16_8 t280 = gm_f_unit_text_mmejmp8((void *)NULL, cx, NULL, t272, t273, t275, t277, t279);
                                    if (gm_unw.kind) {
                                        goto gm_ll243;
                                    }
                                    gm_b0_1 t281 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t270, t280);
                                    if (gm_unw.kind) {
                                        goto gm_ll243;
                                    }
                                    goto gm_lb38;
                                }
gm_lb39:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 617, 5);
                            }
gm_lb38:;
                        }
gm_lb37:;
                        uint64_t t282 = gm_l34;
                        uint64_t t283 = (uint64_t)((uint64_t)t282 + (uint64_t)((uint64_t)1ULL));
                        gm_l34 = t283;
                    }
                }
                goto gm_ls284;
gm_ll243:;
                if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb35; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb37; }
                }
                goto gm_ld58_2;
gm_ls284:;
gm_lb35:;
            }
            {
                gm_b16_8 t285 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_b16_8 t286 = GM_LD(gm_b16_8, ((uint8_t *)&t285));
                gm_l40 = t286;
                gm_l41 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t288 = gm_l41;
                        uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                        uint8_t t290 = (t288 < t289);
                        if (!t290) {
                            goto gm_lb45;
                        }
                        {
                            {
                                uint64_t t291 = gm_l41;
                                void * t292 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                uint64_t t294 = gm_l41;
                                gm_trqfvmjtt4sij t295 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t292) + (uintptr_t)t294 * 40));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l57 + 0), t291);
                                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&gm_l57 + 8), t295);
                            }
                            {
                                {
                                    uint64_t t296 = GM_LD(uint64_t, ((uint8_t *)&gm_l57));
                                    gm_l42 = t296;
                                    {
                                        memmove(((uint8_t *)&F.l43), (((uint8_t *)&gm_l57) + 8), 40);
                                    }
                                    {
                                        void * t297 = GM_LD(void *, ((uint8_t *)&F.l15));
                                        uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                        uint64_t t299 = gm_l42;
                                        if ((uintptr_t)t299 >= (uintptr_t)(t298)) gm_trap_index((uintptr_t)t299, t298, gm_srccfhjr4r9mdef, 626, 16);
                                        memmove(((uint8_t *)&F.l44), (((uint8_t *)t297) + (uintptr_t)t299 * 40), 40);
                                    }
                                    {
                                        {
                                            uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)&F.l43) + 8));
                                            uint8_t t301 = ((t300 == ((uint64_t)0ULL)));
                                            if (!t301) {
                                                goto gm_lb51;
                                            }
                                            uint64_t t302 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 8));
                                            uint8_t t303 = ((t302 == ((uint64_t)0ULL)));
                                            if (!t303) {
                                                goto gm_lb51;
                                            }
                                            goto gm_lb47;
                                        }
gm_lb51:;
                                    }
gm_lb50:;
                                    {
                                        gm_trqfvmjtt4sij t304;
                                        gm_f_list_c8kt75n((void *)&t304, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ll287;
                                        }
                                        F.l45 = t304;
                                    }
                                    void * t305 = (void *)((uint8_t *)&F.l45);
                                    gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
                                    gm_b16_8 t307 = GM_LD(gm_b16_8, ((uint8_t *)&t306));
                                    gm_b0_1 t308 = gm_f_extend_k51ik07((void *)NULL, cx, NULL, t305, t307);
                                    if (gm_unw.kind) {
                                        goto gm_ll287;
                                    }
                                    void * t309 = (void *)((uint8_t *)&F.l45);
                                    gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&F.l44));
                                    gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&t310));
                                    gm_b0_1 t312 = gm_f_extend_k51ik07((void *)NULL, cx, NULL, t309, t311);
                                    if (gm_unw.kind) {
                                        goto gm_ll287;
                                    }
                                    gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&F.l45));
                                    gm_closure t314 = ((gm_closure){GM_PTR_TAG(gm_f_fn_4i8p31t), NULL, cx});
                                    gm_f_sort_by_4j6ktaf(t313, t314);
                                    if (gm_unw.kind) {
                                        goto gm_ll287;
                                    }
                                    {
                                        gm_trqfvmjtt4sij t315;
                                        gm_f_list_uvfu1k1((void *)&t315, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ll287;
                                        }
                                        F.l46 = t315;
                                    }
                                    gm_b16_8 t316 = GM_LD(gm_b16_8, ((uint8_t *)&F.l45));
                                    gm_l47 = t316;
                                    gm_l48 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t318 = gm_l48;
                                            uint64_t t319 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                            uint8_t t320 = (t318 < t319);
                                            if (!t320) {
                                                goto gm_lb52;
                                            }
                                            {
                                                void * t321 = GM_LD(void *, ((uint8_t *)&gm_l47));
                                                uint64_t t322 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                                uint64_t t323 = gm_l48;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&gm_l49), (((uint8_t *)t321) + (uintptr_t)t323 * 32), 32);
                                                        void * t324 = (void *)((uint8_t *)&F.l46);
                                                        gm_b16_8 t325 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l49) + 16));
                                                        gm_b0_1 t326 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t324, t325);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll317;
                                                        }
                                                        goto gm_lb55;
                                                    }
gm_lb56:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 633, 9);
                                                }
gm_lb55:;
                                            }
gm_lb54:;
                                            uint64_t t327 = gm_l48;
                                            uint64_t t328 = (uint64_t)((uint64_t)t327 + (uint64_t)((uint64_t)1ULL));
                                            gm_l48 = t328;
                                        }
                                    }
                                    goto gm_ls329;
gm_ll317:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 10) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb52; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb54; }
                                    }
                                    goto gm_ll287;
gm_ls329:;
gm_lb52:;
                                    void * t330 = (void *)((uint8_t *)&F.l31);
                                    gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                                    gm_b16_8 t332 = GM_LD(gm_b16_8, ((uint8_t *)&t331));
                                    void * t333 = (void *)((uint8_t *)&F.l23);
                                    gm_b16_8 t334 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                    gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
                                    gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                    gm_b16_8 t337 = GM_LD(gm_b16_8, ((uint8_t *)&t336));
                                    void * t338 = gm_l0;
                                    gm_b16_8 t339 = GM_LD(gm_b16_8, (((uint8_t *)t338) + 160));
                                    gm_b16_8 t340 = gm_f_unit_text_mmejmp8((void *)NULL, cx, NULL, t332, t333, t335, t337, t339);
                                    if (gm_unw.kind) {
                                        goto gm_ll287;
                                    }
                                    gm_b0_1 t341 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t330, t340);
                                    if (gm_unw.kind) {
                                        goto gm_ll287;
                                    }
                                    goto gm_lb48;
                                }
gm_lb49:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 625, 5);
                            }
gm_lb48:;
                        }
gm_lb47:;
                        uint64_t t342 = gm_l41;
                        uint64_t t343 = (uint64_t)((uint64_t)t342 + (uint64_t)((uint64_t)1ULL));
                        gm_l41 = t343;
                    }
                }
                goto gm_ls344;
gm_ll287:;
                if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb45; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb47; }
                }
                goto gm_ld58_2;
gm_ls344:;
gm_lb45:;
            }
            {
                void * t345 = gm_l0;
                gm_b16_8 t346 = GM_LD(gm_b16_8, (((uint8_t *)t345) + 112));
                gm_b16_8 t347 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l50 + 0), t346);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l50 + 16), t347);
            }
        }
        {
            void * t349 = (void *)((uint8_t *)&F.l23);
            gm_f_deinit_vtu6170(t349);
        }
        {
            void * t351 = (void *)((uint8_t *)&F.l2);
            gm_f_deinit_nvuvq05(t351);
        }
        goto gm_ls352;
gm_ld58_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t354 = (void *)((uint8_t *)&F.l23);
            gm_f_deinit_vtu6170(t354);
            gm_unw = gm_saved;
        }
gm_ld58_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t356 = (void *)((uint8_t *)&F.l2);
            gm_f_deinit_nvuvq05(t356);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls352:;
gm_lb1:;
    }
    {
        gm_t6j6smj7qoctu t357 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)&gm_l50));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t357);
        ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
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
__attribute__((aligned(4))) void gm_f_split_by_file_hgjqgsp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_split_by_file_hgjqgsp F;
    void * gm_l0; /* parts */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t6j6smj7qoctu gm_l6; /* o */
    gm_b16_8 gm_l8; /* all */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l11; /* item */
    gm_t6j6smj7qoctu gm_l12; /* d */
    gm_t6j6smj7qoctu gm_l13; /* f */
    gm_b16_8 gm_l14; /* name */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    gm_b16_8 gm_l22; /* <tmp> */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* i */
    void * gm_l29; /* l */
    gm_b16_8 gm_l32; /* first */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    gm_b16_8 gm_l39; /* def */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* k */
    gm_b16_8 gm_l47; /* <tmp> */
    uint64_t gm_l48; /* <tmp> */
    gm_t6j6smj7qoctu gm_l49; /* f */
    GM_STACK_CHECK(&F, 4020u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t6j6smj7qoctu gm_l50;
    gm_th2lqbo77pvsc gm_l51;
    gm_ttu09lij36f8c gm_l52;
    gm_ttu09lij36f8c gm_l53;
    gm_th2lqbo77pvsc gm_l54;
    gm_t9re6l0g6jicn gm_l55;
    void * gm_l56;
    gm_tmupb6k0asuti gm_l57;
    {
        {
            {
                {
                    {
                        void * t59 = gm_l0;
                        uint64_t t60 = GM_LD(uint64_t, ((((uint8_t *)t59) + 96) + 8));
                        uint8_t t61 = ((t60 == ((uint64_t)0ULL)));
                        if (!t61) {
                            goto gm_lb3;
                        }
                        void * t62 = gm_l0;
                        uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t62) + 64) + 8));
                        uint8_t t64 = (t63 > ((uint64_t)0ULL));
                        if (!t64) {
                            goto gm_lb3;
                        }
                        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
                        goto gm_fdone;
                    }
gm_lb3:;
                }
gm_lb2:;
                gm_trqfvmjtt4sij t65;
                gm_f_list_016fo30_sso7d0d((void *)&t65, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l1 = t65;
                void * t66 = (void *)((uint8_t *)&F.l1);
                void * t67 = gm_l0;
                gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)t67) + 128));
                gm_b0_1 t69 = gm_f_decls_of_srep9du_sso7d0d((void *)NULL, cx, NULL, t66, t68, ((uint8_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t70 = (void *)((uint8_t *)&F.l1);
                void * t71 = gm_l0;
                gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 144));
                gm_b0_1 t73 = gm_f_decls_of_srep9du_sso7d0d((void *)NULL, cx, NULL, t70, t72, ((uint8_t)1ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_ti1pf1a08scv7 t74;
                gm_f_hash_map_lljdp3h_sso7d0d((void *)&t74, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t74;
                gm_trqfvmjtt4sij t75;
                gm_f_list_1g734tk_sso7d0d((void *)&t75, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld58_1;
                }
                F.l3 = t75;
                void * t76 = gm_l0;
                gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)t76) + 96));
                gm_l4 = t77;
                gm_l5 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t79 = gm_l5;
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t81 = (t79 < t80);
                        if (!t81) {
                            goto gm_lb4;
                        }
                        {
                            void * t82 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t84 = gm_l5;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l6), (((uint8_t *)t82) + (uintptr_t)t84 * 32), 32);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t85;
                                        gm_f_list_c8kt75n_sso7d0d((void *)&t85, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ll78;
                                        }
                                        F.l7 = t85;
                                    }
                                    {
                                        gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 16));
                                        gm_f_items_of_q103oiv_sso7d0d((void *)&gm_l51, (void *)NULL, cx, NULL, t86);
                                        if (gm_unw.kind) {
                                            goto gm_ll78;
                                        }
                                    }
                                    uint8_t t87 = (uint8_t)((((uint8_t *)&gm_l51))[16] != 0);
                                    if (t87) {
                                        gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l51));
                                        gm_l8 = t88;
                                    } else {
                                        memset(&F.ret, 0, sizeof F.ret);
                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                        goto gm_ll78;
                                    }
                                    gm_b16_8 t89 = gm_l8;
                                    gm_l9 = t89;
                                    gm_l10 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t91 = gm_l10;
                                            uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                            uint8_t t93 = (t91 < t92);
                                            if (!t93) {
                                                goto gm_lb9;
                                            }
                                            {
                                                void * t94 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                                uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                                uint64_t t96 = gm_l10;
                                                {
                                                    {
                                                        gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)t94) + (uintptr_t)t96 * 16));
                                                        gm_l11 = t97;
                                                        {
                                                            {
                                                                {
                                                                    gm_b16_8 t98 = gm_l11;
                                                                    gm_f_inline_definition_6aokb9d_sso7d0d((void *)&gm_l52, (void *)NULL, cx, NULL, t98, ((uint64_t)1600ULL));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll90;
                                                                    }
                                                                }
                                                                uint8_t t99 = (uint8_t)((((uint8_t *)&gm_l52))[32] != 0);
                                                                if (!t99) {
                                                                    goto gm_lb15;
                                                                }
                                                                {
                                                                    memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l52), 32);
                                                                }
                                                                void * t100 = (void *)((uint8_t *)&F.l2);
                                                                gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 16));
                                                                uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                                                gm_b0_1 t103 = gm_f_put_qoojoqv_sso7d0d((void *)NULL, cx, NULL, t100, t101, t102);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll90;
                                                                }
                                                                {
                                                                    void * t104 = (void *)((uint8_t *)&F.l1);
                                                                    gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                                                                    gm_b16_8 t106 = gm_f_line_reset_73tgnor_sso7d0d((void *)NULL, cx, NULL, t105);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll90;
                                                                    }
                                                                    gm_b16_8 t107 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 16));
                                                                    gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                                                                    gm_b16_8 t109 = gm_f_gm_names_6ner0lu_sso7d0d((void *)NULL, cx, NULL, t108);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll90;
                                                                    }
                                                                    gm_t84tkl8vf34ko t110;
                                                                    GM_ST(uint8_t, (uint8_t *)&t110 + 49, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&t110 + 50, 0);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t110 + 0), t106);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t110 + 16), t107);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t110 + 32), t109);
                                                                    GM_ST(uint8_t, ((uint8_t *)&t110 + 48), ((uint8_t)5ULL));
                                                                    GM_ST(uint32_t, ((uint8_t *)&t110 + 52), ((uint32_t)0ULL));
                                                                    gm_b0_1 t111 = gm_f_push_rda4o9n_sso7d0d((void *)NULL, cx, NULL, t104, &t110);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll90;
                                                                    }
                                                                }
                                                                goto gm_lb11;
                                                            }
gm_lb15:;
                                                        }
gm_lb14:;
                                                        {
                                                            gm_b16_8 t112 = gm_l11;
                                                            gm_f_function_o2lv8g6_sso7d0d((void *)&gm_l53, (void *)NULL, cx, NULL, t112);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll90;
                                                            }
                                                        }
                                                        uint8_t t113 = (uint8_t)((((uint8_t *)&gm_l53))[32] != 0);
                                                        if (t113) {
                                                            memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l53), 32);
                                                        } else {
                                                            memset(&F.ret, 0, sizeof F.ret);
                                                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                                            goto gm_ll90;
                                                        }
                                                        {
                                                            gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                            gm_f_c_fn_name_77uspqp((void *)&gm_l54, t114);
                                                        }
                                                        uint8_t t115 = (uint8_t)((((uint8_t *)&gm_l54))[16] != 0);
                                                        if (t115) {
                                                            gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l54));
                                                            gm_l14 = t116;
                                                        } else {
                                                            memset(&F.ret, 0, sizeof F.ret);
                                                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                                            goto gm_ll90;
                                                        }
                                                        {
                                                            void * t117 = (void *)((uint8_t *)&F.l7);
                                                            gm_b16_8 t118 = gm_l14;
                                                            gm_b16_8 t119 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l13) + 16));
                                                            gm_b16_8 t120 = gm_f_line_reset_73tgnor_sso7d0d((void *)NULL, cx, NULL, t119);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll90;
                                                            }
                                                            gm_t6j6smj7qoctu t121;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 0), t118);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 16), t120);
                                                            gm_b0_1 t122 = gm_f_push_0ek3ea4_sso7d0d((void *)NULL, cx, NULL, t117, &t121);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll90;
                                                            }
                                                        }
                                                        {
                                                            void * t123 = (void *)((uint8_t *)&F.l1);
                                                            gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                            gm_tnpifv20irnph t125;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t125 + 0), t124);
                                                            gm_b16_8 t126 = gm_f_format_uaq30dv_sso7d0d((void *)NULL, cx, NULL, t125);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll90;
                                                            }
                                                            gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&t126));
                                                            gm_b16_8 t128 = gm_l14;
                                                            gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                            gm_b16_8 t130 = gm_f_gm_names_6ner0lu_sso7d0d((void *)NULL, cx, NULL, t129);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll90;
                                                            }
                                                            gm_t84tkl8vf34ko t131;
                                                            GM_ST(uint8_t, (uint8_t *)&t131 + 49, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t131 + 50, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t131 + 0), t127);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t131 + 16), t128);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t131 + 32), t130);
                                                            GM_ST(uint8_t, ((uint8_t *)&t131 + 48), ((uint8_t)2ULL));
                                                            GM_ST(uint32_t, ((uint8_t *)&t131 + 52), ((uint32_t)0ULL));
                                                            gm_b0_1 t132 = gm_f_push_rda4o9n_sso7d0d((void *)NULL, cx, NULL, t123, &t131);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll90;
                                                            }
                                                        }
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 554, 9);
                                                }
gm_lb12:;
                                            }
gm_lb11:;
                                            uint64_t t133 = gm_l10;
                                            uint64_t t134 = (uint64_t)((uint64_t)t133 + (uint64_t)((uint64_t)1ULL));
                                            gm_l10 = t134;
                                        }
                                    }
                                    goto gm_ls135;
gm_ll90:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb9; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb11; }
                                    }
                                    goto gm_ll78;
gm_ls135:;
gm_lb9:;
                                    {
                                        void * t136 = (void *)((uint8_t *)&F.l3);
                                        gm_b0_1 t137 = gm_f_push_rlpbnuq_sso7d0d((void *)NULL, cx, NULL, t136, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l7)));
                                        if (gm_unw.kind) {
                                            goto gm_ll78;
                                        }
                                    }
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 551, 5);
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t138 = gm_l5;
                        uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
                        gm_l5 = t139;
                    }
                }
                goto gm_ls140;
gm_ll78:;
                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb4; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb6; }
                }
                goto gm_ld58_1;
gm_ls140:;
gm_lb4:;
            }
            {
                gm_trqfvmjtt4sij t141;
                gm_f_list_1g734tk_sso7d0d((void *)&t141, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld58_1;
                }
                F.l15 = t141;
                gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_l16 = t142;
                gm_l17 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t144 = gm_l17;
                        uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                        uint8_t t146 = (t144 < t145);
                        if (!t146) {
                            goto gm_lb16;
                        }
                        {
                            void * t147 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t149 = gm_l17;
                            {
                                {
                                    void * t150 = (void *)((uint8_t *)&F.l15);
                                    gm_trqfvmjtt4sij t151;
                                    gm_f_list_c8kt75n_sso7d0d((void *)&t151, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_ll143;
                                    }
                                    gm_b0_1 t152 = gm_f_push_rlpbnuq_sso7d0d((void *)NULL, cx, NULL, t150, &t151);
                                    if (gm_unw.kind) {
                                        goto gm_ll143;
                                    }
                                    goto gm_lb19;
                                }
gm_lb20:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 568, 5);
                            }
gm_lb19:;
                        }
gm_lb18:;
                        uint64_t t153 = gm_l17;
                        uint64_t t154 = (uint64_t)((uint64_t)t153 + (uint64_t)((uint64_t)1ULL));
                        gm_l17 = t154;
                    }
                }
                goto gm_ls155;
gm_ll143:;
                if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb16; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb18; }
                }
                goto gm_ld58_1;
gm_ls155:;
gm_lb16:;
                void * t156 = gm_l0;
                gm_b16_8 t157 = GM_LD(gm_b16_8, (((uint8_t *)t156) + 16));
                gm_l18 = t157;
                {
                    gm_node wn158 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl3eohg13ts7_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 3, .result = (void *)&F.w3, .fw = NULL, .next = cx};
                    gm_b16_8 t161 = gm_l18;
                    gm_b0_1 t162 = gm_f_lines_9uns0k2_s6i0ef0((void *)NULL, (&wn158), NULL, t161);
                    if (gm_unw.kind) {
                        goto gm_ll160;
                    }
                }
                goto gm_ls163;
gm_ll160:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 3) {
                gm_unw.kind = GM_NONE; goto we159; }
                goto gm_ld58_1;
gm_ls163:;
gm_lb21:;
we159:;
                gm_trqfvmjtt4sij t164;
                gm_f_list_b7l80f8_sso7d0d((void *)&t164, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld58_1;
                }
                F.l19 = t164;
                gm_l21 = ((uint64_t)0ULL);
                gm_l20 = ((uint64_t)16ULL);
                {
                    for (;;) {
                        uint64_t t166 = gm_l21;
                        uint64_t t167 = gm_l20;
                        uint8_t t168 = (t166 < t167);
                        if (!t168) {
                            goto gm_lb22;
                        }
                        {
                            {
                                {
                                    void * t169 = (void *)((uint8_t *)&F.l19);
                                    gm_trqfvmjtt4sij t170;
                                    gm_f_list_epvducg_sso7d0d((void *)&t170, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_ll165;
                                    }
                                    gm_b0_1 t171 = gm_f_push_vnejmrp_sso7d0d((void *)NULL, cx, NULL, t169, &t170);
                                    if (gm_unw.kind) {
                                        goto gm_ll165;
                                    }
                                    goto gm_lb25;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 584, 5);
                            }
gm_lb25:;
                        }
gm_lb24:;
                        uint64_t t172 = gm_l21;
                        uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                        gm_l21 = t173;
                    }
                }
                goto gm_ls174;
gm_ll165:;
                if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb22; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb24; }
                }
                goto gm_ld58_1;
gm_ls174:;
gm_lb22:;
                void * t175 = gm_l0;
                gm_b16_8 t176 = GM_LD(gm_b16_8, (((uint8_t *)t175) + 32));
                gm_l22 = t176;
                {
                    gm_node wn177 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl0rv6t1kjg3_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 5, .result = (void *)&F.w5, .fw = NULL, .next = cx};
                    gm_b16_8 t180 = gm_l22;
                    gm_b0_1 t181 = gm_f_lines_9uns0k2_s7i85j0((void *)NULL, (&wn177), NULL, t180);
                    if (gm_unw.kind) {
                        goto gm_ll179;
                    }
                }
                goto gm_ls182;
gm_ll179:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 5) {
                gm_unw.kind = GM_NONE; goto we178; }
                goto gm_ld58_1;
gm_ls182:;
gm_lb27:;
we178:;
                gm_ti1pf1a08scv7 t183;
                gm_f_hash_map_dklib0j_sso7d0d((void *)&t183, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_ld58_1;
                }
                F.l23 = t183;
            }
            {
                gm_trqfvmjtt4sij t184;
                gm_f_list_5dhgg4i_sso7d0d((void *)&t184, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld58_2;
                }
                F.l24 = t184;
                gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&t185));
                gm_l25 = t186;
                gm_l26 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t188 = gm_l26;
                        uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                        uint8_t t190 = (t188 < t189);
                        if (!t190) {
                            goto gm_lb28;
                        }
                        {
                            {
                                uint64_t t191 = gm_l26;
                                void * t192 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                uint64_t t194 = gm_l26;
                                gm_t84tkl8vf34ko t195 = GM_LD(gm_t84tkl8vf34ko, (((uint8_t *)t192) + (uintptr_t)t194 * 56));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l55 + 0), t191);
                                GM_ST(gm_t84tkl8vf34ko, ((uint8_t *)&gm_l55 + 8), t195);
                            }
                            {
                                {
                                    uint64_t t196 = GM_LD(uint64_t, ((uint8_t *)&gm_l55));
                                    gm_l27 = t196;
                                    memmove(((uint8_t *)&F.l28), (((uint8_t *)&gm_l55) + 8), 56);
                                    uint64_t t197 = GM_LD(uint64_t, ((((uint8_t *)&F.l28) + 16) + 8));
                                    uint8_t t198 = ((t197 == ((uint64_t)0ULL)));
                                    if (t198) {
                                        void * t199 = (void *)((uint8_t *)&F.l24);
                                        uint64_t t200 = gm_l27;
                                        gm_b0_1 t201 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t199, t200);
                                        if (gm_unw.kind) {
                                            goto gm_ll187;
                                        }
                                        goto gm_lb30;
                                    }
                                    {
                                        {
                                            void * t202 = (void *)((uint8_t *)&F.l23);
                                            gm_b16_8 t203 = GM_LD(gm_b16_8, (((uint8_t *)&F.l28) + 16));
                                            void * t204 = gm_f_get_ptr_53uc4fm(t202, t203);
                                            gm_l56 = t204;
                                            uint8_t t205 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l56)) != 0);
                                            if (!t205) {
                                                goto gm_lb34;
                                            }
                                            void * t206 = GM_LD(void *, ((uint8_t *)&gm_l56));
                                            gm_l29 = t206;
                                            void * t207 = gm_l29;
                                            uint64_t t208 = gm_l27;
                                            gm_b0_1 t209 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t207, t208);
                                            if (gm_unw.kind) {
                                                goto gm_ll187;
                                            }
                                            goto gm_lb33;
                                        }
gm_lb34:;
                                        {
                                            gm_trqfvmjtt4sij t210;
                                            gm_f_list_5dhgg4i_sso7d0d((void *)&t210, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll187;
                                            }
                                            F.l30 = t210;
                                        }
                                        void * t211 = (void *)((uint8_t *)&F.l30);
                                        uint64_t t212 = gm_l27;
                                        gm_b0_1 t213 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t211, t212);
                                        if (gm_unw.kind) {
                                            goto gm_ll187;
                                        }
                                        {
                                            void * t214 = (void *)((uint8_t *)&F.l23);
                                            gm_b16_8 t215 = GM_LD(gm_b16_8, (((uint8_t *)&F.l28) + 16));
                                            gm_b0_1 t216 = gm_f_put_7o5vpta_sso7d0d((void *)NULL, cx, NULL, t214, t215, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l30)));
                                            if (gm_unw.kind) {
                                                goto gm_ll187;
                                            }
                                        }
                                    }
gm_lb33:;
                                    goto gm_lb31;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 600, 5);
                            }
gm_lb31:;
                        }
gm_lb30:;
                        uint64_t t217 = gm_l26;
                        uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)1ULL));
                        gm_l26 = t218;
                    }
                }
                goto gm_ls219;
gm_ll187:;
                if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb28; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb30; }
                }
                goto gm_ld58_2;
gm_ls219:;
gm_lb28:;
                gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                void * t221 = (void *)((uint8_t *)&F.l23);
                gm_b0_1 t222 = gm_f_set_depths_1781b1p_sso7d0d((void *)NULL, cx, NULL, t220, t221);
                if (gm_unw.kind) {
                    goto gm_ld58_2;
                }
            }
            {
                gm_trqfvmjtt4sij t223;
                gm_f_list_epvducg_sso7d0d((void *)&t223, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld58_2;
                }
                F.l31 = t223;
                void * t224 = gm_l0;
                gm_b16_8 t225 = GM_LD(gm_b16_8, (((uint8_t *)t224) + 48));
                void * t226 = gm_l0;
                gm_b16_8 t227 = GM_LD(gm_b16_8, (((uint8_t *)t226) + 80));
                gm_t6j6smj7qoctu t228;
                GM_ST(gm_b16_8, ((uint8_t *)&t228 + 0), t225);
                GM_ST(gm_b16_8, ((uint8_t *)&t228 + 16), t227);
                gm_b16_8 t229 = gm_f_format_8n626pi_sso7d0d((void *)NULL, cx, NULL, &t228);
                if (gm_unw.kind) {
                    goto gm_ld58_2;
                }
                gm_l32 = t229;
                void * t230 = (void *)((uint8_t *)&F.l31);
                gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                gm_b16_8 t232 = GM_LD(gm_b16_8, ((uint8_t *)&t231));
                void * t233 = (void *)((uint8_t *)&F.l23);
                gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                gm_b16_8 t235 = GM_LD(gm_b16_8, ((uint8_t *)&t234));
                gm_b16_8 t236 = gm_l32;
                gm_b16_8 t237 = GM_LD(gm_b16_8, ((uint8_t *)&t236));
                void * t238 = gm_l0;
                gm_b16_8 t239 = GM_LD(gm_b16_8, (((uint8_t *)t238) + 160));
                gm_b16_8 t240 = gm_f_unit_text_mmejmp8_sso7d0d((void *)NULL, cx, NULL, t232, t233, t235, t237, t239);
                if (gm_unw.kind) {
                    goto gm_ld58_2;
                }
                gm_b0_1 t241 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t230, t240);
                if (gm_unw.kind) {
                    goto gm_ld58_2;
                }
                gm_b16_8 t242 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                gm_l33 = t242;
                gm_l34 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t244 = gm_l34;
                        uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint8_t t246 = (t244 < t245);
                        if (!t246) {
                            goto gm_lb35;
                        }
                        {
                            void * t247 = GM_LD(void *, ((uint8_t *)&gm_l33));
                            uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                            uint64_t t249 = gm_l34;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l35), (((uint8_t *)t247) + (uintptr_t)t249 * 40), 40);
                                    }
                                    uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&F.l35) + 8));
                                    uint8_t t251 = ((t250 == ((uint64_t)0ULL)));
                                    if (t251) {
                                        goto gm_lb37;
                                    }
                                    gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                    gm_f_sort_skeree7(t252);
                                    {
                                        gm_trqfvmjtt4sij t253;
                                        gm_f_list_uvfu1k1_sso7d0d((void *)&t253, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ll243;
                                        }
                                        F.l36 = t253;
                                    }
                                    gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                    gm_l37 = t254;
                                    gm_l38 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t256 = gm_l38;
                                            uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                            uint8_t t258 = (t256 < t257);
                                            if (!t258) {
                                                goto gm_lb40;
                                            }
                                            {
                                                void * t259 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                uint64_t t261 = gm_l38;
                                                {
                                                    {
                                                        gm_b16_8 t262 = GM_LD(gm_b16_8, (((uint8_t *)t259) + (uintptr_t)t261 * 16));
                                                        gm_l39 = t262;
                                                        void * t263 = (void *)((uint8_t *)&F.l36);
                                                        gm_b16_8 t264 = gm_l39;
                                                        gm_tnpifv20irnph t265;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t265 + 0), t264);
                                                        gm_b0_1 t266 = gm_f_write_cdouvhd_sso7d0d((void *)NULL, cx, NULL, t263, t265);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll255;
                                                        }
                                                        goto gm_lb43;
                                                    }
gm_lb44:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 622, 9);
                                                }
gm_lb43:;
                                            }
gm_lb42:;
                                            uint64_t t267 = gm_l38;
                                            uint64_t t268 = (uint64_t)((uint64_t)t267 + (uint64_t)((uint64_t)1ULL));
                                            gm_l38 = t268;
                                        }
                                    }
                                    goto gm_ls269;
gm_ll255:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb40; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb42; }
                                    }
                                    goto gm_ll243;
gm_ls269:;
gm_lb40:;
                                    void * t270 = (void *)((uint8_t *)&F.l31);
                                    gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                                    gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&t271));
                                    void * t273 = (void *)((uint8_t *)&F.l23);
                                    gm_b16_8 t274 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                    gm_b16_8 t275 = GM_LD(gm_b16_8, ((uint8_t *)&t274));
                                    gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                                    gm_b16_8 t277 = GM_LD(gm_b16_8, ((uint8_t *)&t276));
                                    void * t278 = gm_l0;
                                    gm_b16_8 t279 = GM_LD(gm_b16_8, (((uint8_t *)t278) + 160));
                                    gm_b16_8 t280 = gm_f_unit_text_mmejmp8_sso7d0d((void *)NULL, cx, NULL, t272, t273, t275, t277, t279);
                                    if (gm_unw.kind) {
                                        goto gm_ll243;
                                    }
                                    gm_b0_1 t281 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t270, t280);
                                    if (gm_unw.kind) {
                                        goto gm_ll243;
                                    }
                                    goto gm_lb38;
                                }
gm_lb39:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 617, 5);
                            }
gm_lb38:;
                        }
gm_lb37:;
                        uint64_t t282 = gm_l34;
                        uint64_t t283 = (uint64_t)((uint64_t)t282 + (uint64_t)((uint64_t)1ULL));
                        gm_l34 = t283;
                    }
                }
                goto gm_ls284;
gm_ll243:;
                if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb35; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb37; }
                }
                goto gm_ld58_2;
gm_ls284:;
gm_lb35:;
            }
            {
                gm_b16_8 t285 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_b16_8 t286 = GM_LD(gm_b16_8, ((uint8_t *)&t285));
                gm_l40 = t286;
                gm_l41 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t288 = gm_l41;
                        uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                        uint8_t t290 = (t288 < t289);
                        if (!t290) {
                            goto gm_lb45;
                        }
                        {
                            {
                                uint64_t t291 = gm_l41;
                                void * t292 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                uint64_t t294 = gm_l41;
                                gm_trqfvmjtt4sij t295 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t292) + (uintptr_t)t294 * 40));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l57 + 0), t291);
                                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&gm_l57 + 8), t295);
                            }
                            {
                                {
                                    uint64_t t296 = GM_LD(uint64_t, ((uint8_t *)&gm_l57));
                                    gm_l42 = t296;
                                    {
                                        memmove(((uint8_t *)&F.l43), (((uint8_t *)&gm_l57) + 8), 40);
                                    }
                                    {
                                        void * t297 = GM_LD(void *, ((uint8_t *)&F.l15));
                                        uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                        uint64_t t299 = gm_l42;
                                        if ((uintptr_t)t299 >= (uintptr_t)(t298)) gm_trap_index((uintptr_t)t299, t298, gm_srccfhjr4r9mdef, 626, 16);
                                        memmove(((uint8_t *)&F.l44), (((uint8_t *)t297) + (uintptr_t)t299 * 40), 40);
                                    }
                                    {
                                        {
                                            uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)&F.l43) + 8));
                                            uint8_t t301 = ((t300 == ((uint64_t)0ULL)));
                                            if (!t301) {
                                                goto gm_lb51;
                                            }
                                            uint64_t t302 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 8));
                                            uint8_t t303 = ((t302 == ((uint64_t)0ULL)));
                                            if (!t303) {
                                                goto gm_lb51;
                                            }
                                            goto gm_lb47;
                                        }
gm_lb51:;
                                    }
gm_lb50:;
                                    {
                                        gm_trqfvmjtt4sij t304;
                                        gm_f_list_c8kt75n_sso7d0d((void *)&t304, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ll287;
                                        }
                                        F.l45 = t304;
                                    }
                                    void * t305 = (void *)((uint8_t *)&F.l45);
                                    gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
                                    gm_b16_8 t307 = GM_LD(gm_b16_8, ((uint8_t *)&t306));
                                    gm_b0_1 t308 = gm_f_extend_k51ik07_sso7d0d((void *)NULL, cx, NULL, t305, t307);
                                    if (gm_unw.kind) {
                                        goto gm_ll287;
                                    }
                                    void * t309 = (void *)((uint8_t *)&F.l45);
                                    gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&F.l44));
                                    gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&t310));
                                    gm_b0_1 t312 = gm_f_extend_k51ik07_sso7d0d((void *)NULL, cx, NULL, t309, t311);
                                    if (gm_unw.kind) {
                                        goto gm_ll287;
                                    }
                                    gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&F.l45));
                                    gm_closure t314 = ((gm_closure){GM_PTR_TAG(gm_f_fn_4i8p31t), NULL, cx});
                                    gm_f_sort_by_4j6ktaf(t313, t314);
                                    if (gm_unw.kind) {
                                        goto gm_ll287;
                                    }
                                    {
                                        gm_trqfvmjtt4sij t315;
                                        gm_f_list_uvfu1k1_sso7d0d((void *)&t315, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ll287;
                                        }
                                        F.l46 = t315;
                                    }
                                    gm_b16_8 t316 = GM_LD(gm_b16_8, ((uint8_t *)&F.l45));
                                    gm_l47 = t316;
                                    gm_l48 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t318 = gm_l48;
                                            uint64_t t319 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                            uint8_t t320 = (t318 < t319);
                                            if (!t320) {
                                                goto gm_lb52;
                                            }
                                            {
                                                void * t321 = GM_LD(void *, ((uint8_t *)&gm_l47));
                                                uint64_t t322 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                                uint64_t t323 = gm_l48;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&gm_l49), (((uint8_t *)t321) + (uintptr_t)t323 * 32), 32);
                                                        void * t324 = (void *)((uint8_t *)&F.l46);
                                                        gm_b16_8 t325 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l49) + 16));
                                                        gm_b0_1 t326 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t324, t325);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll317;
                                                        }
                                                        goto gm_lb55;
                                                    }
gm_lb56:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 633, 9);
                                                }
gm_lb55:;
                                            }
gm_lb54:;
                                            uint64_t t327 = gm_l48;
                                            uint64_t t328 = (uint64_t)((uint64_t)t327 + (uint64_t)((uint64_t)1ULL));
                                            gm_l48 = t328;
                                        }
                                    }
                                    goto gm_ls329;
gm_ll317:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 10) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb52; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb54; }
                                    }
                                    goto gm_ll287;
gm_ls329:;
gm_lb52:;
                                    void * t330 = (void *)((uint8_t *)&F.l31);
                                    gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                                    gm_b16_8 t332 = GM_LD(gm_b16_8, ((uint8_t *)&t331));
                                    void * t333 = (void *)((uint8_t *)&F.l23);
                                    gm_b16_8 t334 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                    gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
                                    gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                    gm_b16_8 t337 = GM_LD(gm_b16_8, ((uint8_t *)&t336));
                                    void * t338 = gm_l0;
                                    gm_b16_8 t339 = GM_LD(gm_b16_8, (((uint8_t *)t338) + 160));
                                    gm_b16_8 t340 = gm_f_unit_text_mmejmp8_sso7d0d((void *)NULL, cx, NULL, t332, t333, t335, t337, t339);
                                    if (gm_unw.kind) {
                                        goto gm_ll287;
                                    }
                                    gm_b0_1 t341 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t330, t340);
                                    if (gm_unw.kind) {
                                        goto gm_ll287;
                                    }
                                    goto gm_lb48;
                                }
gm_lb49:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 625, 5);
                            }
gm_lb48:;
                        }
gm_lb47:;
                        uint64_t t342 = gm_l41;
                        uint64_t t343 = (uint64_t)((uint64_t)t342 + (uint64_t)((uint64_t)1ULL));
                        gm_l41 = t343;
                    }
                }
                goto gm_ls344;
gm_ll287:;
                if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb45; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb47; }
                }
                goto gm_ld58_2;
gm_ls344:;
gm_lb45:;
            }
            {
                void * t345 = gm_l0;
                gm_b16_8 t346 = GM_LD(gm_b16_8, (((uint8_t *)t345) + 112));
                gm_b16_8 t347 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l50 + 0), t346);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l50 + 16), t347);
            }
        }
        {
            void * t349 = (void *)((uint8_t *)&F.l23);
            gm_f_deinit_vtu6170(t349);
        }
        {
            void * t351 = (void *)((uint8_t *)&F.l2);
            gm_f_deinit_nvuvq05(t351);
        }
        goto gm_ls352;
gm_ld58_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t354 = (void *)((uint8_t *)&F.l23);
            gm_f_deinit_vtu6170(t354);
            gm_unw = gm_saved;
        }
gm_ld58_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t356 = (void *)((uint8_t *)&F.l2);
            gm_f_deinit_nvuvq05(t356);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls352:;
gm_lb1:;
    }
    {
        gm_t6j6smj7qoctu t357 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)&gm_l50));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t357);
        ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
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
inline __attribute__((aligned(4))) void gm_f_split_jendjdm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_split_jendjdm F;
    void * gm_l0; /* parts */
    uint64_t gm_l1; /* n */
    gm_t6j6smj7qoctu gm_l2; /* s */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* u */
    GM_STACK_CHECK(&F, 394u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_ttu09lij36f8c gm_l7;
    {
        void * t7 = gm_l0;
        uint64_t t8 = gm_l1;
        gm_f_split_shared_a91530r((void *)&gm_l7, (void *)NULL, cx, NULL, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l7))[32] != 0);
    if (t9) {
        memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l7), 32);
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_epvducg((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t10;
    }
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 16));
    gm_l4 = t11;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l5;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t17 = gm_l5;
                {
                    {
                        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t15) + (uintptr_t)t17 * 16));
                        gm_l6 = t18;
                        void * t19 = (void *)((uint8_t *)&F.l3);
                        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                        gm_b16_8 t21 = gm_l6;
                        gm_t6j6smj7qoctu t22;
                        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t20);
                        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
                        gm_b16_8 t23 = gm_f_format_8n626pi((void *)NULL, cx, NULL, &t22);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
                        gm_b0_1 t25 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t19, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 90, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t26 = gm_l5;
            uint64_t t27 = (uint64_t)((uint64_t)t26 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t27;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t28);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
inline __attribute__((aligned(4))) void gm_f_split_jendjdm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_split_jendjdm F;
    void * gm_l0; /* parts */
    uint64_t gm_l1; /* n */
    gm_t6j6smj7qoctu gm_l2; /* s */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* u */
    GM_STACK_CHECK(&F, 394u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_ttu09lij36f8c gm_l7;
    {
        void * t7 = gm_l0;
        uint64_t t8 = gm_l1;
        gm_f_split_shared_a91530r_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l7))[32] != 0);
    if (t9) {
        memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l7), 32);
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_epvducg_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t10;
    }
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 16));
    gm_l4 = t11;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l5;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t17 = gm_l5;
                {
                    {
                        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t15) + (uintptr_t)t17 * 16));
                        gm_l6 = t18;
                        void * t19 = (void *)((uint8_t *)&F.l3);
                        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                        gm_b16_8 t21 = gm_l6;
                        gm_t6j6smj7qoctu t22;
                        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t20);
                        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
                        gm_b16_8 t23 = gm_f_format_8n626pi_sso7d0d((void *)NULL, cx, NULL, &t22);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
                        gm_b0_1 t25 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t19, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 90, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t26 = gm_l5;
            uint64_t t27 = (uint64_t)((uint64_t)t26 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t27;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t28);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
__attribute__((aligned(4))) void gm_f_split_shared_a91530r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_split_shared_a91530r F;
    void * gm_l0; /* parts */
    uint64_t gm_l1; /* n */
    gm_b16_8 gm_l2; /* all */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* item */
    gm_t6j6smj7qoctu gm_l8; /* d */
    gm_b16_8 gm_l12; /* <tmp> */
    gm_b16_8 gm_l13; /* <tmp> */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l17; /* item */
    gm_t6j6smj7qoctu gm_l18; /* f */
    gm_b16_8 gm_l19; /* shared */
    uint64_t gm_l20; /* total */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    gm_b16_8 gm_l23; /* item */
    uint64_t gm_l24; /* share */
    uint64_t gm_l27; /* size */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    gm_b16_8 gm_l30; /* item */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    GM_STACK_CHECK(&F, 2309u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t6j6smj7qoctu gm_l35;
    gm_th2lqbo77pvsc gm_l36;
    gm_ttu09lij36f8c gm_l37;
    uint8_t gm_l38;
    gm_ttu09lij36f8c gm_l39;
    gm_ttu09lij36f8c gm_l40;
    {
        {
            {
                void * t38 = gm_l0;
                gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t38) + 64));
                gm_f_items_of_q103oiv((void *)&gm_l36, (void *)NULL, cx, NULL, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l36))[16] != 0);
                if (t40) {
                    gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l36));
                    gm_l2 = t41;
                } else {
                    memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
                    goto gm_fdone;
                }
                gm_ti1pf1a08scv7 t42;
                gm_f_hash_map_m04clhi((void *)&t42, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t42;
                gm_trqfvmjtt4sij t43;
                gm_f_list_uvfu1k1((void *)&t43, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l4 = t43;
                gm_b16_8 t44 = gm_l2;
                gm_l5 = t44;
                gm_l6 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t46 = gm_l6;
                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint8_t t48 = (t46 < t47);
                        if (!t48) {
                            goto gm_lb2;
                        }
                        {
                            void * t49 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint64_t t51 = gm_l6;
                            {
                                {
                                    gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)t49) + (uintptr_t)t51 * 16));
                                    gm_l7 = t52;
                                    {
                                        {
                                            {
                                                gm_b16_8 t53 = gm_l7;
                                                gm_f_inline_definition_6aokb9d((void *)&gm_l37, (void *)NULL, cx, NULL, t53, ((uint64_t)0ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll45;
                                                }
                                            }
                                            uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l37))[32] != 0);
                                            if (!t54) {
                                                goto gm_lb8;
                                            }
                                            {
                                                memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l37), 32);
                                            }
                                            void * t55 = (void *)((uint8_t *)&F.l4);
                                            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                                            gm_b0_1 t57 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t55, t56);
                                            if (gm_unw.kind) {
                                                goto gm_ll45;
                                            }
                                            void * t58 = (void *)((uint8_t *)&F.l3);
                                            gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 16));
                                            gm_b0_1 t60 = gm_f_put_drsjd1t((void *)NULL, cx, NULL, t58, t59, GM_ZERO(gm_b0_1));
                                            if (gm_unw.kind) {
                                                goto gm_ll45;
                                            }
                                            goto gm_lb7;
                                        }
gm_lb8:;
                                    }
gm_lb7:;
                                    goto gm_lb5;
                                }
gm_lb6:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 133, 5);
                            }
gm_lb5:;
                        }
gm_lb4:;
                        uint64_t t61 = gm_l6;
                        uint64_t t62 = (uint64_t)((uint64_t)t61 + (uint64_t)((uint64_t)1ULL));
                        gm_l6 = t62;
                    }
                }
                goto gm_ls63;
gm_ll45:;
                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb2; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb4; }
                }
                goto gm_ld37_1;
gm_ls63:;
gm_lb2:;
                gm_trqfvmjtt4sij t64;
                gm_f_list_uvfu1k1((void *)&t64, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l9 = t64;
                gm_trqfvmjtt4sij t65;
                gm_f_list_uvfu1k1((void *)&t65, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l10 = t65;
                gm_trqfvmjtt4sij t66;
                gm_f_list_uvfu1k1((void *)&t66, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l11 = t66;
                void * t67 = gm_l0;
                gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)t67) + 16));
                gm_l12 = t68;
            }
            {
                {
                    gm_node wn69 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl7d1ngb2j81, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
                    gm_b16_8 t72 = gm_l12;
                    gm_b0_1 t73 = gm_f_lines_9uns0k2_sc0p6ie((void *)NULL, (&wn69), NULL, t72);
                    if (gm_unw.kind) {
                        goto gm_ll71;
                    }
                }
                goto gm_ls74;
gm_ll71:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
                gm_unw.kind = GM_NONE; goto we70; }
                goto gm_ld37_1;
gm_ls74:;
gm_lb9:;
we70:;
                void * t75 = gm_l0;
                gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)t75) + 32));
                gm_l13 = t76;
                {
                    gm_node wn77 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlep9qnc6thc, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 2, .result = (void *)&F.w2, .fw = NULL, .next = cx};
                    gm_b16_8 t80 = gm_l13;
                    gm_b0_1 t81 = gm_f_lines_9uns0k2_s961clf((void *)NULL, (&wn77), NULL, t80);
                    if (gm_unw.kind) {
                        goto gm_ll79;
                    }
                }
                goto gm_ls82;
gm_ll79:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 2) {
                gm_unw.kind = GM_NONE; goto we78; }
                goto gm_ld37_1;
gm_ls82:;
gm_lb10:;
we78:;
                gm_trqfvmjtt4sij t83;
                gm_f_list_epvducg((void *)&t83, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l14 = t83;
                gm_b16_8 t84 = gm_l2;
                gm_l15 = t84;
                gm_l16 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t86 = gm_l16;
                        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        uint8_t t88 = (t86 < t87);
                        if (!t88) {
                            goto gm_lb11;
                        }
                        {
                            void * t89 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t91 = gm_l16;
                            {
                                {
                                    gm_b16_8 t92 = GM_LD(gm_b16_8, (((uint8_t *)t89) + (uintptr_t)t91 * 16));
                                    gm_l17 = t92;
                                    {
                                        gm_b16_8 t93 = gm_l17;
                                        gm_f_inline_definition_6aokb9d((void *)&gm_l39, (void *)NULL, cx, NULL, t93, ((uint64_t)0ULL));
                                        if (gm_unw.kind) {
                                            goto gm_ll85;
                                        }
                                    }
                                    {
                                        {
                                            uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l39))[32] != 0);
                                            if (t94) {
                                                goto gm_lb17;
                                            }
                                            gm_l38 = ((uint8_t)0);
                                            goto gm_lb16;
                                        }
gm_lb17:;
                                        {
                                            gm_l38 = ((uint8_t)1);
                                            goto gm_lb16;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 163, 12);
                                    }
gm_lb16:;
                                    uint8_t t95 = gm_l38;
                                    if (t95) {
                                        goto gm_lb13;
                                    }
                                    {
                                        gm_b16_8 t96 = gm_l17;
                                        gm_f_function_o2lv8g6((void *)&gm_l40, (void *)NULL, cx, NULL, t96);
                                        if (gm_unw.kind) {
                                            goto gm_ll85;
                                        }
                                    }
                                    uint8_t t97 = (uint8_t)((((uint8_t *)&gm_l40))[32] != 0);
                                    if (t97) {
                                        memmove(((uint8_t *)&gm_l18), ((uint8_t *)&gm_l40), 32);
                                    } else {
                                        memset(&F.ret, 0, sizeof F.ret);
                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                        goto gm_ll85;
                                    }
                                    void * t98 = (void *)((uint8_t *)&F.l9);
                                    gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                                    gm_tnpifv20irnph t100;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t99);
                                    gm_b0_1 t101 = gm_f_write_cdouvhd((void *)NULL, cx, NULL, t98, t100);
                                    if (gm_unw.kind) {
                                        goto gm_ll85;
                                    }
                                    void * t102 = (void *)((uint8_t *)&F.l14);
                                    gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 16));
                                    gm_b0_1 t104 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t102, t103);
                                    if (gm_unw.kind) {
                                        goto gm_ll85;
                                    }
                                    goto gm_lb14;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 162, 5);
                            }
gm_lb14:;
                        }
gm_lb13:;
                        uint64_t t105 = gm_l16;
                        uint64_t t106 = (uint64_t)((uint64_t)t105 + (uint64_t)((uint64_t)1ULL));
                        gm_l16 = t106;
                    }
                }
                goto gm_ls107;
gm_ll85:;
                if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb11; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb13; }
                }
                goto gm_ld37_1;
gm_ls107:;
gm_lb11:;
            }
            {
                void * t108 = gm_l0;
                gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)t108));
                gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                gm_tfeab279c16rr t112;
                GM_ST(gm_b16_8, ((uint8_t *)&t112 + 0), t109);
                GM_ST(gm_b16_8, ((uint8_t *)&t112 + 16), t110);
                GM_ST(gm_b16_8, ((uint8_t *)&t112 + 32), t111);
                gm_b16_8 t113 = gm_f_format_c2lphrf((void *)NULL, cx, NULL, &t112);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                gm_l19 = t113;
                gm_l20 = ((uint64_t)0ULL);
                gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                gm_l21 = t114;
                gm_l22 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t116 = gm_l22;
                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                        uint8_t t118 = (t116 < t117);
                        if (!t118) {
                            goto gm_lb19;
                        }
                        {
                            void * t119 = GM_LD(void *, ((uint8_t *)&gm_l21));
                            uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                            uint64_t t121 = gm_l22;
                            {
                                {
                                    gm_b16_8 t122 = GM_LD(gm_b16_8, (((uint8_t *)t119) + (uintptr_t)t121 * 16));
                                    gm_l23 = t122;
                                    uint64_t t123 = gm_l20;
                                    uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                    uint64_t r125; bool o126 = __builtin_add_overflow(t123, t124, &r125);
                                    if (o126) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 170, 25);
                                    uint64_t t127 = r125;
                                    gm_l20 = t127;
                                    goto gm_lb22;
                                }
gm_lb23:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 170, 5);
                            }
gm_lb22:;
                        }
gm_lb21:;
                        uint64_t t128 = gm_l22;
                        uint64_t t129 = (uint64_t)((uint64_t)t128 + (uint64_t)((uint64_t)1ULL));
                        gm_l22 = t129;
                    }
                }
gm_lb19:;
                uint64_t t130 = gm_l20;
                uint64_t t131 = gm_l1;
                uint64_t t132 = (t131 > ((uint64_t)1ULL) ? t131 : ((uint64_t)1ULL));
                uint64_t r133; bool o134 = __builtin_add_overflow(t130, t132, &r133);
                if (o134) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 171, 16);
                uint64_t t135 = r133;
                uint64_t x138 = t135;
                uint64_t r136 = (uint64_t)(x138 - ((uint64_t)1ULL)); bool o137 = r136 > x138;
                if (o137) gm_trap("integer overflow in `-`", gm_srccfhjr4r9mdef, 171, 16);
                uint64_t t139 = r136;
                uint64_t t140 = gm_l1;
                uint64_t t141 = (t140 > ((uint64_t)1ULL) ? t140 : ((uint64_t)1ULL));
                if (t141 == 0) gm_trap("division by zero", gm_srccfhjr4r9mdef, 171, 15);
                uint64_t t142 = (uint64_t)(t139 / t141);
                uint64_t t143 = (t142 > ((uint64_t)1ULL) ? t142 : ((uint64_t)1ULL));
                gm_l24 = t143;
                gm_trqfvmjtt4sij t144;
                gm_f_list_lj5vg1g((void *)&t144, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l25 = t144;
                gm_trqfvmjtt4sij t145;
                gm_f_list_uvfu1k1((void *)&t145, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l26 = t145;
                void * t146 = (void *)((uint8_t *)&F.l26);
                void * t147 = gm_l0;
                gm_b16_8 t148 = GM_LD(gm_b16_8, (((uint8_t *)t147) + 48));
                gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                gm_tfeab279c16rr t151;
                GM_ST(gm_b16_8, ((uint8_t *)&t151 + 0), t148);
                GM_ST(gm_b16_8, ((uint8_t *)&t151 + 16), t149);
                GM_ST(gm_b16_8, ((uint8_t *)&t151 + 32), t150);
                gm_b0_1 t152 = gm_f_write_qm3m7a0((void *)NULL, cx, NULL, t146, &t151);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                void * t153 = (void *)((uint8_t *)&F.l25);
                gm_b0_1 t154 = gm_f_push_97b8r3k((void *)NULL, cx, NULL, t153, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l26)));
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                gm_l27 = ((uint64_t)0ULL);
                gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                gm_l28 = t155;
                gm_l29 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t157 = gm_l29;
                        uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                        uint8_t t159 = (t157 < t158);
                        if (!t159) {
                            goto gm_lb24;
                        }
                        {
                            void * t160 = GM_LD(void *, ((uint8_t *)&gm_l28));
                            uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                            uint64_t t162 = gm_l29;
                            {
                                {
                                    gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)t160) + (uintptr_t)t162 * 16));
                                    gm_l30 = t163;
                                    {
                                        {
                                            uint64_t t164 = gm_l27;
                                            uint64_t t165 = gm_l24;
                                            uint8_t t166 = (t164 >= t165);
                                            if (!t166) {
                                                goto gm_lb30;
                                            }
                                            uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                            uint64_t t168 = gm_l1;
                                            uint8_t t169 = (t167 < t168);
                                            if (!t169) {
                                                goto gm_lb30;
                                            }
                                            void * t170 = (void *)((uint8_t *)&F.l25);
                                            gm_trqfvmjtt4sij t171;
                                            gm_f_list_uvfu1k1((void *)&t171, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll156;
                                            }
                                            gm_b0_1 t172 = gm_f_push_97b8r3k((void *)NULL, cx, NULL, t170, &t171);
                                            if (gm_unw.kind) {
                                                goto gm_ll156;
                                            }
                                            gm_l27 = ((uint64_t)0ULL);
                                            goto gm_lb29;
                                        }
gm_lb30:;
                                    }
gm_lb29:;
                                    uint64_t t173 = gm_l27;
                                    uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                    uint64_t r175; bool o176 = __builtin_add_overflow(t173, t174, &r175);
                                    if (o176) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 182, 9);
                                    uint64_t t177 = r175;
                                    gm_l27 = t177;
                                    void * t178 = GM_LD(void *, ((uint8_t *)&F.l25));
                                    uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                    uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                    uint64_t x183 = t180;
                                    uint64_t r181 = (uint64_t)(x183 - ((uint64_t)1ULL)); bool o182 = r181 > x183;
                                    if (o182) gm_trap("integer overflow in `-`", gm_srccfhjr4r9mdef, 183, 15);
                                    uint64_t t184 = r181;
                                    if ((uintptr_t)t184 >= (uintptr_t)(t179)) gm_trap_index((uintptr_t)t184, t179, gm_srccfhjr4r9mdef, 183, 9);
                                    void * t185 = (void *)(((uint8_t *)t178) + (uintptr_t)t184 * 40);
                                    gm_b16_8 t186 = gm_l30;
                                    gm_b0_1 t187 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t185, t186);
                                    if (gm_unw.kind) {
                                        goto gm_ll156;
                                    }
                                    goto gm_lb27;
                                }
gm_lb28:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 177, 5);
                            }
gm_lb27:;
                        }
gm_lb26:;
                        uint64_t t188 = gm_l29;
                        uint64_t t189 = (uint64_t)((uint64_t)t188 + (uint64_t)((uint64_t)1ULL));
                        gm_l29 = t189;
                    }
                }
                goto gm_ls190;
gm_ll156:;
                if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb24; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb26; }
                }
                goto gm_ld37_1;
gm_ls190:;
gm_lb24:;
            }
            {
                void * t191 = GM_LD(void *, ((uint8_t *)&F.l25));
                uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t192)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t192, gm_srccfhjr4r9mdef, 185, 5);
                void * t193 = (void *)(((uint8_t *)t191) + (uintptr_t)((uint64_t)0ULL) * 40);
                void * t194 = gm_l0;
                gm_b16_8 t195 = GM_LD(gm_b16_8, (((uint8_t *)t194) + 80));
                gm_b0_1 t196 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t193, t195);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                gm_trqfvmjtt4sij t197;
                gm_f_list_epvducg((void *)&t197, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l31 = t197;
                gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                gm_l32 = t198;
                gm_l33 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t200 = gm_l33;
                        uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                        uint8_t t202 = (t200 < t201);
                        if (!t202) {
                            goto gm_lb31;
                        }
                        {
                            void * t203 = GM_LD(void *, ((uint8_t *)&gm_l32));
                            uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                            uint64_t t205 = gm_l33;
                            {
                                {
                                    memmove(((uint8_t *)&F.l34), (((uint8_t *)t203) + (uintptr_t)t205 * 40), 40);
                                    void * t206 = (void *)((uint8_t *)&F.l31);
                                    gm_b16_8 t207 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
                                    gm_b16_8 t208 = GM_LD(gm_b16_8, ((uint8_t *)&t207));
                                    gm_b0_1 t209 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t206, t208);
                                    if (gm_unw.kind) {
                                        goto gm_ll199;
                                    }
                                    goto gm_lb34;
                                }
gm_lb35:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 187, 5);
                            }
gm_lb34:;
                        }
gm_lb33:;
                        uint64_t t210 = gm_l33;
                        uint64_t t211 = (uint64_t)((uint64_t)t210 + (uint64_t)((uint64_t)1ULL));
                        gm_l33 = t211;
                    }
                }
                goto gm_ls212;
gm_ll199:;
                if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb31; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb33; }
                }
                goto gm_ld37_1;
gm_ls212:;
gm_lb31:;
                gm_b16_8 t213 = gm_l19;
                gm_b16_8 t214 = GM_LD(gm_b16_8, ((uint8_t *)&t213));
                gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l35 + 0), t214);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l35 + 16), t215);
            }
        }
        {
            void * t217 = (void *)((uint8_t *)&F.l3);
            gm_f_deinit_lehld1n(t217);
        }
        goto gm_ls218;
gm_ld37_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t220 = (void *)((uint8_t *)&F.l3);
            gm_f_deinit_lehld1n(t220);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls218:;
gm_lb1:;
    }
    {
        gm_t6j6smj7qoctu t221 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)&gm_l35));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t221);
        ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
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
__attribute__((aligned(4))) void gm_f_split_shared_a91530r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_split_shared_a91530r F;
    void * gm_l0; /* parts */
    uint64_t gm_l1; /* n */
    gm_b16_8 gm_l2; /* all */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* item */
    gm_t6j6smj7qoctu gm_l8; /* d */
    gm_b16_8 gm_l12; /* <tmp> */
    gm_b16_8 gm_l13; /* <tmp> */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l17; /* item */
    gm_t6j6smj7qoctu gm_l18; /* f */
    gm_b16_8 gm_l19; /* shared */
    uint64_t gm_l20; /* total */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    gm_b16_8 gm_l23; /* item */
    uint64_t gm_l24; /* share */
    uint64_t gm_l27; /* size */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    gm_b16_8 gm_l30; /* item */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    GM_STACK_CHECK(&F, 2309u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t6j6smj7qoctu gm_l35;
    gm_th2lqbo77pvsc gm_l36;
    gm_ttu09lij36f8c gm_l37;
    uint8_t gm_l38;
    gm_ttu09lij36f8c gm_l39;
    gm_ttu09lij36f8c gm_l40;
    {
        {
            {
                void * t38 = gm_l0;
                gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t38) + 64));
                gm_f_items_of_q103oiv_sso7d0d((void *)&gm_l36, (void *)NULL, cx, NULL, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l36))[16] != 0);
                if (t40) {
                    gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l36));
                    gm_l2 = t41;
                } else {
                    memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
                    goto gm_fdone;
                }
                gm_ti1pf1a08scv7 t42;
                gm_f_hash_map_m04clhi_sso7d0d((void *)&t42, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t42;
                gm_trqfvmjtt4sij t43;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t43, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l4 = t43;
                gm_b16_8 t44 = gm_l2;
                gm_l5 = t44;
                gm_l6 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t46 = gm_l6;
                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint8_t t48 = (t46 < t47);
                        if (!t48) {
                            goto gm_lb2;
                        }
                        {
                            void * t49 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint64_t t51 = gm_l6;
                            {
                                {
                                    gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)t49) + (uintptr_t)t51 * 16));
                                    gm_l7 = t52;
                                    {
                                        {
                                            {
                                                gm_b16_8 t53 = gm_l7;
                                                gm_f_inline_definition_6aokb9d_sso7d0d((void *)&gm_l37, (void *)NULL, cx, NULL, t53, ((uint64_t)0ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll45;
                                                }
                                            }
                                            uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l37))[32] != 0);
                                            if (!t54) {
                                                goto gm_lb8;
                                            }
                                            {
                                                memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l37), 32);
                                            }
                                            void * t55 = (void *)((uint8_t *)&F.l4);
                                            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                                            gm_b0_1 t57 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t55, t56);
                                            if (gm_unw.kind) {
                                                goto gm_ll45;
                                            }
                                            void * t58 = (void *)((uint8_t *)&F.l3);
                                            gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 16));
                                            gm_b0_1 t60 = gm_f_put_drsjd1t_sso7d0d((void *)NULL, cx, NULL, t58, t59, GM_ZERO(gm_b0_1));
                                            if (gm_unw.kind) {
                                                goto gm_ll45;
                                            }
                                            goto gm_lb7;
                                        }
gm_lb8:;
                                    }
gm_lb7:;
                                    goto gm_lb5;
                                }
gm_lb6:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 133, 5);
                            }
gm_lb5:;
                        }
gm_lb4:;
                        uint64_t t61 = gm_l6;
                        uint64_t t62 = (uint64_t)((uint64_t)t61 + (uint64_t)((uint64_t)1ULL));
                        gm_l6 = t62;
                    }
                }
                goto gm_ls63;
gm_ll45:;
                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb2; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb4; }
                }
                goto gm_ld37_1;
gm_ls63:;
gm_lb2:;
                gm_trqfvmjtt4sij t64;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t64, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l9 = t64;
                gm_trqfvmjtt4sij t65;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t65, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l10 = t65;
                gm_trqfvmjtt4sij t66;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t66, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l11 = t66;
                void * t67 = gm_l0;
                gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)t67) + 16));
                gm_l12 = t68;
            }
            {
                {
                    gm_node wn69 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl7d1ngb2j81_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
                    gm_b16_8 t72 = gm_l12;
                    gm_b0_1 t73 = gm_f_lines_9uns0k2_sutnp4f((void *)NULL, (&wn69), NULL, t72);
                    if (gm_unw.kind) {
                        goto gm_ll71;
                    }
                }
                goto gm_ls74;
gm_ll71:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
                gm_unw.kind = GM_NONE; goto we70; }
                goto gm_ld37_1;
gm_ls74:;
gm_lb9:;
we70:;
                void * t75 = gm_l0;
                gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)t75) + 32));
                gm_l13 = t76;
                {
                    gm_node wn77 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlep9qnc6thc_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 2, .result = (void *)&F.w2, .fw = NULL, .next = cx};
                    gm_b16_8 t80 = gm_l13;
                    gm_b0_1 t81 = gm_f_lines_9uns0k2_s409s0j((void *)NULL, (&wn77), NULL, t80);
                    if (gm_unw.kind) {
                        goto gm_ll79;
                    }
                }
                goto gm_ls82;
gm_ll79:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 2) {
                gm_unw.kind = GM_NONE; goto we78; }
                goto gm_ld37_1;
gm_ls82:;
gm_lb10:;
we78:;
                gm_trqfvmjtt4sij t83;
                gm_f_list_epvducg_sso7d0d((void *)&t83, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l14 = t83;
                gm_b16_8 t84 = gm_l2;
                gm_l15 = t84;
                gm_l16 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t86 = gm_l16;
                        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        uint8_t t88 = (t86 < t87);
                        if (!t88) {
                            goto gm_lb11;
                        }
                        {
                            void * t89 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t91 = gm_l16;
                            {
                                {
                                    gm_b16_8 t92 = GM_LD(gm_b16_8, (((uint8_t *)t89) + (uintptr_t)t91 * 16));
                                    gm_l17 = t92;
                                    {
                                        gm_b16_8 t93 = gm_l17;
                                        gm_f_inline_definition_6aokb9d_sso7d0d((void *)&gm_l39, (void *)NULL, cx, NULL, t93, ((uint64_t)0ULL));
                                        if (gm_unw.kind) {
                                            goto gm_ll85;
                                        }
                                    }
                                    {
                                        {
                                            uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l39))[32] != 0);
                                            if (t94) {
                                                goto gm_lb17;
                                            }
                                            gm_l38 = ((uint8_t)0);
                                            goto gm_lb16;
                                        }
gm_lb17:;
                                        {
                                            gm_l38 = ((uint8_t)1);
                                            goto gm_lb16;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 163, 12);
                                    }
gm_lb16:;
                                    uint8_t t95 = gm_l38;
                                    if (t95) {
                                        goto gm_lb13;
                                    }
                                    {
                                        gm_b16_8 t96 = gm_l17;
                                        gm_f_function_o2lv8g6_sso7d0d((void *)&gm_l40, (void *)NULL, cx, NULL, t96);
                                        if (gm_unw.kind) {
                                            goto gm_ll85;
                                        }
                                    }
                                    uint8_t t97 = (uint8_t)((((uint8_t *)&gm_l40))[32] != 0);
                                    if (t97) {
                                        memmove(((uint8_t *)&gm_l18), ((uint8_t *)&gm_l40), 32);
                                    } else {
                                        memset(&F.ret, 0, sizeof F.ret);
                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                        goto gm_ll85;
                                    }
                                    void * t98 = (void *)((uint8_t *)&F.l9);
                                    gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                                    gm_tnpifv20irnph t100;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t99);
                                    gm_b0_1 t101 = gm_f_write_cdouvhd_sso7d0d((void *)NULL, cx, NULL, t98, t100);
                                    if (gm_unw.kind) {
                                        goto gm_ll85;
                                    }
                                    void * t102 = (void *)((uint8_t *)&F.l14);
                                    gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 16));
                                    gm_b0_1 t104 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t102, t103);
                                    if (gm_unw.kind) {
                                        goto gm_ll85;
                                    }
                                    goto gm_lb14;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 162, 5);
                            }
gm_lb14:;
                        }
gm_lb13:;
                        uint64_t t105 = gm_l16;
                        uint64_t t106 = (uint64_t)((uint64_t)t105 + (uint64_t)((uint64_t)1ULL));
                        gm_l16 = t106;
                    }
                }
                goto gm_ls107;
gm_ll85:;
                if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb11; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb13; }
                }
                goto gm_ld37_1;
gm_ls107:;
gm_lb11:;
            }
            {
                void * t108 = gm_l0;
                gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)t108));
                gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                gm_tfeab279c16rr t112;
                GM_ST(gm_b16_8, ((uint8_t *)&t112 + 0), t109);
                GM_ST(gm_b16_8, ((uint8_t *)&t112 + 16), t110);
                GM_ST(gm_b16_8, ((uint8_t *)&t112 + 32), t111);
                gm_b16_8 t113 = gm_f_format_c2lphrf_sso7d0d((void *)NULL, cx, NULL, &t112);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                gm_l19 = t113;
                gm_l20 = ((uint64_t)0ULL);
                gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                gm_l21 = t114;
                gm_l22 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t116 = gm_l22;
                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                        uint8_t t118 = (t116 < t117);
                        if (!t118) {
                            goto gm_lb19;
                        }
                        {
                            void * t119 = GM_LD(void *, ((uint8_t *)&gm_l21));
                            uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                            uint64_t t121 = gm_l22;
                            {
                                {
                                    gm_b16_8 t122 = GM_LD(gm_b16_8, (((uint8_t *)t119) + (uintptr_t)t121 * 16));
                                    gm_l23 = t122;
                                    uint64_t t123 = gm_l20;
                                    uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                    uint64_t r125; bool o126 = __builtin_add_overflow(t123, t124, &r125);
                                    if (o126) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 170, 25);
                                    uint64_t t127 = r125;
                                    gm_l20 = t127;
                                    goto gm_lb22;
                                }
gm_lb23:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 170, 5);
                            }
gm_lb22:;
                        }
gm_lb21:;
                        uint64_t t128 = gm_l22;
                        uint64_t t129 = (uint64_t)((uint64_t)t128 + (uint64_t)((uint64_t)1ULL));
                        gm_l22 = t129;
                    }
                }
gm_lb19:;
                uint64_t t130 = gm_l20;
                uint64_t t131 = gm_l1;
                uint64_t t132 = (t131 > ((uint64_t)1ULL) ? t131 : ((uint64_t)1ULL));
                uint64_t r133; bool o134 = __builtin_add_overflow(t130, t132, &r133);
                if (o134) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 171, 16);
                uint64_t t135 = r133;
                uint64_t x138 = t135;
                uint64_t r136 = (uint64_t)(x138 - ((uint64_t)1ULL)); bool o137 = r136 > x138;
                if (o137) gm_trap("integer overflow in `-`", gm_srccfhjr4r9mdef, 171, 16);
                uint64_t t139 = r136;
                uint64_t t140 = gm_l1;
                uint64_t t141 = (t140 > ((uint64_t)1ULL) ? t140 : ((uint64_t)1ULL));
                if (t141 == 0) gm_trap("division by zero", gm_srccfhjr4r9mdef, 171, 15);
                uint64_t t142 = (uint64_t)(t139 / t141);
                uint64_t t143 = (t142 > ((uint64_t)1ULL) ? t142 : ((uint64_t)1ULL));
                gm_l24 = t143;
                gm_trqfvmjtt4sij t144;
                gm_f_list_lj5vg1g_sso7d0d((void *)&t144, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l25 = t144;
                gm_trqfvmjtt4sij t145;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t145, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l26 = t145;
                void * t146 = (void *)((uint8_t *)&F.l26);
                void * t147 = gm_l0;
                gm_b16_8 t148 = GM_LD(gm_b16_8, (((uint8_t *)t147) + 48));
                gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                gm_tfeab279c16rr t151;
                GM_ST(gm_b16_8, ((uint8_t *)&t151 + 0), t148);
                GM_ST(gm_b16_8, ((uint8_t *)&t151 + 16), t149);
                GM_ST(gm_b16_8, ((uint8_t *)&t151 + 32), t150);
                gm_b0_1 t152 = gm_f_write_qm3m7a0_sso7d0d((void *)NULL, cx, NULL, t146, &t151);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                void * t153 = (void *)((uint8_t *)&F.l25);
                gm_b0_1 t154 = gm_f_push_97b8r3k_sso7d0d((void *)NULL, cx, NULL, t153, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l26)));
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                gm_l27 = ((uint64_t)0ULL);
                gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                gm_l28 = t155;
                gm_l29 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t157 = gm_l29;
                        uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                        uint8_t t159 = (t157 < t158);
                        if (!t159) {
                            goto gm_lb24;
                        }
                        {
                            void * t160 = GM_LD(void *, ((uint8_t *)&gm_l28));
                            uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                            uint64_t t162 = gm_l29;
                            {
                                {
                                    gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)t160) + (uintptr_t)t162 * 16));
                                    gm_l30 = t163;
                                    {
                                        {
                                            uint64_t t164 = gm_l27;
                                            uint64_t t165 = gm_l24;
                                            uint8_t t166 = (t164 >= t165);
                                            if (!t166) {
                                                goto gm_lb30;
                                            }
                                            uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                            uint64_t t168 = gm_l1;
                                            uint8_t t169 = (t167 < t168);
                                            if (!t169) {
                                                goto gm_lb30;
                                            }
                                            void * t170 = (void *)((uint8_t *)&F.l25);
                                            gm_trqfvmjtt4sij t171;
                                            gm_f_list_uvfu1k1_sso7d0d((void *)&t171, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll156;
                                            }
                                            gm_b0_1 t172 = gm_f_push_97b8r3k_sso7d0d((void *)NULL, cx, NULL, t170, &t171);
                                            if (gm_unw.kind) {
                                                goto gm_ll156;
                                            }
                                            gm_l27 = ((uint64_t)0ULL);
                                            goto gm_lb29;
                                        }
gm_lb30:;
                                    }
gm_lb29:;
                                    uint64_t t173 = gm_l27;
                                    uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                    uint64_t r175; bool o176 = __builtin_add_overflow(t173, t174, &r175);
                                    if (o176) gm_trap("integer overflow in `+`", gm_srccfhjr4r9mdef, 182, 9);
                                    uint64_t t177 = r175;
                                    gm_l27 = t177;
                                    void * t178 = GM_LD(void *, ((uint8_t *)&F.l25));
                                    uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                    uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                                    uint64_t x183 = t180;
                                    uint64_t r181 = (uint64_t)(x183 - ((uint64_t)1ULL)); bool o182 = r181 > x183;
                                    if (o182) gm_trap("integer overflow in `-`", gm_srccfhjr4r9mdef, 183, 15);
                                    uint64_t t184 = r181;
                                    if ((uintptr_t)t184 >= (uintptr_t)(t179)) gm_trap_index((uintptr_t)t184, t179, gm_srccfhjr4r9mdef, 183, 9);
                                    void * t185 = (void *)(((uint8_t *)t178) + (uintptr_t)t184 * 40);
                                    gm_b16_8 t186 = gm_l30;
                                    gm_b0_1 t187 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t185, t186);
                                    if (gm_unw.kind) {
                                        goto gm_ll156;
                                    }
                                    goto gm_lb27;
                                }
gm_lb28:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 177, 5);
                            }
gm_lb27:;
                        }
gm_lb26:;
                        uint64_t t188 = gm_l29;
                        uint64_t t189 = (uint64_t)((uint64_t)t188 + (uint64_t)((uint64_t)1ULL));
                        gm_l29 = t189;
                    }
                }
                goto gm_ls190;
gm_ll156:;
                if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb24; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb26; }
                }
                goto gm_ld37_1;
gm_ls190:;
gm_lb24:;
            }
            {
                void * t191 = GM_LD(void *, ((uint8_t *)&F.l25));
                uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&F.l25) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t192)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t192, gm_srccfhjr4r9mdef, 185, 5);
                void * t193 = (void *)(((uint8_t *)t191) + (uintptr_t)((uint64_t)0ULL) * 40);
                void * t194 = gm_l0;
                gm_b16_8 t195 = GM_LD(gm_b16_8, (((uint8_t *)t194) + 80));
                gm_b0_1 t196 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t193, t195);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                gm_trqfvmjtt4sij t197;
                gm_f_list_epvducg_sso7d0d((void *)&t197, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld37_1;
                }
                F.l31 = t197;
                gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                gm_l32 = t198;
                gm_l33 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t200 = gm_l33;
                        uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                        uint8_t t202 = (t200 < t201);
                        if (!t202) {
                            goto gm_lb31;
                        }
                        {
                            void * t203 = GM_LD(void *, ((uint8_t *)&gm_l32));
                            uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                            uint64_t t205 = gm_l33;
                            {
                                {
                                    memmove(((uint8_t *)&F.l34), (((uint8_t *)t203) + (uintptr_t)t205 * 40), 40);
                                    void * t206 = (void *)((uint8_t *)&F.l31);
                                    gm_b16_8 t207 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
                                    gm_b16_8 t208 = GM_LD(gm_b16_8, ((uint8_t *)&t207));
                                    gm_b0_1 t209 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t206, t208);
                                    if (gm_unw.kind) {
                                        goto gm_ll199;
                                    }
                                    goto gm_lb34;
                                }
gm_lb35:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 187, 5);
                            }
gm_lb34:;
                        }
gm_lb33:;
                        uint64_t t210 = gm_l33;
                        uint64_t t211 = (uint64_t)((uint64_t)t210 + (uint64_t)((uint64_t)1ULL));
                        gm_l33 = t211;
                    }
                }
                goto gm_ls212;
gm_ll199:;
                if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb31; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb33; }
                }
                goto gm_ld37_1;
gm_ls212:;
gm_lb31:;
                gm_b16_8 t213 = gm_l19;
                gm_b16_8 t214 = GM_LD(gm_b16_8, ((uint8_t *)&t213));
                gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l35 + 0), t214);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l35 + 16), t215);
            }
        }
        {
            void * t217 = (void *)((uint8_t *)&F.l3);
            gm_f_deinit_lehld1n(t217);
        }
        goto gm_ls218;
gm_ld37_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t220 = (void *)((uint8_t *)&F.l3);
            gm_f_deinit_lehld1n(t220);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls218:;
gm_lb1:;
    }
    {
        gm_t6j6smj7qoctu t221 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)&gm_l35));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t221);
        ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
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
inline __attribute__((aligned(4))) void gm_f_split_static_data_pn7mpmr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_split_static_data_pn7mpmr F;
    gm_b16_8 gm_l0; /* line */
    gm_b16_8 gm_l1; /* def */
    gm_t6j6smj7qoctu gm_l2; /* eq */
    gm_b16_8 gm_l3; /* head */
    GM_STACK_CHECK(&F, 459u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    gm_ttu09lij36f8c gm_l5;
    gm_b16_8 gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    {
        gm_b16_8 t4 = gm_l0;
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_soa9mnl4ahjud));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(7));
        gm_f_strip_prefix_b4949s8((void *)&gm_l4, t4, t5);
    }
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t6) {
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        gm_l1 = t7;
    } else {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    {
        {
            {
                gm_b16_8 t8 = gm_l1;
                gm_b16_8 t9;
                GM_ST(void *, (uint8_t *)&t9, (void *)(gm_sao4mumvadoct));
                GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(3));
                gm_f_split_once_mqcu1ce((void *)&gm_l5, t8, t9);
            }
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l5))[32] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l5), 32);
            }
            gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_l3 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        gm_b16_8 t12 = gm_l1;
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_spod3tmkh25up));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(1));
        gm_f_strip_suffix_8155gbi((void *)&gm_l7, t12, t13);
        uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
        if (t14) {
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
            gm_l6 = t15;
        } else {
            memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
            goto gm_fdone;
        }
        gm_b16_8 t16 = gm_l6;
        gm_l3 = t16;
    }
gm_lb1:;
    {
        gm_b16_8 t17 = gm_l3;
        gm_tnpifv20irnph t18;
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t17);
        gm_b16_8 t19 = gm_f_format_8l8mb6d((void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_b16_8 t21 = gm_l1;
        gm_t6j6smj7qoctu t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t22);
        ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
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
inline __attribute__((aligned(4))) void gm_f_split_static_data_pn7mpmr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_split_static_data_pn7mpmr F;
    gm_b16_8 gm_l0; /* line */
    gm_b16_8 gm_l1; /* def */
    gm_t6j6smj7qoctu gm_l2; /* eq */
    gm_b16_8 gm_l3; /* head */
    GM_STACK_CHECK(&F, 459u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    gm_ttu09lij36f8c gm_l5;
    gm_b16_8 gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    {
        gm_b16_8 t4 = gm_l0;
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_soa9mnl4ahjud));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(7));
        gm_f_strip_prefix_b4949s8((void *)&gm_l4, t4, t5);
    }
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t6) {
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        gm_l1 = t7;
    } else {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    {
        {
            {
                gm_b16_8 t8 = gm_l1;
                gm_b16_8 t9;
                GM_ST(void *, (uint8_t *)&t9, (void *)(gm_sao4mumvadoct));
                GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(3));
                gm_f_split_once_mqcu1ce((void *)&gm_l5, t8, t9);
            }
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l5))[32] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l5), 32);
            }
            gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_l3 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        gm_b16_8 t12 = gm_l1;
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_spod3tmkh25up));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(1));
        gm_f_strip_suffix_8155gbi((void *)&gm_l7, t12, t13);
        uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
        if (t14) {
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
            gm_l6 = t15;
        } else {
            memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
            goto gm_fdone;
        }
        gm_b16_8 t16 = gm_l6;
        gm_l3 = t16;
    }
gm_lb1:;
    {
        gm_b16_8 t17 = gm_l3;
        gm_tnpifv20irnph t18;
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t17);
        gm_b16_8 t19 = gm_f_format_8l8mb6d_sso7d0d((void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_b16_8 t21 = gm_l1;
        gm_t6j6smj7qoctu t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t22);
        ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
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
extern __attribute__((aligned(4))) uint64_t gm_f_unit_count_dk0d2e4(void * a0, uint64_t a1, gm_tf5srh4mp4b3i a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_unit_text_mmejmp8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_unit_text_mmejmp8 F;
    void * gm_l1; /* by_name */
    gm_b16_8 gm_l2; /* nameless */
    gm_b16_8 gm_l3; /* body */
    gm_b16_8 gm_l4; /* members */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l10; /* w */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l17; /* r */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* k */
    gm_b16_8 gm_l21; /* refs */
    uint8_t gm_l22; /* all */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    gm_b16_8 gm_l25; /* r */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* k */
    uint8_t gm_l30; /* t */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* k */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    gm_b16_8 gm_l40; /* m */
    GM_STACK_CHECK(&F, 2559u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_b16_8 gm_l41;
    gm_th2lqbo77pvsc gm_l42;
    uint8_t gm_l43;
    gm_ttsm01t0d8srg gm_l44;
    gm_tqetrgo0q24b5 gm_l45;
    uint8_t gm_l46;
    gm_ttsm01t0d8srg gm_l47;
    uint8_t gm_l48;
    gm_tqetrgo0q24b5 gm_l49;
    uint8_t gm_l50;
    gm_ttsm01t0d8srg gm_l51;
    gm_tf5srh4mp4b3i gm_l52;
    uint8_t gm_l53;
    gm_ttsm01t0d8srg gm_l54;
    uint8_t gm_l55;
    gm_ttsm01t0d8srg gm_l56;
    {
        {
            {
                gm_trqfvmjtt4sij t67;
                gm_f_list_s83jn2q((void *)&t67, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t67;
                gm_b16_8 t68 = F.l0;
                gm_l6 = t68;
                gm_l7 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t70 = gm_l7;
                        uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t72 = (t70 < t71);
                        if (!t72) {
                            goto gm_lb2;
                        }
                        {
                            void * t73 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t75 = gm_l7;
                            {
                                {
                                    void * t76 = (void *)((uint8_t *)&F.l5);
                                    gm_b0_1 t77 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t76, ((uint8_t)0));
                                    if (gm_unw.kind) {
                                        goto gm_ll69;
                                    }
                                    goto gm_lb5;
                                }
gm_lb6:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 668, 5);
                            }
gm_lb5:;
                        }
gm_lb4:;
                        uint64_t t78 = gm_l7;
                        uint64_t t79 = (uint64_t)((uint64_t)t78 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t79;
                    }
                }
                goto gm_ls80;
gm_ll69:;
                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb2; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb4; }
                }
                goto gm_lad;
gm_ls80:;
gm_lb2:;
                gm_ti1pf1a08scv7 t81;
                gm_f_hash_map_m04clhi((void *)&t81, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l8 = t81;
                gm_trqfvmjtt4sij t82;
                gm_f_list_epvducg((void *)&t82, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                F.l9 = t82;
                void * t83 = (void *)((uint8_t *)&F.l9);
                gm_b16_8 t84 = gm_l3;
                gm_b16_8 t85 = gm_f_gm_names_6ner0lu((void *)NULL, cx, NULL, t84);
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                gm_b0_1 t86 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t83, t85);
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                {
                    for (;;) {
                        void * t88 = (void *)((uint8_t *)&F.l9);
                        gm_f_pop_vr08sii((void *)&gm_l42, t88);
                        uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l42))[16] != 0);
                        if (!t89) {
                            goto gm_lb7;
                        }
                        gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l42));
                        gm_l10 = t90;
                        {
                            void * t91 = (void *)((uint8_t *)&F.l8);
                            gm_b16_8 t92 = gm_l10;
                            gm_ttsm01t0d8srg t93 = gm_f_get_ece4opn(t91, t92);
                            gm_l44 = t93;
                            {
                                {
                                    uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l44))[0] != 0);
                                    if (t94) {
                                        goto gm_lb11;
                                    }
                                    gm_l43 = ((uint8_t)0);
                                    goto gm_lb10;
                                }
gm_lb11:;
                                {
                                    gm_l43 = ((uint8_t)1);
                                    goto gm_lb10;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 674, 12);
                            }
gm_lb10:;
                            uint8_t t95 = gm_l43;
                            if (t95) {
                                goto gm_lb9;
                            }
                            void * t96 = (void *)((uint8_t *)&F.l8);
                            gm_b16_8 t97 = gm_l10;
                            gm_b0_1 t98 = gm_f_put_drsjd1t((void *)NULL, cx, NULL, t96, t97, GM_ZERO(gm_b0_1));
                            if (gm_unw.kind) {
                                goto gm_ll87;
                            }
                            void * t99 = gm_l1;
                            gm_b16_8 t100 = gm_l10;
                            gm_f_get_ohh8mo3((void *)&gm_l45, t99, t100);
                            uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l45))[40] != 0);
                            if (t101) {
                                memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l45), 40);
                            } else {
                                goto gm_lb9;
                            }
                            gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                            gm_l12 = t102;
                            gm_l13 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t104 = gm_l13;
                                    uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint8_t t106 = (t104 < t105);
                                    if (!t106) {
                                        goto gm_lb13;
                                    }
                                    {
                                        void * t107 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                        uint64_t t109 = gm_l13;
                                        {
                                            {
                                                uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)t107) + (uintptr_t)t109 * 8));
                                                gm_l14 = t110;
                                                void * t111 = GM_LD(void *, ((uint8_t *)&F.l5));
                                                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                uint64_t t113 = gm_l14;
                                                if ((uintptr_t)t113 >= (uintptr_t)(t112)) gm_trap_index((uintptr_t)t113, t112, gm_srccfhjr4r9mdef, 678, 16);
                                                uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)t111) + (uintptr_t)t113 * 1));
                                                if (t114) {
                                                    goto gm_lb15;
                                                }
                                                void * t115 = GM_LD(void *, ((uint8_t *)&F.l5));
                                                uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                uint64_t t117 = gm_l14;
                                                if ((uintptr_t)t117 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t117, t116, gm_srccfhjr4r9mdef, 679, 13);
                                                GM_ST(uint8_t, (((uint8_t *)t115) + (uintptr_t)t117 * 1), ((uint8_t)1));
                                                void * t118 = GM_LD(void *, ((uint8_t *)&F.l0));
                                                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                                                uint64_t t120 = gm_l14;
                                                if ((uintptr_t)t120 >= (uintptr_t)(t119)) gm_trap_index((uintptr_t)t120, t119, gm_srccfhjr4r9mdef, 680, 22);
                                                gm_b16_8 t121 = GM_LD(gm_b16_8, ((((uint8_t *)t118) + (uintptr_t)t120 * 56) + 32));
                                                gm_l15 = t121;
                                                gm_l16 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t123 = gm_l16;
                                                        uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint8_t t125 = (t123 < t124);
                                                        if (!t125) {
                                                            goto gm_lb18;
                                                        }
                                                        {
                                                            void * t126 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                            uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                            uint64_t t128 = gm_l16;
                                                            {
                                                                {
                                                                    gm_b16_8 t129 = GM_LD(gm_b16_8, (((uint8_t *)t126) + (uintptr_t)t128 * 16));
                                                                    gm_l17 = t129;
                                                                    void * t130 = (void *)((uint8_t *)&F.l8);
                                                                    gm_b16_8 t131 = gm_l17;
                                                                    gm_ttsm01t0d8srg t132 = gm_f_get_ece4opn(t130, t131);
                                                                    gm_l47 = t132;
                                                                    {
                                                                        {
                                                                            uint8_t t133 = (uint8_t)((((uint8_t *)&gm_l47))[0] != 0);
                                                                            if (t133) {
                                                                                goto gm_lb24;
                                                                            }
                                                                            gm_l46 = ((uint8_t)1);
                                                                            goto gm_lb23;
                                                                        }
gm_lb24:;
                                                                        {
                                                                            gm_l46 = ((uint8_t)0);
                                                                            goto gm_lb23;
                                                                        }
gm_lb25:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 680, 41);
                                                                    }
gm_lb23:;
                                                                    uint8_t t134 = gm_l46;
                                                                    if (t134) {
                                                                        void * t135 = (void *)((uint8_t *)&F.l9);
                                                                        gm_b16_8 t136 = gm_l17;
                                                                        gm_b0_1 t137 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t135, t136);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll122;
                                                                        }
                                                                    }
                                                                    goto gm_lb21;
                                                                }
gm_lb22:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 680, 13);
                                                            }
gm_lb21:;
                                                        }
gm_lb20:;
                                                        uint64_t t138 = gm_l16;
                                                        uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l16 = t139;
                                                    }
                                                }
                                                goto gm_ls140;
gm_ll122:;
                                                if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                                if (gm_unw.kind == GM_BREAK) {
                                                gm_unw.kind = GM_NONE; goto gm_lb18; }
                                                if (gm_unw.kind == GM_CONTINUE) {
                                                gm_unw.kind = GM_NONE; goto gm_lb20; }
                                                }
                                                goto gm_ll103;
gm_ls140:;
gm_lb18:;
                                                goto gm_lb16;
                                            }
gm_lb17:;
                                            gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 677, 9);
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    uint64_t t141 = gm_l13;
                                    uint64_t t142 = (uint64_t)((uint64_t)t141 + (uint64_t)((uint64_t)1ULL));
                                    gm_l13 = t142;
                                }
                            }
                            goto gm_ls143;
gm_ll103:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb15; }
                            }
                            goto gm_ll87;
gm_ls143:;
gm_lb13:;
                        }
gm_lb9:;
                    }
                }
                goto gm_ls144;
gm_ll87:;
                if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb7; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb9; }
                }
                goto gm_ld66_1;
gm_ls144:;
gm_lb7:;
            }
            {
                gm_b16_8 t145 = gm_l2;
                gm_l18 = t145;
                gm_l19 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t147 = gm_l19;
                        uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                        uint8_t t149 = (t147 < t148);
                        if (!t149) {
                            goto gm_lb26;
                        }
                        {
                            void * t150 = GM_LD(void *, ((uint8_t *)&gm_l18));
                            uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                            uint64_t t152 = gm_l19;
                            {
                                {
                                    uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)t150) + (uintptr_t)t152 * 8));
                                    gm_l20 = t153;
                                    void * t154 = GM_LD(void *, ((uint8_t *)&F.l0));
                                    uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                                    uint64_t t156 = gm_l20;
                                    if ((uintptr_t)t156 >= (uintptr_t)(t155)) gm_trap_index((uintptr_t)t156, t155, gm_srccfhjr4r9mdef, 685, 17);
                                    gm_b16_8 t157 = GM_LD(gm_b16_8, ((((uint8_t *)t154) + (uintptr_t)t156 * 56) + 32));
                                    gm_l21 = t157;
                                    uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                    uint8_t t159 = ((t158 == ((uint64_t)0ULL)));
                                    if (t159) {
                                        goto gm_lb28;
                                    }
                                    gm_l22 = ((uint8_t)1);
                                    gm_b16_8 t160 = gm_l21;
                                    gm_l23 = t160;
                                    gm_l24 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t162 = gm_l24;
                                            uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                            uint8_t t164 = (t162 < t163);
                                            if (!t164) {
                                                goto gm_lb31;
                                            }
                                            {
                                                void * t165 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                uint64_t t167 = gm_l24;
                                                {
                                                    {
                                                        gm_b16_8 t168 = GM_LD(gm_b16_8, (((uint8_t *)t165) + (uintptr_t)t167 * 16));
                                                        gm_l25 = t168;
                                                        {
                                                            {
                                                                void * t169 = gm_l1;
                                                                gm_b16_8 t170 = gm_l25;
                                                                gm_f_get_ohh8mo3((void *)&gm_l49, t169, t170);
                                                                {
                                                                    {
                                                                        uint8_t t171 = (uint8_t)((((uint8_t *)&gm_l49))[40] != 0);
                                                                        if (t171) {
                                                                            goto gm_lb39;
                                                                        }
                                                                        gm_l48 = ((uint8_t)0);
                                                                        goto gm_lb38;
                                                                    }
gm_lb39:;
                                                                    {
                                                                        gm_l48 = ((uint8_t)1);
                                                                        goto gm_lb38;
                                                                    }
gm_lb40:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 689, 16);
                                                                }
gm_lb38:;
                                                                uint8_t t172 = gm_l48;
                                                                if (!t172) {
                                                                    goto gm_lb37;
                                                                }
                                                                void * t173 = (void *)((uint8_t *)&F.l8);
                                                                gm_b16_8 t174 = gm_l25;
                                                                gm_ttsm01t0d8srg t175 = gm_f_get_ece4opn(t173, t174);
                                                                gm_l51 = t175;
                                                                {
                                                                    {
                                                                        uint8_t t176 = (uint8_t)((((uint8_t *)&gm_l51))[0] != 0);
                                                                        if (t176) {
                                                                            goto gm_lb42;
                                                                        }
                                                                        gm_l50 = ((uint8_t)1);
                                                                        goto gm_lb41;
                                                                    }
gm_lb42:;
                                                                    {
                                                                        gm_l50 = ((uint8_t)0);
                                                                        goto gm_lb41;
                                                                    }
gm_lb43:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 689, 47);
                                                                }
gm_lb41:;
                                                                uint8_t t177 = gm_l50;
                                                                if (!t177) {
                                                                    goto gm_lb37;
                                                                }
                                                                gm_l22 = ((uint8_t)0);
                                                                goto gm_lb36;
                                                            }
gm_lb37:;
                                                        }
gm_lb36:;
                                                        goto gm_lb34;
                                                    }
gm_lb35:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 688, 9);
                                                }
gm_lb34:;
                                            }
gm_lb33:;
                                            uint64_t t178 = gm_l24;
                                            uint64_t t179 = (uint64_t)((uint64_t)t178 + (uint64_t)((uint64_t)1ULL));
                                            gm_l24 = t179;
                                        }
                                    }
gm_lb31:;
                                    uint8_t t180 = gm_l22;
                                    if (t180) {
                                        void * t181 = GM_LD(void *, ((uint8_t *)&F.l5));
                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                        uint64_t t183 = gm_l20;
                                        if ((uintptr_t)t183 >= (uintptr_t)(t182)) gm_trap_index((uintptr_t)t183, t182, gm_srccfhjr4r9mdef, 691, 18);
                                        GM_ST(uint8_t, (((uint8_t *)t181) + (uintptr_t)t183 * 1), ((uint8_t)1));
                                    }
                                    goto gm_lb29;
                                }
gm_lb30:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 684, 5);
                            }
gm_lb29:;
                        }
gm_lb28:;
                        uint64_t t184 = gm_l19;
                        uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                        gm_l19 = t185;
                    }
                }
gm_lb26:;
            }
            {
                gm_trqfvmjtt4sij t186;
                gm_f_list_5dhgg4i((void *)&t186, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                F.l26 = t186;
                gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                gm_l27 = t188;
                gm_l28 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t190 = gm_l28;
                        uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                        uint8_t t192 = (t190 < t191);
                        if (!t192) {
                            goto gm_lb44;
                        }
                        {
                            uint64_t t193 = gm_l28;
                            void * t194 = GM_LD(void *, ((uint8_t *)&gm_l27));
                            uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                            uint64_t t196 = gm_l28;
                            uint8_t t197 = GM_LD(uint8_t, (((uint8_t *)t194) + (uintptr_t)t196 * 1));
                            gm_tf5srh4mp4b3i t198;
                            GM_ST(uint8_t, (uint8_t *)&t198 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t198 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t198 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t198 + 0), t193);
                            GM_ST(uint8_t, ((uint8_t *)&t198 + 8), t197);
                            gm_l52 = t198;
                            {
                                {
                                    uint64_t t199 = GM_LD(uint64_t, ((uint8_t *)&gm_l52));
                                    gm_l29 = t199;
                                    uint8_t t200 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 8));
                                    gm_l30 = t200;
                                    uint8_t t201 = gm_l30;
                                    if (t201) {
                                        void * t202 = (void *)((uint8_t *)&F.l26);
                                        uint64_t t203 = gm_l29;
                                        gm_b0_1 t204 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t202, t203);
                                        if (gm_unw.kind) {
                                            goto gm_ll189;
                                        }
                                    }
                                    goto gm_lb47;
                                }
gm_lb48:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 694, 5);
                            }
gm_lb47:;
                        }
gm_lb46:;
                        uint64_t t205 = gm_l28;
                        uint64_t t206 = (uint64_t)((uint64_t)t205 + (uint64_t)((uint64_t)1ULL));
                        gm_l28 = t206;
                    }
                }
                goto gm_ls207;
gm_ll189:;
                if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb44; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb46; }
                }
                goto gm_ld66_1;
gm_ls207:;
gm_lb44:;
                gm_b16_8 t208 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                gm_closure t209 = ((gm_closure){(void *)gm_f_fn_700i3dl, (void *)&F.h, cx});
                gm_f_sort_by_08k4kf2(t208, t209);
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                gm_trqfvmjtt4sij t210;
                gm_f_list_uvfu1k1((void *)&t210, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                F.l31 = t210;
                gm_ti1pf1a08scv7 t211;
                gm_f_hash_map_m04clhi((void *)&t211, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                F.l32 = t211;
                gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                gm_l33 = t212;
                gm_l34 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t214 = gm_l34;
                        uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint8_t t216 = (t214 < t215);
                        if (!t216) {
                            goto gm_lb49;
                        }
                        {
                            void * t217 = GM_LD(void *, ((uint8_t *)&gm_l33));
                            uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                            uint64_t t219 = gm_l34;
                            {
                                {
                                    uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)t217) + (uintptr_t)t219 * 8));
                                    gm_l35 = t220;
                                    void * t221 = (void *)((uint8_t *)&F.l32);
                                    void * t222 = GM_LD(void *, ((uint8_t *)&F.l0));
                                    uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                                    uint64_t t224 = gm_l35;
                                    if ((uintptr_t)t224 >= (uintptr_t)(t223)) gm_trap_index((uintptr_t)t224, t223, gm_srccfhjr4r9mdef, 701, 21);
                                    gm_b16_8 t225 = GM_LD(gm_b16_8, (((uint8_t *)t222) + (uintptr_t)t224 * 56));
                                    gm_ttsm01t0d8srg t226 = gm_f_get_ece4opn(t221, t225);
                                    gm_l54 = t226;
                                    {
                                        {
                                            uint8_t t227 = (uint8_t)((((uint8_t *)&gm_l54))[0] != 0);
                                            if (t227) {
                                                goto gm_lb55;
                                            }
                                            gm_l53 = ((uint8_t)0);
                                            goto gm_lb54;
                                        }
gm_lb55:;
                                        {
                                            gm_l53 = ((uint8_t)1);
                                            goto gm_lb54;
                                        }
gm_lb56:;
                                        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 701, 12);
                                    }
gm_lb54:;
                                    uint8_t t228 = gm_l53;
                                    if (t228) {
                                        goto gm_lb51;
                                    }
                                    void * t229 = (void *)((uint8_t *)&F.l32);
                                    void * t230 = GM_LD(void *, ((uint8_t *)&F.l0));
                                    uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                                    uint64_t t232 = gm_l35;
                                    if ((uintptr_t)t232 >= (uintptr_t)(t231)) gm_trap_index((uintptr_t)t232, t231, gm_srccfhjr4r9mdef, 702, 18);
                                    gm_b16_8 t233 = GM_LD(gm_b16_8, (((uint8_t *)t230) + (uintptr_t)t232 * 56));
                                    gm_b0_1 t234 = gm_f_put_drsjd1t((void *)NULL, cx, NULL, t229, t233, GM_ZERO(gm_b0_1));
                                    if (gm_unw.kind) {
                                        goto gm_ll213;
                                    }
                                    void * t235 = (void *)((uint8_t *)&F.l31);
                                    void * t236 = GM_LD(void *, ((uint8_t *)&F.l0));
                                    uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                                    uint64_t t238 = gm_l35;
                                    if ((uintptr_t)t238 >= (uintptr_t)(t237)) gm_trap_index((uintptr_t)t238, t237, gm_srccfhjr4r9mdef, 703, 21);
                                    gm_b16_8 t239 = GM_LD(gm_b16_8, (((uint8_t *)t236) + (uintptr_t)t238 * 56));
                                    gm_b0_1 t240 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t235, t239);
                                    if (gm_unw.kind) {
                                        goto gm_ll213;
                                    }
                                    goto gm_lb52;
                                }
gm_lb53:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 699, 5);
                            }
gm_lb52:;
                        }
gm_lb51:;
                        uint64_t t241 = gm_l34;
                        uint64_t t242 = (uint64_t)((uint64_t)t241 + (uint64_t)((uint64_t)1ULL));
                        gm_l34 = t242;
                    }
                }
                goto gm_ls243;
gm_ll213:;
                if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb49; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb51; }
                }
                goto gm_ld66_2;
gm_ls243:;
gm_lb49:;
            }
            {
                gm_trqfvmjtt4sij t244;
                gm_f_list_epvducg((void *)&t244, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld66_2;
                }
                F.l36 = t244;
                uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t246 = (t245 > ((uint64_t)0ULL));
                if (t246) {
                    gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                    gm_b16_8 t248 = GM_LD(gm_b16_8, ((uint8_t *)&t247));
                    gm_ti1pf1a08scv7 t249;
                    gm_f_ident_set_9ajalpn((void *)&t249, (void *)NULL, cx, NULL, t248);
                    if (gm_unw.kind) {
                        goto gm_ld66_2;
                    }
                    F.l37 = t249;
                    gm_b16_8 t250 = gm_l4;
                    gm_l38 = t250;
                    gm_l39 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t252 = gm_l39;
                            uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                            uint8_t t254 = (t252 < t253);
                            if (!t254) {
                                goto gm_lb57;
                            }
                            {
                                void * t255 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                uint64_t t256 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                uint64_t t257 = gm_l39;
                                {
                                    {
                                        gm_b16_8 t258 = GM_LD(gm_b16_8, (((uint8_t *)t255) + (uintptr_t)t257 * 16));
                                        gm_l40 = t258;
                                        void * t259 = (void *)((uint8_t *)&F.l37);
                                        gm_b16_8 t260 = gm_l40;
                                        gm_ttsm01t0d8srg t261 = gm_f_get_ece4opn(t259, t260);
                                        gm_l56 = t261;
                                        {
                                            {
                                                uint8_t t262 = (uint8_t)((((uint8_t *)&gm_l56))[0] != 0);
                                                if (t262) {
                                                    goto gm_lb63;
                                                }
                                                gm_l55 = ((uint8_t)0);
                                                goto gm_lb62;
                                            }
gm_lb63:;
                                            {
                                                gm_l55 = ((uint8_t)1);
                                                goto gm_lb62;
                                            }
gm_lb64:;
                                            gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 708, 31);
                                        }
gm_lb62:;
                                        uint8_t t263 = gm_l55;
                                        if (t263) {
                                            void * t264 = (void *)((uint8_t *)&F.l36);
                                            gm_b16_8 t265 = gm_l40;
                                            gm_b0_1 t266 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t264, t265);
                                            if (gm_unw.kind) {
                                                goto gm_ll251;
                                            }
                                        }
                                        goto gm_lb60;
                                    }
gm_lb61:;
                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 708, 9);
                                }
gm_lb60:;
                            }
gm_lb59:;
                            uint64_t t267 = gm_l39;
                            uint64_t t268 = (uint64_t)((uint64_t)t267 + (uint64_t)((uint64_t)1ULL));
                            gm_l39 = t268;
                        }
                    }
                    goto gm_ls269;
gm_ll251:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb57; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb59; }
                    }
                    goto gm_ld66_2;
gm_ls269:;
gm_lb57:;
                }
                gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                gm_b16_8 t273 = GM_LD(gm_b16_8, ((uint8_t *)&t272));
                gm_b16_8 t274 = gm_f_guard_o7k9a0e((void *)NULL, cx, NULL, t271, t273);
                if (gm_unw.kind) {
                    goto gm_ld66_2;
                }
                gm_b16_8 t275 = gm_l3;
                gm_t6j6smj7qoctu t276;
                GM_ST(gm_b16_8, ((uint8_t *)&t276 + 0), t274);
                GM_ST(gm_b16_8, ((uint8_t *)&t276 + 16), t275);
                gm_b16_8 t277 = gm_f_format_8n626pi((void *)NULL, cx, NULL, &t276);
                if (gm_unw.kind) {
                    goto gm_ld66_2;
                }
                gm_l41 = t277;
            }
        }
        {
            void * t279 = (void *)((uint8_t *)&F.l32);
            gm_f_deinit_lehld1n(t279);
        }
        {
            void * t281 = (void *)((uint8_t *)&F.l8);
            gm_f_deinit_lehld1n(t281);
        }
        goto gm_ls282;
gm_ld66_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t284 = (void *)((uint8_t *)&F.l32);
            gm_f_deinit_lehld1n(t284);
            gm_unw = gm_saved;
        }
gm_ld66_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t286 = (void *)((uint8_t *)&F.l8);
            gm_f_deinit_lehld1n(t286);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls282:;
gm_lb1:;
    }
    {
        gm_b16_8 t287 = gm_l41;
        gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&t287));
        F.ret = t288;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_unit_text_mmejmp8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_unit_text_mmejmp8 F;
    void * gm_l1; /* by_name */
    gm_b16_8 gm_l2; /* nameless */
    gm_b16_8 gm_l3; /* body */
    gm_b16_8 gm_l4; /* members */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l10; /* w */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l17; /* r */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* k */
    gm_b16_8 gm_l21; /* refs */
    uint8_t gm_l22; /* all */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    gm_b16_8 gm_l25; /* r */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* k */
    uint8_t gm_l30; /* t */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* k */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    gm_b16_8 gm_l40; /* m */
    GM_STACK_CHECK(&F, 2559u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_b16_8 gm_l41;
    gm_th2lqbo77pvsc gm_l42;
    uint8_t gm_l43;
    gm_ttsm01t0d8srg gm_l44;
    gm_tqetrgo0q24b5 gm_l45;
    uint8_t gm_l46;
    gm_ttsm01t0d8srg gm_l47;
    uint8_t gm_l48;
    gm_tqetrgo0q24b5 gm_l49;
    uint8_t gm_l50;
    gm_ttsm01t0d8srg gm_l51;
    gm_tf5srh4mp4b3i gm_l52;
    uint8_t gm_l53;
    gm_ttsm01t0d8srg gm_l54;
    uint8_t gm_l55;
    gm_ttsm01t0d8srg gm_l56;
    {
        {
            {
                gm_trqfvmjtt4sij t67;
                gm_f_list_s83jn2q_sso7d0d((void *)&t67, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t67;
                gm_b16_8 t68 = F.l0;
                gm_l6 = t68;
                gm_l7 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t70 = gm_l7;
                        uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t72 = (t70 < t71);
                        if (!t72) {
                            goto gm_lb2;
                        }
                        {
                            void * t73 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t75 = gm_l7;
                            {
                                {
                                    void * t76 = (void *)((uint8_t *)&F.l5);
                                    gm_b0_1 t77 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t76, ((uint8_t)0));
                                    if (gm_unw.kind) {
                                        goto gm_ll69;
                                    }
                                    goto gm_lb5;
                                }
gm_lb6:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 668, 5);
                            }
gm_lb5:;
                        }
gm_lb4:;
                        uint64_t t78 = gm_l7;
                        uint64_t t79 = (uint64_t)((uint64_t)t78 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t79;
                    }
                }
                goto gm_ls80;
gm_ll69:;
                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb2; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb4; }
                }
                goto gm_lad;
gm_ls80:;
gm_lb2:;
                gm_ti1pf1a08scv7 t81;
                gm_f_hash_map_m04clhi_sso7d0d((void *)&t81, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l8 = t81;
                gm_trqfvmjtt4sij t82;
                gm_f_list_epvducg_sso7d0d((void *)&t82, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                F.l9 = t82;
                void * t83 = (void *)((uint8_t *)&F.l9);
                gm_b16_8 t84 = gm_l3;
                gm_b16_8 t85 = gm_f_gm_names_6ner0lu_sso7d0d((void *)NULL, cx, NULL, t84);
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                gm_b0_1 t86 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t83, t85);
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                {
                    for (;;) {
                        void * t88 = (void *)((uint8_t *)&F.l9);
                        gm_f_pop_vr08sii((void *)&gm_l42, t88);
                        uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l42))[16] != 0);
                        if (!t89) {
                            goto gm_lb7;
                        }
                        gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l42));
                        gm_l10 = t90;
                        {
                            void * t91 = (void *)((uint8_t *)&F.l8);
                            gm_b16_8 t92 = gm_l10;
                            gm_ttsm01t0d8srg t93 = gm_f_get_ece4opn(t91, t92);
                            gm_l44 = t93;
                            {
                                {
                                    uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l44))[0] != 0);
                                    if (t94) {
                                        goto gm_lb11;
                                    }
                                    gm_l43 = ((uint8_t)0);
                                    goto gm_lb10;
                                }
gm_lb11:;
                                {
                                    gm_l43 = ((uint8_t)1);
                                    goto gm_lb10;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 674, 12);
                            }
gm_lb10:;
                            uint8_t t95 = gm_l43;
                            if (t95) {
                                goto gm_lb9;
                            }
                            void * t96 = (void *)((uint8_t *)&F.l8);
                            gm_b16_8 t97 = gm_l10;
                            gm_b0_1 t98 = gm_f_put_drsjd1t_sso7d0d((void *)NULL, cx, NULL, t96, t97, GM_ZERO(gm_b0_1));
                            if (gm_unw.kind) {
                                goto gm_ll87;
                            }
                            void * t99 = gm_l1;
                            gm_b16_8 t100 = gm_l10;
                            gm_f_get_ohh8mo3((void *)&gm_l45, t99, t100);
                            uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l45))[40] != 0);
                            if (t101) {
                                memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l45), 40);
                            } else {
                                goto gm_lb9;
                            }
                            gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                            gm_l12 = t102;
                            gm_l13 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t104 = gm_l13;
                                    uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint8_t t106 = (t104 < t105);
                                    if (!t106) {
                                        goto gm_lb13;
                                    }
                                    {
                                        void * t107 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                        uint64_t t109 = gm_l13;
                                        {
                                            {
                                                uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)t107) + (uintptr_t)t109 * 8));
                                                gm_l14 = t110;
                                                void * t111 = GM_LD(void *, ((uint8_t *)&F.l5));
                                                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                uint64_t t113 = gm_l14;
                                                if ((uintptr_t)t113 >= (uintptr_t)(t112)) gm_trap_index((uintptr_t)t113, t112, gm_srccfhjr4r9mdef, 678, 16);
                                                uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)t111) + (uintptr_t)t113 * 1));
                                                if (t114) {
                                                    goto gm_lb15;
                                                }
                                                void * t115 = GM_LD(void *, ((uint8_t *)&F.l5));
                                                uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                uint64_t t117 = gm_l14;
                                                if ((uintptr_t)t117 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t117, t116, gm_srccfhjr4r9mdef, 679, 13);
                                                GM_ST(uint8_t, (((uint8_t *)t115) + (uintptr_t)t117 * 1), ((uint8_t)1));
                                                void * t118 = GM_LD(void *, ((uint8_t *)&F.l0));
                                                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                                                uint64_t t120 = gm_l14;
                                                if ((uintptr_t)t120 >= (uintptr_t)(t119)) gm_trap_index((uintptr_t)t120, t119, gm_srccfhjr4r9mdef, 680, 22);
                                                gm_b16_8 t121 = GM_LD(gm_b16_8, ((((uint8_t *)t118) + (uintptr_t)t120 * 56) + 32));
                                                gm_l15 = t121;
                                                gm_l16 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t123 = gm_l16;
                                                        uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                        uint8_t t125 = (t123 < t124);
                                                        if (!t125) {
                                                            goto gm_lb18;
                                                        }
                                                        {
                                                            void * t126 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                            uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                            uint64_t t128 = gm_l16;
                                                            {
                                                                {
                                                                    gm_b16_8 t129 = GM_LD(gm_b16_8, (((uint8_t *)t126) + (uintptr_t)t128 * 16));
                                                                    gm_l17 = t129;
                                                                    void * t130 = (void *)((uint8_t *)&F.l8);
                                                                    gm_b16_8 t131 = gm_l17;
                                                                    gm_ttsm01t0d8srg t132 = gm_f_get_ece4opn(t130, t131);
                                                                    gm_l47 = t132;
                                                                    {
                                                                        {
                                                                            uint8_t t133 = (uint8_t)((((uint8_t *)&gm_l47))[0] != 0);
                                                                            if (t133) {
                                                                                goto gm_lb24;
                                                                            }
                                                                            gm_l46 = ((uint8_t)1);
                                                                            goto gm_lb23;
                                                                        }
gm_lb24:;
                                                                        {
                                                                            gm_l46 = ((uint8_t)0);
                                                                            goto gm_lb23;
                                                                        }
gm_lb25:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 680, 41);
                                                                    }
gm_lb23:;
                                                                    uint8_t t134 = gm_l46;
                                                                    if (t134) {
                                                                        void * t135 = (void *)((uint8_t *)&F.l9);
                                                                        gm_b16_8 t136 = gm_l17;
                                                                        gm_b0_1 t137 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t135, t136);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll122;
                                                                        }
                                                                    }
                                                                    goto gm_lb21;
                                                                }
gm_lb22:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 680, 13);
                                                            }
gm_lb21:;
                                                        }
gm_lb20:;
                                                        uint64_t t138 = gm_l16;
                                                        uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l16 = t139;
                                                    }
                                                }
                                                goto gm_ls140;
gm_ll122:;
                                                if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                                if (gm_unw.kind == GM_BREAK) {
                                                gm_unw.kind = GM_NONE; goto gm_lb18; }
                                                if (gm_unw.kind == GM_CONTINUE) {
                                                gm_unw.kind = GM_NONE; goto gm_lb20; }
                                                }
                                                goto gm_ll103;
gm_ls140:;
gm_lb18:;
                                                goto gm_lb16;
                                            }
gm_lb17:;
                                            gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 677, 9);
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    uint64_t t141 = gm_l13;
                                    uint64_t t142 = (uint64_t)((uint64_t)t141 + (uint64_t)((uint64_t)1ULL));
                                    gm_l13 = t142;
                                }
                            }
                            goto gm_ls143;
gm_ll103:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb13; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb15; }
                            }
                            goto gm_ll87;
gm_ls143:;
gm_lb13:;
                        }
gm_lb9:;
                    }
                }
                goto gm_ls144;
gm_ll87:;
                if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb7; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb9; }
                }
                goto gm_ld66_1;
gm_ls144:;
gm_lb7:;
            }
            {
                gm_b16_8 t145 = gm_l2;
                gm_l18 = t145;
                gm_l19 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t147 = gm_l19;
                        uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                        uint8_t t149 = (t147 < t148);
                        if (!t149) {
                            goto gm_lb26;
                        }
                        {
                            void * t150 = GM_LD(void *, ((uint8_t *)&gm_l18));
                            uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                            uint64_t t152 = gm_l19;
                            {
                                {
                                    uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)t150) + (uintptr_t)t152 * 8));
                                    gm_l20 = t153;
                                    void * t154 = GM_LD(void *, ((uint8_t *)&F.l0));
                                    uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                                    uint64_t t156 = gm_l20;
                                    if ((uintptr_t)t156 >= (uintptr_t)(t155)) gm_trap_index((uintptr_t)t156, t155, gm_srccfhjr4r9mdef, 685, 17);
                                    gm_b16_8 t157 = GM_LD(gm_b16_8, ((((uint8_t *)t154) + (uintptr_t)t156 * 56) + 32));
                                    gm_l21 = t157;
                                    uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                    uint8_t t159 = ((t158 == ((uint64_t)0ULL)));
                                    if (t159) {
                                        goto gm_lb28;
                                    }
                                    gm_l22 = ((uint8_t)1);
                                    gm_b16_8 t160 = gm_l21;
                                    gm_l23 = t160;
                                    gm_l24 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t162 = gm_l24;
                                            uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                            uint8_t t164 = (t162 < t163);
                                            if (!t164) {
                                                goto gm_lb31;
                                            }
                                            {
                                                void * t165 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                uint64_t t167 = gm_l24;
                                                {
                                                    {
                                                        gm_b16_8 t168 = GM_LD(gm_b16_8, (((uint8_t *)t165) + (uintptr_t)t167 * 16));
                                                        gm_l25 = t168;
                                                        {
                                                            {
                                                                void * t169 = gm_l1;
                                                                gm_b16_8 t170 = gm_l25;
                                                                gm_f_get_ohh8mo3((void *)&gm_l49, t169, t170);
                                                                {
                                                                    {
                                                                        uint8_t t171 = (uint8_t)((((uint8_t *)&gm_l49))[40] != 0);
                                                                        if (t171) {
                                                                            goto gm_lb39;
                                                                        }
                                                                        gm_l48 = ((uint8_t)0);
                                                                        goto gm_lb38;
                                                                    }
gm_lb39:;
                                                                    {
                                                                        gm_l48 = ((uint8_t)1);
                                                                        goto gm_lb38;
                                                                    }
gm_lb40:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 689, 16);
                                                                }
gm_lb38:;
                                                                uint8_t t172 = gm_l48;
                                                                if (!t172) {
                                                                    goto gm_lb37;
                                                                }
                                                                void * t173 = (void *)((uint8_t *)&F.l8);
                                                                gm_b16_8 t174 = gm_l25;
                                                                gm_ttsm01t0d8srg t175 = gm_f_get_ece4opn(t173, t174);
                                                                gm_l51 = t175;
                                                                {
                                                                    {
                                                                        uint8_t t176 = (uint8_t)((((uint8_t *)&gm_l51))[0] != 0);
                                                                        if (t176) {
                                                                            goto gm_lb42;
                                                                        }
                                                                        gm_l50 = ((uint8_t)1);
                                                                        goto gm_lb41;
                                                                    }
gm_lb42:;
                                                                    {
                                                                        gm_l50 = ((uint8_t)0);
                                                                        goto gm_lb41;
                                                                    }
gm_lb43:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 689, 47);
                                                                }
gm_lb41:;
                                                                uint8_t t177 = gm_l50;
                                                                if (!t177) {
                                                                    goto gm_lb37;
                                                                }
                                                                gm_l22 = ((uint8_t)0);
                                                                goto gm_lb36;
                                                            }
gm_lb37:;
                                                        }
gm_lb36:;
                                                        goto gm_lb34;
                                                    }
gm_lb35:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 688, 9);
                                                }
gm_lb34:;
                                            }
gm_lb33:;
                                            uint64_t t178 = gm_l24;
                                            uint64_t t179 = (uint64_t)((uint64_t)t178 + (uint64_t)((uint64_t)1ULL));
                                            gm_l24 = t179;
                                        }
                                    }
gm_lb31:;
                                    uint8_t t180 = gm_l22;
                                    if (t180) {
                                        void * t181 = GM_LD(void *, ((uint8_t *)&F.l5));
                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                        uint64_t t183 = gm_l20;
                                        if ((uintptr_t)t183 >= (uintptr_t)(t182)) gm_trap_index((uintptr_t)t183, t182, gm_srccfhjr4r9mdef, 691, 18);
                                        GM_ST(uint8_t, (((uint8_t *)t181) + (uintptr_t)t183 * 1), ((uint8_t)1));
                                    }
                                    goto gm_lb29;
                                }
gm_lb30:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 684, 5);
                            }
gm_lb29:;
                        }
gm_lb28:;
                        uint64_t t184 = gm_l19;
                        uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                        gm_l19 = t185;
                    }
                }
gm_lb26:;
            }
            {
                gm_trqfvmjtt4sij t186;
                gm_f_list_5dhgg4i_sso7d0d((void *)&t186, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                F.l26 = t186;
                gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
                gm_l27 = t188;
                gm_l28 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t190 = gm_l28;
                        uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                        uint8_t t192 = (t190 < t191);
                        if (!t192) {
                            goto gm_lb44;
                        }
                        {
                            uint64_t t193 = gm_l28;
                            void * t194 = GM_LD(void *, ((uint8_t *)&gm_l27));
                            uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                            uint64_t t196 = gm_l28;
                            uint8_t t197 = GM_LD(uint8_t, (((uint8_t *)t194) + (uintptr_t)t196 * 1));
                            gm_tf5srh4mp4b3i t198;
                            GM_ST(uint8_t, (uint8_t *)&t198 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t198 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t198 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t198 + 0), t193);
                            GM_ST(uint8_t, ((uint8_t *)&t198 + 8), t197);
                            gm_l52 = t198;
                            {
                                {
                                    uint64_t t199 = GM_LD(uint64_t, ((uint8_t *)&gm_l52));
                                    gm_l29 = t199;
                                    uint8_t t200 = GM_LD(uint8_t, (((uint8_t *)&gm_l52) + 8));
                                    gm_l30 = t200;
                                    uint8_t t201 = gm_l30;
                                    if (t201) {
                                        void * t202 = (void *)((uint8_t *)&F.l26);
                                        uint64_t t203 = gm_l29;
                                        gm_b0_1 t204 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t202, t203);
                                        if (gm_unw.kind) {
                                            goto gm_ll189;
                                        }
                                    }
                                    goto gm_lb47;
                                }
gm_lb48:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 694, 5);
                            }
gm_lb47:;
                        }
gm_lb46:;
                        uint64_t t205 = gm_l28;
                        uint64_t t206 = (uint64_t)((uint64_t)t205 + (uint64_t)((uint64_t)1ULL));
                        gm_l28 = t206;
                    }
                }
                goto gm_ls207;
gm_ll189:;
                if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb44; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb46; }
                }
                goto gm_ld66_1;
gm_ls207:;
gm_lb44:;
                gm_b16_8 t208 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                gm_closure t209 = ((gm_closure){(void *)gm_f_fn_700i3dl, (void *)&F.h, cx});
                gm_f_sort_by_08k4kf2(t208, t209);
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                gm_trqfvmjtt4sij t210;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t210, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                F.l31 = t210;
                gm_ti1pf1a08scv7 t211;
                gm_f_hash_map_m04clhi_sso7d0d((void *)&t211, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_ld66_1;
                }
                F.l32 = t211;
                gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                gm_l33 = t212;
                gm_l34 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t214 = gm_l34;
                        uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint8_t t216 = (t214 < t215);
                        if (!t216) {
                            goto gm_lb49;
                        }
                        {
                            void * t217 = GM_LD(void *, ((uint8_t *)&gm_l33));
                            uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                            uint64_t t219 = gm_l34;
                            {
                                {
                                    uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)t217) + (uintptr_t)t219 * 8));
                                    gm_l35 = t220;
                                    void * t221 = (void *)((uint8_t *)&F.l32);
                                    void * t222 = GM_LD(void *, ((uint8_t *)&F.l0));
                                    uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                                    uint64_t t224 = gm_l35;
                                    if ((uintptr_t)t224 >= (uintptr_t)(t223)) gm_trap_index((uintptr_t)t224, t223, gm_srccfhjr4r9mdef, 701, 21);
                                    gm_b16_8 t225 = GM_LD(gm_b16_8, (((uint8_t *)t222) + (uintptr_t)t224 * 56));
                                    gm_ttsm01t0d8srg t226 = gm_f_get_ece4opn(t221, t225);
                                    gm_l54 = t226;
                                    {
                                        {
                                            uint8_t t227 = (uint8_t)((((uint8_t *)&gm_l54))[0] != 0);
                                            if (t227) {
                                                goto gm_lb55;
                                            }
                                            gm_l53 = ((uint8_t)0);
                                            goto gm_lb54;
                                        }
gm_lb55:;
                                        {
                                            gm_l53 = ((uint8_t)1);
                                            goto gm_lb54;
                                        }
gm_lb56:;
                                        gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 701, 12);
                                    }
gm_lb54:;
                                    uint8_t t228 = gm_l53;
                                    if (t228) {
                                        goto gm_lb51;
                                    }
                                    void * t229 = (void *)((uint8_t *)&F.l32);
                                    void * t230 = GM_LD(void *, ((uint8_t *)&F.l0));
                                    uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                                    uint64_t t232 = gm_l35;
                                    if ((uintptr_t)t232 >= (uintptr_t)(t231)) gm_trap_index((uintptr_t)t232, t231, gm_srccfhjr4r9mdef, 702, 18);
                                    gm_b16_8 t233 = GM_LD(gm_b16_8, (((uint8_t *)t230) + (uintptr_t)t232 * 56));
                                    gm_b0_1 t234 = gm_f_put_drsjd1t_sso7d0d((void *)NULL, cx, NULL, t229, t233, GM_ZERO(gm_b0_1));
                                    if (gm_unw.kind) {
                                        goto gm_ll213;
                                    }
                                    void * t235 = (void *)((uint8_t *)&F.l31);
                                    void * t236 = GM_LD(void *, ((uint8_t *)&F.l0));
                                    uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                                    uint64_t t238 = gm_l35;
                                    if ((uintptr_t)t238 >= (uintptr_t)(t237)) gm_trap_index((uintptr_t)t238, t237, gm_srccfhjr4r9mdef, 703, 21);
                                    gm_b16_8 t239 = GM_LD(gm_b16_8, (((uint8_t *)t236) + (uintptr_t)t238 * 56));
                                    gm_b0_1 t240 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t235, t239);
                                    if (gm_unw.kind) {
                                        goto gm_ll213;
                                    }
                                    goto gm_lb52;
                                }
gm_lb53:;
                                gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 699, 5);
                            }
gm_lb52:;
                        }
gm_lb51:;
                        uint64_t t241 = gm_l34;
                        uint64_t t242 = (uint64_t)((uint64_t)t241 + (uint64_t)((uint64_t)1ULL));
                        gm_l34 = t242;
                    }
                }
                goto gm_ls243;
gm_ll213:;
                if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb49; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb51; }
                }
                goto gm_ld66_2;
gm_ls243:;
gm_lb49:;
            }
            {
                gm_trqfvmjtt4sij t244;
                gm_f_list_epvducg_sso7d0d((void *)&t244, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld66_2;
                }
                F.l36 = t244;
                uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t246 = (t245 > ((uint64_t)0ULL));
                if (t246) {
                    gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                    gm_b16_8 t248 = GM_LD(gm_b16_8, ((uint8_t *)&t247));
                    gm_ti1pf1a08scv7 t249;
                    gm_f_ident_set_9ajalpn_sso7d0d((void *)&t249, (void *)NULL, cx, NULL, t248);
                    if (gm_unw.kind) {
                        goto gm_ld66_2;
                    }
                    F.l37 = t249;
                    gm_b16_8 t250 = gm_l4;
                    gm_l38 = t250;
                    gm_l39 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t252 = gm_l39;
                            uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                            uint8_t t254 = (t252 < t253);
                            if (!t254) {
                                goto gm_lb57;
                            }
                            {
                                void * t255 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                uint64_t t256 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                uint64_t t257 = gm_l39;
                                {
                                    {
                                        gm_b16_8 t258 = GM_LD(gm_b16_8, (((uint8_t *)t255) + (uintptr_t)t257 * 16));
                                        gm_l40 = t258;
                                        void * t259 = (void *)((uint8_t *)&F.l37);
                                        gm_b16_8 t260 = gm_l40;
                                        gm_ttsm01t0d8srg t261 = gm_f_get_ece4opn(t259, t260);
                                        gm_l56 = t261;
                                        {
                                            {
                                                uint8_t t262 = (uint8_t)((((uint8_t *)&gm_l56))[0] != 0);
                                                if (t262) {
                                                    goto gm_lb63;
                                                }
                                                gm_l55 = ((uint8_t)0);
                                                goto gm_lb62;
                                            }
gm_lb63:;
                                            {
                                                gm_l55 = ((uint8_t)1);
                                                goto gm_lb62;
                                            }
gm_lb64:;
                                            gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 708, 31);
                                        }
gm_lb62:;
                                        uint8_t t263 = gm_l55;
                                        if (t263) {
                                            void * t264 = (void *)((uint8_t *)&F.l36);
                                            gm_b16_8 t265 = gm_l40;
                                            gm_b0_1 t266 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t264, t265);
                                            if (gm_unw.kind) {
                                                goto gm_ll251;
                                            }
                                        }
                                        goto gm_lb60;
                                    }
gm_lb61:;
                                    gm_trap("no match arm matched the scrutinee", gm_srccfhjr4r9mdef, 708, 9);
                                }
gm_lb60:;
                            }
gm_lb59:;
                            uint64_t t267 = gm_l39;
                            uint64_t t268 = (uint64_t)((uint64_t)t267 + (uint64_t)((uint64_t)1ULL));
                            gm_l39 = t268;
                        }
                    }
                    goto gm_ls269;
gm_ll251:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb57; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb59; }
                    }
                    goto gm_ld66_2;
gm_ls269:;
gm_lb57:;
                }
                gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                gm_b16_8 t273 = GM_LD(gm_b16_8, ((uint8_t *)&t272));
                gm_b16_8 t274 = gm_f_guard_o7k9a0e_sso7d0d((void *)NULL, cx, NULL, t271, t273);
                if (gm_unw.kind) {
                    goto gm_ld66_2;
                }
                gm_b16_8 t275 = gm_l3;
                gm_t6j6smj7qoctu t276;
                GM_ST(gm_b16_8, ((uint8_t *)&t276 + 0), t274);
                GM_ST(gm_b16_8, ((uint8_t *)&t276 + 16), t275);
                gm_b16_8 t277 = gm_f_format_8n626pi_sso7d0d((void *)NULL, cx, NULL, &t276);
                if (gm_unw.kind) {
                    goto gm_ld66_2;
                }
                gm_l41 = t277;
            }
        }
        {
            void * t279 = (void *)((uint8_t *)&F.l32);
            gm_f_deinit_lehld1n(t279);
        }
        {
            void * t281 = (void *)((uint8_t *)&F.l8);
            gm_f_deinit_lehld1n(t281);
        }
        goto gm_ls282;
gm_ld66_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t284 = (void *)((uint8_t *)&F.l32);
            gm_f_deinit_lehld1n(t284);
            gm_unw = gm_saved;
        }
gm_ld66_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t286 = (void *)((uint8_t *)&F.l8);
            gm_f_deinit_lehld1n(t286);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls282:;
gm_lb1:;
    }
    {
        gm_b16_8 t287 = gm_l41;
        gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&t287));
        F.ret = t288;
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
