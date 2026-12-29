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
typedef struct gm_cs9ufftihtbpo2 { uint32_t f0; uint32_t f1; } gm_cs9ufftihtbpo2;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kckpb326dr0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km7q0ie45th_t;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { double f0; } gm_tidu2er0d7h95;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_cs9ufftihtbpo2) == 8 && _Alignof(gm_cs9ufftihtbpo2) == 4 && offsetof(gm_cs9ufftihtbpo2, f0) == 0 && offsetof(gm_cs9ufftihtbpo2, f1) == 4, "layout of `LineCol`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { uint64_t f0; gm_tcc1rq4n1avb2 f1; } gm_t2aqa0c3djlco;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; } gm_t5hdnnftkup6m;
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; int64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t5j14m8ru132p;
typedef struct { uint64_t f0; gm_t2lqu8jsj511d f1; } gm_t5o7duvovobu1;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_tcc1rq4n1avb2 f0; uint32_t f1; } gm_td2c4hd56n1kt;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_tdgfduqjheqdm;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
_Static_assert(sizeof(gm_tidu2er0d7h95) == 8 && _Alignof(gm_tidu2er0d7h95) == 8 && offsetof(gm_tidu2er0d7h95, f0) == 0, "layout of `(f64,)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t4ce0jd3tdro4 v0; } f1; } gm_ttiiv5vhiuvvr;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t2aqa0c3djlco) == 16 && _Alignof(gm_t2aqa0c3djlco) == 8 && offsetof(gm_t2aqa0c3djlco, f0) == 0 && offsetof(gm_t2aqa0c3djlco, f1) == 8, "layout of `(usize, Jump)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { uint64_t f0; gm_t5hdnnftkup6m f1; } gm_t4c7ikvc472re;
_Static_assert(sizeof(gm_t5hdnnftkup6m) == 24 && _Alignof(gm_t5hdnnftkup6m) == 8 && offsetof(gm_t5hdnnftkup6m, f0) == 0 && offsetof(gm_t5hdnnftkup6m, f1) == 16 && offsetof(gm_t5hdnnftkup6m, f2) == 20, "layout of `(string, u32, u32)`");
_Static_assert(sizeof(gm_t5j14m8ru132p) == 32 && _Alignof(gm_t5j14m8ru132p) == 8 && offsetof(gm_t5j14m8ru132p, f0) == 0 && offsetof(gm_t5j14m8ru132p, f1) == 8 && offsetof(gm_t5j14m8ru132p, f2) == 16 && offsetof(gm_t5j14m8ru132p, f3) == 24, "layout of `FileInfo`");
_Static_assert(sizeof(gm_t5o7duvovobu1) == 24 && _Alignof(gm_t5o7duvovobu1) == 8 && offsetof(gm_t5o7duvovobu1, f0) == 0 && offsetof(gm_t5o7duvovobu1, f1) == 8, "layout of `(usize, (lo: usize, hi: usize))`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_td2c4hd56n1kt) == 12 && _Alignof(gm_td2c4hd56n1kt) == 4 && offsetof(gm_td2c4hd56n1kt, f0) == 0 && offsetof(gm_td2c4hd56n1kt, f1) == 8, "layout of `Slot((u32, u32), u32)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tdgfduqjheqdm) == 64 && _Alignof(gm_tdgfduqjheqdm) == 8 && offsetof(gm_tdgfduqjheqdm, f0) == 0 && offsetof(gm_tdgfduqjheqdm, f1) == 8 && offsetof(gm_tdgfduqjheqdm, f2) == 24 && offsetof(gm_tdgfduqjheqdm, f3) == 40 && offsetof(gm_tdgfduqjheqdm, f4) == 48 && offsetof(gm_tdgfduqjheqdm, f5) == 56, "layout of `FnDef`");
typedef struct { gm_tdgfduqjheqdm f0; uint8_t f1; uint8_t pe[7]; } gm_tdn4erebgflsv;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_t5j14m8ru132p v1; } f1; } gm_tih6h4avv5nrb;
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { gm_trqfvmjtt4sij f0; } gm_tin97tt4ud0s1;
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttiiv5vhiuvvr v0; uint32_t v1; } f1; } gm_tssfa0col9q01;
_Static_assert(sizeof(gm_ttiiv5vhiuvvr) == 16 && _Alignof(gm_ttiiv5vhiuvvr) == 8 && offsetof(gm_ttiiv5vhiuvvr, f0) == 0 && offsetof(gm_ttiiv5vhiuvvr, f1) == 8, "layout of `ParseError`");
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4c7ikvc472re) == 32 && _Alignof(gm_t4c7ikvc472re) == 8 && offsetof(gm_t4c7ikvc472re, f0) == 0 && offsetof(gm_t4c7ikvc472re, f1) == 8, "layout of `(usize, Hit)`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdn4erebgflsv) == 72 && _Alignof(gm_tdn4erebgflsv) == 8 && offsetof(gm_tdn4erebgflsv, f0) == 0 && offsetof(gm_tdn4erebgflsv, f1) == 64, "layout of `?FnDef`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tih6h4avv5nrb) == 40 && _Alignof(gm_tih6h4avv5nrb) == 8 && offsetof(gm_tih6h4avv5nrb, f0) == 0 && offsetof(gm_tih6h4avv5nrb, f1) == 8, "layout of `IoError!FileInfo`");
_Static_assert(sizeof(gm_tin97tt4ud0s1) == 40 && _Alignof(gm_tin97tt4ud0s1) == 8 && offsetof(gm_tin97tt4ud0s1, f0) == 0, "layout of `SourceMap`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tssfa0col9q01) == 24 && _Alignof(gm_tssfa0col9q01) == 8 && offsetof(gm_tssfa0col9q01, f0) == 0 && offsetof(gm_tssfa0col9q01, f1) == 8, "layout of `ParseError!u32`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { void * f0; void * f1; gm_ti1pf1a08scv7 f2; gm_ti1pf1a08scv7 f3; gm_tin97tt4ud0s1 f4; } gm_ttcf5g8dr4l64;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_ttcf5g8dr4l64) == 184 && _Alignof(gm_ttcf5g8dr4l64) == 8 && offsetof(gm_ttcf5g8dr4l64, f0) == 0 && offsetof(gm_ttcf5g8dr4l64, f1) == 8 && offsetof(gm_ttcf5g8dr4l64, f2) == 16 && offsetof(gm_ttcf5g8dr4l64, f3) == 80 && offsetof(gm_ttcf5g8dr4l64, f4) == 144, "layout of `Instrument`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
struct gm_fr_add_counts_hprtdd9 {
    gm_frame h;
    void * l0; /* counts */
    uint64_t l2; /* i */
    gm_b0_1 ret;
    gm_b0_1 w0;
};
struct gm_fr_block_u0oqu8p {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* stmts */
    gm_b0_1 ret;
};
struct gm_fr_chars_232hkk6 {
    gm_frame h;
    uint64_t l1; /* n */
    uint64_t ret;
    gm_b0_1 w0;
};
struct gm_fr_counted_fns_j3p4pgn {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* tests */
    gm_trqfvmjtt4sij l6; /* out */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_cover_stmt_bp29hrl {
    gm_frame h;
    gm_trcmmd12cefb1 ret;
};
struct gm_fr_coverage_report_hrhbf22 {
    gm_frame h;
    gm_ti1pf1a08scv7 l5; /* canon */
    gm_trqfvmjtt4sij l6; /* all */
    gm_trqfvmjtt4sij l14; /* lines */
    gm_trqfvmjtt4sij l19; /* files */
    gm_trqfvmjtt4sij l24; /* names */
    gm_trqfvmjtt4sij l43; /* text */
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_def_of_m512sbu {
    gm_frame h;
    gm_tdgfduqjheqdm l2; /* d */
    gm_tdgfduqjheqdm ret;
};
struct gm_fr_empty_slice_0lkule6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_es387ts {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n0agqu3 {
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
struct gm_fr_empty_slice_r81t436 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_v7c9k0s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_5p81fc1 {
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
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_find_ci1c6mk {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_cbp0cv5 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_q7ujvr3 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_qibm06h {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hb6lt4h {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_a0jiaab {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_b1hf3tu_16 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_30 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_lurspl8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_jla4pqb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_vnrhqrs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_01jvudh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_78dnvqp {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_get_dk5gh28 {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_6cul2eh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_gsr5sn1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_ho247d9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_map_70470jk {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_tl7apid {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_hash_map_vqsve4u {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_instrument_mk8clvl {
    gm_frame h;
    gm_ttcf5g8dr4l64 l2; /* cx */
    gm_trqfvmjtt4sij l3; /* counted */
    gm_trqfvmjtt4sij l11; /* stmts */
    gm_tin97tt4ud0s1 ret;
};
struct gm_fr_is_dir_6sd3mnh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_test_208r6bt {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_qasrbu4 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_td9pjmr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_a8a5e8m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_nkn0rq8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_list_14sicke {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_1qnmubu {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7s4om10 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ir0h3tc_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_rdfjble {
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
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_pad_o3a3nuu {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_percent_ie1duk3 {
    gm_frame h;
    double ret;
};
struct gm_fr_point_8frh2ab {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_push_0mk7udh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_8cklqk5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_lstf2b8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vd1290p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vgae2dr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_a7l7vun {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_po09vud {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_v6g5pup {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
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
struct gm_fr_regrow_cn0f3rg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_gpvm1qb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_t78qm6v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_v0p8ic9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_scope_4n0q0tq {
    gm_frame h;
    gm_t6j6smj7qoctu ret;
};
struct gm_fr_sort_by_lh24ei9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_starts_with_ahdikpt {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_stmt_span_slh12dn {
    gm_frame h;
    gm_toceffb697p0u ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_trim_fdrfe6i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_under_rb6c23o {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_visit_mnqi05r {
    gm_frame h;
    void * l0; /* cx */
    gm_t710lsrq1m8gk l3; /* l */
    gm_b0_1 ret;
};
struct gm_fr_write_erog63d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_l7mh821 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_lmets0c {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq8l669blqfv(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_counts_hprtdd9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_counts_hprtdd9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_u0oqu8p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_u0oqu8p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_canonical_path_q6lq4b6(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_canonical_path_q6lq4b6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint64_t gm_f_chars_232hkk6(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_counted_fns_j3p4pgn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_counted_fns_j3p4pgn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_cover_stmt_bp29hrl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void gm_f_cover_stmt_bp29hrl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint8_t gm_f_coverage_report_hrhbf22(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, const void * a4);
__attribute__((aligned(4))) uint8_t gm_f_coverage_report_hrhbf22_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, const void * a4);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_50denkn(gm_toe5fmr3vvf4d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_0lkule6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_es387ts(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n0agqu3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n44tb4r(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qsq36pn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_v7c9k0s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_5p81fc1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_5p81fc1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_6fpg3f1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_6fpg3f1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9n9d55l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9n9d55l_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ci1c6mk(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_cbp0cv5(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_q7ujvr3(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_qibm06h(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_hb6lt4h(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_find_package_root_fs4fuqj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_find_package_root_fs4fuqj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_a0jiaab(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_16(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_30(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_5(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_lurspl8(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jla4pqb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jla4pqb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vnrhqrs(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_01jvudh(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_01jvudh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6dvr333(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6dvr333_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_78dnvqp(void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_dk5gh28(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_get_gnmase9(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_get_mk00hfd(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_6cul2eh(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_6cul2eh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_gsr5sn1(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_gsr5sn1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ho247d9(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ho247d9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) void gm_f_hash_map_70470jk(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_70470jk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_tl7apid(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_tl7apid_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_map_vqsve4u(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_vqsve4u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_instrument_mk8clvl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_instrument_mk8clvl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_introsort_se56bco(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_6sd3mnh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_test_208r6bt(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_qasrbu4(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_a8a5e8m(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_cs9ufftihtbpo2 gm_f_line_col_9vn24mu(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s0mjh2k(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sp8l9ko(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_list_14sicke(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_14sicke_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_1qnmubu(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_1qnmubu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rdfjble(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rdfjble_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_dsbahke_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_pad_o3a3nuu(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_pad_o3a3nuu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_parent_lk0iero(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parent_lk0iero_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_int_i2lnj6n(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_path_less_ufjsogb(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) double gm_f_percent_ie1duk3(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_point_8frh2ab(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_point_8frh2ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8cklqk5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8cklqk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lstf2b8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lstf2b8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgae2dr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgae2dr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_a7l7vun(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_a7l7vun_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_po09vud(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_po09vud_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_v6g5pup(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_v6g5pup_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cn0f3rg(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cn0f3rg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gpvm1qb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gpvm1qb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t78qm6v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t78qm6v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_runes_5kk1v3e_s5d70om(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_scope_4n0q0tq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_scope_4n0q0tq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_sort_by_lh24ei9(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_ahdikpt(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_ahdikpt_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_std_root_rbsgjs4(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_std_root_rbsgjs4_sso7d0d(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_toceffb697p0u gm_f_stmt_span_slh12dn(const void * a0);
__attribute__((aligned(4))) gm_toceffb697p0u gm_f_stmt_span_slh12dn_c(gm_trcmmd12cefb1 a0);
__attribute__((aligned(4))) void gm_f_strip_prefix_vl3t0h4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_strip_prefix_vl3t0h4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_under_rb6c23o(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_under_rb6c23o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_mnqi05r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_mnqi05r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_write_all_o8ucaji(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_buk3227(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_buk3227_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_erog63d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_erog63d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_l7mh821(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_l7mh821_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_lldn1qi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_lldn1qi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_lmets0c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_lmets0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash8l669blqfv(const uint8_t *v, uint64_t h);
GM_NOINLINE bool gm_pf1m4b8q4e78(gm_node *cx, const void *d, uintptr_t n, const char *file, uint32_t line, uint32_t col);
GM_NOINLINE bool gm_pf454qfrpt6r(gm_node *cx, const void *d, uintptr_t n, const char *file, uint32_t line, uint32_t col);
GM_NOINLINE void gm_pfmaojsuds6a(gm_node *cx, gm_b16_8 a, const char *file, uint32_t line, uint32_t col);
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern void *const gm_hlfqmdb8o0vf[];
extern void *const gm_hlqm5bbp9520[];
extern void *const gm_hlqm5bbp9520_sso7d0d[];
extern const gm_kckpb326dr0_t gm_kckpb326dr0[1] __attribute__((aligned(8)));
extern const gm_km7q0ie45th_t gm_km7q0ie45th[1] __attribute__((aligned(8)));
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s4h0qjq5qavbn[10];
extern const uint8_t gm_s7r1917rmmif7[21];
extern const uint8_t gm_s93p2i934ld6p[5];
extern const uint8_t gm_sgankvlme129s[3];
extern const uint8_t gm_sh90fjlgqrlfc[7];
extern const uint8_t gm_skrht660q9e9a[6];
extern const uint8_t gm_sl1f0va0l61bh[23];
extern const uint8_t gm_sl6eotv49v54f[38];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_snge4b9tsq8qc[8];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_sofs2uc27fjvk[3];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcgr7vbgb5cqmg[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srcne58m9cqp42d[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_ss7qhfi2s00na[11];
extern const uint8_t gm_ssipp3o8q1jun[11];
extern const uint8_t gm_ssop3uk516o5c[27];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_suc2pvoh9ktdi[6];
extern const gm_tmpl gm_tpl1oodsdaf08oj;
extern const gm_tmpl gm_tplidl0tsmrpak6;
extern const gm_tmpl gm_tplpqtqehhhq7oj;
extern const gm_tmpl gm_tplt392n8hqfhn9;
extern const gm_type gm_ty6groq37ram;
extern const gm_type gm_tybihgc69jv3;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq8l669blqfv(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    return true;
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_counts_hprtdd9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_counts_hprtdd9 F;
    gm_b16_8 gm_l1; /* text */
    gm_b16_8 gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = ((uint64_t)0ULL);
    gm_b16_8 t3 = gm_l1;
    gm_l3 = t3;
    {
        gm_node wn4 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlqm5bbp9520, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t7 = gm_l3;
        gm_b0_1 t8 = gm_f_lines_9uns0k2_s0mjh2k((void *)NULL, (&wn4), NULL, t7);
        if (gm_unw.kind) {
            goto gm_ll6;
        }
    }
    goto gm_ls9;
gm_ll6:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we5; }
    goto gm_lad;
gm_ls9:;
gm_lb1:;
we5:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_counts_hprtdd9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_counts_hprtdd9 F;
    gm_b16_8 gm_l1; /* text */
    gm_b16_8 gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = ((uint64_t)0ULL);
    gm_b16_8 t3 = gm_l1;
    gm_l3 = t3;
    {
        gm_node wn4 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlqm5bbp9520_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t7 = gm_l3;
        gm_b0_1 t8 = gm_f_lines_9uns0k2_sp8l9ko((void *)NULL, (&wn4), NULL, t7);
        if (gm_unw.kind) {
            goto gm_ll6;
        }
    }
    goto gm_ls9;
gm_ll6:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we5; }
    goto gm_lad;
gm_ls9:;
gm_lb1:;
we5:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_chars_232hkk6(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_chars_232hkk6 F;
    gm_b16_8 gm_l0; /* s */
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
        gm_node wn4 = {.eff = 78927826, .kind = GM_LIT, .clauses = gm_hlfqmdb8o0vf, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t7 = gm_l2;
        gm_b0_1 t8 = gm_f_runes_5kk1v3e_s5d70om((void *)NULL, (&wn4), NULL, t7);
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
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_def_of_m512sbu F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdn4erebgflsv gm_l3;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = (void *)(((uint8_t *)t4) + 2448);
                uint32_t t6 = gm_l1;
                gm_f_get_mk00hfd((void *)&gm_l3, t5, t6);
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[64] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 64);
            }
            {
                memmove(gm_out, ((uint8_t *)&F.l2), 64);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 496));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 496) + 8));
    uint32_t t11 = gm_l1;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srclv0dcbbfhves, 687, 5);
    memmove(gm_out, (((uint8_t *)t9) + (uintptr_t)t11 * 64), 64);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_0lkule6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_0lkule6 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_es387ts(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_es387ts F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n0agqu3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_n0agqu3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r81t436 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_v7c9k0s(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_v7c9k0s F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vj3ckdj_2 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_5p81fc1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint32_t a2) {
    struct gm_fr_entry_5p81fc1 F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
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
    uint64_t t7 = gm_f_key_hash_a8a5e8m(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_qibm06h(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_6cul2eh((void *)NULL, cx, NULL, t28);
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
    gm_tcc1rq4n1avb2 t63 = gm_l1;
    uint32_t t64 = gm_l2;
    gm_td2c4hd56n1kt t65;
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_td2c4hd56n1kt, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_5p81fc1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint32_t a2) {
    struct gm_fr_entry_5p81fc1 F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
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
    uint64_t t7 = gm_f_key_hash_a8a5e8m(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_qibm06h(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_6cul2eh_sso7d0d((void *)NULL, cx, NULL, t28);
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
    gm_tcc1rq4n1avb2 t63 = gm_l1;
    uint32_t t64 = gm_l2;
    gm_td2c4hd56n1kt t65;
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_td2c4hd56n1kt, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_9n9d55l_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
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
        gm_b0_1 t29 = gm_f_grow_gsr5sn1_sso7d0d((void *)NULL, cx, NULL, t28);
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
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_file_o15fqku F;
    void * gm_l0; /* sm */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcv1nri2247d2r, 115, 75);
    void * t6 = (void *)(((uint8_t *)t3) + (uintptr_t)t5 * 80);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ci1c6mk(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_ci1c6mk F;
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
    uint64_t t11 = gm_f_key_hash_a8a5e8m(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_qibm06h(t6, t7, t11);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_qibm06h(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_qibm06h F;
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
                            uint8_t t62 = gm_f_key_eq_qasrbu4(t60, t61);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_hb6lt4h(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hb6lt4h F;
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
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_cbp0cv5(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_a0jiaab(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_a0jiaab F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 141u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    void * t4 = gm_l1;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)t4));
    uint8_t t6 = (!gm_eq0iqiubfm7e(((uint8_t *)&t3), ((uint8_t *)&t5)));
    if (t6) {
        void * t7 = gm_l0;
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
        void * t9 = gm_l1;
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)t9));
        uint8_t t11 = gm_f_path_less_ufjsogb(t8, t10);
        F.ret = t11;
        goto gm_fret;
    }
    void * t12 = gm_l0;
    uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)t12) + 16));
    void * t14 = gm_l1;
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t14) + 16));
    uint8_t t16 = (t13 < t15);
    F.ret = t16;
    goto gm_fret;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_30(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_30 F;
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
    uint64_t t6 = gm_f_key_hash_a8a5e8m(t4, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_lurspl8(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_lurspl8 F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_visit_mnqi05r *)((&F.h)->up))->l0));
    void * t3 = gm_l0;
    gm_b0_1 t4 = gm_f_visit_mnqi05r((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vnrhqrs(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_for_body_vnrhqrs F;
    uint32_t gm_l0; /* <item> */
    GM_STACK_CHECK_SHALLOW(&F, 20u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_chars_232hkk6 *)((&F.h)->up))->l1));
            uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
            if (o6) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 179, 25);
            uint64_t t7 = r5;
            GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_chars_232hkk6 *)((&F.h)->up))->l1), t7);
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 179, 5);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_01jvudh(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0) {
    struct gm_fr_format_01jvudh F;
    gm_tidu2er0d7h95 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tidu2er0d7h95 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skrht660q9e9a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_6dvr333((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt392n8hqfhn9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_01jvudh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0) {
    struct gm_fr_format_01jvudh F;
    gm_tidu2er0d7h95 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tidu2er0d7h95 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skrht660q9e9a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_6dvr333_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt392n8hqfhn9), t3);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_78dnvqp(void * a0, gm_tcc1rq4n1avb2 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_78dnvqp F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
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
    gm_tf5srh4mp4b3i t4 = gm_f_find_ci1c6mk(t2, t3);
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
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_dk5gh28(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_dk5gh28 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 118u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_hb6lt4h(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tqs5p4n2tq19v t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 8) + 4));
    gm_tqs5p4n2tq19v t13;
    GM_ST(uint8_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[1] = 1;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_6cul2eh(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_6cul2eh F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)12ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_30));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_6cul2eh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_6cul2eh F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)12ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_30));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_gsr5sn1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_gsr5sn1 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_16));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_vqsve4u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_vqsve4u F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_es387ts();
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_test_208r6bt(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_test_208r6bt F;
    gm_b16_8 gm_l0; /* name */
    GM_STACK_CHECK_SHALLOW(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sh90fjlgqrlfc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    uint8_t t4 = gm_f_starts_with_6vvt01e(t2, t3);
    if (t4) {
        gm_l1 = ((uint8_t)1);
    } else {
        gm_b16_8 t5 = gm_l0;
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_snge4b9tsq8qc));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(7));
        uint8_t t7 = gm_f_starts_with_6vvt01e(t5, t6);
        gm_l1 = t7;
    }
    uint8_t t8 = gm_l1;
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_qasrbu4(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_qasrbu4 F;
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
    gm_tcc1rq4n1avb2 t12 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_tcc1rq4n1avb2 t14 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)t13));
    uint8_t t15 = (gm_eq8l669blqfv(((uint8_t *)&t12), ((uint8_t *)&t14)));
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
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_a8a5e8m(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_a8a5e8m F;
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
    gm_tcc1rq4n1avb2 t12 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash8l669blqfv(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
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
inline __attribute__((aligned(4))) void gm_f_list_14sicke(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_14sicke F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_0lkule6();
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
inline __attribute__((aligned(4))) void gm_f_list_14sicke_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_14sicke F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_0lkule6();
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
inline __attribute__((aligned(4))) void gm_f_list_1qnmubu(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1qnmubu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n0agqu3();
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
inline __attribute__((aligned(4))) void gm_f_list_1qnmubu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1qnmubu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n0agqu3();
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
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7s4om10 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r81t436();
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
inline __attribute__((aligned(4))) void gm_f_list_7s4om10_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7s4om10 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r81t436();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj_2();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj_2();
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
inline __attribute__((aligned(4))) void gm_f_list_rdfjble(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rdfjble F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_v7c9k0s();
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
inline __attribute__((aligned(4))) void gm_f_list_rdfjble_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rdfjble F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_v7c9k0s();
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
inline __attribute__((aligned(4))) double gm_f_percent_ie1duk3(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_percent_ie1duk3 F;
    uint64_t gm_l0; /* hit */
    uint64_t gm_l1; /* all */
    GM_STACK_CHECK_SHALLOW(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    double gm_l2;
    uint64_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        gm_l2 = ((double)1e2);
    } else {
        uint64_t t4 = gm_l0;
        double t5 = (double)(t4);
        double t6 = (t5 * ((double)1e2));
        uint64_t t7 = gm_l1;
        double t8 = (double)(t7);
        double t9 = (t6 / t8);
        gm_l2 = t9;
    }
    double t10 = gm_l2;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8cklqk5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_8cklqk5 F;
    void * gm_l0; /* l */
    gm_t5hdnnftkup6m gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_0lkule6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_gpvm1qb((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8cklqk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_8cklqk5 F;
    void * gm_l0; /* l */
    gm_t5hdnnftkup6m gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_0lkule6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_gpvm1qb_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)&gm_l1), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)&gm_l1), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lstf2b8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_push_lstf2b8 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_n0agqu3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_t78qm6v((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lstf2b8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_push_lstf2b8 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_n0agqu3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_t78qm6v_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgae2dr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_push_vgae2dr F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_v7c9k0s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_cn0f3rg((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t2lqu8jsj511d t15 = gm_l1;
    GM_ST(gm_t2lqu8jsj511d, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgae2dr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_push_vgae2dr F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_v7c9k0s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_cn0f3rg_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t2lqu8jsj511d t15 = gm_l1;
    GM_ST(gm_t2lqu8jsj511d, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_a7l7vun(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint32_t a2) {
    struct gm_fr_put_a7l7vun F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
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
    gm_tcc1rq4n1avb2 t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_5p81fc1((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_a7l7vun_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint32_t a2) {
    struct gm_fr_put_a7l7vun F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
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
    gm_tcc1rq4n1avb2 t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_5p81fc1_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_v6g5pup_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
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
    gm_f_entry_9n9d55l_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cn0f3rg(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_cn0f3rg F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cn0f3rg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_cn0f3rg F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gpvm1qb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_gpvm1qb F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gpvm1qb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_gpvm1qb F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t78qm6v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_t78qm6v F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t78qm6v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_t78qm6v F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) void gm_f_sort_by_lh24ei9(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_lh24ei9 F;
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
    gm_f_introsort_se56bco(t2, t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_ahdikpt(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_starts_with_ahdikpt F;
    gm_b16_8 gm_l0; /* p */
    gm_b16_8 gm_l1; /* base */
    GM_STACK_CHECK(&F, 93u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_th2lqbo77pvsc gm_l3;
    gm_b16_8 t5 = gm_l0;
    gm_b16_8 t6 = gm_l1;
    gm_f_strip_prefix_vl3t0h4((void *)&gm_l3, (void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (t7) {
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
        gm_trap("no match arm matched the scrutinee", gm_srcne58m9cqp42d, 125, 72);
    }
gm_lb1:;
    uint8_t t8 = gm_l2;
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_ahdikpt_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_starts_with_ahdikpt F;
    gm_b16_8 gm_l0; /* p */
    gm_b16_8 gm_l1; /* base */
    GM_STACK_CHECK(&F, 93u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_th2lqbo77pvsc gm_l3;
    gm_b16_8 t5 = gm_l0;
    gm_b16_8 t6 = gm_l1;
    gm_f_strip_prefix_vl3t0h4_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (t7) {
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
        gm_trap("no match arm matched the scrutinee", gm_srcne58m9cqp42d, 125, 72);
    }
gm_lb1:;
    uint8_t t8 = gm_l2;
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
inline __attribute__((aligned(4))) uint8_t gm_f_under_rb6c23o(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_under_rb6c23o F;
    gm_b16_8 gm_l0; /* p */
    gm_b16_8 gm_l1; /* dir */
    GM_STACK_CHECK(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint8_t t4 = gm_f_starts_with_ahdikpt((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_under_rb6c23o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_under_rb6c23o F;
    gm_b16_8 gm_l0; /* p */
    gm_b16_8 gm_l1; /* dir */
    GM_STACK_CHECK(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint8_t t4 = gm_f_starts_with_ahdikpt_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_erog63d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_write_erog63d F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tcc1rq4n1avb2 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s4h0qjq5qavbn));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b0_1 t5 = gm_f_write_lldn1qi((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl1oodsdaf08oj), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_erog63d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_write_erog63d F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tcc1rq4n1avb2 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s4h0qjq5qavbn));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b0_1 t5 = gm_f_write_lldn1qi_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl1oodsdaf08oj), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_l7mh821(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_l7mh821 F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssop3uk516o5c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(26));
    gm_b0_1 t5 = gm_f_write_buk3227((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplpqtqehhhq7oj), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_l7mh821_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_l7mh821 F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssop3uk516o5c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(26));
    gm_b0_1 t5 = gm_f_write_buk3227_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplpqtqehhhq7oj), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_lmets0c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_lmets0c F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssipp3o8q1jun));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplidl0tsmrpak6), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_lmets0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_lmets0c F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssipp3o8q1jun));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplidl0tsmrpak6), t4);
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
inline uint64_t gm_hash8l669blqfv(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    return h;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_counts_hprtdd9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_counts_hprtdd9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_block_u0oqu8p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_block_u0oqu8p F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_trcmmd12cefb1 gm_l5; /* st */
    gm_tl874t2atnlh3 gm_l6; /* span */
    uint32_t gm_l7; /* id */
    void * gm_l8; /* t */
    uint32_t gm_l9; /* id */
    GM_STACK_CHECK(&F, 557u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_toceffb697p0u gm_l10;
    gm_t9805qtonbsag gm_l11;
    gm_t9805qtonbsag gm_l12;
    gm_trqfvmjtt4sij t15;
    gm_f_list_ir0h3tc_2((void *)&t15, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t15;
    void * t16 = gm_l1;
    gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)t16));
    gm_l3 = t17;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l4;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t23 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l5), (((uint8_t *)t21) + (uintptr_t)t23 * 32), 32);
                        }
                        {
                            {
                                gm_toceffb697p0u t24 = gm_f_stmt_span_slh12dn(&(*(gm_trcmmd12cefb1 *)((uint8_t *)&gm_l5)));
                                gm_l10 = t24;
                                uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l10))[12] != 0);
                                if (!t25) {
                                    goto gm_lb7;
                                }
                                gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l10));
                                gm_l6 = t26;
                                {
                                    {
                                        void * t27 = gm_l0;
                                        gm_tl874t2atnlh3 t28 = gm_l6;
                                        gm_t9805qtonbsag t29 = gm_f_point_8frh2ab((void *)NULL, cx, NULL, t27, t28);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l11 = t29;
                                        uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l11))[4] != 0);
                                        if (!t30) {
                                            goto gm_lb9;
                                        }
                                        uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&gm_l11));
                                        gm_l7 = t31;
                                        void * t32 = (void *)((uint8_t *)&F.l2);
                                        void * t33 = gm_l0;
                                        void * t34 = GM_LD(void *, ((uint8_t *)t33));
                                        uint32_t t35 = gm_l7;
                                        gm_tl874t2atnlh3 t36 = gm_l6;
                                        gm_trcmmd12cefb1 t37;
                                        gm_f_cover_stmt_bp29hrl((void *)&t37, (void *)NULL, cx, NULL, t34, t35, t36);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t38 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t32, &t37);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        {
                            void * t39 = (void *)((uint8_t *)&F.l2);
                            gm_b0_1 t40 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t39, &(*(gm_trcmmd12cefb1 *)((uint8_t *)&gm_l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 132, 5);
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
    {
        {
            void * t43 = gm_l1;
            uint8_t t44 = (uint8_t)(GM_LD(void *, (((uint8_t *)t43) + 16)) != 0);
            if (!t44) {
                goto gm_lb11;
            }
            void * t45 = GM_LD(void *, (((uint8_t *)t43) + 16));
            gm_l8 = t45;
            {
                {
                    void * t46 = gm_l0;
                    void * t47 = gm_l8;
                    gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t47) + 72));
                    gm_t9805qtonbsag t49 = gm_f_point_8frh2ab((void *)NULL, cx, NULL, t46, t48);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l12 = t49;
                    uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                    if (!t50) {
                        goto gm_lb13;
                    }
                    uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                    gm_l9 = t51;
                    void * t52 = (void *)((uint8_t *)&F.l2);
                    void * t53 = gm_l0;
                    void * t54 = GM_LD(void *, ((uint8_t *)t53));
                    uint32_t t55 = gm_l9;
                    void * t56 = gm_l8;
                    gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 72));
                    gm_trcmmd12cefb1 t58;
                    gm_f_cover_stmt_bp29hrl((void *)&t58, (void *)NULL, cx, NULL, t54, t55, t57);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t59 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t52, &t58);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb12;
                }
gm_lb13:;
            }
gm_lb12:;
            goto gm_lb10;
        }
gm_lb11:;
    }
gm_lb10:;
    void * t60 = gm_l1;
    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    GM_ST(gm_b16_8, ((uint8_t *)t60), t61);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_block_u0oqu8p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_block_u0oqu8p F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_trcmmd12cefb1 gm_l5; /* st */
    gm_tl874t2atnlh3 gm_l6; /* span */
    uint32_t gm_l7; /* id */
    void * gm_l8; /* t */
    uint32_t gm_l9; /* id */
    GM_STACK_CHECK(&F, 557u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_toceffb697p0u gm_l10;
    gm_t9805qtonbsag gm_l11;
    gm_t9805qtonbsag gm_l12;
    gm_trqfvmjtt4sij t15;
    gm_f_list_ir0h3tc_2_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t15;
    void * t16 = gm_l1;
    gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)t16));
    gm_l3 = t17;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l4;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t23 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l5), (((uint8_t *)t21) + (uintptr_t)t23 * 32), 32);
                        }
                        {
                            {
                                gm_toceffb697p0u t24 = gm_f_stmt_span_slh12dn(&(*(gm_trcmmd12cefb1 *)((uint8_t *)&gm_l5)));
                                gm_l10 = t24;
                                uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l10))[12] != 0);
                                if (!t25) {
                                    goto gm_lb7;
                                }
                                gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l10));
                                gm_l6 = t26;
                                {
                                    {
                                        void * t27 = gm_l0;
                                        gm_tl874t2atnlh3 t28 = gm_l6;
                                        gm_t9805qtonbsag t29 = gm_f_point_8frh2ab_sso7d0d((void *)NULL, cx, NULL, t27, t28);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l11 = t29;
                                        uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l11))[4] != 0);
                                        if (!t30) {
                                            goto gm_lb9;
                                        }
                                        uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&gm_l11));
                                        gm_l7 = t31;
                                        void * t32 = (void *)((uint8_t *)&F.l2);
                                        void * t33 = gm_l0;
                                        void * t34 = GM_LD(void *, ((uint8_t *)t33));
                                        uint32_t t35 = gm_l7;
                                        gm_tl874t2atnlh3 t36 = gm_l6;
                                        gm_trcmmd12cefb1 t37;
                                        gm_f_cover_stmt_bp29hrl_sso7d0d((void *)&t37, (void *)NULL, cx, NULL, t34, t35, t36);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t38 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t32, &t37);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        {
                            void * t39 = (void *)((uint8_t *)&F.l2);
                            gm_b0_1 t40 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t39, &(*(gm_trcmmd12cefb1 *)((uint8_t *)&gm_l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 132, 5);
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
    {
        {
            void * t43 = gm_l1;
            uint8_t t44 = (uint8_t)(GM_LD(void *, (((uint8_t *)t43) + 16)) != 0);
            if (!t44) {
                goto gm_lb11;
            }
            void * t45 = GM_LD(void *, (((uint8_t *)t43) + 16));
            gm_l8 = t45;
            {
                {
                    void * t46 = gm_l0;
                    void * t47 = gm_l8;
                    gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t47) + 72));
                    gm_t9805qtonbsag t49 = gm_f_point_8frh2ab_sso7d0d((void *)NULL, cx, NULL, t46, t48);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l12 = t49;
                    uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                    if (!t50) {
                        goto gm_lb13;
                    }
                    uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                    gm_l9 = t51;
                    void * t52 = (void *)((uint8_t *)&F.l2);
                    void * t53 = gm_l0;
                    void * t54 = GM_LD(void *, ((uint8_t *)t53));
                    uint32_t t55 = gm_l9;
                    void * t56 = gm_l8;
                    gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 72));
                    gm_trcmmd12cefb1 t58;
                    gm_f_cover_stmt_bp29hrl_sso7d0d((void *)&t58, (void *)NULL, cx, NULL, t54, t55, t57);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t59 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t52, &t58);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb12;
                }
gm_lb13:;
            }
gm_lb12:;
            goto gm_lb10;
        }
gm_lb11:;
    }
gm_lb10:;
    void * t60 = gm_l1;
    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    GM_ST(gm_b16_8, ((uint8_t *)t60), t61);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_chars_232hkk6(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_counted_fns_j3p4pgn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_counted_fns_j3p4pgn F;
    void * gm_l0; /* s */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    void * gm_l5; /* b */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    void * gm_l10; /* sig */
    gm_b16_8 gm_l11; /* name */
    uint8_t gm_l12; /* generated */
    uint8_t gm_l13; /* in_test */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_tl874t2atnlh3 gm_l16; /* t */
    uint8_t gm_l17; /* has_body */
    GM_STACK_CHECK(&F, 949u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdgfduqjheqdm gm_l18;
    void * gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    gm_tdgfduqjheqdm gm_l22;
    void * gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    {
        gm_trqfvmjtt4sij t22;
        gm_f_list_7s4om10((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t22;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t23 = gm_l0;
    uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t23) + 456) + 8));
    gm_l2 = t24;
    {
        for (;;) {
            uint64_t t25 = gm_l3;
            uint64_t t26 = gm_l2;
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t28 = gm_l3;
                        gm_l4 = t28;
                        void * t29 = gm_l0;
                        void * t30 = GM_LD(void *, (((uint8_t *)t29) + 456));
                        uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t29) + 456) + 8));
                        uint64_t t32 = gm_l4;
                        if ((uintptr_t)t32 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t32, t31, gm_srcgr7vbgb5cqmg, 81, 24);
                        gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t30) + (uintptr_t)t32 * 200));
                        uint8_t t34 = gm_f_is_test_208r6bt(t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t35 = (uint8_t)!t34;
                        if (t35) {
                            goto gm_lb3;
                        }
                        void * t36 = gm_l0;
                        uint64_t t37 = gm_l4;
                        if (!((uint64_t)(t37) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr7vbgb5cqmg, 82, 23);
                        uint32_t t38 = (uint32_t)t37;
                        gm_f_def_of_m512sbu((void *)&gm_l18, t36, t38);
                        void * t39 = GM_LD(void *, (((uint8_t *)&gm_l18) + 40));
                        gm_l19 = t39;
                        uint8_t t40 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l19)) != 0);
                        if (t40) {
                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l19));
                            gm_l5 = t41;
                        } else {
                            goto gm_lb3;
                        }
                        void * t42 = (void *)((uint8_t *)&F.l1);
                        void * t43 = gm_l5;
                        gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 72));
                        gm_b0_1 t45 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t42, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 80, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l3;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t47;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t48;
        gm_f_list_s83jn2q((void *)&t48, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t48;
    }
    gm_l8 = ((uint64_t)0ULL);
    void * t49 = gm_l0;
    uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)t49) + 456) + 8));
    gm_l7 = t50;
    {
        for (;;) {
            uint64_t t51 = gm_l8;
            uint64_t t52 = gm_l7;
            uint8_t t53 = (t51 < t52);
            if (!t53) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t54 = gm_l8;
                        gm_l9 = t54;
                        void * t55 = gm_l0;
                        void * t56 = GM_LD(void *, (((uint8_t *)t55) + 456));
                        uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t55) + 456) + 8));
                        uint64_t t58 = gm_l9;
                        if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcgr7vbgb5cqmg, 87, 17);
                        void * t59 = (void *)(((uint8_t *)t56) + (uintptr_t)t58 * 200);
                        gm_l10 = t59;
                        void * t60 = gm_l10;
                        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)t60));
                        gm_l11 = t61;
                        gm_b16_8 t62 = gm_l11;
                        gm_b16_8 t63;
                        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_s1f440st4mnkp));
                        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(1));
                        uint8_t t64 = gm_f_starts_with_6vvt01e(t62, t63);
                        if (t64) {
                            gm_b16_8 t65 = gm_l11;
                            gm_b16_8 t66;
                            GM_ST(void *, (uint8_t *)&t66, (void *)(gm_s93p2i934ld6p));
                            GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(4));
                            uint8_t t67 = (!gm_eq0iqiubfm7e(((uint8_t *)&t65), ((uint8_t *)&t66)));
                            gm_l21 = t67;
                        } else {
                            gm_l21 = ((uint8_t)0);
                        }
                        uint8_t t68 = gm_l21;
                        if (t68) {
                            gm_b16_8 t69 = gm_l11;
                            gm_b16_8 t70;
                            GM_ST(void *, (uint8_t *)&t70, (void *)(gm_ss7qhfi2s00na));
                            GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(10));
                            uint8_t t71 = (!gm_eq0iqiubfm7e(((uint8_t *)&t69), ((uint8_t *)&t70)));
                            gm_l20 = t71;
                        } else {
                            gm_l20 = ((uint8_t)0);
                        }
                        uint8_t t72 = gm_l20;
                        gm_l12 = t72;
                        gm_l13 = ((uint8_t)0);
                        gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                        gm_l14 = t73;
                        gm_l15 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t74 = gm_l15;
                                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                uint8_t t76 = (t74 < t75);
                                if (!t76) {
                                    goto gm_lb11;
                                }
                                {
                                    void * t77 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                    uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint64_t t79 = gm_l15;
                                    {
                                        {
                                            gm_tl874t2atnlh3 t80 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t77) + (uintptr_t)t79 * 12));
                                            gm_l16 = t80;
                                            {
                                                {
                                                    uint32_t t81 = GM_LD(uint32_t, ((uint8_t *)&gm_l16));
                                                    void * t82 = gm_l10;
                                                    uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)t82) + 16));
                                                    uint8_t t84 = ((t81 == t83));
                                                    if (!t84) {
                                                        goto gm_lb17;
                                                    }
                                                    uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 4));
                                                    void * t86 = gm_l10;
                                                    uint32_t t87 = GM_LD(uint32_t, ((((uint8_t *)t86) + 16) + 4));
                                                    uint8_t t88 = (t85 <= t87);
                                                    if (!t88) {
                                                        goto gm_lb17;
                                                    }
                                                    void * t89 = gm_l10;
                                                    uint32_t t90 = GM_LD(uint32_t, ((((uint8_t *)t89) + 16) + 8));
                                                    uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 8));
                                                    uint8_t t92 = (t90 <= t91);
                                                    if (!t92) {
                                                        goto gm_lb17;
                                                    }
                                                    gm_l13 = ((uint8_t)1);
                                                    goto gm_lb16;
                                                }
gm_lb17:;
                                            }
gm_lb16:;
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 91, 9);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t93 = gm_l15;
                                uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
                                gm_l15 = t94;
                            }
                        }
gm_lb11:;
                        void * t95 = gm_l0;
                        uint64_t t96 = gm_l9;
                        if (!((uint64_t)(t96) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr7vbgb5cqmg, 94, 30);
                        uint32_t t97 = (uint32_t)t96;
                        gm_f_def_of_m512sbu((void *)&gm_l22, t95, t97);
                        void * t98 = GM_LD(void *, (((uint8_t *)&gm_l22) + 40));
                        gm_l23 = t98;
                        {
                            {
                                uint8_t t99 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l23)) != 0);
                                if (t99) {
                                    goto gm_lb19;
                                }
                                gm_l17 = ((uint8_t)0);
                                goto gm_lb18;
                            }
gm_lb19:;
                            {
                                gm_l17 = ((uint8_t)1);
                                goto gm_lb18;
                            }
gm_lb20:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 94, 21);
                        }
gm_lb18:;
                        void * t100 = (void *)((uint8_t *)&F.l6);
                        uint8_t t101 = gm_l17;
                        if (t101) {
                            uint8_t t102 = gm_l12;
                            uint8_t t103 = (uint8_t)!t102;
                            gm_l26 = t103;
                        } else {
                            gm_l26 = ((uint8_t)0);
                        }
                        uint8_t t104 = gm_l26;
                        if (t104) {
                            gm_b16_8 t105 = gm_l11;
                            uint8_t t106 = gm_f_is_test_208r6bt(t105);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t107 = (uint8_t)!t106;
                            gm_l25 = t107;
                        } else {
                            gm_l25 = ((uint8_t)0);
                        }
                        uint8_t t108 = gm_l25;
                        if (t108) {
                            uint8_t t109 = gm_l13;
                            uint8_t t110 = (uint8_t)!t109;
                            gm_l24 = t110;
                        } else {
                            gm_l24 = ((uint8_t)0);
                        }
                        uint8_t t111 = gm_l24;
                        gm_b0_1 t112 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t100, t111);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 86, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t113 = gm_l8;
            uint64_t t114 = (uint64_t)((uint64_t)t113 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t114;
        }
    }
gm_lb6:;
    {
        memmove(gm_out, ((uint8_t *)&F.l6), 40);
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
__attribute__((aligned(4))) void gm_f_counted_fns_j3p4pgn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_counted_fns_j3p4pgn F;
    void * gm_l0; /* s */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    void * gm_l5; /* b */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    void * gm_l10; /* sig */
    gm_b16_8 gm_l11; /* name */
    uint8_t gm_l12; /* generated */
    uint8_t gm_l13; /* in_test */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_tl874t2atnlh3 gm_l16; /* t */
    uint8_t gm_l17; /* has_body */
    GM_STACK_CHECK(&F, 949u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdgfduqjheqdm gm_l18;
    void * gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    gm_tdgfduqjheqdm gm_l22;
    void * gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    {
        gm_trqfvmjtt4sij t22;
        gm_f_list_7s4om10_sso7d0d((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t22;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t23 = gm_l0;
    uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t23) + 456) + 8));
    gm_l2 = t24;
    {
        for (;;) {
            uint64_t t25 = gm_l3;
            uint64_t t26 = gm_l2;
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t28 = gm_l3;
                        gm_l4 = t28;
                        void * t29 = gm_l0;
                        void * t30 = GM_LD(void *, (((uint8_t *)t29) + 456));
                        uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t29) + 456) + 8));
                        uint64_t t32 = gm_l4;
                        if ((uintptr_t)t32 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t32, t31, gm_srcgr7vbgb5cqmg, 81, 24);
                        gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t30) + (uintptr_t)t32 * 200));
                        uint8_t t34 = gm_f_is_test_208r6bt(t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t35 = (uint8_t)!t34;
                        if (t35) {
                            goto gm_lb3;
                        }
                        void * t36 = gm_l0;
                        uint64_t t37 = gm_l4;
                        if (!((uint64_t)(t37) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr7vbgb5cqmg, 82, 23);
                        uint32_t t38 = (uint32_t)t37;
                        gm_f_def_of_m512sbu((void *)&gm_l18, t36, t38);
                        void * t39 = GM_LD(void *, (((uint8_t *)&gm_l18) + 40));
                        gm_l19 = t39;
                        uint8_t t40 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l19)) != 0);
                        if (t40) {
                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l19));
                            gm_l5 = t41;
                        } else {
                            goto gm_lb3;
                        }
                        void * t42 = (void *)((uint8_t *)&F.l1);
                        void * t43 = gm_l5;
                        gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 72));
                        gm_b0_1 t45 = gm_f_push_0mk7udh_sso7d0d((void *)NULL, cx, NULL, t42, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 80, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l3;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t47;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t48;
        gm_f_list_s83jn2q_sso7d0d((void *)&t48, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t48;
    }
    gm_l8 = ((uint64_t)0ULL);
    void * t49 = gm_l0;
    uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)t49) + 456) + 8));
    gm_l7 = t50;
    {
        for (;;) {
            uint64_t t51 = gm_l8;
            uint64_t t52 = gm_l7;
            uint8_t t53 = (t51 < t52);
            if (!t53) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t54 = gm_l8;
                        gm_l9 = t54;
                        void * t55 = gm_l0;
                        void * t56 = GM_LD(void *, (((uint8_t *)t55) + 456));
                        uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t55) + 456) + 8));
                        uint64_t t58 = gm_l9;
                        if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcgr7vbgb5cqmg, 87, 17);
                        void * t59 = (void *)(((uint8_t *)t56) + (uintptr_t)t58 * 200);
                        gm_l10 = t59;
                        void * t60 = gm_l10;
                        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)t60));
                        gm_l11 = t61;
                        gm_b16_8 t62 = gm_l11;
                        gm_b16_8 t63;
                        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_s1f440st4mnkp));
                        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(1));
                        uint8_t t64 = gm_f_starts_with_6vvt01e(t62, t63);
                        if (t64) {
                            gm_b16_8 t65 = gm_l11;
                            gm_b16_8 t66;
                            GM_ST(void *, (uint8_t *)&t66, (void *)(gm_s93p2i934ld6p));
                            GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(4));
                            uint8_t t67 = (!gm_eq0iqiubfm7e(((uint8_t *)&t65), ((uint8_t *)&t66)));
                            gm_l21 = t67;
                        } else {
                            gm_l21 = ((uint8_t)0);
                        }
                        uint8_t t68 = gm_l21;
                        if (t68) {
                            gm_b16_8 t69 = gm_l11;
                            gm_b16_8 t70;
                            GM_ST(void *, (uint8_t *)&t70, (void *)(gm_ss7qhfi2s00na));
                            GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(10));
                            uint8_t t71 = (!gm_eq0iqiubfm7e(((uint8_t *)&t69), ((uint8_t *)&t70)));
                            gm_l20 = t71;
                        } else {
                            gm_l20 = ((uint8_t)0);
                        }
                        uint8_t t72 = gm_l20;
                        gm_l12 = t72;
                        gm_l13 = ((uint8_t)0);
                        gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                        gm_l14 = t73;
                        gm_l15 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t74 = gm_l15;
                                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                uint8_t t76 = (t74 < t75);
                                if (!t76) {
                                    goto gm_lb11;
                                }
                                {
                                    void * t77 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                    uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint64_t t79 = gm_l15;
                                    {
                                        {
                                            gm_tl874t2atnlh3 t80 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t77) + (uintptr_t)t79 * 12));
                                            gm_l16 = t80;
                                            {
                                                {
                                                    uint32_t t81 = GM_LD(uint32_t, ((uint8_t *)&gm_l16));
                                                    void * t82 = gm_l10;
                                                    uint32_t t83 = GM_LD(uint32_t, (((uint8_t *)t82) + 16));
                                                    uint8_t t84 = ((t81 == t83));
                                                    if (!t84) {
                                                        goto gm_lb17;
                                                    }
                                                    uint32_t t85 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 4));
                                                    void * t86 = gm_l10;
                                                    uint32_t t87 = GM_LD(uint32_t, ((((uint8_t *)t86) + 16) + 4));
                                                    uint8_t t88 = (t85 <= t87);
                                                    if (!t88) {
                                                        goto gm_lb17;
                                                    }
                                                    void * t89 = gm_l10;
                                                    uint32_t t90 = GM_LD(uint32_t, ((((uint8_t *)t89) + 16) + 8));
                                                    uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 8));
                                                    uint8_t t92 = (t90 <= t91);
                                                    if (!t92) {
                                                        goto gm_lb17;
                                                    }
                                                    gm_l13 = ((uint8_t)1);
                                                    goto gm_lb16;
                                                }
gm_lb17:;
                                            }
gm_lb16:;
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 91, 9);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t93 = gm_l15;
                                uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
                                gm_l15 = t94;
                            }
                        }
gm_lb11:;
                        void * t95 = gm_l0;
                        uint64_t t96 = gm_l9;
                        if (!((uint64_t)(t96) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr7vbgb5cqmg, 94, 30);
                        uint32_t t97 = (uint32_t)t96;
                        gm_f_def_of_m512sbu((void *)&gm_l22, t95, t97);
                        void * t98 = GM_LD(void *, (((uint8_t *)&gm_l22) + 40));
                        gm_l23 = t98;
                        {
                            {
                                uint8_t t99 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l23)) != 0);
                                if (t99) {
                                    goto gm_lb19;
                                }
                                gm_l17 = ((uint8_t)0);
                                goto gm_lb18;
                            }
gm_lb19:;
                            {
                                gm_l17 = ((uint8_t)1);
                                goto gm_lb18;
                            }
gm_lb20:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 94, 21);
                        }
gm_lb18:;
                        void * t100 = (void *)((uint8_t *)&F.l6);
                        uint8_t t101 = gm_l17;
                        if (t101) {
                            uint8_t t102 = gm_l12;
                            uint8_t t103 = (uint8_t)!t102;
                            gm_l26 = t103;
                        } else {
                            gm_l26 = ((uint8_t)0);
                        }
                        uint8_t t104 = gm_l26;
                        if (t104) {
                            gm_b16_8 t105 = gm_l11;
                            uint8_t t106 = gm_f_is_test_208r6bt(t105);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t107 = (uint8_t)!t106;
                            gm_l25 = t107;
                        } else {
                            gm_l25 = ((uint8_t)0);
                        }
                        uint8_t t108 = gm_l25;
                        if (t108) {
                            uint8_t t109 = gm_l13;
                            uint8_t t110 = (uint8_t)!t109;
                            gm_l24 = t110;
                        } else {
                            gm_l24 = ((uint8_t)0);
                        }
                        uint8_t t111 = gm_l24;
                        gm_b0_1 t112 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t100, t111);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 86, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t113 = gm_l8;
            uint64_t t114 = (uint64_t)((uint64_t)t113 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t114;
        }
    }
gm_lb6:;
    {
        memmove(gm_out, ((uint8_t *)&F.l6), 40);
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
inline __attribute__((aligned(4))) void gm_f_cover_stmt_bp29hrl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_cover_stmt_bp29hrl F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* id */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t5 = gm_l1;
    gm_t15hmfia7l7vj t6;
    GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t6 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)90ULL));
    GM_ST(uint32_t, ((uint8_t *)&t6 + 4), t5);
    gm_b16_8 t7 = gm_f_empty_slice_g3tddrb_2();
    gm_tljc3t68rn7vt t8;
    GM_ST(uint32_t, (uint8_t *)&t8 + 12, 0);
    GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t8 + 0), t6);
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t7);
    gm_tl874t2atnlh3 t9 = gm_l2;
    gm_t2utdmquh0c0o t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 48, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 56, 0);
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)34ULL));
    GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t10 + 8), t8);
    void * t11 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t4, &t10, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 0), ((uint8_t)4ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 8), t11);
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
inline __attribute__((aligned(4))) void gm_f_cover_stmt_bp29hrl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_cover_stmt_bp29hrl F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* id */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t5 = gm_l1;
    gm_t15hmfia7l7vj t6;
    GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t6 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)90ULL));
    GM_ST(uint32_t, ((uint8_t *)&t6 + 4), t5);
    gm_b16_8 t7 = gm_f_empty_slice_g3tddrb_2();
    gm_tljc3t68rn7vt t8;
    GM_ST(uint32_t, (uint8_t *)&t8 + 12, 0);
    GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t8 + 0), t6);
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t7);
    gm_tl874t2atnlh3 t9 = gm_l2;
    gm_t2utdmquh0c0o t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 48, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 56, 0);
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)34ULL));
    GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t10 + 8), t8);
    void * t11 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t4, &t10, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 0), ((uint8_t)4ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 8), t11);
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
__attribute__((aligned(4))) uint8_t gm_f_coverage_report_hrhbf22(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, const void * a4) {
    struct gm_fr_coverage_report_hrhbf22 F;
    void * gm_l0; /* s */
    void * gm_l1; /* scope */
    void * gm_l2; /* map */
    gm_b16_8 gm_l3; /* counts */
    gm_th2lqbo77pvsc gm_l4; /* lcov */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    gm_tcc1rq4n1avb2 gm_l10; /* p */
    gm_b16_8 gm_l11; /* given */
    gm_b16_8 gm_l12; /* c */
    gm_b16_8 gm_l13; /* path */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_t5hdnnftkup6m gm_l17; /* h */
    uint64_t gm_l18; /* n */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* i */
    gm_t5hdnnftkup6m gm_l23; /* h */
    uint64_t gm_l25; /* width */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_t2lqu8jsj511d gm_l28; /* f */
    gm_b16_8 gm_l29; /* path */
    gm_b16_8 gm_l30; /* rel */
    uint64_t gm_l31; /* total_hit */
    uint64_t gm_l32; /* total_all */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    gm_t2lqu8jsj511d gm_l36; /* f */
    uint64_t gm_l37; /* hit */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    gm_t5hdnnftkup6m gm_l40; /* h */
    uint64_t gm_l41; /* n */
    gm_b16_8 gm_l42; /* out */
    gm_b16_8 gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    gm_t2lqu8jsj511d gm_l46; /* f */
    uint64_t gm_l47; /* hit */
    gm_b16_8 gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    gm_t5hdnnftkup6m gm_l50; /* h */
    gm_toe5fmr3vvf4d gm_l51; /* e */
    GM_STACK_CHECK(&F, 3691u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t2aqa0c3djlco gm_l52;
    gm_th2lqbo77pvsc gm_l53;
    uint32_t gm_l54;
    gm_t4c7ikvc472re gm_l55;
    uint8_t gm_l56;
    gm_b16_8 gm_l57;
    gm_t5o7duvovobu1 gm_l58;
    gm_ttln0d0hd70en gm_l59;
    {
        gm_ti1pf1a08scv7 t46;
        gm_f_hash_map_tl7apid((void *)&t46, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t46;
        gm_trqfvmjtt4sij t47;
        gm_f_list_14sicke((void *)&t47, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t47;
        void * t48 = gm_l2;
        gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)t48));
        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
        gm_l7 = t50;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t51 = gm_l8;
                uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t53 = (t51 < t52);
                if (!t53) {
                    goto gm_lb1;
                }
                {
                    uint64_t t54 = gm_l8;
                    void * t55 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t57 = gm_l8;
                    gm_tcc1rq4n1avb2 t58 = GM_LD(gm_tcc1rq4n1avb2, (((uint8_t *)t55) + (uintptr_t)t57 * 8));
                    gm_t2aqa0c3djlco t59;
                    GM_ST(uint64_t, ((uint8_t *)&t59 + 0), t54);
                    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t59 + 8), t58);
                    gm_l52 = t59;
                    {
                        {
                            uint64_t t60 = GM_LD(uint64_t, ((uint8_t *)&gm_l52));
                            gm_l9 = t60;
                            gm_tcc1rq4n1avb2 t61 = GM_LD(gm_tcc1rq4n1avb2, (((uint8_t *)&gm_l52) + 8));
                            gm_l10 = t61;
                            {
                                void * t62 = (void *)((uint8_t *)&F.l5);
                                uint32_t t63 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                gm_f_get_gnmase9((void *)&gm_l53, t62, t63);
                            }
                            uint8_t t64 = (uint8_t)((((uint8_t *)&gm_l53))[16] != 0);
                            if (t64) {
                                gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l53));
                                gm_l13 = t65;
                            } else {
                                void * t66 = gm_l0;
                                void * t67 = GM_LD(void *, ((uint8_t *)t66));
                                void * t68 = GM_LD(void *, ((uint8_t *)t67));
                                uint32_t t69 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                void * t70 = gm_f_file_o15fqku(t68, t69);
                                gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)t70));
                                gm_l11 = t71;
                                gm_b16_8 t72 = gm_l11;
                                gm_b16_8 t73 = gm_f_canonical_path_q6lq4b6((void *)NULL, cx, NULL, t72);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l12 = t73;
                                void * t74 = (void *)((uint8_t *)&F.l5);
                                uint32_t t75 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                gm_b16_8 t76 = gm_l12;
                                gm_b0_1 t77 = gm_f_put_po09vud((void *)NULL, cx, NULL, t74, t75, t76);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t78 = gm_l12;
                                gm_l13 = t78;
                            }
                            gm_b16_8 t79 = gm_l13;
                            gm_l13 = t79;
                            {
                                void * t80 = (void *)((uint8_t *)&F.l6);
                                gm_b16_8 t81 = gm_l13;
                                uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 4));
                                uint64_t t83 = gm_l9;
                                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint8_t t85 = (t83 < t84);
                                if (t85) {
                                    void * t86 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t88 = gm_l9;
                                    uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)t86) + (uintptr_t)t88 * 4));
                                    gm_l54 = t89;
                                } else {
                                    gm_l54 = ((uint32_t)0ULL);
                                }
                                uint32_t t90 = gm_l54;
                                gm_t5hdnnftkup6m t91;
                                GM_ST(gm_b16_8, ((uint8_t *)&t91 + 0), t81);
                                GM_ST(uint32_t, ((uint8_t *)&t91 + 16), t82);
                                GM_ST(uint32_t, ((uint8_t *)&t91 + 20), t90);
                                gm_b0_1 t92 = gm_f_push_8cklqk5((void *)NULL, cx, NULL, t80, &t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 198, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t93 = gm_l8;
                uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t94;
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_closure t96 = ((gm_closure){GM_PTR_TAG(gm_f_fn_a0jiaab), NULL, cx});
        gm_f_sort_by_lh24ei9(t95, t96);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t97;
        gm_f_list_14sicke((void *)&t97, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t97;
        gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_l15 = t98;
        gm_l16 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t99 = gm_l16;
                uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t101 = (t99 < t100);
                if (!t101) {
                    goto gm_lb6;
                }
                {
                    void * t102 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint64_t t104 = gm_l16;
                    {
                        {
                            memmove(((uint8_t *)&gm_l17), (((uint8_t *)t102) + (uintptr_t)t104 * 24), 24);
                            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                            gm_l18 = t105;
                            {
                                {
                                    uint64_t t106 = gm_l18;
                                    uint8_t t107 = (t106 > ((uint64_t)0ULL));
                                    if (!t107) {
                                        goto gm_lb12;
                                    }
                                    void * t108 = GM_LD(void *, ((uint8_t *)&F.l14));
                                    uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                    uint64_t t110 = gm_l18;
                                    uint64_t x113 = t110;
                                    uint64_t r111 = (uint64_t)(x113 - ((uint64_t)1ULL)); bool o112 = r111 > x113;
                                    if (o112) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 215, 28);
                                    uint64_t t114 = r111;
                                    if ((uintptr_t)t114 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t114, t109, gm_srcgr7vbgb5cqmg, 215, 22);
                                    gm_b16_8 t115 = GM_LD(gm_b16_8, (((uint8_t *)t108) + (uintptr_t)t114 * 24));
                                    gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                                    uint8_t t117 = (gm_eq0iqiubfm7e(((uint8_t *)&t115), ((uint8_t *)&t116)));
                                    if (!t117) {
                                        goto gm_lb12;
                                    }
                                    void * t118 = GM_LD(void *, ((uint8_t *)&F.l14));
                                    uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                    uint64_t t120 = gm_l18;
                                    uint64_t x123 = t120;
                                    uint64_t r121 = (uint64_t)(x123 - ((uint64_t)1ULL)); bool o122 = r121 > x123;
                                    if (o122) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 215, 60);
                                    uint64_t t124 = r121;
                                    if ((uintptr_t)t124 >= (uintptr_t)(t119)) gm_trap_index((uintptr_t)t124, t119, gm_srcgr7vbgb5cqmg, 215, 54);
                                    uint32_t t125 = GM_LD(uint32_t, ((((uint8_t *)t118) + (uintptr_t)t124 * 24) + 16));
                                    uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)&gm_l17) + 16));
                                    uint8_t t127 = ((t125 == t126));
                                    if (!t127) {
                                        goto gm_lb12;
                                    }
                                    void * t128 = GM_LD(void *, ((uint8_t *)&F.l14));
                                    uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                    uint64_t t130 = gm_l18;
                                    uint64_t x133 = t130;
                                    uint64_t r131 = (uint64_t)(x133 - ((uint64_t)1ULL)); bool o132 = r131 > x133;
                                    if (o132) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 216, 19);
                                    uint64_t t134 = r131;
                                    if ((uintptr_t)t134 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t134, t129, gm_srcgr7vbgb5cqmg, 216, 13);
                                    void * t135 = GM_LD(void *, ((uint8_t *)&F.l14));
                                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                    uint64_t t137 = gm_l18;
                                    uint64_t x140 = t137;
                                    uint64_t r138 = (uint64_t)(x140 - ((uint64_t)1ULL)); bool o139 = r138 > x140;
                                    if (o139) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 216, 39);
                                    uint64_t t141 = r138;
                                    if ((uintptr_t)t141 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t141, t136, gm_srcgr7vbgb5cqmg, 216, 33);
                                    uint32_t t142 = GM_LD(uint32_t, ((((uint8_t *)t135) + (uintptr_t)t141 * 24) + 20));
                                    uint32_t t143 = GM_LD(uint32_t, (((uint8_t *)&gm_l17) + 20));
                                    uint32_t t144 = (t142 > t143 ? t142 : t143);
                                    GM_ST(uint32_t, ((((uint8_t *)t128) + (uintptr_t)t134 * 24) + 20), t144);
                                    goto gm_lb11;
                                }
gm_lb12:;
                                void * t145 = (void *)((uint8_t *)&F.l14);
                                gm_b0_1 t146 = gm_f_push_8cklqk5((void *)NULL, cx, NULL, t145, &(*(gm_t5hdnnftkup6m *)((uint8_t *)&gm_l17)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 213, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t147 = gm_l16;
                uint64_t t148 = (uint64_t)((uint64_t)t147 + (uint64_t)((uint64_t)1ULL));
                gm_l16 = t148;
            }
        }
gm_lb6:;
    }
    {
        gm_trqfvmjtt4sij t149;
        gm_f_list_rdfjble((void *)&t149, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l19 = t149;
        gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&t150));
        gm_l20 = t151;
        gm_l21 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t152 = gm_l21;
                uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                uint8_t t154 = (t152 < t153);
                if (!t154) {
                    goto gm_lb13;
                }
                {
                    {
                        uint64_t t155 = gm_l21;
                        void * t156 = GM_LD(void *, ((uint8_t *)&gm_l20));
                        uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                        uint64_t t158 = gm_l21;
                        gm_t5hdnnftkup6m t159 = GM_LD(gm_t5hdnnftkup6m, (((uint8_t *)t156) + (uintptr_t)t158 * 24));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l55 + 0), t155);
                        GM_ST(gm_t5hdnnftkup6m, ((uint8_t *)&gm_l55 + 8), t159);
                    }
                    {
                        {
                            uint64_t t160 = GM_LD(uint64_t, ((uint8_t *)&gm_l55));
                            gm_l22 = t160;
                            memmove(((uint8_t *)&gm_l23), (((uint8_t *)&gm_l55) + 8), 24);
                            uint64_t t161 = gm_l22;
                            uint8_t t162 = ((t161 == ((uint64_t)0ULL)));
                            if (t162) {
                                gm_l56 = ((uint8_t)1);
                            } else {
                                void * t163 = GM_LD(void *, ((uint8_t *)&F.l14));
                                uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                uint64_t t165 = gm_l22;
                                uint64_t x168 = t165;
                                uint64_t r166 = (uint64_t)(x168 - ((uint64_t)1ULL)); bool o167 = r166 > x168;
                                if (o167) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 224, 28);
                                uint64_t t169 = r166;
                                if ((uintptr_t)t169 >= (uintptr_t)(t164)) gm_trap_index((uintptr_t)t169, t164, gm_srcgr7vbgb5cqmg, 224, 22);
                                gm_b16_8 t170 = GM_LD(gm_b16_8, (((uint8_t *)t163) + (uintptr_t)t169 * 24));
                                gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l23));
                                uint8_t t172 = (!gm_eq0iqiubfm7e(((uint8_t *)&t170), ((uint8_t *)&t171)));
                                gm_l56 = t172;
                            }
                            uint8_t t173 = gm_l56;
                            if (t173) {
                                void * t174 = (void *)((uint8_t *)&F.l19);
                                uint64_t t175 = gm_l22;
                                uint64_t t176 = gm_l22;
                                uint64_t r177; bool o178 = __builtin_add_overflow(t176, ((uint64_t)1ULL), &r177);
                                if (o178) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 224, 79);
                                uint64_t t179 = r177;
                                gm_t2lqu8jsj511d t180;
                                GM_ST(uint64_t, ((uint8_t *)&t180 + 0), t175);
                                GM_ST(uint64_t, ((uint8_t *)&t180 + 8), t179);
                                gm_b0_1 t181 = gm_f_push_vgae2dr((void *)NULL, cx, NULL, t174, t180);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t182 = GM_LD(void *, ((uint8_t *)&F.l19));
                                uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                uint64_t x187 = t184;
                                uint64_t r185 = (uint64_t)(x187 - ((uint64_t)1ULL)); bool o186 = r185 > x187;
                                if (o186) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 224, 102);
                                uint64_t t188 = r185;
                                if ((uintptr_t)t188 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t188, t183, gm_srcgr7vbgb5cqmg, 224, 96);
                                uint64_t t189 = gm_l22;
                                uint64_t r190; bool o191 = __builtin_add_overflow(t189, ((uint64_t)1ULL), &r190);
                                if (o191) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 224, 122);
                                uint64_t t192 = r190;
                                GM_ST(uint64_t, ((((uint8_t *)t182) + (uintptr_t)t188 * 16) + 8), t192);
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 223, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t193 = gm_l21;
                uint64_t t194 = (uint64_t)((uint64_t)t193 + (uint64_t)((uint64_t)1ULL));
                gm_l21 = t194;
            }
        }
gm_lb13:;
        if (gm_pf1m4b8q4e78(cx, gm_so514oj5nbhcu, 1, gm_srcgr7vbgb5cqmg, 226, 5)) {
            goto gm_lad;
        }
        uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
        uint8_t t196 = ((t195 == ((uint64_t)0ULL)));
        if (t196) {
            if (gm_pf1m4b8q4e78(cx, gm_sl6eotv49v54f, 37, gm_srcgr7vbgb5cqmg, 228, 9)) {
                goto gm_lad;
            }
        } else {
            gm_trqfvmjtt4sij t197;
            gm_f_list_epvducg((void *)&t197, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l24 = t197;
            gm_b16_8 t198;
            GM_ST(void *, (uint8_t *)&t198, (void *)(gm_suc2pvoh9ktdi));
            GM_ST(uintptr_t, (uint8_t *)&t198 + 8, (uintptr_t)(5));
            gm_l57 = t198;
            uint64_t t199 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
            gm_l25 = t199;
            gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
            gm_l26 = t200;
            gm_l27 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t201 = gm_l27;
                    uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    uint8_t t203 = (t201 < t202);
                    if (!t203) {
                        goto gm_lb18;
                    }
                    {
                        void * t204 = GM_LD(void *, ((uint8_t *)&gm_l26));
                        uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                        uint64_t t206 = gm_l27;
                        {
                            {
                                gm_t2lqu8jsj511d t207 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)t204) + (uintptr_t)t206 * 16));
                                gm_l28 = t207;
                                void * t208 = GM_LD(void *, ((uint8_t *)&F.l14));
                                uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                uint64_t t210 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                                if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_srcgr7vbgb5cqmg, 233, 21);
                                gm_b16_8 t211 = GM_LD(gm_b16_8, (((uint8_t *)t208) + (uintptr_t)t210 * 24));
                                gm_l29 = t211;
                                gm_b16_8 t212 = gm_l29;
                                gm_l30 = t212;
                                {
                                    {
                                        gm_b16_8 t213 = gm_l29;
                                        void * t214 = gm_l1;
                                        gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)t214));
                                        uint8_t t216 = gm_f_under_rb6c23o((void *)NULL, cx, NULL, t213, t215);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        if (!t216) {
                                            goto gm_lb24;
                                        }
                                        uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                        void * t218 = gm_l1;
                                        uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)t218) + 8));
                                        uint8_t t220 = (t217 > t219);
                                        if (!t220) {
                                            goto gm_lb24;
                                        }
                                        void * t221 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                        uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                        void * t223 = gm_l1;
                                        uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)t223) + 8));
                                        uint64_t t225 = (uintptr_t)t224;
                                        uint64_t t226 = (uintptr_t)t222;
                                        if (t225 > t226 || t226 > (uintptr_t)t222) gm_trap_slice(t225, t226, t222, gm_srcgr7vbgb5cqmg, 236, 23);
                                        uint64_t t227 = ((uintptr_t)t222) - (uintptr_t)t224;
                                        gm_b16_8 t228;
                                        GM_ST(void *, (uint8_t *)&t228, (void *)(((uint8_t *)t221 + (uintptr_t)t224 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t228 + 8, (uintptr_t)(t227));
                                        gm_l30 = t228;
                                        gm_b16_8 t229 = gm_l30;
                                        gm_b16_8 t230;
                                        GM_ST(void *, (uint8_t *)&t230, (void *)(gm_st3ja0nqi37bv));
                                        GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(1));
                                        uint8_t t231 = gm_f_starts_with_6vvt01e(t229, t230);
                                        if (t231) {
                                            void * t232 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                            uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                            uint64_t t234 = (uintptr_t)((uint64_t)1ULL);
                                            uint64_t t235 = (uintptr_t)t233;
                                            if (t234 > t235 || t235 > (uintptr_t)t233) gm_trap_slice(t234, t235, t233, gm_srcgr7vbgb5cqmg, 237, 49);
                                            uint64_t t236 = ((uintptr_t)t233) - (uintptr_t)((uint64_t)1ULL);
                                            gm_b16_8 t237;
                                            GM_ST(void *, (uint8_t *)&t237, (void *)(((uint8_t *)t232 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(t236));
                                            gm_l30 = t237;
                                        }
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                }
gm_lb23:;
                                void * t238 = (void *)((uint8_t *)&F.l24);
                                gm_b16_8 t239 = gm_l30;
                                gm_b0_1 t240 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t238, t239);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t241 = gm_l25;
                                gm_b16_8 t242 = gm_l30;
                                uint64_t t243 = gm_f_chars_232hkk6(t242);
                                uint64_t t244 = (t241 > t243 ? t241 : t243);
                                gm_l25 = t244;
                                goto gm_lb21;
                            }
gm_lb22:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 232, 9);
                        }
gm_lb21:;
                    }
gm_lb20:;
                    uint64_t t245 = gm_l27;
                    uint64_t t246 = (uint64_t)((uint64_t)t245 + (uint64_t)((uint64_t)1ULL));
                    gm_l27 = t246;
                }
            }
gm_lb18:;
            if (gm_pf1m4b8q4e78(cx, gm_sl1f0va0l61bh, 22, gm_srcgr7vbgb5cqmg, 242, 9)) {
                goto gm_lad;
            }
            gm_l31 = ((uint64_t)0ULL);
            gm_l32 = ((uint64_t)0ULL);
            gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
            gm_b16_8 t248 = GM_LD(gm_b16_8, ((uint8_t *)&t247));
            gm_l33 = t248;
            gm_l34 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t249 = gm_l34;
                    uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                    uint8_t t251 = (t249 < t250);
                    if (!t251) {
                        goto gm_lb25;
                    }
                    {
                        uint64_t t252 = gm_l34;
                        void * t253 = GM_LD(void *, ((uint8_t *)&gm_l33));
                        uint64_t t254 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint64_t t255 = gm_l34;
                        gm_t2lqu8jsj511d t256 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)t253) + (uintptr_t)t255 * 16));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l58 + 0), t252);
                        GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&gm_l58 + 8), t256);
                        {
                            {
                                uint64_t t257 = GM_LD(uint64_t, ((uint8_t *)&gm_l58));
                                gm_l35 = t257;
                                gm_t2lqu8jsj511d t258 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)&gm_l58) + 8));
                                gm_l36 = t258;
                                gm_l37 = ((uint64_t)0ULL);
                                void * t259 = GM_LD(void *, ((uint8_t *)&F.l14));
                                uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                uint64_t t261 = GM_LD(uint64_t, ((uint8_t *)&gm_l36));
                                uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                uint64_t t263 = (uintptr_t)t261;
                                uint64_t t264 = (uintptr_t)t262;
                                if (t263 > t264 || t264 > (uintptr_t)t260) gm_trap_slice(t263, t264, t260, gm_srcgr7vbgb5cqmg, 247, 22);
                                uint64_t t265 = ((uintptr_t)t262) - (uintptr_t)t261;
                                gm_b16_8 t266;
                                GM_ST(void *, (uint8_t *)&t266, (void *)(((uint8_t *)t259 + (uintptr_t)t261 * 24)));
                                GM_ST(uintptr_t, (uint8_t *)&t266 + 8, (uintptr_t)(t265));
                                gm_l38 = t266;
                                gm_l39 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t267 = gm_l39;
                                        uint64_t t268 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                        uint8_t t269 = (t267 < t268);
                                        if (!t269) {
                                            goto gm_lb30;
                                        }
                                        {
                                            void * t270 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                            uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                            uint64_t t272 = gm_l39;
                                            {
                                                {
                                                    memmove(((uint8_t *)&gm_l40), (((uint8_t *)t270) + (uintptr_t)t272 * 24), 24);
                                                    uint32_t t273 = GM_LD(uint32_t, (((uint8_t *)&gm_l40) + 20));
                                                    uint8_t t274 = (t273 > ((uint32_t)0ULL));
                                                    if (t274) {
                                                        uint64_t t275 = gm_l37;
                                                        uint64_t r276; bool o277 = __builtin_add_overflow(t275, ((uint64_t)1ULL), &r276);
                                                        if (o277) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 248, 33);
                                                        uint64_t t278 = r276;
                                                        gm_l37 = t278;
                                                    }
                                                    goto gm_lb33;
                                                }
gm_lb34:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 247, 13);
                                            }
gm_lb33:;
                                        }
gm_lb32:;
                                        uint64_t t279 = gm_l39;
                                        uint64_t t280 = (uint64_t)((uint64_t)t279 + (uint64_t)((uint64_t)1ULL));
                                        gm_l39 = t280;
                                    }
                                }
gm_lb30:;
                                uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                uint64_t t282 = GM_LD(uint64_t, ((uint8_t *)&gm_l36));
                                uint64_t x285 = t281;
                                uint64_t r283 = (uint64_t)(x285 - t282); bool o284 = r283 > x285;
                                if (o284) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 250, 18);
                                uint64_t t286 = r283;
                                gm_l41 = t286;
                                uint64_t t287 = gm_l31;
                                uint64_t t288 = gm_l37;
                                uint64_t r289; bool o290 = __builtin_add_overflow(t287, t288, &r289);
                                if (o290) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 251, 13);
                                uint64_t t291 = r289;
                                gm_l31 = t291;
                                uint64_t t292 = gm_l32;
                                uint64_t t293 = gm_l41;
                                uint64_t r294; bool o295 = __builtin_add_overflow(t292, t293, &r294);
                                if (o295) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 252, 13);
                                uint64_t t296 = r294;
                                gm_l32 = t296;
                                void * t297 = GM_LD(void *, ((uint8_t *)&F.l24));
                                uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&F.l24) + 8));
                                uint64_t t299 = gm_l35;
                                if ((uintptr_t)t299 >= (uintptr_t)(t298)) gm_trap_index((uintptr_t)t299, t298, gm_srcgr7vbgb5cqmg, 253, 52);
                                gm_b16_8 t300 = GM_LD(gm_b16_8, (((uint8_t *)t297) + (uintptr_t)t299 * 16));
                                uint64_t t301 = gm_l25;
                                gm_b16_8 t302 = gm_f_pad_o3a3nuu((void *)NULL, cx, NULL, t300, t301);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t303 = gm_l37;
                                uint64_t t304 = gm_l41;
                                uint64_t t305 = gm_l37;
                                uint64_t t306 = gm_l41;
                                double t307 = gm_f_percent_ie1duk3(t305, t306);
                                gm_tidu2er0d7h95 t308;
                                GM_ST(double, ((uint8_t *)&t308 + 0), t307);
                                gm_b16_8 t309 = gm_f_format_01jvudh((void *)NULL, cx, NULL, t308);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (gm_pf1m4b8q4e78(cx, gm_sgankvlme129s, 2, gm_srcgr7vbgb5cqmg, 253, 13)) {
                                    goto gm_lad;
                                }
                                if ((GM_LD(uintptr_t, ((uint8_t *)&t302) + 8) != 0 && gm_pf1m4b8q4e78(cx, GM_LD(void *, ((uint8_t *)&t302)), GM_LD(uintptr_t, ((uint8_t *)&t302) + 8), gm_srcgr7vbgb5cqmg, 253, 13))) {
                                    goto gm_lad;
                                }
                                if (gm_pf1m4b8q4e78(cx, gm_s3p0rbs9hc3lg, 1, gm_srcgr7vbgb5cqmg, 253, 13)) {
                                    goto gm_lad;
                                }
                                gm_buf b310 = {0};
                                gm_format_spec(&b310, &gm_ty6groq37ram, ((uint8_t *)&t303), &(gm_spec){32, 2, 0, 0, 0, 0, 5u, -1});
                                if (b310.len != 0) {
                                    gm_b16_8 t311;
                                    GM_ST(void *, (uint8_t *)&t311, (void *)(b310.data));
                                    GM_ST(uintptr_t, (uint8_t *)&t311 + 8, (uintptr_t)(b310.len));
                                    gm_pfmaojsuds6a(cx, t311, gm_srcgr7vbgb5cqmg, 253, 13);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                gm_buf_free(&b310);
                                if (gm_pf1m4b8q4e78(cx, gm_st3ja0nqi37bv, 1, gm_srcgr7vbgb5cqmg, 253, 13)) {
                                    goto gm_lad;
                                }
                                gm_buf b312 = {0};
                                gm_format_spec(&b312, &gm_ty6groq37ram, ((uint8_t *)&t304), &(gm_spec){32, 1, 0, 0, 0, 0, 5u, -1});
                                if (b312.len != 0) {
                                    gm_b16_8 t313;
                                    GM_ST(void *, (uint8_t *)&t313, (void *)(b312.data));
                                    GM_ST(uintptr_t, (uint8_t *)&t313 + 8, (uintptr_t)(b312.len));
                                    gm_pfmaojsuds6a(cx, t313, gm_srcgr7vbgb5cqmg, 253, 13);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                gm_buf_free(&b312);
                                if (gm_pf1m4b8q4e78(cx, gm_s3p0rbs9hc3lg, 1, gm_srcgr7vbgb5cqmg, 253, 13)) {
                                    goto gm_lad;
                                }
                                gm_buf b314 = {0};
                                gm_format_spec(&b314, &gm_tybihgc69jv3, ((uint8_t *)&t309), &(gm_spec){32, 2, 0, 0, 0, 0, 6u, -1});
                                if (b314.len != 0) {
                                    gm_b16_8 t315;
                                    GM_ST(void *, (uint8_t *)&t315, (void *)(b314.data));
                                    GM_ST(uintptr_t, (uint8_t *)&t315 + 8, (uintptr_t)(b314.len));
                                    gm_pfmaojsuds6a(cx, t315, gm_srcgr7vbgb5cqmg, 253, 13);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                gm_buf_free(&b314);
                                if (gm_pf1m4b8q4e78(cx, gm_sofs2uc27fjvk, 2, gm_srcgr7vbgb5cqmg, 253, 13)) {
                                    goto gm_lad;
                                }
                                goto gm_lb28;
                            }
gm_lb29:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 245, 9);
                        }
gm_lb28:;
                    }
gm_lb27:;
                    uint64_t t316 = gm_l34;
                    uint64_t t317 = (uint64_t)((uint64_t)t316 + (uint64_t)((uint64_t)1ULL));
                    gm_l34 = t317;
                }
            }
gm_lb25:;
            gm_b16_8 t318;
            GM_ST(void *, (uint8_t *)&t318, (void *)(gm_suc2pvoh9ktdi));
            GM_ST(uintptr_t, (uint8_t *)&t318 + 8, (uintptr_t)(5));
            uint64_t t319 = gm_l25;
            gm_b16_8 t320 = gm_f_pad_o3a3nuu((void *)NULL, cx, NULL, t318, t319);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t321 = gm_l31;
            uint64_t t322 = gm_l32;
            uint64_t t323 = gm_l31;
            uint64_t t324 = gm_l32;
            double t325 = gm_f_percent_ie1duk3(t323, t324);
            gm_tidu2er0d7h95 t326;
            GM_ST(double, ((uint8_t *)&t326 + 0), t325);
            gm_b16_8 t327 = gm_f_format_01jvudh((void *)NULL, cx, NULL, t326);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (gm_pf1m4b8q4e78(cx, gm_sgankvlme129s, 2, gm_srcgr7vbgb5cqmg, 255, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t320) + 8) != 0 && gm_pf1m4b8q4e78(cx, GM_LD(void *, ((uint8_t *)&t320)), GM_LD(uintptr_t, ((uint8_t *)&t320) + 8), gm_srcgr7vbgb5cqmg, 255, 9))) {
                goto gm_lad;
            }
            if (gm_pf1m4b8q4e78(cx, gm_s3p0rbs9hc3lg, 1, gm_srcgr7vbgb5cqmg, 255, 9)) {
                goto gm_lad;
            }
            gm_buf b328 = {0};
            gm_format_spec(&b328, &gm_ty6groq37ram, ((uint8_t *)&t321), &(gm_spec){32, 2, 0, 0, 0, 0, 5u, -1});
            if (b328.len != 0) {
                gm_b16_8 t329;
                GM_ST(void *, (uint8_t *)&t329, (void *)(b328.data));
                GM_ST(uintptr_t, (uint8_t *)&t329 + 8, (uintptr_t)(b328.len));
                gm_pfmaojsuds6a(cx, t329, gm_srcgr7vbgb5cqmg, 255, 9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_buf_free(&b328);
            if (gm_pf1m4b8q4e78(cx, gm_st3ja0nqi37bv, 1, gm_srcgr7vbgb5cqmg, 255, 9)) {
                goto gm_lad;
            }
            gm_buf b330 = {0};
            gm_format_spec(&b330, &gm_ty6groq37ram, ((uint8_t *)&t322), &(gm_spec){32, 1, 0, 0, 0, 0, 5u, -1});
            if (b330.len != 0) {
                gm_b16_8 t331;
                GM_ST(void *, (uint8_t *)&t331, (void *)(b330.data));
                GM_ST(uintptr_t, (uint8_t *)&t331 + 8, (uintptr_t)(b330.len));
                gm_pfmaojsuds6a(cx, t331, gm_srcgr7vbgb5cqmg, 255, 9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_buf_free(&b330);
            if (gm_pf1m4b8q4e78(cx, gm_s3p0rbs9hc3lg, 1, gm_srcgr7vbgb5cqmg, 255, 9)) {
                goto gm_lad;
            }
            gm_buf b332 = {0};
            gm_format_spec(&b332, &gm_tybihgc69jv3, ((uint8_t *)&t327), &(gm_spec){32, 2, 0, 0, 0, 0, 6u, -1});
            if (b332.len != 0) {
                gm_b16_8 t333;
                GM_ST(void *, (uint8_t *)&t333, (void *)(b332.data));
                GM_ST(uintptr_t, (uint8_t *)&t333 + 8, (uintptr_t)(b332.len));
                gm_pfmaojsuds6a(cx, t333, gm_srcgr7vbgb5cqmg, 255, 9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_buf_free(&b332);
            if (gm_pf1m4b8q4e78(cx, gm_sofs2uc27fjvk, 2, gm_srcgr7vbgb5cqmg, 255, 9)) {
                goto gm_lad;
            }
        }
    }
    {
        uint8_t t334 = (uint8_t)((((uint8_t *)a4))[16] != 0);
        if (t334) {
            gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)a4));
            gm_l42 = t335;
        } else {
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
        gm_trqfvmjtt4sij t336;
        gm_f_list_uvfu1k1((void *)&t336, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l43 = t336;
        gm_b16_8 t337 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
        gm_l44 = t337;
        gm_l45 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t338 = gm_l45;
                uint64_t t339 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                uint8_t t340 = (t338 < t339);
                if (!t340) {
                    goto gm_lb35;
                }
                {
                    void * t341 = GM_LD(void *, ((uint8_t *)&gm_l44));
                    uint64_t t342 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                    uint64_t t343 = gm_l45;
                    {
                        {
                            gm_t2lqu8jsj511d t344 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)t341) + (uintptr_t)t343 * 16));
                            gm_l46 = t344;
                            void * t345 = (void *)((uint8_t *)&F.l43);
                            void * t346 = GM_LD(void *, ((uint8_t *)&F.l14));
                            uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                            uint64_t t348 = GM_LD(uint64_t, ((uint8_t *)&gm_l46));
                            if ((uintptr_t)t348 >= (uintptr_t)(t347)) gm_trap_index((uintptr_t)t348, t347, gm_srcgr7vbgb5cqmg, 260, 36);
                            gm_b16_8 t349 = GM_LD(gm_b16_8, (((uint8_t *)t346) + (uintptr_t)t348 * 24));
                            gm_tnpifv20irnph t350;
                            GM_ST(gm_b16_8, ((uint8_t *)&t350 + 0), t349);
                            gm_b0_1 t351 = gm_f_write_lmets0c((void *)NULL, cx, NULL, t345, t350);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l47 = ((uint64_t)0ULL);
                            void * t352 = GM_LD(void *, ((uint8_t *)&F.l14));
                            uint64_t t353 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                            uint64_t t354 = GM_LD(uint64_t, ((uint8_t *)&gm_l46));
                            uint64_t t355 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                            uint64_t t356 = (uintptr_t)t354;
                            uint64_t t357 = (uintptr_t)t355;
                            if (t356 > t357 || t357 > (uintptr_t)t353) gm_trap_slice(t356, t357, t353, gm_srcgr7vbgb5cqmg, 262, 18);
                            uint64_t t358 = ((uintptr_t)t355) - (uintptr_t)t354;
                            gm_b16_8 t359;
                            GM_ST(void *, (uint8_t *)&t359, (void *)(((uint8_t *)t352 + (uintptr_t)t354 * 24)));
                            GM_ST(uintptr_t, (uint8_t *)&t359 + 8, (uintptr_t)(t358));
                            gm_l48 = t359;
                            gm_l49 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t360 = gm_l49;
                                    uint64_t t361 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                    uint8_t t362 = (t360 < t361);
                                    if (!t362) {
                                        goto gm_lb40;
                                    }
                                    {
                                        void * t363 = GM_LD(void *, ((uint8_t *)&gm_l48));
                                        uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                        uint64_t t365 = gm_l49;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l50), (((uint8_t *)t363) + (uintptr_t)t365 * 24), 24);
                                                void * t366 = (void *)((uint8_t *)&F.l43);
                                                uint32_t t367 = GM_LD(uint32_t, (((uint8_t *)&gm_l50) + 16));
                                                uint32_t t368 = GM_LD(uint32_t, (((uint8_t *)&gm_l50) + 20));
                                                gm_tcc1rq4n1avb2 t369;
                                                GM_ST(uint32_t, ((uint8_t *)&t369 + 0), t367);
                                                GM_ST(uint32_t, ((uint8_t *)&t369 + 4), t368);
                                                gm_b0_1 t370 = gm_f_write_erog63d((void *)NULL, cx, NULL, t366, t369);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint32_t t371 = GM_LD(uint32_t, (((uint8_t *)&gm_l50) + 20));
                                                uint8_t t372 = (t371 > ((uint32_t)0ULL));
                                                if (t372) {
                                                    uint64_t t373 = gm_l47;
                                                    uint64_t r374; bool o375 = __builtin_add_overflow(t373, ((uint64_t)1ULL), &r374);
                                                    if (o375) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 264, 29);
                                                    uint64_t t376 = r374;
                                                    gm_l47 = t376;
                                                }
                                                goto gm_lb43;
                                            }
gm_lb44:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 262, 9);
                                        }
gm_lb43:;
                                    }
gm_lb42:;
                                    uint64_t t377 = gm_l49;
                                    uint64_t t378 = (uint64_t)((uint64_t)t377 + (uint64_t)((uint64_t)1ULL));
                                    gm_l49 = t378;
                                }
                            }
gm_lb40:;
                            void * t379 = (void *)((uint8_t *)&F.l43);
                            uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                            uint64_t t381 = GM_LD(uint64_t, ((uint8_t *)&gm_l46));
                            uint64_t x384 = t380;
                            uint64_t r382 = (uint64_t)(x384 - t381); bool o383 = r382 > x384;
                            if (o383) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 266, 53);
                            uint64_t t385 = r382;
                            uint64_t t386 = gm_l47;
                            gm_t2lqu8jsj511d t387;
                            GM_ST(uint64_t, ((uint8_t *)&t387 + 0), t385);
                            GM_ST(uint64_t, ((uint8_t *)&t387 + 8), t386);
                            gm_b0_1 t388 = gm_f_write_l7mh821((void *)NULL, cx, NULL, t379, t387);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb38;
                        }
gm_lb39:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 259, 5);
                    }
gm_lb38:;
                }
gm_lb37:;
                uint64_t t389 = gm_l45;
                uint64_t t390 = (uint64_t)((uint64_t)t389 + (uint64_t)((uint64_t)1ULL));
                gm_l45 = t390;
            }
        }
gm_lb35:;
    }
    {
        gm_b16_8 t391 = gm_l42;
        gm_b16_8 t392 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
        gm_b16_8 t393 = GM_LD(gm_b16_8, ((uint8_t *)&t392));
        gm_ttln0d0hd70en t394 = gm_f_write_all_o8ucaji((void *)NULL, cx, NULL, t391, t393);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l59 = t394;
        uint8_t t395 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
        if (t395) {
        } else {
            gm_toe5fmr3vvf4d t396 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l59) + 4));
            gm_l51 = t396;
            gm_b16_8 t397 = gm_l42;
            gm_toe5fmr3vvf4d t398 = gm_l51;
            gm_b16_8 t399 = gm_f_describe_50denkn(t398);
            if (gm_pf454qfrpt6r(cx, gm_s7r1917rmmif7, 20, gm_srcgr7vbgb5cqmg, 269, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t397) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t397)), GM_LD(uintptr_t, ((uint8_t *)&t397) + 8), gm_srcgr7vbgb5cqmg, 269, 9))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_slgmqgkioa4u6, 2, gm_srcgr7vbgb5cqmg, 269, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t399) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t399)), GM_LD(uintptr_t, ((uint8_t *)&t399) + 8), gm_srcgr7vbgb5cqmg, 269, 9))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcgr7vbgb5cqmg, 269, 9)) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)0);
            goto gm_fret;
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
__attribute__((aligned(4))) uint8_t gm_f_coverage_report_hrhbf22_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, const void * a4) {
    struct gm_fr_coverage_report_hrhbf22 F;
    void * gm_l0; /* s */
    void * gm_l1; /* scope */
    void * gm_l2; /* map */
    gm_b16_8 gm_l3; /* counts */
    gm_th2lqbo77pvsc gm_l4; /* lcov */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    gm_tcc1rq4n1avb2 gm_l10; /* p */
    gm_b16_8 gm_l11; /* given */
    gm_b16_8 gm_l12; /* c */
    gm_b16_8 gm_l13; /* path */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_t5hdnnftkup6m gm_l17; /* h */
    uint64_t gm_l18; /* n */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* i */
    gm_t5hdnnftkup6m gm_l23; /* h */
    uint64_t gm_l25; /* width */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_t2lqu8jsj511d gm_l28; /* f */
    gm_b16_8 gm_l29; /* path */
    gm_b16_8 gm_l30; /* rel */
    uint64_t gm_l31; /* total_hit */
    uint64_t gm_l32; /* total_all */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    gm_t2lqu8jsj511d gm_l36; /* f */
    uint64_t gm_l37; /* hit */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    gm_t5hdnnftkup6m gm_l40; /* h */
    uint64_t gm_l41; /* n */
    gm_b16_8 gm_l42; /* out */
    gm_b16_8 gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    gm_t2lqu8jsj511d gm_l46; /* f */
    uint64_t gm_l47; /* hit */
    gm_b16_8 gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    gm_t5hdnnftkup6m gm_l50; /* h */
    gm_toe5fmr3vvf4d gm_l51; /* e */
    GM_STACK_CHECK(&F, 3691u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t2aqa0c3djlco gm_l52;
    gm_th2lqbo77pvsc gm_l53;
    uint32_t gm_l54;
    gm_t4c7ikvc472re gm_l55;
    uint8_t gm_l56;
    gm_b16_8 gm_l57;
    gm_t5o7duvovobu1 gm_l58;
    gm_ttln0d0hd70en gm_l59;
    {
        gm_ti1pf1a08scv7 t46;
        gm_f_hash_map_tl7apid_sso7d0d((void *)&t46, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t46;
        gm_trqfvmjtt4sij t47;
        gm_f_list_14sicke_sso7d0d((void *)&t47, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t47;
        void * t48 = gm_l2;
        gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)t48));
        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
        gm_l7 = t50;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t51 = gm_l8;
                uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t53 = (t51 < t52);
                if (!t53) {
                    goto gm_lb1;
                }
                {
                    uint64_t t54 = gm_l8;
                    void * t55 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t57 = gm_l8;
                    gm_tcc1rq4n1avb2 t58 = GM_LD(gm_tcc1rq4n1avb2, (((uint8_t *)t55) + (uintptr_t)t57 * 8));
                    gm_t2aqa0c3djlco t59;
                    GM_ST(uint64_t, ((uint8_t *)&t59 + 0), t54);
                    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t59 + 8), t58);
                    gm_l52 = t59;
                    {
                        {
                            uint64_t t60 = GM_LD(uint64_t, ((uint8_t *)&gm_l52));
                            gm_l9 = t60;
                            gm_tcc1rq4n1avb2 t61 = GM_LD(gm_tcc1rq4n1avb2, (((uint8_t *)&gm_l52) + 8));
                            gm_l10 = t61;
                            {
                                void * t62 = (void *)((uint8_t *)&F.l5);
                                uint32_t t63 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                gm_f_get_gnmase9((void *)&gm_l53, t62, t63);
                            }
                            uint8_t t64 = (uint8_t)((((uint8_t *)&gm_l53))[16] != 0);
                            if (t64) {
                                gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l53));
                                gm_l13 = t65;
                            } else {
                                void * t66 = gm_l0;
                                void * t67 = GM_LD(void *, ((uint8_t *)t66));
                                void * t68 = GM_LD(void *, ((uint8_t *)t67));
                                uint32_t t69 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                void * t70 = gm_f_file_o15fqku(t68, t69);
                                gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)t70));
                                gm_l11 = t71;
                                gm_b16_8 t72 = gm_l11;
                                gm_b16_8 t73 = gm_f_canonical_path_q6lq4b6_sso7d0d((void *)NULL, cx, NULL, t72);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l12 = t73;
                                void * t74 = (void *)((uint8_t *)&F.l5);
                                uint32_t t75 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                gm_b16_8 t76 = gm_l12;
                                gm_b0_1 t77 = gm_f_put_po09vud_sso7d0d((void *)NULL, cx, NULL, t74, t75, t76);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t78 = gm_l12;
                                gm_l13 = t78;
                            }
                            gm_b16_8 t79 = gm_l13;
                            gm_l13 = t79;
                            {
                                void * t80 = (void *)((uint8_t *)&F.l6);
                                gm_b16_8 t81 = gm_l13;
                                uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 4));
                                uint64_t t83 = gm_l9;
                                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint8_t t85 = (t83 < t84);
                                if (t85) {
                                    void * t86 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t88 = gm_l9;
                                    uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)t86) + (uintptr_t)t88 * 4));
                                    gm_l54 = t89;
                                } else {
                                    gm_l54 = ((uint32_t)0ULL);
                                }
                                uint32_t t90 = gm_l54;
                                gm_t5hdnnftkup6m t91;
                                GM_ST(gm_b16_8, ((uint8_t *)&t91 + 0), t81);
                                GM_ST(uint32_t, ((uint8_t *)&t91 + 16), t82);
                                GM_ST(uint32_t, ((uint8_t *)&t91 + 20), t90);
                                gm_b0_1 t92 = gm_f_push_8cklqk5_sso7d0d((void *)NULL, cx, NULL, t80, &t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 198, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t93 = gm_l8;
                uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t94;
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_closure t96 = ((gm_closure){GM_PTR_TAG(gm_f_fn_a0jiaab), NULL, cx});
        gm_f_sort_by_lh24ei9(t95, t96);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t97;
        gm_f_list_14sicke_sso7d0d((void *)&t97, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t97;
        gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_l15 = t98;
        gm_l16 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t99 = gm_l16;
                uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t101 = (t99 < t100);
                if (!t101) {
                    goto gm_lb6;
                }
                {
                    void * t102 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint64_t t104 = gm_l16;
                    {
                        {
                            memmove(((uint8_t *)&gm_l17), (((uint8_t *)t102) + (uintptr_t)t104 * 24), 24);
                            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                            gm_l18 = t105;
                            {
                                {
                                    uint64_t t106 = gm_l18;
                                    uint8_t t107 = (t106 > ((uint64_t)0ULL));
                                    if (!t107) {
                                        goto gm_lb12;
                                    }
                                    void * t108 = GM_LD(void *, ((uint8_t *)&F.l14));
                                    uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                    uint64_t t110 = gm_l18;
                                    uint64_t x113 = t110;
                                    uint64_t r111 = (uint64_t)(x113 - ((uint64_t)1ULL)); bool o112 = r111 > x113;
                                    if (o112) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 215, 28);
                                    uint64_t t114 = r111;
                                    if ((uintptr_t)t114 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t114, t109, gm_srcgr7vbgb5cqmg, 215, 22);
                                    gm_b16_8 t115 = GM_LD(gm_b16_8, (((uint8_t *)t108) + (uintptr_t)t114 * 24));
                                    gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                                    uint8_t t117 = (gm_eq0iqiubfm7e(((uint8_t *)&t115), ((uint8_t *)&t116)));
                                    if (!t117) {
                                        goto gm_lb12;
                                    }
                                    void * t118 = GM_LD(void *, ((uint8_t *)&F.l14));
                                    uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                    uint64_t t120 = gm_l18;
                                    uint64_t x123 = t120;
                                    uint64_t r121 = (uint64_t)(x123 - ((uint64_t)1ULL)); bool o122 = r121 > x123;
                                    if (o122) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 215, 60);
                                    uint64_t t124 = r121;
                                    if ((uintptr_t)t124 >= (uintptr_t)(t119)) gm_trap_index((uintptr_t)t124, t119, gm_srcgr7vbgb5cqmg, 215, 54);
                                    uint32_t t125 = GM_LD(uint32_t, ((((uint8_t *)t118) + (uintptr_t)t124 * 24) + 16));
                                    uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)&gm_l17) + 16));
                                    uint8_t t127 = ((t125 == t126));
                                    if (!t127) {
                                        goto gm_lb12;
                                    }
                                    void * t128 = GM_LD(void *, ((uint8_t *)&F.l14));
                                    uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                    uint64_t t130 = gm_l18;
                                    uint64_t x133 = t130;
                                    uint64_t r131 = (uint64_t)(x133 - ((uint64_t)1ULL)); bool o132 = r131 > x133;
                                    if (o132) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 216, 19);
                                    uint64_t t134 = r131;
                                    if ((uintptr_t)t134 >= (uintptr_t)(t129)) gm_trap_index((uintptr_t)t134, t129, gm_srcgr7vbgb5cqmg, 216, 13);
                                    void * t135 = GM_LD(void *, ((uint8_t *)&F.l14));
                                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                    uint64_t t137 = gm_l18;
                                    uint64_t x140 = t137;
                                    uint64_t r138 = (uint64_t)(x140 - ((uint64_t)1ULL)); bool o139 = r138 > x140;
                                    if (o139) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 216, 39);
                                    uint64_t t141 = r138;
                                    if ((uintptr_t)t141 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t141, t136, gm_srcgr7vbgb5cqmg, 216, 33);
                                    uint32_t t142 = GM_LD(uint32_t, ((((uint8_t *)t135) + (uintptr_t)t141 * 24) + 20));
                                    uint32_t t143 = GM_LD(uint32_t, (((uint8_t *)&gm_l17) + 20));
                                    uint32_t t144 = (t142 > t143 ? t142 : t143);
                                    GM_ST(uint32_t, ((((uint8_t *)t128) + (uintptr_t)t134 * 24) + 20), t144);
                                    goto gm_lb11;
                                }
gm_lb12:;
                                void * t145 = (void *)((uint8_t *)&F.l14);
                                gm_b0_1 t146 = gm_f_push_8cklqk5_sso7d0d((void *)NULL, cx, NULL, t145, &(*(gm_t5hdnnftkup6m *)((uint8_t *)&gm_l17)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 213, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t147 = gm_l16;
                uint64_t t148 = (uint64_t)((uint64_t)t147 + (uint64_t)((uint64_t)1ULL));
                gm_l16 = t148;
            }
        }
gm_lb6:;
    }
    {
        gm_trqfvmjtt4sij t149;
        gm_f_list_rdfjble_sso7d0d((void *)&t149, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l19 = t149;
        gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&t150));
        gm_l20 = t151;
        gm_l21 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t152 = gm_l21;
                uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                uint8_t t154 = (t152 < t153);
                if (!t154) {
                    goto gm_lb13;
                }
                {
                    {
                        uint64_t t155 = gm_l21;
                        void * t156 = GM_LD(void *, ((uint8_t *)&gm_l20));
                        uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                        uint64_t t158 = gm_l21;
                        gm_t5hdnnftkup6m t159 = GM_LD(gm_t5hdnnftkup6m, (((uint8_t *)t156) + (uintptr_t)t158 * 24));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l55 + 0), t155);
                        GM_ST(gm_t5hdnnftkup6m, ((uint8_t *)&gm_l55 + 8), t159);
                    }
                    {
                        {
                            uint64_t t160 = GM_LD(uint64_t, ((uint8_t *)&gm_l55));
                            gm_l22 = t160;
                            memmove(((uint8_t *)&gm_l23), (((uint8_t *)&gm_l55) + 8), 24);
                            uint64_t t161 = gm_l22;
                            uint8_t t162 = ((t161 == ((uint64_t)0ULL)));
                            if (t162) {
                                gm_l56 = ((uint8_t)1);
                            } else {
                                void * t163 = GM_LD(void *, ((uint8_t *)&F.l14));
                                uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                uint64_t t165 = gm_l22;
                                uint64_t x168 = t165;
                                uint64_t r166 = (uint64_t)(x168 - ((uint64_t)1ULL)); bool o167 = r166 > x168;
                                if (o167) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 224, 28);
                                uint64_t t169 = r166;
                                if ((uintptr_t)t169 >= (uintptr_t)(t164)) gm_trap_index((uintptr_t)t169, t164, gm_srcgr7vbgb5cqmg, 224, 22);
                                gm_b16_8 t170 = GM_LD(gm_b16_8, (((uint8_t *)t163) + (uintptr_t)t169 * 24));
                                gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l23));
                                uint8_t t172 = (!gm_eq0iqiubfm7e(((uint8_t *)&t170), ((uint8_t *)&t171)));
                                gm_l56 = t172;
                            }
                            uint8_t t173 = gm_l56;
                            if (t173) {
                                void * t174 = (void *)((uint8_t *)&F.l19);
                                uint64_t t175 = gm_l22;
                                uint64_t t176 = gm_l22;
                                uint64_t r177; bool o178 = __builtin_add_overflow(t176, ((uint64_t)1ULL), &r177);
                                if (o178) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 224, 79);
                                uint64_t t179 = r177;
                                gm_t2lqu8jsj511d t180;
                                GM_ST(uint64_t, ((uint8_t *)&t180 + 0), t175);
                                GM_ST(uint64_t, ((uint8_t *)&t180 + 8), t179);
                                gm_b0_1 t181 = gm_f_push_vgae2dr_sso7d0d((void *)NULL, cx, NULL, t174, t180);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t182 = GM_LD(void *, ((uint8_t *)&F.l19));
                                uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                uint64_t x187 = t184;
                                uint64_t r185 = (uint64_t)(x187 - ((uint64_t)1ULL)); bool o186 = r185 > x187;
                                if (o186) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 224, 102);
                                uint64_t t188 = r185;
                                if ((uintptr_t)t188 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t188, t183, gm_srcgr7vbgb5cqmg, 224, 96);
                                uint64_t t189 = gm_l22;
                                uint64_t r190; bool o191 = __builtin_add_overflow(t189, ((uint64_t)1ULL), &r190);
                                if (o191) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 224, 122);
                                uint64_t t192 = r190;
                                GM_ST(uint64_t, ((((uint8_t *)t182) + (uintptr_t)t188 * 16) + 8), t192);
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 223, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t193 = gm_l21;
                uint64_t t194 = (uint64_t)((uint64_t)t193 + (uint64_t)((uint64_t)1ULL));
                gm_l21 = t194;
            }
        }
gm_lb13:;
        if (gm_pf1m4b8q4e78(cx, gm_so514oj5nbhcu, 1, gm_srcgr7vbgb5cqmg, 226, 5)) {
            goto gm_lad;
        }
        uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
        uint8_t t196 = ((t195 == ((uint64_t)0ULL)));
        if (t196) {
            if (gm_pf1m4b8q4e78(cx, gm_sl6eotv49v54f, 37, gm_srcgr7vbgb5cqmg, 228, 9)) {
                goto gm_lad;
            }
        } else {
            gm_trqfvmjtt4sij t197;
            gm_f_list_epvducg_sso7d0d((void *)&t197, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l24 = t197;
            gm_b16_8 t198;
            GM_ST(void *, (uint8_t *)&t198, (void *)(gm_suc2pvoh9ktdi));
            GM_ST(uintptr_t, (uint8_t *)&t198 + 8, (uintptr_t)(5));
            gm_l57 = t198;
            uint64_t t199 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
            gm_l25 = t199;
            gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
            gm_l26 = t200;
            gm_l27 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t201 = gm_l27;
                    uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    uint8_t t203 = (t201 < t202);
                    if (!t203) {
                        goto gm_lb18;
                    }
                    {
                        void * t204 = GM_LD(void *, ((uint8_t *)&gm_l26));
                        uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                        uint64_t t206 = gm_l27;
                        {
                            {
                                gm_t2lqu8jsj511d t207 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)t204) + (uintptr_t)t206 * 16));
                                gm_l28 = t207;
                                void * t208 = GM_LD(void *, ((uint8_t *)&F.l14));
                                uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                uint64_t t210 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                                if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_srcgr7vbgb5cqmg, 233, 21);
                                gm_b16_8 t211 = GM_LD(gm_b16_8, (((uint8_t *)t208) + (uintptr_t)t210 * 24));
                                gm_l29 = t211;
                                gm_b16_8 t212 = gm_l29;
                                gm_l30 = t212;
                                {
                                    {
                                        gm_b16_8 t213 = gm_l29;
                                        void * t214 = gm_l1;
                                        gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)t214));
                                        uint8_t t216 = gm_f_under_rb6c23o_sso7d0d((void *)NULL, cx, NULL, t213, t215);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        if (!t216) {
                                            goto gm_lb24;
                                        }
                                        uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                        void * t218 = gm_l1;
                                        uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)t218) + 8));
                                        uint8_t t220 = (t217 > t219);
                                        if (!t220) {
                                            goto gm_lb24;
                                        }
                                        void * t221 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                        uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                        void * t223 = gm_l1;
                                        uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)t223) + 8));
                                        uint64_t t225 = (uintptr_t)t224;
                                        uint64_t t226 = (uintptr_t)t222;
                                        if (t225 > t226 || t226 > (uintptr_t)t222) gm_trap_slice(t225, t226, t222, gm_srcgr7vbgb5cqmg, 236, 23);
                                        uint64_t t227 = ((uintptr_t)t222) - (uintptr_t)t224;
                                        gm_b16_8 t228;
                                        GM_ST(void *, (uint8_t *)&t228, (void *)(((uint8_t *)t221 + (uintptr_t)t224 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t228 + 8, (uintptr_t)(t227));
                                        gm_l30 = t228;
                                        gm_b16_8 t229 = gm_l30;
                                        gm_b16_8 t230;
                                        GM_ST(void *, (uint8_t *)&t230, (void *)(gm_st3ja0nqi37bv));
                                        GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(1));
                                        uint8_t t231 = gm_f_starts_with_6vvt01e(t229, t230);
                                        if (t231) {
                                            void * t232 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                            uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                            uint64_t t234 = (uintptr_t)((uint64_t)1ULL);
                                            uint64_t t235 = (uintptr_t)t233;
                                            if (t234 > t235 || t235 > (uintptr_t)t233) gm_trap_slice(t234, t235, t233, gm_srcgr7vbgb5cqmg, 237, 49);
                                            uint64_t t236 = ((uintptr_t)t233) - (uintptr_t)((uint64_t)1ULL);
                                            gm_b16_8 t237;
                                            GM_ST(void *, (uint8_t *)&t237, (void *)(((uint8_t *)t232 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(t236));
                                            gm_l30 = t237;
                                        }
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                }
gm_lb23:;
                                void * t238 = (void *)((uint8_t *)&F.l24);
                                gm_b16_8 t239 = gm_l30;
                                gm_b0_1 t240 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t238, t239);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t241 = gm_l25;
                                gm_b16_8 t242 = gm_l30;
                                uint64_t t243 = gm_f_chars_232hkk6(t242);
                                uint64_t t244 = (t241 > t243 ? t241 : t243);
                                gm_l25 = t244;
                                goto gm_lb21;
                            }
gm_lb22:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 232, 9);
                        }
gm_lb21:;
                    }
gm_lb20:;
                    uint64_t t245 = gm_l27;
                    uint64_t t246 = (uint64_t)((uint64_t)t245 + (uint64_t)((uint64_t)1ULL));
                    gm_l27 = t246;
                }
            }
gm_lb18:;
            if (gm_pf1m4b8q4e78(cx, gm_sl1f0va0l61bh, 22, gm_srcgr7vbgb5cqmg, 242, 9)) {
                goto gm_lad;
            }
            gm_l31 = ((uint64_t)0ULL);
            gm_l32 = ((uint64_t)0ULL);
            gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
            gm_b16_8 t248 = GM_LD(gm_b16_8, ((uint8_t *)&t247));
            gm_l33 = t248;
            gm_l34 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t249 = gm_l34;
                    uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                    uint8_t t251 = (t249 < t250);
                    if (!t251) {
                        goto gm_lb25;
                    }
                    {
                        uint64_t t252 = gm_l34;
                        void * t253 = GM_LD(void *, ((uint8_t *)&gm_l33));
                        uint64_t t254 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint64_t t255 = gm_l34;
                        gm_t2lqu8jsj511d t256 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)t253) + (uintptr_t)t255 * 16));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l58 + 0), t252);
                        GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&gm_l58 + 8), t256);
                        {
                            {
                                uint64_t t257 = GM_LD(uint64_t, ((uint8_t *)&gm_l58));
                                gm_l35 = t257;
                                gm_t2lqu8jsj511d t258 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)&gm_l58) + 8));
                                gm_l36 = t258;
                                gm_l37 = ((uint64_t)0ULL);
                                void * t259 = GM_LD(void *, ((uint8_t *)&F.l14));
                                uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                uint64_t t261 = GM_LD(uint64_t, ((uint8_t *)&gm_l36));
                                uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                uint64_t t263 = (uintptr_t)t261;
                                uint64_t t264 = (uintptr_t)t262;
                                if (t263 > t264 || t264 > (uintptr_t)t260) gm_trap_slice(t263, t264, t260, gm_srcgr7vbgb5cqmg, 247, 22);
                                uint64_t t265 = ((uintptr_t)t262) - (uintptr_t)t261;
                                gm_b16_8 t266;
                                GM_ST(void *, (uint8_t *)&t266, (void *)(((uint8_t *)t259 + (uintptr_t)t261 * 24)));
                                GM_ST(uintptr_t, (uint8_t *)&t266 + 8, (uintptr_t)(t265));
                                gm_l38 = t266;
                                gm_l39 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t267 = gm_l39;
                                        uint64_t t268 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                        uint8_t t269 = (t267 < t268);
                                        if (!t269) {
                                            goto gm_lb30;
                                        }
                                        {
                                            void * t270 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                            uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                            uint64_t t272 = gm_l39;
                                            {
                                                {
                                                    memmove(((uint8_t *)&gm_l40), (((uint8_t *)t270) + (uintptr_t)t272 * 24), 24);
                                                    uint32_t t273 = GM_LD(uint32_t, (((uint8_t *)&gm_l40) + 20));
                                                    uint8_t t274 = (t273 > ((uint32_t)0ULL));
                                                    if (t274) {
                                                        uint64_t t275 = gm_l37;
                                                        uint64_t r276; bool o277 = __builtin_add_overflow(t275, ((uint64_t)1ULL), &r276);
                                                        if (o277) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 248, 33);
                                                        uint64_t t278 = r276;
                                                        gm_l37 = t278;
                                                    }
                                                    goto gm_lb33;
                                                }
gm_lb34:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 247, 13);
                                            }
gm_lb33:;
                                        }
gm_lb32:;
                                        uint64_t t279 = gm_l39;
                                        uint64_t t280 = (uint64_t)((uint64_t)t279 + (uint64_t)((uint64_t)1ULL));
                                        gm_l39 = t280;
                                    }
                                }
gm_lb30:;
                                uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                uint64_t t282 = GM_LD(uint64_t, ((uint8_t *)&gm_l36));
                                uint64_t x285 = t281;
                                uint64_t r283 = (uint64_t)(x285 - t282); bool o284 = r283 > x285;
                                if (o284) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 250, 18);
                                uint64_t t286 = r283;
                                gm_l41 = t286;
                                uint64_t t287 = gm_l31;
                                uint64_t t288 = gm_l37;
                                uint64_t r289; bool o290 = __builtin_add_overflow(t287, t288, &r289);
                                if (o290) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 251, 13);
                                uint64_t t291 = r289;
                                gm_l31 = t291;
                                uint64_t t292 = gm_l32;
                                uint64_t t293 = gm_l41;
                                uint64_t r294; bool o295 = __builtin_add_overflow(t292, t293, &r294);
                                if (o295) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 252, 13);
                                uint64_t t296 = r294;
                                gm_l32 = t296;
                                void * t297 = GM_LD(void *, ((uint8_t *)&F.l24));
                                uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&F.l24) + 8));
                                uint64_t t299 = gm_l35;
                                if ((uintptr_t)t299 >= (uintptr_t)(t298)) gm_trap_index((uintptr_t)t299, t298, gm_srcgr7vbgb5cqmg, 253, 52);
                                gm_b16_8 t300 = GM_LD(gm_b16_8, (((uint8_t *)t297) + (uintptr_t)t299 * 16));
                                uint64_t t301 = gm_l25;
                                gm_b16_8 t302 = gm_f_pad_o3a3nuu_sso7d0d((void *)NULL, cx, NULL, t300, t301);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t303 = gm_l37;
                                uint64_t t304 = gm_l41;
                                uint64_t t305 = gm_l37;
                                uint64_t t306 = gm_l41;
                                double t307 = gm_f_percent_ie1duk3(t305, t306);
                                gm_tidu2er0d7h95 t308;
                                GM_ST(double, ((uint8_t *)&t308 + 0), t307);
                                gm_b16_8 t309 = gm_f_format_01jvudh_sso7d0d((void *)NULL, cx, NULL, t308);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (gm_pf1m4b8q4e78(cx, gm_sgankvlme129s, 2, gm_srcgr7vbgb5cqmg, 253, 13)) {
                                    goto gm_lad;
                                }
                                if ((GM_LD(uintptr_t, ((uint8_t *)&t302) + 8) != 0 && gm_pf1m4b8q4e78(cx, GM_LD(void *, ((uint8_t *)&t302)), GM_LD(uintptr_t, ((uint8_t *)&t302) + 8), gm_srcgr7vbgb5cqmg, 253, 13))) {
                                    goto gm_lad;
                                }
                                if (gm_pf1m4b8q4e78(cx, gm_s3p0rbs9hc3lg, 1, gm_srcgr7vbgb5cqmg, 253, 13)) {
                                    goto gm_lad;
                                }
                                gm_buf b310 = {0};
                                gm_format_spec(&b310, &gm_ty6groq37ram, ((uint8_t *)&t303), &(gm_spec){32, 2, 0, 0, 0, 0, 5u, -1});
                                if (b310.len != 0) {
                                    gm_b16_8 t311;
                                    GM_ST(void *, (uint8_t *)&t311, (void *)(b310.data));
                                    GM_ST(uintptr_t, (uint8_t *)&t311 + 8, (uintptr_t)(b310.len));
                                    gm_pfmaojsuds6a(cx, t311, gm_srcgr7vbgb5cqmg, 253, 13);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                gm_buf_free(&b310);
                                if (gm_pf1m4b8q4e78(cx, gm_st3ja0nqi37bv, 1, gm_srcgr7vbgb5cqmg, 253, 13)) {
                                    goto gm_lad;
                                }
                                gm_buf b312 = {0};
                                gm_format_spec(&b312, &gm_ty6groq37ram, ((uint8_t *)&t304), &(gm_spec){32, 1, 0, 0, 0, 0, 5u, -1});
                                if (b312.len != 0) {
                                    gm_b16_8 t313;
                                    GM_ST(void *, (uint8_t *)&t313, (void *)(b312.data));
                                    GM_ST(uintptr_t, (uint8_t *)&t313 + 8, (uintptr_t)(b312.len));
                                    gm_pfmaojsuds6a(cx, t313, gm_srcgr7vbgb5cqmg, 253, 13);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                gm_buf_free(&b312);
                                if (gm_pf1m4b8q4e78(cx, gm_s3p0rbs9hc3lg, 1, gm_srcgr7vbgb5cqmg, 253, 13)) {
                                    goto gm_lad;
                                }
                                gm_buf b314 = {0};
                                gm_format_spec(&b314, &gm_tybihgc69jv3, ((uint8_t *)&t309), &(gm_spec){32, 2, 0, 0, 0, 0, 6u, -1});
                                if (b314.len != 0) {
                                    gm_b16_8 t315;
                                    GM_ST(void *, (uint8_t *)&t315, (void *)(b314.data));
                                    GM_ST(uintptr_t, (uint8_t *)&t315 + 8, (uintptr_t)(b314.len));
                                    gm_pfmaojsuds6a(cx, t315, gm_srcgr7vbgb5cqmg, 253, 13);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                gm_buf_free(&b314);
                                if (gm_pf1m4b8q4e78(cx, gm_sofs2uc27fjvk, 2, gm_srcgr7vbgb5cqmg, 253, 13)) {
                                    goto gm_lad;
                                }
                                goto gm_lb28;
                            }
gm_lb29:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 245, 9);
                        }
gm_lb28:;
                    }
gm_lb27:;
                    uint64_t t316 = gm_l34;
                    uint64_t t317 = (uint64_t)((uint64_t)t316 + (uint64_t)((uint64_t)1ULL));
                    gm_l34 = t317;
                }
            }
gm_lb25:;
            gm_b16_8 t318;
            GM_ST(void *, (uint8_t *)&t318, (void *)(gm_suc2pvoh9ktdi));
            GM_ST(uintptr_t, (uint8_t *)&t318 + 8, (uintptr_t)(5));
            uint64_t t319 = gm_l25;
            gm_b16_8 t320 = gm_f_pad_o3a3nuu_sso7d0d((void *)NULL, cx, NULL, t318, t319);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t321 = gm_l31;
            uint64_t t322 = gm_l32;
            uint64_t t323 = gm_l31;
            uint64_t t324 = gm_l32;
            double t325 = gm_f_percent_ie1duk3(t323, t324);
            gm_tidu2er0d7h95 t326;
            GM_ST(double, ((uint8_t *)&t326 + 0), t325);
            gm_b16_8 t327 = gm_f_format_01jvudh_sso7d0d((void *)NULL, cx, NULL, t326);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (gm_pf1m4b8q4e78(cx, gm_sgankvlme129s, 2, gm_srcgr7vbgb5cqmg, 255, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t320) + 8) != 0 && gm_pf1m4b8q4e78(cx, GM_LD(void *, ((uint8_t *)&t320)), GM_LD(uintptr_t, ((uint8_t *)&t320) + 8), gm_srcgr7vbgb5cqmg, 255, 9))) {
                goto gm_lad;
            }
            if (gm_pf1m4b8q4e78(cx, gm_s3p0rbs9hc3lg, 1, gm_srcgr7vbgb5cqmg, 255, 9)) {
                goto gm_lad;
            }
            gm_buf b328 = {0};
            gm_format_spec(&b328, &gm_ty6groq37ram, ((uint8_t *)&t321), &(gm_spec){32, 2, 0, 0, 0, 0, 5u, -1});
            if (b328.len != 0) {
                gm_b16_8 t329;
                GM_ST(void *, (uint8_t *)&t329, (void *)(b328.data));
                GM_ST(uintptr_t, (uint8_t *)&t329 + 8, (uintptr_t)(b328.len));
                gm_pfmaojsuds6a(cx, t329, gm_srcgr7vbgb5cqmg, 255, 9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_buf_free(&b328);
            if (gm_pf1m4b8q4e78(cx, gm_st3ja0nqi37bv, 1, gm_srcgr7vbgb5cqmg, 255, 9)) {
                goto gm_lad;
            }
            gm_buf b330 = {0};
            gm_format_spec(&b330, &gm_ty6groq37ram, ((uint8_t *)&t322), &(gm_spec){32, 1, 0, 0, 0, 0, 5u, -1});
            if (b330.len != 0) {
                gm_b16_8 t331;
                GM_ST(void *, (uint8_t *)&t331, (void *)(b330.data));
                GM_ST(uintptr_t, (uint8_t *)&t331 + 8, (uintptr_t)(b330.len));
                gm_pfmaojsuds6a(cx, t331, gm_srcgr7vbgb5cqmg, 255, 9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_buf_free(&b330);
            if (gm_pf1m4b8q4e78(cx, gm_s3p0rbs9hc3lg, 1, gm_srcgr7vbgb5cqmg, 255, 9)) {
                goto gm_lad;
            }
            gm_buf b332 = {0};
            gm_format_spec(&b332, &gm_tybihgc69jv3, ((uint8_t *)&t327), &(gm_spec){32, 2, 0, 0, 0, 0, 6u, -1});
            if (b332.len != 0) {
                gm_b16_8 t333;
                GM_ST(void *, (uint8_t *)&t333, (void *)(b332.data));
                GM_ST(uintptr_t, (uint8_t *)&t333 + 8, (uintptr_t)(b332.len));
                gm_pfmaojsuds6a(cx, t333, gm_srcgr7vbgb5cqmg, 255, 9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_buf_free(&b332);
            if (gm_pf1m4b8q4e78(cx, gm_sofs2uc27fjvk, 2, gm_srcgr7vbgb5cqmg, 255, 9)) {
                goto gm_lad;
            }
        }
    }
    {
        uint8_t t334 = (uint8_t)((((uint8_t *)a4))[16] != 0);
        if (t334) {
            gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)a4));
            gm_l42 = t335;
        } else {
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
        gm_trqfvmjtt4sij t336;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t336, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l43 = t336;
        gm_b16_8 t337 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
        gm_l44 = t337;
        gm_l45 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t338 = gm_l45;
                uint64_t t339 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                uint8_t t340 = (t338 < t339);
                if (!t340) {
                    goto gm_lb35;
                }
                {
                    void * t341 = GM_LD(void *, ((uint8_t *)&gm_l44));
                    uint64_t t342 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                    uint64_t t343 = gm_l45;
                    {
                        {
                            gm_t2lqu8jsj511d t344 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)t341) + (uintptr_t)t343 * 16));
                            gm_l46 = t344;
                            void * t345 = (void *)((uint8_t *)&F.l43);
                            void * t346 = GM_LD(void *, ((uint8_t *)&F.l14));
                            uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                            uint64_t t348 = GM_LD(uint64_t, ((uint8_t *)&gm_l46));
                            if ((uintptr_t)t348 >= (uintptr_t)(t347)) gm_trap_index((uintptr_t)t348, t347, gm_srcgr7vbgb5cqmg, 260, 36);
                            gm_b16_8 t349 = GM_LD(gm_b16_8, (((uint8_t *)t346) + (uintptr_t)t348 * 24));
                            gm_tnpifv20irnph t350;
                            GM_ST(gm_b16_8, ((uint8_t *)&t350 + 0), t349);
                            gm_b0_1 t351 = gm_f_write_lmets0c_sso7d0d((void *)NULL, cx, NULL, t345, t350);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l47 = ((uint64_t)0ULL);
                            void * t352 = GM_LD(void *, ((uint8_t *)&F.l14));
                            uint64_t t353 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                            uint64_t t354 = GM_LD(uint64_t, ((uint8_t *)&gm_l46));
                            uint64_t t355 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                            uint64_t t356 = (uintptr_t)t354;
                            uint64_t t357 = (uintptr_t)t355;
                            if (t356 > t357 || t357 > (uintptr_t)t353) gm_trap_slice(t356, t357, t353, gm_srcgr7vbgb5cqmg, 262, 18);
                            uint64_t t358 = ((uintptr_t)t355) - (uintptr_t)t354;
                            gm_b16_8 t359;
                            GM_ST(void *, (uint8_t *)&t359, (void *)(((uint8_t *)t352 + (uintptr_t)t354 * 24)));
                            GM_ST(uintptr_t, (uint8_t *)&t359 + 8, (uintptr_t)(t358));
                            gm_l48 = t359;
                            gm_l49 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t360 = gm_l49;
                                    uint64_t t361 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                    uint8_t t362 = (t360 < t361);
                                    if (!t362) {
                                        goto gm_lb40;
                                    }
                                    {
                                        void * t363 = GM_LD(void *, ((uint8_t *)&gm_l48));
                                        uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                        uint64_t t365 = gm_l49;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l50), (((uint8_t *)t363) + (uintptr_t)t365 * 24), 24);
                                                void * t366 = (void *)((uint8_t *)&F.l43);
                                                uint32_t t367 = GM_LD(uint32_t, (((uint8_t *)&gm_l50) + 16));
                                                uint32_t t368 = GM_LD(uint32_t, (((uint8_t *)&gm_l50) + 20));
                                                gm_tcc1rq4n1avb2 t369;
                                                GM_ST(uint32_t, ((uint8_t *)&t369 + 0), t367);
                                                GM_ST(uint32_t, ((uint8_t *)&t369 + 4), t368);
                                                gm_b0_1 t370 = gm_f_write_erog63d_sso7d0d((void *)NULL, cx, NULL, t366, t369);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint32_t t371 = GM_LD(uint32_t, (((uint8_t *)&gm_l50) + 20));
                                                uint8_t t372 = (t371 > ((uint32_t)0ULL));
                                                if (t372) {
                                                    uint64_t t373 = gm_l47;
                                                    uint64_t r374; bool o375 = __builtin_add_overflow(t373, ((uint64_t)1ULL), &r374);
                                                    if (o375) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 264, 29);
                                                    uint64_t t376 = r374;
                                                    gm_l47 = t376;
                                                }
                                                goto gm_lb43;
                                            }
gm_lb44:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 262, 9);
                                        }
gm_lb43:;
                                    }
gm_lb42:;
                                    uint64_t t377 = gm_l49;
                                    uint64_t t378 = (uint64_t)((uint64_t)t377 + (uint64_t)((uint64_t)1ULL));
                                    gm_l49 = t378;
                                }
                            }
gm_lb40:;
                            void * t379 = (void *)((uint8_t *)&F.l43);
                            uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                            uint64_t t381 = GM_LD(uint64_t, ((uint8_t *)&gm_l46));
                            uint64_t x384 = t380;
                            uint64_t r382 = (uint64_t)(x384 - t381); bool o383 = r382 > x384;
                            if (o383) gm_trap("integer overflow in `-`", gm_srcgr7vbgb5cqmg, 266, 53);
                            uint64_t t385 = r382;
                            uint64_t t386 = gm_l47;
                            gm_t2lqu8jsj511d t387;
                            GM_ST(uint64_t, ((uint8_t *)&t387 + 0), t385);
                            GM_ST(uint64_t, ((uint8_t *)&t387 + 8), t386);
                            gm_b0_1 t388 = gm_f_write_l7mh821_sso7d0d((void *)NULL, cx, NULL, t379, t387);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb38;
                        }
gm_lb39:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 259, 5);
                    }
gm_lb38:;
                }
gm_lb37:;
                uint64_t t389 = gm_l45;
                uint64_t t390 = (uint64_t)((uint64_t)t389 + (uint64_t)((uint64_t)1ULL));
                gm_l45 = t390;
            }
        }
gm_lb35:;
    }
    {
        gm_b16_8 t391 = gm_l42;
        gm_b16_8 t392 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
        gm_b16_8 t393 = GM_LD(gm_b16_8, ((uint8_t *)&t392));
        gm_ttln0d0hd70en t394 = gm_f_write_all_o8ucaji((void *)NULL, cx, NULL, t391, t393);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l59 = t394;
        uint8_t t395 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
        if (t395) {
        } else {
            gm_toe5fmr3vvf4d t396 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l59) + 4));
            gm_l51 = t396;
            gm_b16_8 t397 = gm_l42;
            gm_toe5fmr3vvf4d t398 = gm_l51;
            gm_b16_8 t399 = gm_f_describe_50denkn(t398);
            if (gm_pf454qfrpt6r(cx, gm_s7r1917rmmif7, 20, gm_srcgr7vbgb5cqmg, 269, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t397) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t397)), GM_LD(uintptr_t, ((uint8_t *)&t397) + 8), gm_srcgr7vbgb5cqmg, 269, 9))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_slgmqgkioa4u6, 2, gm_srcgr7vbgb5cqmg, 269, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t399) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t399)), GM_LD(uintptr_t, ((uint8_t *)&t399) + 8), gm_srcgr7vbgb5cqmg, 269, 9))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcgr7vbgb5cqmg, 269, 9)) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)0);
            goto gm_fret;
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
extern __attribute__((aligned(4))) uint8_t gm_f_fn_a0jiaab(void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_lurspl8(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jla4pqb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_jla4pqb F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* l */
    uint32_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 238u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tssfa0col9q01 gm_l3;
    {
        {
            gm_b16_8 t7 = gm_l0;
            gm_l1 = t7;
            gm_b16_8 t8 = gm_l1;
            gm_b16_8 t9 = gm_f_trim_fdrfe6i(t8);
            gm_f_parse_int_i2lnj6n((void *)&gm_l3, t9);
            uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
            if (t10) {
                uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 8));
                gm_l2 = t11;
            } else {
                gm_l2 = ((uint32_t)0ULL);
            }
            {
                for (;;) {
                    void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l0));
                    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 8));
                    uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l2));
                    uint8_t t15 = (t13 <= t14);
                    if (!t15) {
                        goto gm_lb3;
                    }
                    {
                        void * t16 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l0));
                        gm_b0_1 t17 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t16, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb5:;
                }
            }
gm_lb3:;
            void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l0));
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t18) + 8));
            uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l2));
            if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcgr7vbgb5cqmg, 164, 9);
            void * t22 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l0));
            void * t23 = GM_LD(void *, ((uint8_t *)t22));
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
            uint64_t t25 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l2));
            if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcgr7vbgb5cqmg, 164, 21);
            uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)t23) + (uintptr_t)t25 * 4));
            uint32_t t27 = gm_l2;
            uint32_t t28 = (uint32_t)((uint32_t)t26 + (uint32_t)t27);
            GM_ST(uint32_t, (((uint8_t *)t19) + (uintptr_t)t21 * 4), t28);
            uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l2));
            uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
            if (o31) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 165, 9);
            uint64_t t32 = r30;
            GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l2), t32);
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 161, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jla4pqb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_jla4pqb F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* l */
    uint32_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 238u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tssfa0col9q01 gm_l3;
    {
        {
            gm_b16_8 t7 = gm_l0;
            gm_l1 = t7;
            gm_b16_8 t8 = gm_l1;
            gm_b16_8 t9 = gm_f_trim_fdrfe6i(t8);
            gm_f_parse_int_i2lnj6n((void *)&gm_l3, t9);
            uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
            if (t10) {
                uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 8));
                gm_l2 = t11;
            } else {
                gm_l2 = ((uint32_t)0ULL);
            }
            {
                for (;;) {
                    void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l0));
                    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 8));
                    uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l2));
                    uint8_t t15 = (t13 <= t14);
                    if (!t15) {
                        goto gm_lb3;
                    }
                    {
                        void * t16 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l0));
                        gm_b0_1 t17 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t16, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb5:;
                }
            }
gm_lb3:;
            void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l0));
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t18) + 8));
            uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l2));
            if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcgr7vbgb5cqmg, 164, 9);
            void * t22 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l0));
            void * t23 = GM_LD(void *, ((uint8_t *)t22));
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
            uint64_t t25 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l2));
            if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcgr7vbgb5cqmg, 164, 21);
            uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)t23) + (uintptr_t)t25 * 4));
            uint32_t t27 = gm_l2;
            uint32_t t28 = (uint32_t)((uint32_t)t26 + (uint32_t)t27);
            GM_ST(uint32_t, (((uint8_t *)t19) + (uintptr_t)t21 * 4), t28);
            uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l2));
            uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
            if (o31) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 165, 9);
            uint64_t t32 = r30;
            GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_add_counts_hprtdd9 *)((&F.h)->up))->l2), t32);
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 161, 5);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vnrhqrs(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) void gm_f_instrument_mk8clvl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_instrument_mk8clvl F;
    void * gm_l0; /* s */
    void * gm_l1; /* scope */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* f */
    void * gm_l7; /* body */
    gm_tl874t2atnlh3 gm_l8; /* span */
    uint32_t gm_l9; /* id */
    void * gm_l10; /* old */
    void * gm_l12; /* block */
    GM_STACK_CHECK(&F, 1855u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdgfduqjheqdm gm_l13;
    void * gm_l14;
    uint8_t gm_l15;
    gm_t9805qtonbsag gm_l16;
    {
        void * t22 = gm_l0;
        void * t23 = gm_l1;
        gm_ti1pf1a08scv7 t24;
        gm_f_hash_map_vqsve4u((void *)&t24, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t25;
        gm_f_hash_map_70470jk((void *)&t25, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t26;
        gm_f_list_1qnmubu((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tin97tt4ud0s1 t27;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t27 + 0), t26);
        gm_ttcf5g8dr4l64 t28;
        GM_ST(void *, ((uint8_t *)&t28 + 0), t22);
        GM_ST(void *, ((uint8_t *)&t28 + 8), t23);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t28 + 16), t24);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t28 + 80), t25);
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&t28 + 144), t27);
        F.l2 = t28;
    }
    {
        void * t29 = gm_l0;
        gm_f_counted_fns_j3p4pgn((void *)&F.l3, (void *)NULL, cx, NULL, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l5 = ((uint64_t)0ULL);
    void * t30 = gm_l0;
    uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t30) + 456) + 8));
    gm_l4 = t31;
    {
        {
            uint64_t t32 = gm_l5;
            uint64_t t33 = gm_l4;
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb11;
            }
            uint64_t t35 = (uint64_t)((uint64_t)t33 - (uint64_t)((uint64_t)1ULL));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb11;
            }
            for (;;) {
                uint64_t t38 = gm_l5;
                uint64_t t39 = gm_l4;
                uint8_t t40 = (t38 < t39);
                if (!t40) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t41 = gm_l5;
                            gm_l6 = t41;
                            void * t42 = GM_LD(void *, ((uint8_t *)&F.l3));
                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                            uint64_t t44 = gm_l6;
                            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t42) + (uintptr_t)t44 * 1));
                            uint8_t t46 = (uint8_t)!t45;
                            if (t46) {
                                goto gm_lb12;
                            }
                            void * t47 = gm_l0;
                            uint64_t t48 = gm_l6;
                            if (!((uint64_t)(t48) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr7vbgb5cqmg, 56, 26);
                            uint32_t t49 = (uint32_t)t48;
                            gm_f_def_of_m512sbu((void *)&gm_l13, t47, t49);
                            void * t50 = GM_LD(void *, (((uint8_t *)&gm_l13) + 40));
                            gm_l14 = t50;
                            uint8_t t51 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                            if (t51) {
                                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                gm_l7 = t52;
                            } else {
                                goto gm_lb12;
                            }
                            void * t53 = gm_l7;
                            {
                                {
                                    uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t53) + 8) + 0));
                                    uint8_t t55 = (uint8_t)(t54 == ((uint8_t)47ULL));
                                    if (!t55) {
                                        goto gm_lb16;
                                    }
                                    gm_l15 = ((uint8_t)0);
                                    goto gm_lb15;
                                }
gm_lb16:;
                                {
                                    gm_l15 = ((uint8_t)1);
                                    goto gm_lb15;
                                }
gm_lb17:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 57, 12);
                            }
gm_lb15:;
                            uint8_t t56 = gm_l15;
                            if (t56) {
                                void * t57 = gm_l7;
                                gm_tl874t2atnlh3 t58 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t57) + 72));
                                gm_l8 = t58;
                                {
                                    {
                                        void * t59 = (void *)((uint8_t *)&F.l2);
                                        gm_tl874t2atnlh3 t60 = gm_l8;
                                        gm_t9805qtonbsag t61 = gm_f_point_8frh2ab((void *)NULL, cx, NULL, t59, t60);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l16 = t61;
                                        uint8_t t62 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                                        if (!t62) {
                                            goto gm_lb19;
                                        }
                                        uint32_t t63 = GM_LD(uint32_t, ((uint8_t *)&gm_l16));
                                        gm_l9 = t63;
                                        {
                                            void * t64 = gm_l7;
                                            gm_t88rcucg1b7uk t65 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t64));
                                            void * t66 = gm_l7;
                                            gm_tl874t2atnlh3 t67 = gm_l8;
                                            void * t68 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t65, &(*(gm_t2utdmquh0c0o *)(((uint8_t *)t66) + 8)), t67);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l10 = t68;
                                        }
                                        {
                                            gm_trqfvmjtt4sij t69;
                                            gm_f_list_ir0h3tc_2((void *)&t69, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.l11 = t69;
                                        }
                                        {
                                            void * t70 = (void *)((uint8_t *)&F.l11);
                                            void * t71 = gm_l0;
                                            uint32_t t72 = gm_l9;
                                            gm_tl874t2atnlh3 t73 = gm_l8;
                                            gm_trcmmd12cefb1 t74;
                                            gm_f_cover_stmt_bp29hrl((void *)&t74, (void *)NULL, cx, NULL, t71, t72, t73);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t75 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t70, &t74);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        {
                                            gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                                            void * t77 = gm_l10;
                                            gm_tl874t2atnlh3 t78 = gm_l8;
                                            gm_tgabaikr08mjg t79;
                                            GM_ST(uint32_t, (uint8_t *)&t79 + 36, 0);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t76);
                                            GM_ST(void *, ((uint8_t *)&t79 + 16), t77);
                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t79 + 24), t78);
                                            void * t80 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t79, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kckpb326dr0)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l12 = t80;
                                        }
                                        {
                                            void * t81 = gm_l7;
                                            void * t82 = gm_l7;
                                            gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t82));
                                            void * t84 = gm_l12;
                                            gm_tl874t2atnlh3 t85 = gm_l8;
                                            gm_t2utdmquh0c0o t86;
                                            memset(&t86, 0, sizeof t86);
                                            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)47ULL));
                                            GM_ST(void *, ((uint8_t *)&t86 + 8), t84);
                                            gm_tu9od693vb52r t87;
                                            GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t87 + 84, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t87 + 0), t83);
                                            GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t87 + 8), t86);
                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t87 + 72), t85);
                                            GM_ST(gm_tu9od693vb52r, ((uint8_t *)t81), t87);
                                        }
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                }
gm_lb18:;
                            }
                            void * t88 = (void *)((uint8_t *)&F.l2);
                            void * t89 = gm_l7;
                            gm_b0_1 t90 = gm_f_visit_mnqi05r((void *)NULL, cx, NULL, t88, t89);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 54, 5);
                    }
gm_lb13:;
                }
gm_lb12:;
                uint64_t t91 = gm_l5;
                uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t92;
            }
        }
gm_lb11:;
        for (;;) {
            uint64_t t93 = gm_l5;
            uint64_t t94 = gm_l4;
            uint8_t t95 = (t93 < t94);
            if (!t95) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t96 = gm_l5;
                        gm_l6 = t96;
                        void * t97 = GM_LD(void *, ((uint8_t *)&F.l3));
                        uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                        uint64_t t99 = gm_l6;
                        if ((uintptr_t)t99 >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)t99, t98, gm_srcgr7vbgb5cqmg, 55, 16);
                        uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)t97) + (uintptr_t)t99 * 1));
                        uint8_t t101 = (uint8_t)!t100;
                        if (t101) {
                            goto gm_lb3;
                        }
                        void * t102 = gm_l0;
                        uint64_t t103 = gm_l6;
                        if (!((uint64_t)(t103) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr7vbgb5cqmg, 56, 26);
                        uint32_t t104 = (uint32_t)t103;
                        gm_f_def_of_m512sbu((void *)&gm_l13, t102, t104);
                        void * t105 = GM_LD(void *, (((uint8_t *)&gm_l13) + 40));
                        gm_l14 = t105;
                        uint8_t t106 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                        if (t106) {
                            void * t107 = GM_LD(void *, ((uint8_t *)&gm_l14));
                            gm_l7 = t107;
                        } else {
                            goto gm_lb3;
                        }
                        void * t108 = gm_l7;
                        {
                            {
                                uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)t108) + 8) + 0));
                                uint8_t t110 = (uint8_t)(t109 == ((uint8_t)47ULL));
                                if (!t110) {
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
                            gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 57, 12);
                        }
gm_lb6:;
                        uint8_t t111 = gm_l15;
                        if (t111) {
                            void * t112 = gm_l7;
                            gm_tl874t2atnlh3 t113 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t112) + 72));
                            gm_l8 = t113;
                            {
                                {
                                    void * t114 = (void *)((uint8_t *)&F.l2);
                                    gm_tl874t2atnlh3 t115 = gm_l8;
                                    gm_t9805qtonbsag t116 = gm_f_point_8frh2ab((void *)NULL, cx, NULL, t114, t115);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l16 = t116;
                                    uint8_t t117 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                                    if (!t117) {
                                        goto gm_lb10;
                                    }
                                    uint32_t t118 = GM_LD(uint32_t, ((uint8_t *)&gm_l16));
                                    gm_l9 = t118;
                                    {
                                        void * t119 = gm_l7;
                                        gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t119));
                                        void * t121 = gm_l7;
                                        gm_tl874t2atnlh3 t122 = gm_l8;
                                        void * t123 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t120, &(*(gm_t2utdmquh0c0o *)(((uint8_t *)t121) + 8)), t122);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l10 = t123;
                                    }
                                    {
                                        gm_trqfvmjtt4sij t124;
                                        gm_f_list_ir0h3tc_2((void *)&t124, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l11 = t124;
                                    }
                                    {
                                        void * t125 = (void *)((uint8_t *)&F.l11);
                                        void * t126 = gm_l0;
                                        uint32_t t127 = gm_l9;
                                        gm_tl874t2atnlh3 t128 = gm_l8;
                                        gm_trcmmd12cefb1 t129;
                                        gm_f_cover_stmt_bp29hrl((void *)&t129, (void *)NULL, cx, NULL, t126, t127, t128);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t130 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t125, &t129);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                                        void * t132 = gm_l10;
                                        gm_tl874t2atnlh3 t133 = gm_l8;
                                        gm_tgabaikr08mjg t134;
                                        GM_ST(uint32_t, (uint8_t *)&t134 + 36, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 0), t131);
                                        GM_ST(void *, ((uint8_t *)&t134 + 16), t132);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t134 + 24), t133);
                                        void * t135 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t134, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kckpb326dr0)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l12 = t135;
                                    }
                                    {
                                        void * t136 = gm_l7;
                                        void * t137 = gm_l7;
                                        gm_t88rcucg1b7uk t138 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t137));
                                        void * t139 = gm_l12;
                                        gm_tl874t2atnlh3 t140 = gm_l8;
                                        gm_t2utdmquh0c0o t141;
                                        memset(&t141, 0, sizeof t141);
                                        GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)47ULL));
                                        GM_ST(void *, ((uint8_t *)&t141 + 8), t139);
                                        gm_tu9od693vb52r t142;
                                        GM_ST(uint32_t, (uint8_t *)&t142 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t142 + 84, 0);
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t142 + 0), t138);
                                        GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t142 + 8), t141);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t142 + 72), t140);
                                        GM_ST(gm_tu9od693vb52r, ((uint8_t *)t136), t142);
                                    }
                                    goto gm_lb9;
                                }
gm_lb10:;
                            }
gm_lb9:;
                        }
                        void * t143 = (void *)((uint8_t *)&F.l2);
                        void * t144 = gm_l7;
                        gm_b0_1 t145 = gm_f_visit_mnqi05r((void *)NULL, cx, NULL, t143, t144);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 54, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t146 = gm_l5;
            uint64_t t147 = (uint64_t)((uint64_t)t146 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t147;
        }
    }
gm_lb1:;
    void * t148 = gm_l0;
    uint64_t t149 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 144) + 8));
    if (!((uint64_t)(t149) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr7vbgb5cqmg, 70, 24);
    uint32_t t150 = (uint32_t)t149;
    GM_ST(uint32_t, (((uint8_t *)t148) + 2552), t150);
    {
        memmove(gm_out, (((uint8_t *)&F.l2) + 144), 40);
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
__attribute__((aligned(4))) void gm_f_instrument_mk8clvl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_instrument_mk8clvl F;
    void * gm_l0; /* s */
    void * gm_l1; /* scope */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* f */
    void * gm_l7; /* body */
    gm_tl874t2atnlh3 gm_l8; /* span */
    uint32_t gm_l9; /* id */
    void * gm_l10; /* old */
    void * gm_l12; /* block */
    GM_STACK_CHECK(&F, 1855u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdgfduqjheqdm gm_l13;
    void * gm_l14;
    uint8_t gm_l15;
    gm_t9805qtonbsag gm_l16;
    {
        void * t22 = gm_l0;
        void * t23 = gm_l1;
        gm_ti1pf1a08scv7 t24;
        gm_f_hash_map_vqsve4u_sso7d0d((void *)&t24, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti1pf1a08scv7 t25;
        gm_f_hash_map_70470jk_sso7d0d((void *)&t25, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t26;
        gm_f_list_1qnmubu_sso7d0d((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tin97tt4ud0s1 t27;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t27 + 0), t26);
        gm_ttcf5g8dr4l64 t28;
        GM_ST(void *, ((uint8_t *)&t28 + 0), t22);
        GM_ST(void *, ((uint8_t *)&t28 + 8), t23);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t28 + 16), t24);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t28 + 80), t25);
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&t28 + 144), t27);
        F.l2 = t28;
    }
    {
        void * t29 = gm_l0;
        gm_f_counted_fns_j3p4pgn_sso7d0d((void *)&F.l3, (void *)NULL, cx, NULL, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l5 = ((uint64_t)0ULL);
    void * t30 = gm_l0;
    uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t30) + 456) + 8));
    gm_l4 = t31;
    {
        {
            uint64_t t32 = gm_l5;
            uint64_t t33 = gm_l4;
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb11;
            }
            uint64_t t35 = (uint64_t)((uint64_t)t33 - (uint64_t)((uint64_t)1ULL));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb11;
            }
            for (;;) {
                uint64_t t38 = gm_l5;
                uint64_t t39 = gm_l4;
                uint8_t t40 = (t38 < t39);
                if (!t40) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t41 = gm_l5;
                            gm_l6 = t41;
                            void * t42 = GM_LD(void *, ((uint8_t *)&F.l3));
                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                            uint64_t t44 = gm_l6;
                            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t42) + (uintptr_t)t44 * 1));
                            uint8_t t46 = (uint8_t)!t45;
                            if (t46) {
                                goto gm_lb12;
                            }
                            void * t47 = gm_l0;
                            uint64_t t48 = gm_l6;
                            if (!((uint64_t)(t48) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr7vbgb5cqmg, 56, 26);
                            uint32_t t49 = (uint32_t)t48;
                            gm_f_def_of_m512sbu((void *)&gm_l13, t47, t49);
                            void * t50 = GM_LD(void *, (((uint8_t *)&gm_l13) + 40));
                            gm_l14 = t50;
                            uint8_t t51 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                            if (t51) {
                                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                gm_l7 = t52;
                            } else {
                                goto gm_lb12;
                            }
                            void * t53 = gm_l7;
                            {
                                {
                                    uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t53) + 8) + 0));
                                    uint8_t t55 = (uint8_t)(t54 == ((uint8_t)47ULL));
                                    if (!t55) {
                                        goto gm_lb16;
                                    }
                                    gm_l15 = ((uint8_t)0);
                                    goto gm_lb15;
                                }
gm_lb16:;
                                {
                                    gm_l15 = ((uint8_t)1);
                                    goto gm_lb15;
                                }
gm_lb17:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 57, 12);
                            }
gm_lb15:;
                            uint8_t t56 = gm_l15;
                            if (t56) {
                                void * t57 = gm_l7;
                                gm_tl874t2atnlh3 t58 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t57) + 72));
                                gm_l8 = t58;
                                {
                                    {
                                        void * t59 = (void *)((uint8_t *)&F.l2);
                                        gm_tl874t2atnlh3 t60 = gm_l8;
                                        gm_t9805qtonbsag t61 = gm_f_point_8frh2ab_sso7d0d((void *)NULL, cx, NULL, t59, t60);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l16 = t61;
                                        uint8_t t62 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                                        if (!t62) {
                                            goto gm_lb19;
                                        }
                                        uint32_t t63 = GM_LD(uint32_t, ((uint8_t *)&gm_l16));
                                        gm_l9 = t63;
                                        {
                                            void * t64 = gm_l7;
                                            gm_t88rcucg1b7uk t65 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t64));
                                            void * t66 = gm_l7;
                                            gm_tl874t2atnlh3 t67 = gm_l8;
                                            void * t68 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t65, &(*(gm_t2utdmquh0c0o *)(((uint8_t *)t66) + 8)), t67);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l10 = t68;
                                        }
                                        {
                                            gm_trqfvmjtt4sij t69;
                                            gm_f_list_ir0h3tc_2_sso7d0d((void *)&t69, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.l11 = t69;
                                        }
                                        {
                                            void * t70 = (void *)((uint8_t *)&F.l11);
                                            void * t71 = gm_l0;
                                            uint32_t t72 = gm_l9;
                                            gm_tl874t2atnlh3 t73 = gm_l8;
                                            gm_trcmmd12cefb1 t74;
                                            gm_f_cover_stmt_bp29hrl_sso7d0d((void *)&t74, (void *)NULL, cx, NULL, t71, t72, t73);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t75 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t70, &t74);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        {
                                            gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                                            void * t77 = gm_l10;
                                            gm_tl874t2atnlh3 t78 = gm_l8;
                                            gm_tgabaikr08mjg t79;
                                            GM_ST(uint32_t, (uint8_t *)&t79 + 36, 0);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t76);
                                            GM_ST(void *, ((uint8_t *)&t79 + 16), t77);
                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t79 + 24), t78);
                                            void * t80 = gm_f_new_dsbahke_sso7d0d((void *)NULL, cx, NULL, &t79, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kckpb326dr0)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l12 = t80;
                                        }
                                        {
                                            void * t81 = gm_l7;
                                            void * t82 = gm_l7;
                                            gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t82));
                                            void * t84 = gm_l12;
                                            gm_tl874t2atnlh3 t85 = gm_l8;
                                            gm_t2utdmquh0c0o t86;
                                            memset(&t86, 0, sizeof t86);
                                            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)47ULL));
                                            GM_ST(void *, ((uint8_t *)&t86 + 8), t84);
                                            gm_tu9od693vb52r t87;
                                            GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t87 + 84, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t87 + 0), t83);
                                            GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t87 + 8), t86);
                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t87 + 72), t85);
                                            GM_ST(gm_tu9od693vb52r, ((uint8_t *)t81), t87);
                                        }
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                }
gm_lb18:;
                            }
                            void * t88 = (void *)((uint8_t *)&F.l2);
                            void * t89 = gm_l7;
                            gm_b0_1 t90 = gm_f_visit_mnqi05r_sso7d0d((void *)NULL, cx, NULL, t88, t89);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 54, 5);
                    }
gm_lb13:;
                }
gm_lb12:;
                uint64_t t91 = gm_l5;
                uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t92;
            }
        }
gm_lb11:;
        for (;;) {
            uint64_t t93 = gm_l5;
            uint64_t t94 = gm_l4;
            uint8_t t95 = (t93 < t94);
            if (!t95) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t96 = gm_l5;
                        gm_l6 = t96;
                        void * t97 = GM_LD(void *, ((uint8_t *)&F.l3));
                        uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                        uint64_t t99 = gm_l6;
                        if ((uintptr_t)t99 >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)t99, t98, gm_srcgr7vbgb5cqmg, 55, 16);
                        uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)t97) + (uintptr_t)t99 * 1));
                        uint8_t t101 = (uint8_t)!t100;
                        if (t101) {
                            goto gm_lb3;
                        }
                        void * t102 = gm_l0;
                        uint64_t t103 = gm_l6;
                        if (!((uint64_t)(t103) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr7vbgb5cqmg, 56, 26);
                        uint32_t t104 = (uint32_t)t103;
                        gm_f_def_of_m512sbu((void *)&gm_l13, t102, t104);
                        void * t105 = GM_LD(void *, (((uint8_t *)&gm_l13) + 40));
                        gm_l14 = t105;
                        uint8_t t106 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                        if (t106) {
                            void * t107 = GM_LD(void *, ((uint8_t *)&gm_l14));
                            gm_l7 = t107;
                        } else {
                            goto gm_lb3;
                        }
                        void * t108 = gm_l7;
                        {
                            {
                                uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)t108) + 8) + 0));
                                uint8_t t110 = (uint8_t)(t109 == ((uint8_t)47ULL));
                                if (!t110) {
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
                            gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 57, 12);
                        }
gm_lb6:;
                        uint8_t t111 = gm_l15;
                        if (t111) {
                            void * t112 = gm_l7;
                            gm_tl874t2atnlh3 t113 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t112) + 72));
                            gm_l8 = t113;
                            {
                                {
                                    void * t114 = (void *)((uint8_t *)&F.l2);
                                    gm_tl874t2atnlh3 t115 = gm_l8;
                                    gm_t9805qtonbsag t116 = gm_f_point_8frh2ab_sso7d0d((void *)NULL, cx, NULL, t114, t115);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l16 = t116;
                                    uint8_t t117 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                                    if (!t117) {
                                        goto gm_lb10;
                                    }
                                    uint32_t t118 = GM_LD(uint32_t, ((uint8_t *)&gm_l16));
                                    gm_l9 = t118;
                                    {
                                        void * t119 = gm_l7;
                                        gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t119));
                                        void * t121 = gm_l7;
                                        gm_tl874t2atnlh3 t122 = gm_l8;
                                        void * t123 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t120, &(*(gm_t2utdmquh0c0o *)(((uint8_t *)t121) + 8)), t122);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l10 = t123;
                                    }
                                    {
                                        gm_trqfvmjtt4sij t124;
                                        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t124, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l11 = t124;
                                    }
                                    {
                                        void * t125 = (void *)((uint8_t *)&F.l11);
                                        void * t126 = gm_l0;
                                        uint32_t t127 = gm_l9;
                                        gm_tl874t2atnlh3 t128 = gm_l8;
                                        gm_trcmmd12cefb1 t129;
                                        gm_f_cover_stmt_bp29hrl_sso7d0d((void *)&t129, (void *)NULL, cx, NULL, t126, t127, t128);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t130 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t125, &t129);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                                        void * t132 = gm_l10;
                                        gm_tl874t2atnlh3 t133 = gm_l8;
                                        gm_tgabaikr08mjg t134;
                                        GM_ST(uint32_t, (uint8_t *)&t134 + 36, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 0), t131);
                                        GM_ST(void *, ((uint8_t *)&t134 + 16), t132);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t134 + 24), t133);
                                        void * t135 = gm_f_new_dsbahke_sso7d0d((void *)NULL, cx, NULL, &t134, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kckpb326dr0)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l12 = t135;
                                    }
                                    {
                                        void * t136 = gm_l7;
                                        void * t137 = gm_l7;
                                        gm_t88rcucg1b7uk t138 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t137));
                                        void * t139 = gm_l12;
                                        gm_tl874t2atnlh3 t140 = gm_l8;
                                        gm_t2utdmquh0c0o t141;
                                        memset(&t141, 0, sizeof t141);
                                        GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)47ULL));
                                        GM_ST(void *, ((uint8_t *)&t141 + 8), t139);
                                        gm_tu9od693vb52r t142;
                                        GM_ST(uint32_t, (uint8_t *)&t142 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t142 + 84, 0);
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t142 + 0), t138);
                                        GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t142 + 8), t141);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t142 + 72), t140);
                                        GM_ST(gm_tu9od693vb52r, ((uint8_t *)t136), t142);
                                    }
                                    goto gm_lb9;
                                }
gm_lb10:;
                            }
gm_lb9:;
                        }
                        void * t143 = (void *)((uint8_t *)&F.l2);
                        void * t144 = gm_l7;
                        gm_b0_1 t145 = gm_f_visit_mnqi05r_sso7d0d((void *)NULL, cx, NULL, t143, t144);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 54, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t146 = gm_l5;
            uint64_t t147 = (uint64_t)((uint64_t)t146 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t147;
        }
    }
gm_lb1:;
    void * t148 = gm_l0;
    uint64_t t149 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 144) + 8));
    if (!((uint64_t)(t149) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr7vbgb5cqmg, 70, 24);
    uint32_t t150 = (uint32_t)t149;
    GM_ST(uint32_t, (((uint8_t *)t148) + 2552), t150);
    {
        memmove(gm_out, (((uint8_t *)&F.l2) + 144), 40);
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
extern __attribute__((aligned(4))) uint8_t gm_f_is_test_208r6bt(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_pad_o3a3nuu(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_pad_o3a3nuu F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* width */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    void * t8 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t9 = gm_l0;
    gm_b0_1 t10 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = gm_l0;
    uint64_t t12 = gm_f_chars_232hkk6(t11);
    gm_l4 = t12;
    uint64_t t13 = gm_l1;
    gm_l3 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l4;
            uint64_t t15 = gm_l3;
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t17 = (void *)((uint8_t *)&F.l2);
                        gm_b0_1 t18 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t17, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 187, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l4;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t20;
        }
    }
gm_lb1:;
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_pad_o3a3nuu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_pad_o3a3nuu F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* width */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    void * t8 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t9 = gm_l0;
    gm_b0_1 t10 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = gm_l0;
    uint64_t t12 = gm_f_chars_232hkk6(t11);
    gm_l4 = t12;
    uint64_t t13 = gm_l1;
    gm_l3 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l4;
            uint64_t t15 = gm_l3;
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t17 = (void *)((uint8_t *)&F.l2);
                        gm_b0_1 t18 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t17, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 187, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l4;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t20;
        }
    }
gm_lb1:;
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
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
extern __attribute__((aligned(4))) double gm_f_percent_ie1duk3(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_point_8frh2ab(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_point_8frh2ab F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* path */
    gm_b16_8 gm_l3; /* canon */
    uint8_t gm_l4; /* yes */
    uint8_t gm_l5; /* inside */
    uint32_t gm_l6; /* line */
    gm_tcc1rq4n1avb2 gm_l7; /* key */
    uint32_t gm_l8; /* id */
    uint32_t gm_l9; /* id */
    GM_STACK_CHECK(&F, 608u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l10;
    uint8_t gm_l11;
    gm_tcc1rq4n1avb2 gm_l12;
    gm_t9805qtonbsag gm_l13;
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t6 = (gm_eqff85ac10o3(((uint8_t *)&t4), ((uint8_t *)&t5)));
    if (t6) {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 80);
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    gm_tqs5p4n2tq19v t11 = gm_f_get_dk5gh28(t9, t10);
    gm_l10 = t11;
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l10))[1] != 0);
    if (t12) {
        uint8_t t13 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
        gm_l5 = t13;
    } else {
        void * t14 = gm_l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        void * t16 = GM_LD(void *, ((uint8_t *)t15));
        void * t17 = GM_LD(void *, ((uint8_t *)t16));
        uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        void * t19 = gm_f_file_o15fqku(t17, t18);
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)t19));
        gm_l2 = t20;
        gm_b16_8 t21 = gm_l2;
        gm_b16_8 t22 = gm_f_canonical_path_q6lq4b6((void *)NULL, cx, NULL, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t22;
        gm_b16_8 t23 = gm_l3;
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 8));
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)t25));
        uint8_t t27 = gm_f_under_rb6c23o((void *)NULL, cx, NULL, t23, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t27) {
            gm_b16_8 t28 = gm_l3;
            void * t29 = gm_l0;
            void * t30 = GM_LD(void *, (((uint8_t *)t29) + 8));
            gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 16));
            uint8_t t32 = gm_f_under_rb6c23o((void *)NULL, cx, NULL, t28, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t33 = (uint8_t)!t32;
            gm_l11 = t33;
        } else {
            gm_l11 = ((uint8_t)0);
        }
        uint8_t t34 = gm_l11;
        gm_l4 = t34;
        void * t35 = gm_l0;
        void * t36 = (void *)(((uint8_t *)t35) + 80);
        uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint8_t t38 = gm_l4;
        gm_b0_1 t39 = gm_f_put_v6g5pup((void *)NULL, cx, NULL, t36, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t40 = gm_l4;
        gm_l5 = t40;
    }
    uint8_t t41 = gm_l5;
    gm_l5 = t41;
    uint8_t t42 = gm_l5;
    uint8_t t43 = (uint8_t)!t42;
    if (t43) {
        gm_t9805qtonbsag t44;
        memset(&t44, 0, sizeof t44);
        F.ret = t44;
        goto gm_fret;
    }
    void * t45 = gm_l0;
    void * t46 = GM_LD(void *, ((uint8_t *)t45));
    void * t47 = GM_LD(void *, ((uint8_t *)t46));
    void * t48 = GM_LD(void *, ((uint8_t *)t47));
    uint32_t t49 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t50 = gm_f_file_o15fqku(t48, t49);
    uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t52 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t50, t51));
    gm_l12 = t52;
    uint32_t t53 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
    gm_l6 = t53;
    uint32_t t54 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint32_t t55 = gm_l6;
    gm_tcc1rq4n1avb2 t56;
    GM_ST(uint32_t, ((uint8_t *)&t56 + 0), t54);
    GM_ST(uint32_t, ((uint8_t *)&t56 + 4), t55);
    gm_l7 = t56;
    {
        {
            void * t57 = gm_l0;
            void * t58 = (void *)(((uint8_t *)t57) + 16);
            gm_tcc1rq4n1avb2 t59 = gm_l7;
            gm_t9805qtonbsag t60 = gm_f_get_78dnvqp(t58, t59);
            gm_l13 = t60;
            uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l13))[4] != 0);
            if (!t61) {
                goto gm_lb2;
            }
            uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)&gm_l13));
            gm_l8 = t62;
            uint32_t t63 = gm_l8;
            gm_t9805qtonbsag t64;
            GM_ST(uint8_t, (uint8_t *)&t64 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t64 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t64), t63);
            ((uint8_t *)&t64)[4] = 1;
            F.ret = t64;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t65 = gm_l0;
    uint64_t t66 = GM_LD(uint64_t, ((((uint8_t *)t65) + 144) + 8));
    if (!((uint64_t)(t66) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr7vbgb5cqmg, 114, 11);
    uint32_t t67 = (uint32_t)t66;
    gm_l9 = t67;
    void * t68 = gm_l0;
    void * t69 = (void *)(((uint8_t *)t68) + 144);
    uint32_t t70 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint32_t t71 = gm_l6;
    gm_tcc1rq4n1avb2 t72;
    GM_ST(uint32_t, ((uint8_t *)&t72 + 0), t70);
    GM_ST(uint32_t, ((uint8_t *)&t72 + 4), t71);
    gm_b0_1 t73 = gm_f_push_lstf2b8((void *)NULL, cx, NULL, t69, t72);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t74 = gm_l0;
    void * t75 = (void *)(((uint8_t *)t74) + 16);
    gm_tcc1rq4n1avb2 t76 = gm_l7;
    uint32_t t77 = gm_l9;
    gm_b0_1 t78 = gm_f_put_a7l7vun((void *)NULL, cx, NULL, t75, t76, t77);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t79 = gm_l9;
    gm_t9805qtonbsag t80;
    GM_ST(uint8_t, (uint8_t *)&t80 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t80 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t80), t79);
    ((uint8_t *)&t80)[4] = 1;
    F.ret = t80;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_point_8frh2ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_point_8frh2ab F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* path */
    gm_b16_8 gm_l3; /* canon */
    uint8_t gm_l4; /* yes */
    uint8_t gm_l5; /* inside */
    uint32_t gm_l6; /* line */
    gm_tcc1rq4n1avb2 gm_l7; /* key */
    uint32_t gm_l8; /* id */
    uint32_t gm_l9; /* id */
    GM_STACK_CHECK(&F, 608u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l10;
    uint8_t gm_l11;
    gm_tcc1rq4n1avb2 gm_l12;
    gm_t9805qtonbsag gm_l13;
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t6 = (gm_eqff85ac10o3(((uint8_t *)&t4), ((uint8_t *)&t5)));
    if (t6) {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 80);
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    gm_tqs5p4n2tq19v t11 = gm_f_get_dk5gh28(t9, t10);
    gm_l10 = t11;
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l10))[1] != 0);
    if (t12) {
        uint8_t t13 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
        gm_l5 = t13;
    } else {
        void * t14 = gm_l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        void * t16 = GM_LD(void *, ((uint8_t *)t15));
        void * t17 = GM_LD(void *, ((uint8_t *)t16));
        uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        void * t19 = gm_f_file_o15fqku(t17, t18);
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)t19));
        gm_l2 = t20;
        gm_b16_8 t21 = gm_l2;
        gm_b16_8 t22 = gm_f_canonical_path_q6lq4b6_sso7d0d((void *)NULL, cx, NULL, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t22;
        gm_b16_8 t23 = gm_l3;
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 8));
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)t25));
        uint8_t t27 = gm_f_under_rb6c23o_sso7d0d((void *)NULL, cx, NULL, t23, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t27) {
            gm_b16_8 t28 = gm_l3;
            void * t29 = gm_l0;
            void * t30 = GM_LD(void *, (((uint8_t *)t29) + 8));
            gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 16));
            uint8_t t32 = gm_f_under_rb6c23o_sso7d0d((void *)NULL, cx, NULL, t28, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t33 = (uint8_t)!t32;
            gm_l11 = t33;
        } else {
            gm_l11 = ((uint8_t)0);
        }
        uint8_t t34 = gm_l11;
        gm_l4 = t34;
        void * t35 = gm_l0;
        void * t36 = (void *)(((uint8_t *)t35) + 80);
        uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint8_t t38 = gm_l4;
        gm_b0_1 t39 = gm_f_put_v6g5pup_sso7d0d((void *)NULL, cx, NULL, t36, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t40 = gm_l4;
        gm_l5 = t40;
    }
    uint8_t t41 = gm_l5;
    gm_l5 = t41;
    uint8_t t42 = gm_l5;
    uint8_t t43 = (uint8_t)!t42;
    if (t43) {
        gm_t9805qtonbsag t44;
        memset(&t44, 0, sizeof t44);
        F.ret = t44;
        goto gm_fret;
    }
    void * t45 = gm_l0;
    void * t46 = GM_LD(void *, ((uint8_t *)t45));
    void * t47 = GM_LD(void *, ((uint8_t *)t46));
    void * t48 = GM_LD(void *, ((uint8_t *)t47));
    uint32_t t49 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t50 = gm_f_file_o15fqku(t48, t49);
    uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t52 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t50, t51));
    gm_l12 = t52;
    uint32_t t53 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
    gm_l6 = t53;
    uint32_t t54 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint32_t t55 = gm_l6;
    gm_tcc1rq4n1avb2 t56;
    GM_ST(uint32_t, ((uint8_t *)&t56 + 0), t54);
    GM_ST(uint32_t, ((uint8_t *)&t56 + 4), t55);
    gm_l7 = t56;
    {
        {
            void * t57 = gm_l0;
            void * t58 = (void *)(((uint8_t *)t57) + 16);
            gm_tcc1rq4n1avb2 t59 = gm_l7;
            gm_t9805qtonbsag t60 = gm_f_get_78dnvqp(t58, t59);
            gm_l13 = t60;
            uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l13))[4] != 0);
            if (!t61) {
                goto gm_lb2;
            }
            uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)&gm_l13));
            gm_l8 = t62;
            uint32_t t63 = gm_l8;
            gm_t9805qtonbsag t64;
            GM_ST(uint8_t, (uint8_t *)&t64 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t64 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t64), t63);
            ((uint8_t *)&t64)[4] = 1;
            F.ret = t64;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t65 = gm_l0;
    uint64_t t66 = GM_LD(uint64_t, ((((uint8_t *)t65) + 144) + 8));
    if (!((uint64_t)(t66) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr7vbgb5cqmg, 114, 11);
    uint32_t t67 = (uint32_t)t66;
    gm_l9 = t67;
    void * t68 = gm_l0;
    void * t69 = (void *)(((uint8_t *)t68) + 144);
    uint32_t t70 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint32_t t71 = gm_l6;
    gm_tcc1rq4n1avb2 t72;
    GM_ST(uint32_t, ((uint8_t *)&t72 + 0), t70);
    GM_ST(uint32_t, ((uint8_t *)&t72 + 4), t71);
    gm_b0_1 t73 = gm_f_push_lstf2b8_sso7d0d((void *)NULL, cx, NULL, t69, t72);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t74 = gm_l0;
    void * t75 = (void *)(((uint8_t *)t74) + 16);
    gm_tcc1rq4n1avb2 t76 = gm_l7;
    uint32_t t77 = gm_l9;
    gm_b0_1 t78 = gm_f_put_a7l7vun_sso7d0d((void *)NULL, cx, NULL, t75, t76, t77);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t79 = gm_l9;
    gm_t9805qtonbsag t80;
    GM_ST(uint8_t, (uint8_t *)&t80 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t80 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t80), t79);
    ((uint8_t *)&t80)[4] = 1;
    F.ret = t80;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_scope_4n0q0tq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_scope_4n0q0tq F;
    gm_b16_8 gm_l0; /* input */
    gm_b16_8 gm_l1; /* canon */
    gm_b16_8 gm_l2; /* dir */
    gm_b16_8 gm_l3; /* root */
    gm_b16_8 gm_l4; /* std */
    GM_STACK_CHECK(&F, 387u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_canonical_path_q6lq4b6((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t3;
    gm_b16_8 t4 = gm_l1;
    uint8_t t5 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t5) {
        gm_b16_8 t6 = gm_l1;
        gm_l2 = t6;
    } else {
        gm_b16_8 t7 = gm_l1;
        gm_f_parent_lk0iero((void *)&gm_l6, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
        if (t8) {
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
            gm_l5 = t9;
        } else {
            gm_b16_8 t10;
            GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(0));
            gm_l5 = t10;
        }
        gm_b16_8 t11 = gm_l5;
        gm_l2 = t11;
    }
    {
        gm_b16_8 t12 = gm_l2;
        gm_f_find_package_root_fs4fuqj((void *)&gm_l7, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
    if (t13) {
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
        gm_l3 = t14;
    } else {
        gm_b16_8 t15 = gm_l2;
        gm_l3 = t15;
    }
    gm_b16_8 t16 = gm_f_std_root_rbsgjs4((void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t16;
    {
        gm_b16_8 t17 = gm_l3;
        gm_b16_8 t18 = gm_l4;
        gm_b16_8 t19 = gm_f_canonical_path_q6lq4b6((void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6j6smj7qoctu *)gm_out) + 0), t17);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6j6smj7qoctu *)gm_out) + 16), t19);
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
inline __attribute__((aligned(4))) void gm_f_scope_4n0q0tq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_scope_4n0q0tq F;
    gm_b16_8 gm_l0; /* input */
    gm_b16_8 gm_l1; /* canon */
    gm_b16_8 gm_l2; /* dir */
    gm_b16_8 gm_l3; /* root */
    gm_b16_8 gm_l4; /* std */
    GM_STACK_CHECK(&F, 387u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_canonical_path_q6lq4b6_sso7d0d((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t3;
    gm_b16_8 t4 = gm_l1;
    uint8_t t5 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t5) {
        gm_b16_8 t6 = gm_l1;
        gm_l2 = t6;
    } else {
        gm_b16_8 t7 = gm_l1;
        gm_f_parent_lk0iero_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
        if (t8) {
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
            gm_l5 = t9;
        } else {
            gm_b16_8 t10;
            GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(0));
            gm_l5 = t10;
        }
        gm_b16_8 t11 = gm_l5;
        gm_l2 = t11;
    }
    {
        gm_b16_8 t12 = gm_l2;
        gm_f_find_package_root_fs4fuqj_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
    if (t13) {
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
        gm_l3 = t14;
    } else {
        gm_b16_8 t15 = gm_l2;
        gm_l3 = t15;
    }
    gm_b16_8 t16 = gm_f_std_root_rbsgjs4_sso7d0d((void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t16;
    {
        gm_b16_8 t17 = gm_l3;
        gm_b16_8 t18 = gm_l4;
        gm_b16_8 t19 = gm_f_canonical_path_q6lq4b6_sso7d0d((void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6j6smj7qoctu *)gm_out) + 0), t17);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6j6smj7qoctu *)gm_out) + 16), t19);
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
inline __attribute__((aligned(4))) gm_toceffb697p0u gm_f_stmt_span_slh12dn(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stmt_span_slh12dn F;
    gm_trcmmd12cefb1 gm_l0; /* st */
    void * gm_l1; /* x */
    void * gm_l2; /* init */
    void * gm_l3; /* place */
    void * gm_l4; /* value */
    void * gm_l5; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 404u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_toceffb697p0u gm_l6;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint8_t t12 = (uint8_t)(GM_LD(void *, ((((uint8_t *)a0) + 8) + 8)) != 0);
            if (t12) {
                goto gm_lb2;
            }
            gm_toceffb697p0u t13;
            memset(&t13, 0, sizeof t13);
            gm_l6 = t13;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)0ULL));
            if (!t15) {
                goto gm_lb3;
            }
            uint8_t t16 = (uint8_t)(GM_LD(void *, ((((uint8_t *)a0) + 8) + 8)) != 0);
            if (!t16) {
                goto gm_lb3;
            }
            void * t17 = GM_LD(void *, ((((uint8_t *)a0) + 8) + 8));
            gm_l1 = t17;
            void * t18 = gm_l1;
            gm_tl874t2atnlh3 t19 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t18) + 72));
            gm_toceffb697p0u t20;
            GM_ST(uint8_t, (uint8_t *)&t20 + 13, 0);
            GM_ST(uint16_t, (uint8_t *)&t20 + 14, 0);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t20), t19);
            ((uint8_t *)&t20)[12] = 1;
            gm_l6 = t20;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)1ULL));
            if (!t22) {
                goto gm_lb4;
            }
            void * t23 = GM_LD(void *, ((((uint8_t *)a0) + 8) + 16));
            gm_l2 = t23;
            void * t24 = gm_l2;
            gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t24) + 72));
            gm_toceffb697p0u t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 13, 0);
            GM_ST(uint16_t, (uint8_t *)&t26 + 14, 0);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t26), t25);
            ((uint8_t *)&t26)[12] = 1;
            gm_l6 = t26;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)2ULL));
            if (!t28) {
                goto gm_lb5;
            }
            void * t29 = GM_LD(void *, (((uint8_t *)a0) + 8));
            gm_l3 = t29;
            void * t30 = gm_l3;
            gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t30) + 72));
            gm_toceffb697p0u t32;
            GM_ST(uint8_t, (uint8_t *)&t32 + 13, 0);
            GM_ST(uint16_t, (uint8_t *)&t32 + 14, 0);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t32), t31);
            ((uint8_t *)&t32)[12] = 1;
            gm_l6 = t32;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)3ULL));
            if (!t34) {
                goto gm_lb6;
            }
            void * t35 = GM_LD(void *, ((((uint8_t *)a0) + 8) + 16));
            gm_l4 = t35;
            void * t36 = gm_l4;
            gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t36) + 72));
            gm_toceffb697p0u t38;
            GM_ST(uint8_t, (uint8_t *)&t38 + 13, 0);
            GM_ST(uint16_t, (uint8_t *)&t38 + 14, 0);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t38), t37);
            ((uint8_t *)&t38)[12] = 1;
            gm_l6 = t38;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)4ULL));
            if (!t40) {
                goto gm_lb7;
            }
            void * t41 = GM_LD(void *, (((uint8_t *)a0) + 8));
            gm_l5 = t41;
            void * t42 = gm_l5;
            gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t42) + 72));
            gm_toceffb697p0u t44;
            GM_ST(uint8_t, (uint8_t *)&t44 + 13, 0);
            GM_ST(uint16_t, (uint8_t *)&t44 + 14, 0);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t44), t43);
            ((uint8_t *)&t44)[12] = 1;
            gm_l6 = t44;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)5ULL));
            if (!t46) {
                goto gm_lb8;
            }
            gm_toceffb697p0u t47;
            memset(&t47, 0, sizeof t47);
            gm_l6 = t47;
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 145, 50);
    }
gm_lb1:;
    gm_toceffb697p0u t48 = gm_l6;
    F.ret = t48;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_toceffb697p0u gm_f_stmt_span_slh12dn_c(gm_trcmmd12cefb1 a0) { return gm_f_stmt_span_slh12dn(&a0); }
extern __attribute__((aligned(4))) uint8_t gm_f_under_rb6c23o(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) uint8_t gm_f_under_rb6c23o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_visit_mnqi05r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_visit_mnqi05r F;
    void * gm_l1; /* e */
    void * gm_l2; /* b */
    GM_STACK_CHECK(&F, 100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    void * t6 = gm_l1;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)47ULL));
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 8));
            gm_l2 = t9;
            void * t10 = F.l0;
            void * t11 = gm_l2;
            gm_b0_1 t12 = gm_f_block_u0oqu8p((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)49ULL));
            if (!t14) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t6) + 8) + 8), 40);
            void * t15 = F.l0;
            void * t16 = GM_LD(void *, (((uint8_t *)&F.l3) + 24));
            gm_b0_1 t17 = gm_f_block_u0oqu8p((void *)NULL, cx, NULL, t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 121, 5);
    }
gm_lb1:;
    void * t18 = gm_l1;
    gm_closure t19 = ((gm_closure){(void *)gm_f_fn_lurspl8, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t18, t19);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_visit_mnqi05r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_visit_mnqi05r F;
    void * gm_l1; /* e */
    void * gm_l2; /* b */
    GM_STACK_CHECK(&F, 100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    void * t6 = gm_l1;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)47ULL));
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = GM_LD(void *, ((((uint8_t *)t6) + 8) + 8));
            gm_l2 = t9;
            void * t10 = F.l0;
            void * t11 = gm_l2;
            gm_b0_1 t12 = gm_f_block_u0oqu8p_sso7d0d((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)49ULL));
            if (!t14) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t6) + 8) + 8), 40);
            void * t15 = F.l0;
            void * t16 = GM_LD(void *, (((uint8_t *)&F.l3) + 24));
            gm_b0_1 t17 = gm_f_block_u0oqu8p_sso7d0d((void *)NULL, cx, NULL, t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 121, 5);
    }
gm_lb1:;
    void * t18 = gm_l1;
    gm_closure t19 = ((gm_closure){(void *)gm_f_fn_lurspl8, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t18, t19);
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
