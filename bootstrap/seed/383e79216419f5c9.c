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
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint64_t f2; } gm_tuglhjjmj2g58;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { gm_b16_8 f0; uint64_t f1; uint32_t f2; uint8_t pe[4]; } gm_t2uvipuorh8ng;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; uint64_t f3; gm_b16_8 f4; gm_b16_8 f5; } gm_t4h7ujcq6ba5p;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint32_t f2; uint8_t p3[4]; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; gm_b16_8 f7; } gm_t586m754bse2v;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; } gm_t5hdnnftkup6m;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tuglhjjmj2g58 v0; uint16_t v1; } f1; } gm_t5v8n6qrn4rh4;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
typedef struct { gm_b16_8 a[3]; } gm_t9bmh80edou9c;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint32_t f2; uint8_t pe[4]; } gm_td7tfovebirdn;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; } gm_tftksr4op114e;
typedef struct { uint32_t f0; uint32_t f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tgat3d8836orb;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t p2[4]; gm_b16_8 f2; uint64_t f3; uint64_t f4; gm_b16_8 f5; gm_b16_8 f6; uint32_t f7; uint8_t pe[4]; } gm_thrf53cmdgq59;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; } gm_ti71ll5knnvij;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; } gm_tif3elqk01bdl;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t9805qtonbsag f0; gm_t9805qtonbsag f1; gm_t9805qtonbsag f2; gm_t9805qtonbsag f3; } gm_tk8ebsa8coi4p;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint32_t f2; uint8_t p3[4]; gm_b16_8 f3; uint32_t f4; uint32_t f5; uint32_t f6; uint8_t pe[4]; } gm_tm2hqcnc71t1h;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; uint64_t f4; gm_b16_8 f5; gm_b16_8 f6; gm_b16_8 f7; gm_b16_8 f8; } gm_tn96msocmj81h;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_t88rcucg1b7uk a[1]; } gm_tnqk2qt7j42o9;
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t p2[4]; gm_b16_8 f2; gm_b16_8 f3; uint64_t f4; gm_b16_8 f5; uint32_t f6; uint8_t pe[4]; } gm_tobu7tlrkigeq;
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t pe[4]; } gm_tommf4j9upomc;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; uint64_t f3; gm_b16_8 f4; } gm_tpjnu3ebd7fgf;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint64_t f3; } gm_tttl9nsdo1iu6;
_Static_assert(sizeof(gm_tuglhjjmj2g58) == 16 && _Alignof(gm_tuglhjjmj2g58) == 8 && offsetof(gm_tuglhjjmj2g58, f0) == 0 && offsetof(gm_tuglhjjmj2g58, f1) == 4 && offsetof(gm_tuglhjjmj2g58, f2) == 8, "layout of `(signed: bool, bits: u32, storage: u64)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; gm_b16_8 f7; } gm_tugm09l04ds1m;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint32_t f2; uint8_t p3[4]; gm_b16_8 f3; } gm_tvi24gafvcime;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
_Static_assert(sizeof(gm_t2uvipuorh8ng) == 32 && _Alignof(gm_t2uvipuorh8ng) == 8 && offsetof(gm_t2uvipuorh8ng, f0) == 0 && offsetof(gm_t2uvipuorh8ng, f1) == 16 && offsetof(gm_t2uvipuorh8ng, f2) == 24, "layout of `(string, u64, u32)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t4h7ujcq6ba5p) == 80 && _Alignof(gm_t4h7ujcq6ba5p) == 8 && offsetof(gm_t4h7ujcq6ba5p, f0) == 0 && offsetof(gm_t4h7ujcq6ba5p, f1) == 16 && offsetof(gm_t4h7ujcq6ba5p, f2) == 32 && offsetof(gm_t4h7ujcq6ba5p, f3) == 40 && offsetof(gm_t4h7ujcq6ba5p, f4) == 48 && offsetof(gm_t4h7ujcq6ba5p, f5) == 64, "layout of `([]u8, string, u64, u64, []u8, []u8)`");
_Static_assert(sizeof(gm_t586m754bse2v) == 120 && _Alignof(gm_t586m754bse2v) == 8 && offsetof(gm_t586m754bse2v, f0) == 0 && offsetof(gm_t586m754bse2v, f1) == 16 && offsetof(gm_t586m754bse2v, f2) == 32 && offsetof(gm_t586m754bse2v, f3) == 40 && offsetof(gm_t586m754bse2v, f4) == 56 && offsetof(gm_t586m754bse2v, f5) == 72 && offsetof(gm_t586m754bse2v, f6) == 88 && offsetof(gm_t586m754bse2v, f7) == 104, "layout of `([]u8, string, u32, []u8, []u8, []u8, []u8, []u8)`");
_Static_assert(sizeof(gm_t5hdnnftkup6m) == 24 && _Alignof(gm_t5hdnnftkup6m) == 8 && offsetof(gm_t5hdnnftkup6m, f0) == 0 && offsetof(gm_t5hdnnftkup6m, f1) == 16 && offsetof(gm_t5hdnnftkup6m, f2) == 20, "layout of `(string, u32, u32)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_b16_8 v1; } f1; } gm_t5o0tpv5jka2l;
_Static_assert(sizeof(gm_t5v8n6qrn4rh4) == 24 && _Alignof(gm_t5v8n6qrn4rh4) == 8 && offsetof(gm_t5v8n6qrn4rh4, f0) == 0 && offsetof(gm_t5v8n6qrn4rh4, f1) == 8, "layout of `Repr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_th2lqbo77pvsc v1; } f1; } gm_t6j4d6ei14c2t;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t9bmh80edou9c) == 48 && _Alignof(gm_t9bmh80edou9c) == 8 && offsetof(gm_t9bmh80edou9c, a) == 0, "layout of `[3]string`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_td7tfovebirdn) == 40 && _Alignof(gm_td7tfovebirdn) == 8 && offsetof(gm_td7tfovebirdn, f0) == 0 && offsetof(gm_td7tfovebirdn, f1) == 16 && offsetof(gm_td7tfovebirdn, f2) == 32, "layout of `([]u8, string, u32)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tftksr4op114e) == 40 && _Alignof(gm_tftksr4op114e) == 8 && offsetof(gm_tftksr4op114e, f0) == 0 && offsetof(gm_tftksr4op114e, f1) == 16 && offsetof(gm_tftksr4op114e, f2) == 32, "layout of `(string, string, usize)`");
_Static_assert(sizeof(gm_tgat3d8836orb) == 40 && _Alignof(gm_tgat3d8836orb) == 8 && offsetof(gm_tgat3d8836orb, f0) == 0 && offsetof(gm_tgat3d8836orb, f1) == 4 && offsetof(gm_tgat3d8836orb, f2) == 8 && offsetof(gm_tgat3d8836orb, f3) == 24, "layout of `(u32, u32, string, string)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thrf53cmdgq59) == 96 && _Alignof(gm_thrf53cmdgq59) == 8 && offsetof(gm_thrf53cmdgq59, f0) == 0 && offsetof(gm_thrf53cmdgq59, f1) == 16 && offsetof(gm_thrf53cmdgq59, f2) == 24 && offsetof(gm_thrf53cmdgq59, f3) == 40 && offsetof(gm_thrf53cmdgq59, f4) == 48 && offsetof(gm_thrf53cmdgq59, f5) == 56 && offsetof(gm_thrf53cmdgq59, f6) == 72 && offsetof(gm_thrf53cmdgq59, f7) == 88, "layout of `([]u8, u32, string, u64, u64, string, string, u32)`");
_Static_assert(sizeof(gm_ti71ll5knnvij) == 72 && _Alignof(gm_ti71ll5knnvij) == 8 && offsetof(gm_ti71ll5knnvij, f0) == 0 && offsetof(gm_ti71ll5knnvij, f1) == 16 && offsetof(gm_ti71ll5knnvij, f2) == 32 && offsetof(gm_ti71ll5knnvij, f3) == 40 && offsetof(gm_ti71ll5knnvij, f4) == 56, "layout of `(string, []u8, usize, []u8, string)`");
_Static_assert(sizeof(gm_tif3elqk01bdl) == 96 && _Alignof(gm_tif3elqk01bdl) == 8 && offsetof(gm_tif3elqk01bdl, f0) == 0 && offsetof(gm_tif3elqk01bdl, f1) == 16 && offsetof(gm_tif3elqk01bdl, f2) == 32 && offsetof(gm_tif3elqk01bdl, f3) == 48 && offsetof(gm_tif3elqk01bdl, f4) == 64 && offsetof(gm_tif3elqk01bdl, f5) == 80, "layout of `(string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tk8ebsa8coi4p) == 32 && _Alignof(gm_tk8ebsa8coi4p) == 4 && offsetof(gm_tk8ebsa8coi4p, f0) == 0 && offsetof(gm_tk8ebsa8coi4p, f1) == 8 && offsetof(gm_tk8ebsa8coi4p, f2) == 16 && offsetof(gm_tk8ebsa8coi4p, f3) == 24, "layout of `Ambient`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tm2hqcnc71t1h) == 64 && _Alignof(gm_tm2hqcnc71t1h) == 8 && offsetof(gm_tm2hqcnc71t1h, f0) == 0 && offsetof(gm_tm2hqcnc71t1h, f1) == 8 && offsetof(gm_tm2hqcnc71t1h, f2) == 24 && offsetof(gm_tm2hqcnc71t1h, f3) == 32 && offsetof(gm_tm2hqcnc71t1h, f4) == 48 && offsetof(gm_tm2hqcnc71t1h, f5) == 52 && offsetof(gm_tm2hqcnc71t1h, f6) == 56, "layout of `(u32, string, u32, string, u32, u32, u32)`");
_Static_assert(sizeof(gm_tn96msocmj81h) == 136 && _Alignof(gm_tn96msocmj81h) == 8 && offsetof(gm_tn96msocmj81h, f0) == 0 && offsetof(gm_tn96msocmj81h, f1) == 16 && offsetof(gm_tn96msocmj81h, f2) == 32 && offsetof(gm_tn96msocmj81h, f3) == 48 && offsetof(gm_tn96msocmj81h, f4) == 64 && offsetof(gm_tn96msocmj81h, f5) == 72 && offsetof(gm_tn96msocmj81h, f6) == 88 && offsetof(gm_tn96msocmj81h, f7) == 104 && offsetof(gm_tn96msocmj81h, f8) == 120, "layout of `(string, string, string, string, u64, string, string, string, string)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tnqk2qt7j42o9) == 4 && _Alignof(gm_tnqk2qt7j42o9) == 4 && offsetof(gm_tnqk2qt7j42o9, a) == 0, "layout of `[1]Ty`");
_Static_assert(sizeof(gm_tobu7tlrkigeq) == 88 && _Alignof(gm_tobu7tlrkigeq) == 8 && offsetof(gm_tobu7tlrkigeq, f0) == 0 && offsetof(gm_tobu7tlrkigeq, f1) == 16 && offsetof(gm_tobu7tlrkigeq, f2) == 24 && offsetof(gm_tobu7tlrkigeq, f3) == 40 && offsetof(gm_tobu7tlrkigeq, f4) == 56 && offsetof(gm_tobu7tlrkigeq, f5) == 64 && offsetof(gm_tobu7tlrkigeq, f6) == 80, "layout of `([]u8, u32, string, string, u64, string, u32)`");
_Static_assert(sizeof(gm_tommf4j9upomc) == 24 && _Alignof(gm_tommf4j9upomc) == 8 && offsetof(gm_tommf4j9upomc, f0) == 0 && offsetof(gm_tommf4j9upomc, f1) == 16, "layout of `(string, u32)`");
_Static_assert(sizeof(gm_tpjnu3ebd7fgf) == 64 && _Alignof(gm_tpjnu3ebd7fgf) == 8 && offsetof(gm_tpjnu3ebd7fgf, f0) == 0 && offsetof(gm_tpjnu3ebd7fgf, f1) == 16 && offsetof(gm_tpjnu3ebd7fgf, f2) == 32 && offsetof(gm_tpjnu3ebd7fgf, f3) == 40 && offsetof(gm_tpjnu3ebd7fgf, f4) == 48, "layout of `([]u8, string, u64, u64, string)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; } f1; } gm_tqgtd5gtgj65s;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tttl9nsdo1iu6) == 56 && _Alignof(gm_tttl9nsdo1iu6) == 8 && offsetof(gm_tttl9nsdo1iu6, f0) == 0 && offsetof(gm_tttl9nsdo1iu6, f1) == 16 && offsetof(gm_tttl9nsdo1iu6, f2) == 32 && offsetof(gm_tttl9nsdo1iu6, f3) == 48, "layout of `(string, string, string, u64)`");
_Static_assert(sizeof(gm_tugm09l04ds1m) == 120 && _Alignof(gm_tugm09l04ds1m) == 8 && offsetof(gm_tugm09l04ds1m, f0) == 0 && offsetof(gm_tugm09l04ds1m, f1) == 16 && offsetof(gm_tugm09l04ds1m, f2) == 32 && offsetof(gm_tugm09l04ds1m, f3) == 40 && offsetof(gm_tugm09l04ds1m, f4) == 56 && offsetof(gm_tugm09l04ds1m, f5) == 72 && offsetof(gm_tugm09l04ds1m, f6) == 88 && offsetof(gm_tugm09l04ds1m, f7) == 104, "layout of `(string, string, u64, string, string, string, string, string)`");
_Static_assert(sizeof(gm_tvi24gafvcime) == 48 && _Alignof(gm_tvi24gafvcime) == 8 && offsetof(gm_tvi24gafvcime, f0) == 0 && offsetof(gm_tvi24gafvcime, f1) == 8 && offsetof(gm_tvi24gafvcime, f2) == 24 && offsetof(gm_tvi24gafvcime, f3) == 32, "layout of `(u32, string, u32, string)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t5o0tpv5jka2l) == 40 && _Alignof(gm_t5o0tpv5jka2l) == 8 && offsetof(gm_t5o0tpv5jka2l, f0) == 0 && offsetof(gm_t5o0tpv5jka2l, f1) == 8, "layout of `Unsup!string`");
_Static_assert(sizeof(gm_t6j4d6ei14c2t) == 40 && _Alignof(gm_t6j4d6ei14c2t) == 8 && offsetof(gm_t6j4d6ei14c2t, f0) == 0 && offsetof(gm_t6j4d6ei14c2t, f1) == 8, "layout of `Unsup!?string`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tqgtd5gtgj65s) == 40 && _Alignof(gm_tqgtd5gtgj65s) == 8 && offsetof(gm_tqgtd5gtgj65s, f0) == 0 && offsetof(gm_tqgtd5gtgj65s, f1) == 8, "layout of `Unsup!()`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
struct gm_fr_blob_d5apnrc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_blob_var_77pokf6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_call_closure_mha9p1e {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_call_fn_q122g0r {
    gm_frame h;
    gm_trqfvmjtt4sij l18; /* tys */
    gm_trqfvmjtt4sij l26; /* args */
    gm_trqfvmjtt4sij l32; /* rest */
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_call_indirect_khk02ee {
    gm_frame h;
    void * l0; /* fg */
    gm_b16_8 l11; /* p */
    gm_trqfvmjtt4sij l15; /* sp_ps */
    gm_trqfvmjtt4sij l21; /* sp_args */
    gm_b16_8 l28; /* plain_fn */
    gm_b16_8 l29; /* from_c */
    gm_b16_8 l32; /* set */
    gm_trqfvmjtt4sij l42; /* ps */
    gm_trqfvmjtt4sij l50; /* pargs */
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_call_result_vg14o5p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_call_site_8n74to1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_callee_name_4k9m9s6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_calls_emit_plain_euobq8f {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_calls_native_set_iq1d80t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_check_unwind_2hji4bl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_closure_context_a5dg326 {
    gm_frame h;
    gm_tddtjfggdat0d l3; /* sig */
    gm_t6j6smj7qoctu ret;
};
struct gm_fr_conv_attr_m0b89pc {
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
struct gm_fr_empty_slice_5nn7ph0 {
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
struct gm_fr_entry_ciraui2 {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_equal_hcuag9d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_vogsd72 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_hashed_lj1vtrd {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_b1hf3tu_8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_format_stub_53r45gt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fn_ptr_type_f9efs3c {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* ps */
    gm_t9bmh80edou9c l5; /* <temporary array> */
    gm_b16_8 ret;
};
struct gm_fr_fn_ptr_type_plain_bi8eu4l {
    gm_frame h;
    gm_tddtjfggdat0d l2; /* sig */
    uint8_t ret;
};
struct gm_fr_fn_sink_stub_5ipff9h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_01h4tbj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_0kr1son {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_0mp0khb {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_18tu4v6 {
    gm_frame h;
    gm_t586m754bse2v l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_35to3im {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_37aah2s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3o89hhj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3s8s1g6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_570tujl {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_5p0qm94 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6m84e0r {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7tqfnpi {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_8n626pi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_99gc605 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bba8rjb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bkaem8a {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_c0par3h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_drnt54k {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_eir8aii {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_g55p0hj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gkqvlg7 {
    gm_frame h;
    gm_ti71ll5knnvij l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_h6b2ofo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ht2r43m {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_itcjtai {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jp1qc7o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jqi4sqt {
    gm_frame h;
    gm_tugm09l04ds1m l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_kknqfnf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l0bpsnf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lc73epv {
    gm_frame h;
    gm_tif3elqk01bdl l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_lqj9u6r {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_mgf81l5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_n1vqu08 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_nivudut {
    gm_frame h;
    gm_tgat3d8836orb l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_nn9ka8h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_nv0oocf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p19pl6n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qr5c6un {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_r9dvh2e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ru16275 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s34tb5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ulcn8fq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_v55t3k8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vint18q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fresh_5kokjmg {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_gamma_arg_ldsagr2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_gamma_args_jb6l3ik {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_b16_8 ret;
};
struct gm_fr_gamma_value_rgbfhcc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_sqv0tvs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_is_never_in5ftma {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_unit_17uennd {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_unit_n83ttnb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_void_vs2outo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_7nhp7gb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_keyed_h72lrop {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_kind_ghvav22 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_layout_of_e6hfj1r {
    gm_frame h;
    gm_tbccvikg6b96e ret;
};
struct gm_fr_line_l6u87p9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_054n00d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_0v7c424 {
    gm_frame h;
    gm_tttl9nsdo1iu6 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_15rt2bu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_3fol08t {
    gm_frame h;
    gm_tftksr4op114e l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_98ea3qh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_bg1q0dr {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_cehdag9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_cf5thm0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_ch11let {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_e33234c {
    gm_frame h;
    gm_tvi24gafvcime l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_eu82l49 {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_gg3n7rd {
    gm_frame h;
    gm_td7tfovebirdn l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_i003f3i {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_i03em5a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_i5ai2tu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_icst3ps {
    gm_frame h;
    gm_t0uuhaljsf410 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_ifns83k {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_kofe71a {
    gm_frame h;
    gm_tm2hqcnc71t1h l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_lot5c36 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_pbofp1r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_qg7idri {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_qqk2cu4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_r7l9v9r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_r8hpipk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_rtonhdu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_ubknr7g {
    gm_frame h;
    gm_t586m754bse2v l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_up3h3jj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_uu8i6ue {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_v355qja {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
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
struct gm_fr_native_op_r81a4at {
    gm_frame h;
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_native_terminal_uq2eptv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_offsets_eh6vfle {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_out_call_uj833o2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_out_stub_ils4a69 {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_param_cty_e8tvhrm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_perform_t77ghfg {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_piece_stub_m8mb7rc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_plain_args_o7acjm5 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_plain_cty_q9lhlci {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_plain_idt5aiq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_plain_value_e380k1u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_ptr_bytes_eocneng {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ptr_type_plain_sanetd4 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_7shfu9u {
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
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_result_var_rn01cvq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_safe_sb_words_m802ahi {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_safe_slice_len_tr8o01v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_size_dmhtkib {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_size_of_k0fluj2 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_slice_5dt9121 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_string_ty_j74ff0o {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_string_ty_kk94re3 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_stub_perform_m3dbb7g {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_u8_ty_afkvj25 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_8ekedsl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unit_ty_vgceilu {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_write_3en7qlk {
    gm_frame h;
    gm_thrf53cmdgq59 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_502hm86 {
    gm_frame h;
    gm_ti71ll5knnvij l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_6gil7oe {
    gm_frame h;
    gm_t4h7ujcq6ba5p l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_6o17mnv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_7dc0n3a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_fp9dg1h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_mv65o15 {
    gm_frame h;
    gm_tobu7tlrkigeq l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_otf2npe {
    gm_frame h;
    gm_tn96msocmj81h l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_pevu7u4 {
    gm_frame h;
    gm_tpjnu3ebd7fgf l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_scdecr6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_sslo1ir {
    gm_frame h;
    gm_tpjnu3ebd7fgf l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_vp4v8ut {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqkricceou4u(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b16_8 gm_f_addr_of_hiaqkn0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_addr_of_hiaqkn0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_blob_d5apnrc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_blob_d5apnrc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_blob_var_77pokf6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_blob_var_77pokf6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_by_ref_fi0o860(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_by_ref_fi0o860_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_call_closure_mha9p1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) void gm_f_call_closure_mha9p1e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) void gm_f_call_fn_q122g0r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_call_fn_q122g0r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_call_indirect_khk02ee(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, uint8_t a7, uint8_t a8, gm_tl874t2atnlh3 a9);
__attribute__((aligned(4))) void gm_f_call_indirect_khk02ee_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, uint8_t a7, uint8_t a8, gm_tl874t2atnlh3 a9);
__attribute__((aligned(4))) gm_b16_8 gm_f_call_result_vg14o5p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_call_result_vg14o5p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_call_site_8n74to1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_call_site_8n74to1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_callee_name_4k9m9s6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_callee_name_4k9m9s6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_calls_emit_plain_euobq8f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_calls_emit_plain_euobq8f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_calls_native_set_iq1d80t(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_calls_native_set_iq1d80t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_unwind_2hji4bl(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_unwind_2hji4bl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_clone_may_unwind_u69scgj(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t9805qtonbsag a2);
__attribute__((aligned(4))) uint8_t gm_f_clone_may_unwind_u69scgj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t9805qtonbsag a2);
__attribute__((aligned(4))) void gm_f_closure_context_a5dg326(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_closure_context_a5dg326_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_conv_attr_m0b89pc(uint8_t a0);
__attribute__((aligned(4))) void gm_f_ctl_perform_be6h6eo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5);
__attribute__((aligned(4))) void gm_f_ctl_perform_be6h6eo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_direct_perform_vc33l18(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5);
__attribute__((aligned(4))) void gm_f_direct_perform_vc33l18_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5);
__attribute__((aligned(4))) uint32_t gm_f_effect_id_5588nqa(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint32_t gm_f_effect_id_5588nqa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_ciraui2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_ciraui2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_eq_fn_5udvcnu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_eq_fn_5udvcnu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_equal_hcuag9d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_equal_hcuag9d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_lj1vtrd(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_8(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_format_stub_53r45gt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_format_stub_53r45gt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_name_6n34573(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_name_6n34573_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_ptr_type_f9efs3c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_ptr_type_f9efs3c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_fn_ptr_type_plain_bi8eu4l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_fn_ptr_type_plain_bi8eu4l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_sink_stub_5ipff9h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_sink_stub_5ipff9h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_01h4tbj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_01h4tbj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0kr1son(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0kr1son_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0mp0khb(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0mp0khb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_0qfc89k(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_0qfc89k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_18tu4v6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_18tu4v6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_35to3im(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_35to3im_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_37aah2s(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_37aah2s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3o89hhj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3o89hhj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3s8s1g6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3s8s1g6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_570tujl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_570tujl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5p0qm94(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5p0qm94_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6hrn7j8(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6hrn7j8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6m84e0r(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6m84e0r_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_7q3a2d9(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_7q3a2d9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7tqfnpi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7tqfnpi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bba8rjb(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bba8rjb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bkaem8a(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bkaem8a_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0par3h(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0par3h_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_drnt54k(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_drnt54k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eir8aii(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eir8aii_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ev2so3i(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ev2so3i_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g55p0hj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g55p0hj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gkqvlg7(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gkqvlg7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h6b2ofo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h6b2ofo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ht2r43m(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ht2r43m_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_itcjtai(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_itcjtai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jp1qc7o(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jp1qc7o_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jqi4sqt(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jqi4sqt_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kknqfnf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kknqfnf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l0bpsnf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l0bpsnf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lc73epv(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lc73epv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lqj9u6r(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lqj9u6r_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mgf81l5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mgf81l5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n1vqu08(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n1vqu08_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n5jb9pb(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n5jb9pb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nivudut(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nivudut_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nn9ka8h(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nn9ka8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nv0oocf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nv0oocf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p19pl6n(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p19pl6n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qr5c6un(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qr5c6un_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r9dvh2e(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r9dvh2e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ru16275(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ru16275_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s34tb5s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s34tb5s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_tpina9m(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_tpina9m_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ulcn8fq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ulcn8fq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_v38mj3a(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_v38mj3a_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v55t3k8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v55t3k8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vint18q(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vint18q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_frame_up_g8486eu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_frame_up_g8486eu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_5kokjmg(void * a0);
__attribute__((aligned(4))) void * gm_f_func_27r26el(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void * gm_f_func_27r26el_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_gamma_arg_ldsagr2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_gamma_arg_ldsagr2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_gamma_args_jb6l3ik(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_gamma_args_jb6l3ik_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_gamma_value_rgbfhcc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_gamma_value_rgbfhcc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_get_e3joqcc(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_sqv0tvs(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_sqv0tvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_text_4aekv10(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_text_4aekv10_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_indent_line_b3mckqa(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_indent_line_b3mckqa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_ctl_j1i86ke(void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_is_never_in5ftma(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_plain_qr08i40(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_plain_qr08i40_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_temp_rrllgdr(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_17uennd(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_void_vs2outo(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_054n00d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_054n00d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_0v7c424(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_0v7c424_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_15rt2bu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_3fol08t(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_3fol08t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_768l1lj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_768l1lj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_7afcl2l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_7afcl2l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_8uttu8h(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_8uttu8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9379f24(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9379f24_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_98ea3qh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_98ea3qh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9ar5ccv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9ar5ccv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9fi0qm1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9fi0qm1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9u95itl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9u95itl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ao39327(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ao39327_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bg1q0dr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bg1q0dr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_cehdag9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_cehdag9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_cf5thm0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_cf5thm0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ch11let(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ch11let_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_d96evvt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_d96evvt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_e33234c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_e33234c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_eu82l49(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_fa323qa(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_fa323qa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_g7pd75n(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_g7pd75n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_gg3n7rd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_gg3n7rd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i003f3i(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i003f3i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i03em5a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i03em5a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i5ai2tu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i5ai2tu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_icst3ps(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_icst3ps_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ifns83k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ifns83k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_kofe71a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_kofe71a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_lot5c36(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_lot5c36_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_mb588qm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_mb588qm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_nlc1tuc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_nlc1tuc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_pbofp1r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_pbofp1r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qg7idri(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qg7idri_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qqk2cu4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qqk2cu4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_r4nvni4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_r4nvni4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_r7l9v9r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_r7l9v9r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_r8hpipk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_r8hpipk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_rho83iv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_rho83iv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ro0flsf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ro0flsf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_rosnm2q(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_rosnm2q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rtonhdu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rtonhdu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_slpvrc7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_slpvrc7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ubknr7g(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ubknr7g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_up3h3jj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_up3h3jj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_v355qja(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_v355qja_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_v4quu36(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_v4quu36_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_none_v2s8s0l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_none_v2s8s0l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_slice_sa50efe(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_slice_sa50efe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_some_9aqq928(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_some_9aqq928_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) void gm_f_mirror_lcjegsf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_mirror_lcjegsf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_native_op_r81a4at(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, const void * a4, gm_t88rcucg1b7uk a5);
__attribute__((aligned(4))) void gm_f_native_op_r81a4at_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, const void * a4, gm_t88rcucg1b7uk a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_native_terminal_uq2eptv(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_native_terminal_uq2eptv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_out_call_uj833o2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_out_call_uj833o2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_out_stub_ils4a69(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5);
__attribute__((aligned(4))) void gm_f_out_stub_ils4a69_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_cty_e8tvhrm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_cty_e8tvhrm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_passed_spec_rvmvr8h(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_passed_spec_rvmvr8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_perform_t77ghfg(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3, gm_b16_8 a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6);
__attribute__((aligned(4))) void gm_f_perform_t77ghfg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3, gm_b16_8 a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6);
__attribute__((aligned(4))) gm_b16_8 gm_f_piece_stub_m8mb7rc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_piece_stub_m8mb7rc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void gm_f_plain_args_o7acjm5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_plain_args_o7acjm5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_plain_cty_q9lhlci(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_plain_cty_q9lhlci_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_plain_idt5aiq(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_plain_value_e380k1u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_plain_value_e380k1u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_bytes_eocneng(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_ptr_type_plain_sanetd4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint8_t gm_f_ptr_type_plain_sanetd4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_7shfu9u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_7shfu9u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_queue_cd51r8c(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_queue_cd51r8c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_queue_spec_khngsmv(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_queue_spec_khngsmv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) void gm_f_repr_53quqki(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_repr_53quqki_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_result_var_rn01cvq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_result_var_rn01cvq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_safe_c_pointer_call_n83qh03(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_safe_c_pointer_call_n83qh03_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint64_t gm_f_safe_fn_sig_jtqqroo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3);
__attribute__((aligned(4))) uint64_t gm_f_safe_fn_sig_jtqqroo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_safe_foreign_call_f6mrbu4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_safe_foreign_call_f6mrbu4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_make_slice_taas3q7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_make_slice_taas3q7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) uint64_t gm_f_safe_sb_words_m802ahi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_safe_sb_words_m802ahi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_len_tr8o01v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_len_tr8o01v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_ptr_ts9m8if(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_ptr_ts9m8if_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_sview_2almlfl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_sview_2almlfl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_src_loc_lrhtj7i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_src_loc_lrhtj7i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_start_exit_m57dnn5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_start_exit_m57dnn5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_kk94re3(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_kk94re3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_stub_perform_m3dbb7g(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3, uint32_t a4, gm_b16_8 a5, gm_b16_8 a6, gm_t88rcucg1b7uk a7);
__attribute__((aligned(4))) void gm_f_stub_perform_m3dbb7g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3, uint32_t a4, gm_b16_8 a5, gm_b16_8 a6, gm_t88rcucg1b7uk a7);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uninit_jr39s5u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uninit_jr39s5u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uohsptq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uohsptq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_unique_fba8sj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_unique_fba8sj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_8ekedsl(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_8ekedsl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_unwind_ladder_a9ij1gj(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_unwind_ladder_a9ij1gj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint8_t gm_f_within_sys_rr62ope(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3en7qlk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3en7qlk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_502hm86(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_502hm86_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_53s6qp5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_53s6qp5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6gil7oe(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6gil7oe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6o17mnv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6o17mnv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_7dc0n3a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_7dc0n3a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fp9dg1h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fp9dg1h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_gca9chf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_gca9chf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_gosg23k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_gosg23k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hvsp2g7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hvsp2g7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_isshs6q(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_isshs6q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_k43dopo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_k43dopo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mv65o15(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mv65o15_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_otf2npe(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_otf2npe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_pevu7u4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_pevu7u4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_qd5c27u(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_qd5c27u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_scdecr6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_scdecr6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_sslo1ir(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_sslo1ir_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vp4v8ut(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vp4v8ut_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_vq1ifl4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_vq1ifl4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_zero_tlk13aa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_zero_tlk13aa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const uint8_t gm_s021pqnhopt43[5];
extern const uint8_t gm_s02uuedsru1qu[9];
extern const uint8_t gm_s03pmf867dcsr[2];
extern const uint8_t gm_s04qus0luoga5[5];
extern const uint8_t gm_s0aqhubr4upni[7];
extern const uint8_t gm_s0u8mps9im3l5[42];
extern const uint8_t gm_s1qa92o15tnkc[61];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s2r03t2n892pm[27];
extern const uint8_t gm_s312ibu3ccl18[12];
extern const uint8_t gm_s329kcr9363eu[11];
extern const uint8_t gm_s3f8u490f8neh[31];
extern const uint8_t gm_s3jl3afv8nlvv[4];
extern const uint8_t gm_s3vqae7u5ljtm[14];
extern const uint8_t gm_s44ek1gecbajs[7];
extern const uint8_t gm_s4a6h3o2n8s33[94];
extern const uint8_t gm_s4eqf9g14kvd6[66];
extern const uint8_t gm_s4n8c66u7mg94[19];
extern const uint8_t gm_s4q8cddc9473e[14];
extern const uint8_t gm_s4uh375udgni3[206];
extern const uint8_t gm_s519l85f26pmp[81];
extern const uint8_t gm_s579fb7l5l6df[3];
extern const uint8_t gm_s5ie9tn1qnf6v[9];
extern const uint8_t gm_s5u07ahpa78ud[27];
extern const uint8_t gm_s6gdvd9iv385v[6];
extern const uint8_t gm_s6kp8voc0etjv[60];
extern const uint8_t gm_s6qop16borqmo[16];
extern const uint8_t gm_s71f9mnst8dn2[58];
extern const uint8_t gm_s71l0hs29ihls[39];
extern const uint8_t gm_s8o6lm1cn4eo5[3];
extern const uint8_t gm_s99236k10livu[17];
extern const uint8_t gm_s9go9vvkpcjpd[48];
extern const uint8_t gm_s9k5efk65sblm[12];
extern const uint8_t gm_s9u3cqhrfmcru[13];
extern const uint8_t gm_sa8q5t8i6ht30[6];
extern const uint8_t gm_saiorleub0000[39];
extern const uint8_t gm_satkhe9qra7p5[13];
extern const uint8_t gm_sauknalgur9no[11];
extern const uint8_t gm_sb6j3egm9oljk[5];
extern const uint8_t gm_sbejm626620qa[94];
extern const uint8_t gm_sbhb8tp17a257[33];
extern const uint8_t gm_sblrthn9kdt6r[68];
extern const uint8_t gm_sbvadn8cpbom2[228];
extern const uint8_t gm_sbvdvkd7bikd7[25];
extern const uint8_t gm_sc0he2rgu6a2c[40];
extern const uint8_t gm_sc4r4l9k6f577[3];
extern const uint8_t gm_sdhfhk2lh639q[56];
extern const uint8_t gm_sdq3fc3eu3ll2[13];
extern const uint8_t gm_sdu7bd5v9q750[65];
extern const uint8_t gm_seednm51oq6em[102];
extern const uint8_t gm_seftt830rf80r[30];
extern const uint8_t gm_sf3fmcr9mrflm[15];
extern const uint8_t gm_sg0d2oq6ikvj8[28];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg682q89tn2cf[19];
extern const uint8_t gm_sh3f6cabpefdd[30];
extern const uint8_t gm_shfuf0tdpqgc0[320];
extern const uint8_t gm_shjri07u8kc84[27];
extern const uint8_t gm_si731m8b0sr6s[4];
extern const uint8_t gm_si8mfk78m2qdp[31];
extern const uint8_t gm_sicgmpca63jln[2];
extern const uint8_t gm_sigjilgl161c6[5];
extern const uint8_t gm_siihmb4jo3dsn[125];
extern const uint8_t gm_sil41urphp1ol[12];
extern const uint8_t gm_sis7td48ftki1[651];
extern const uint8_t gm_sjetu5176c70q[213];
extern const uint8_t gm_sjvtpaes95ji4[27];
extern const uint8_t gm_sk58ngu8da4p7[101];
extern const uint8_t gm_sk8csn7us23m3[9];
extern const uint8_t gm_sk8kb6i47rud8[44];
extern const uint8_t gm_skdpq4t6o94o2[25];
extern const uint8_t gm_skmsgkj4jeo7n[6];
extern const uint8_t gm_sl5h9isb3bijl[5];
extern const uint8_t gm_sl84tf4h2e7v7[29];
extern const uint8_t gm_sl8of2tnl835f[6];
extern const uint8_t gm_slq58vfha8k9h[2];
extern const uint8_t gm_smhvmmegaur89[7];
extern const uint8_t gm_sml8k4s0jrt7p[62];
extern const uint8_t gm_smms0tkjusago[24];
extern const uint8_t gm_smnfu5n5pum1l[2];
extern const uint8_t gm_smr5ddngcjuao[19];
extern const uint8_t gm_sn6kdlfrvokdu[7];
extern const uint8_t gm_sn9fg2capllh2[79];
extern const uint8_t gm_so78814tnt5g5[2];
extern const uint8_t gm_sofgn7ilt7vsg[17];
extern const uint8_t gm_soh97sflbds87[11];
extern const uint8_t gm_somhu4vltiil1[4];
extern const uint8_t gm_sono5n5lrjd7h[10];
extern const uint8_t gm_sp5b2hbslij9l[5];
extern const uint8_t gm_spa1rds0jje3m[66];
extern const uint8_t gm_spkcu8lv7g8jc[5];
extern const uint8_t gm_spsh7mv5lihcc[34];
extern const uint8_t gm_spsq9o3dsv1dj[42];
extern const uint8_t gm_sq3oimi1i4re9[27];
extern const uint8_t gm_sq75i0jov46r1[63];
extern const uint8_t gm_sq7tob97ji30g[590];
extern const uint8_t gm_sqbq94vn3heqs[49];
extern const uint8_t gm_sqf3cuedcn484[21];
extern const uint8_t gm_sqi7tb51umq69[13];
extern const uint8_t gm_sqmpncmbmfe90[8];
extern const uint8_t gm_sqtc9fffut4s2[13];
extern const uint8_t gm_sqvgecd0v5l54[208];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcmeaag4q4qrjl[];
extern const char gm_srcmok80ho8hh01[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcuvj7t66sp6i8[];
extern const uint8_t gm_ss68frkanf9nm[56];
extern const uint8_t gm_st6to3kuud2ge[46];
extern const uint8_t gm_stafskn6bv24f[2];
extern const uint8_t gm_stf7lvoc7oe54[16];
extern const uint8_t gm_sti3dlq1ol3rp[77];
extern const uint8_t gm_stm46orgt9h8k[317];
extern const uint8_t gm_sts5j6f5pkov0[5];
extern const uint8_t gm_stuj0mv5nl55t[4];
extern const uint8_t gm_su2c9m69n1vjb[31];
extern const uint8_t gm_su4qhq4tf7vke[414];
extern const uint8_t gm_sufil5dud65av[62];
extern const uint8_t gm_sujs43rrijg57[102];
extern const uint8_t gm_suptd32i8k1qp[26];
extern const uint8_t gm_svstbjrqdnepr[18];
extern const uint8_t gm_svubtddeidu1d[2];
extern const uint8_t gm_svuqipdfg8jie[43];
extern const gm_tmpl gm_tpl0jj60jomb08c;
extern const gm_tmpl gm_tpl0qht8d5me9ih;
extern const gm_tmpl gm_tpl0v0dinrpdv6d;
extern const gm_tmpl gm_tpl0v2pofusugn6;
extern const gm_tmpl gm_tpl1blafg62e77e;
extern const gm_tmpl gm_tpl32a3esdpchum;
extern const gm_tmpl gm_tpl32o7ct8vibbi;
extern const gm_tmpl gm_tpl4dkmnviaa508;
extern const gm_tmpl gm_tpl4js09etrrdbl;
extern const gm_tmpl gm_tpl56mvlv70ecs8;
extern const gm_tmpl gm_tpl578lpoev0s9s;
extern const gm_tmpl gm_tpl5a82k57h7h7l;
extern const gm_tmpl gm_tpl5jhqvjrqbu80;
extern const gm_tmpl gm_tpl5uqj3jbiq5f0;
extern const gm_tmpl gm_tpl63q0okjspir3;
extern const gm_tmpl gm_tpl6gmot6d7lh6n;
extern const gm_tmpl gm_tpl6qn0lh1bihvs;
extern const gm_tmpl gm_tpl6ue06erksjt1;
extern const gm_tmpl gm_tpl713oonjl3hb2;
extern const gm_tmpl gm_tpl7b1ibjg22p4i;
extern const gm_tmpl gm_tpl7dh44jmr11le;
extern const gm_tmpl gm_tpl7g7g3h6bn28m;
extern const gm_tmpl gm_tpl81nh98hgo1rk;
extern const gm_tmpl gm_tpl9bim66fl3b37;
extern const gm_tmpl gm_tpl9qchhbq9qlbm;
extern const gm_tmpl gm_tpla1fscog446dv;
extern const gm_tmpl gm_tplak7vr9q0b05e;
extern const gm_tmpl gm_tplbds9vab28sq8;
extern const gm_tmpl gm_tplcds7lgoqlsvc;
extern const gm_tmpl gm_tpld5inhq0v5s9r;
extern const gm_tmpl gm_tpldff5gvnhne6f;
extern const gm_tmpl gm_tple4upi9cflnq6;
extern const gm_tmpl gm_tple6jpca094i2j;
extern const gm_tmpl gm_tplei8v65ors6jc;
extern const gm_tmpl gm_tplf3en286s8fa5;
extern const gm_tmpl gm_tplf9q60in6m019;
extern const gm_tmpl gm_tplfrm74l83ht8l;
extern const gm_tmpl gm_tplgrl6a3b983mi;
extern const gm_tmpl gm_tpli2ivqo4qj5ok;
extern const gm_tmpl gm_tpljclhasnf2sgk;
extern const gm_tmpl gm_tpljs50k2mcuqeo;
extern const gm_tmpl gm_tplk1dctbs79mmk;
extern const gm_tmpl gm_tplk5t5jhqqvnff;
extern const gm_tmpl gm_tplkjh7li83dd9g;
extern const gm_tmpl gm_tplkp06s34ois53;
extern const gm_tmpl gm_tplkqb8bq1vg3ka;
extern const gm_tmpl gm_tpll9g0ell7ocpk;
extern const gm_tmpl gm_tpllc6r78fq9cl8;
extern const gm_tmpl gm_tpllni7ogbav7ln;
extern const gm_tmpl gm_tplm4g02ceml4qq;
extern const gm_tmpl gm_tplmjmservvuqtp;
extern const gm_tmpl gm_tplmm5mgnjalbfr;
extern const gm_tmpl gm_tplmnat7396cfm2;
extern const gm_tmpl gm_tpln3iqs8rl9pjm;
extern const gm_tmpl gm_tpln7alt1hrab2m;
extern const gm_tmpl gm_tplnj652dueebni;
extern const gm_tmpl gm_tplnndmi09f8nur;
extern const gm_tmpl gm_tplnqsd884dfb2a;
extern const gm_tmpl gm_tplnr2qhie4t5ta;
extern const gm_tmpl gm_tplnv6l3ecgreid;
extern const gm_tmpl gm_tplo4mr4l55q97r;
extern const gm_tmpl gm_tploc8iqi9f2el1;
extern const gm_tmpl gm_tploergi022fu92;
extern const gm_tmpl gm_tplos649kqnf7fi;
extern const gm_tmpl gm_tplp4f8nloo6fdo;
extern const gm_tmpl gm_tplpisv4chqaruo;
extern const gm_tmpl gm_tplqf4sdp4e4jgr;
extern const gm_tmpl gm_tplr9ocl0upgsti;
extern const gm_tmpl gm_tpls2ou5a11vcn7;
extern const gm_tmpl gm_tpls5bjfpqmr7e0;
extern const gm_tmpl gm_tplsfrupsaoln3v;
extern const gm_tmpl gm_tplsh15opdodgmp;
extern const gm_tmpl gm_tplsthb0beh35ts;
extern const gm_tmpl gm_tpltdh9l4qjtpek;
extern const gm_tmpl gm_tpltl0rfkesf8ms;
extern const gm_tmpl gm_tplu1eag3nb9r8a;
extern const gm_tmpl gm_tplu272587ugnvi;
extern const gm_tmpl gm_tplu9669cm9mqja;
extern const gm_tmpl gm_tplue2kdcikgcof;
extern const gm_tmpl gm_tplv1shkj7l87mc;
extern const gm_tmpl gm_tplv8ckuk7p1s8m;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqkricceou4u(const uint8_t *a, const uint8_t *b) {
    if (a[4] != b[4]) return false;
    return !a[4] || gm_eq467d5cm1d5(a, b);
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_blob_d5apnrc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_blob_d5apnrc F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* n */
    GM_STACK_CHECK(&F, 176u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_f_blob_var_77pokf6((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    gm_b16_8 t6 = gm_l2;
    gm_b16_8 t7 = gm_l2;
    gm_t6j6smj7qoctu t8;
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t6);
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t7);
    gm_b0_1 t9 = gm_f_linef_cf5thm0((void *)NULL, cx, NULL, t5, &t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t10 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_blob_d5apnrc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_blob_d5apnrc F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* n */
    GM_STACK_CHECK(&F, 176u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_f_blob_var_77pokf6_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    void * t5 = gm_l0;
    gm_b16_8 t6 = gm_l2;
    gm_b16_8 t7 = gm_l2;
    gm_t6j6smj7qoctu t8;
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t6);
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t7);
    gm_b0_1 t9 = gm_f_linef_cf5thm0_sso7d0d((void *)NULL, cx, NULL, t5, &t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t10 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_blob_var_77pokf6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_blob_var_77pokf6 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* d */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = (uint8_t)(((((uint8_t *)t4) + 96))[16] != 0);
            if (!t5) {
                goto gm_lb2;
            }
            gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t4) + 96));
            gm_l2 = t6;
            void * t7 = gm_l0;
            gm_th2lqbo77pvsc t8;
            memset(&t8, 0, sizeof t8);
            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t7) + 96), t8);
            gm_b16_8 t9 = gm_l2;
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t10 = gm_l0;
    gm_t88rcucg1b7uk t11 = gm_l1;
    gm_b16_8 t12 = gm_f_tmp_uninit_jr39s5u((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t12;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_blob_var_77pokf6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_blob_var_77pokf6 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* d */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = (uint8_t)(((((uint8_t *)t4) + 96))[16] != 0);
            if (!t5) {
                goto gm_lb2;
            }
            gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t4) + 96));
            gm_l2 = t6;
            void * t7 = gm_l0;
            gm_th2lqbo77pvsc t8;
            memset(&t8, 0, sizeof t8);
            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t7) + 96), t8);
            gm_b16_8 t9 = gm_l2;
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t10 = gm_l0;
    gm_t88rcucg1b7uk t11 = gm_l1;
    gm_b16_8 t12 = gm_f_tmp_uninit_jr39s5u_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t12;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_callee_name_4k9m9s6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_callee_name_4k9m9s6 F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_b16_8 t4 = gm_f_fn_name_6n34573((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_callee_name_4k9m9s6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_callee_name_4k9m9s6 F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_b16_8 t4 = gm_f_fn_name_6n34573_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_calls_native_set_iq1d80t(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2) {
    struct gm_fr_calls_native_set_iq1d80t F;
    void * gm_l0; /* fg */
    gm_th2lqbo77pvsc gm_l1; /* res */
    gm_b16_8 gm_l2; /* v */
    gm_b16_8 gm_l3; /* r */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)a1))[16] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)a1));
            gm_l3 = t5;
            void * t6 = gm_l0;
            gm_b16_8 t7 = gm_l3;
            gm_b16_8 t8 = gm_l2;
            gm_t6j6smj7qoctu t9;
            GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t7);
            GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
            gm_b0_1 t10 = gm_f_linef_uu8i6ue((void *)NULL, cx, NULL, t6, &t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_calls_native_set_iq1d80t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2) {
    struct gm_fr_calls_native_set_iq1d80t F;
    void * gm_l0; /* fg */
    gm_th2lqbo77pvsc gm_l1; /* res */
    gm_b16_8 gm_l2; /* v */
    gm_b16_8 gm_l3; /* r */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)a1))[16] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)a1));
            gm_l3 = t5;
            void * t6 = gm_l0;
            gm_b16_8 t7 = gm_l3;
            gm_b16_8 t8 = gm_l2;
            gm_t6j6smj7qoctu t9;
            GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t7);
            GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
            gm_b0_1 t10 = gm_f_linef_uu8i6ue_sso7d0d((void *)NULL, cx, NULL, t6, &t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_unwind_2hji4bl(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_unwind_2hji4bl F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 240));
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = gm_l0;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_smr5ddngcjuao));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(18));
    gm_b0_1 t6 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = gm_l0;
    gm_b0_1 t8 = gm_f_unwind_ladder_a9ij1gj((void *)NULL, cx, NULL, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_unwind_2hji4bl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_unwind_2hji4bl F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 240));
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = gm_l0;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_smr5ddngcjuao));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(18));
    gm_b0_1 t6 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = gm_l0;
    gm_b0_1 t8 = gm_f_unwind_ladder_a9ij1gj_sso7d0d((void *)NULL, cx, NULL, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_conv_attr_m0b89pc(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_conv_attr_m0b89pc F;
    uint8_t gm_l0; /* win64 */
    GM_STACK_CHECK_SHALLOW(&F, 98u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    uint8_t t2 = gm_l0;
    if (t2) {
        gm_b16_8 t3;
        GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skdpq4t6o94o2));
        GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
        gm_l1 = t3;
    } else {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(0));
        gm_l1 = t4;
    }
    gm_b16_8 t5 = gm_l1;
    F.ret = t5;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_ciraui2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_entry_ciraui2 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    gm_b16_8 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 589u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_lj1vtrd(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 32);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 32) + 16);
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
        gm_b0_1 t29 = gm_f_grow_sqv0tvs((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 32);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_b16_8 t63 = gm_l1;
        gm_b16_8 t64 = gm_l2;
        gm_t6j6smj7qoctu t65;
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_ciraui2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_entry_ciraui2 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    gm_b16_8 gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 589u);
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_lj1vtrd(t8, t9, t10);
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
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 32);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 32) + 16);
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
        gm_b0_1 t29 = gm_f_grow_sqv0tvs_sso7d0d((void *)NULL, cx, NULL, t28);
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
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 32);
    gm_l6 = t61;
    {
        void * t62 = gm_l6;
        gm_b16_8 t63 = gm_l1;
        gm_b16_8 t64 = gm_l2;
        gm_t6j6smj7qoctu t65;
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_lj1vtrd(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_lj1vtrd F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 32);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_8(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_01h4tbj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_01h4tbj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn9fg2capllh2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(78));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0v2pofusugn6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_01h4tbj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_01h4tbj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn9fg2capllh2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(78));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0v2pofusugn6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0kr1son(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0kr1son F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg682q89tn2cf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsh15opdodgmp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0kr1son_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0kr1son F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg682q89tn2cf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsh15opdodgmp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0mp0khb(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0mp0khb F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbvdvkd7bikd7));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpldff5gvnhne6f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0mp0khb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0mp0khb F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbvdvkd7bikd7));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpldff5gvnhne6f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_18tu4v6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_18tu4v6 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqbq94vn3heqs));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(48));
    gm_b16_8 t3 = gm_f_format_7q3a2d9((void *)NULL, cx, NULL, &(*(gm_t586m754bse2v *)((uint8_t *)a0)), ((void *)&gm_tpllc6r78fq9cl8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_18tu4v6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_18tu4v6 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqbq94vn3heqs));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(48));
    gm_b16_8 t3 = gm_f_format_7q3a2d9_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t586m754bse2v *)((uint8_t *)a0)), ((void *)&gm_tpllc6r78fq9cl8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_35to3im(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_35to3im F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjvtpaes95ji4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_n5jb9pb((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tploc8iqi9f2el1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_35to3im_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_35to3im F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjvtpaes95ji4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_n5jb9pb_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tploc8iqi9f2el1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_37aah2s(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_37aah2s F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdu7bd5v9q750));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(64));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9qchhbq9qlbm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_37aah2s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_37aah2s F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdu7bd5v9q750));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(64));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9qchhbq9qlbm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3o89hhj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3o89hhj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s519l85f26pmp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(80));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplf9q60in6m019), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3o89hhj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3o89hhj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s519l85f26pmp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(80));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplf9q60in6m019), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3s8s1g6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3s8s1g6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stf7lvoc7oe54));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(15));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplmjmservvuqtp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3s8s1g6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3s8s1g6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stf7lvoc7oe54));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(15));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplmjmservvuqtp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_570tujl(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_570tujl F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2r03t2n892pm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplnr2qhie4t5ta), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_570tujl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_570tujl F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2r03t2n892pm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplnr2qhie4t5ta), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5p0qm94(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_5p0qm94 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl84tf4h2e7v7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl32o7ct8vibbi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5p0qm94_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_5p0qm94 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl84tf4h2e7v7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl32o7ct8vibbi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6m84e0r(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6m84e0r F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sauknalgur9no));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1blafg62e77e), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6m84e0r_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6m84e0r F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sauknalgur9no));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1blafg62e77e), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7tqfnpi(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7tqfnpi F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_satkhe9qra7p5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(12));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfrm74l83ht8l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7tqfnpi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7tqfnpi F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_satkhe9qra7p5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(12));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfrm74l83ht8l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_99gc605 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smhvmmegaur89));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnv6l3ecgreid), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_99gc605 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smhvmmegaur89));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_01lon97_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnv6l3ecgreid), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bba8rjb(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_bba8rjb F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdhfhk2lh639q));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(55));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljs50k2mcuqeo), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bba8rjb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_bba8rjb F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdhfhk2lh639q));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(55));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljs50k2mcuqeo), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bkaem8a(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_bkaem8a F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spsq9o3dsv1dj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_v38mj3a((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplmnat7396cfm2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bkaem8a_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_bkaem8a F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spsq9o3dsv1dj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_v38mj3a_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplmnat7396cfm2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0par3h(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c0par3h F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sml8k4s0jrt7p));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(61));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnj652dueebni), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0par3h_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c0par3h F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sml8k4s0jrt7p));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(61));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnj652dueebni), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_drnt54k(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_drnt54k F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s71l0hs29ihls));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplo4mr4l55q97r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_drnt54k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_drnt54k F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s71l0hs29ihls));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplo4mr4l55q97r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eir8aii(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_eir8aii F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn6kdlfrvokdu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplp4f8nloo6fdo), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eir8aii_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_eir8aii F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn6kdlfrvokdu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplp4f8nloo6fdo), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g55p0hj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g55p0hj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sf3fmcr9mrflm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpls2ou5a11vcn7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g55p0hj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g55p0hj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sf3fmcr9mrflm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpls2ou5a11vcn7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gkqvlg7(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_gkqvlg7 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0u8mps9im3l5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_0qfc89k((void *)NULL, cx, NULL, &(*(gm_ti71ll5knnvij *)((uint8_t *)a0)), ((void *)&gm_tplcds7lgoqlsvc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gkqvlg7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_gkqvlg7 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0u8mps9im3l5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_0qfc89k_sso7d0d((void *)NULL, cx, NULL, &(*(gm_ti71ll5knnvij *)((uint8_t *)a0)), ((void *)&gm_tplcds7lgoqlsvc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h6b2ofo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h6b2ofo F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stuj0mv5nl55t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf3en286s8fa5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h6b2ofo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h6b2ofo F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stuj0mv5nl55t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf3en286s8fa5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ht2r43m(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ht2r43m F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s329kcr9363eu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplkjh7li83dd9g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ht2r43m_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ht2r43m F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s329kcr9363eu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplkjh7li83dd9g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_itcjtai(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_itcjtai F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4q8cddc9473e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpls5bjfpqmr7e0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_itcjtai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_itcjtai F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4q8cddc9473e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpls5bjfpqmr7e0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jp1qc7o(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jp1qc7o F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sil41urphp1ol));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpltl0rfkesf8ms), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jp1qc7o_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jp1qc7o F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sil41urphp1ol));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpltl0rfkesf8ms), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jqi4sqt(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jqi4sqt F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ss68frkanf9nm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(55));
    gm_b16_8 t3 = gm_f_format_tpina9m((void *)NULL, cx, NULL, &(*(gm_tugm09l04ds1m *)((uint8_t *)a0)), ((void *)&gm_tpljclhasnf2sgk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jqi4sqt_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jqi4sqt F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ss68frkanf9nm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(55));
    gm_b16_8 t3 = gm_f_format_tpina9m_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tugm09l04ds1m *)((uint8_t *)a0)), ((void *)&gm_tpljclhasnf2sgk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kknqfnf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kknqfnf F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg0d2oq6ikvj8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpld5inhq0v5s9r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kknqfnf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kknqfnf F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg0d2oq6ikvj8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpld5inhq0v5s9r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l0bpsnf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_l0bpsnf F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqmpncmbmfe90));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnndmi09f8nur), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l0bpsnf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_l0bpsnf F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqmpncmbmfe90));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnndmi09f8nur), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lc73epv(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lc73epv F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5u07ahpa78ud));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_6hrn7j8((void *)NULL, cx, NULL, &(*(gm_tif3elqk01bdl *)((uint8_t *)a0)), ((void *)&gm_tpl7dh44jmr11le), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lc73epv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lc73epv F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5u07ahpa78ud));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_6hrn7j8_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tif3elqk01bdl *)((uint8_t *)a0)), ((void *)&gm_tpl7dh44jmr11le), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lqj9u6r(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lqj9u6r F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdq3fc3eu3ll2));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(12));
    gm_b16_8 t3 = gm_f_format_n5jb9pb((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl32a3esdpchum), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lqj9u6r_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lqj9u6r F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdq3fc3eu3ll2));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(12));
    gm_b16_8 t3 = gm_f_format_n5jb9pb_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl32a3esdpchum), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mgf81l5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_mgf81l5 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sigjilgl161c6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplak7vr9q0b05e), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mgf81l5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_mgf81l5 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sigjilgl161c6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplak7vr9q0b05e), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n1vqu08(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_n1vqu08 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sujs43rrijg57));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(101));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7b1ibjg22p4i), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n1vqu08_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_n1vqu08 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sujs43rrijg57));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(101));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7b1ibjg22p4i), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nivudut(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nivudut F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s312ibu3ccl18));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_ev2so3i((void *)NULL, cx, NULL, &(*(gm_tgat3d8836orb *)((uint8_t *)a0)), ((void *)&gm_tplue2kdcikgcof), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nivudut_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nivudut F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s312ibu3ccl18));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(11));
    gm_b16_8 t3 = gm_f_format_ev2so3i_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tgat3d8836orb *)((uint8_t *)a0)), ((void *)&gm_tplue2kdcikgcof), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nn9ka8h(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nn9ka8h F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spa1rds0jje3m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplnqsd884dfb2a), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nn9ka8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nn9ka8h F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spa1rds0jje3m));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplnqsd884dfb2a), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nv0oocf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nv0oocf F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk58ngu8da4p7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(100));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpisv4chqaruo), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nv0oocf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nv0oocf F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk58ngu8da4p7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(100));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpisv4chqaruo), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p19pl6n(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p19pl6n F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_soh97sflbds87));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplv8ckuk7p1s8m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p19pl6n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p19pl6n F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_soh97sflbds87));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_01lon97_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplv8ckuk7p1s8m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qr5c6un(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_qr5c6un F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skmsgkj4jeo7n));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk5t5jhqqvnff), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qr5c6un_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_qr5c6un F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skmsgkj4jeo7n));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk5t5jhqqvnff), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r9dvh2e(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_r9dvh2e F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spkcu8lv7g8jc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl56mvlv70ecs8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r9dvh2e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_r9dvh2e F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spkcu8lv7g8jc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl56mvlv70ecs8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ru16275(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ru16275 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6kp8voc0etjv));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(59));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplkp06s34ois53), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ru16275_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ru16275 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6kp8voc0etjv));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(59));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplkp06s34ois53), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s34tb5s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_s34tb5s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sti3dlq1ol3rp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(76));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu1eag3nb9r8a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s34tb5s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_s34tb5s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sti3dlq1ol3rp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(76));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu1eag3nb9r8a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ulcn8fq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ulcn8fq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6gdvd9iv385v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm4g02ceml4qq), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ulcn8fq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ulcn8fq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6gdvd9iv385v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm4g02ceml4qq), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v55t3k8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_v55t3k8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9k5efk65sblm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl713oonjl3hb2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v55t3k8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_v55t3k8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9k5efk65sblm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl713oonjl3hb2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vint18q(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vint18q F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1qa92o15tnkc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl7g7g3h6bn28m), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vint18q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vint18q F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1qa92o15tnkc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl7g7g3h6bn28m), t2);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_sqv0tvs(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_sqv0tvs F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)32ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_8));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_sqv0tvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_sqv0tvs F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)32ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_8));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_17uennd(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_unit_17uennd F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_unit_n83ttnb(t4, GM_CONV(gm_csguankko4lmhd, t5));
    F.ret = t6;
    goto gm_fret;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_void_vs2outo(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_void_vs2outo F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 42u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_is_unit_17uennd(t2, GM_CONV(gm_csguankko4lmhd, t3));
    if (t4) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = gm_l1;
        uint8_t t7 = gm_f_is_never_in5ftma(t5, GM_CONV(gm_csguankko4lmhd, t6));
        gm_l2 = t7;
    }
    uint8_t t8 = gm_l2;
    F.ret = t8;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_keyed_h72lrop F;
    void * gm_l0; /* n */
    gm_b16_8 gm_l1; /* prefix */
    gm_b16_8 gm_l2; /* key */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_b16_8 t5 = gm_f_hash_text_4aekv10((void *)NULL, cx, NULL, t4, ((uint64_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_8n626pi((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = gm_f_unique_fba8sj3((void *)NULL, cx, NULL, t2, t8);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_keyed_h72lrop F;
    void * gm_l0; /* n */
    gm_b16_8 gm_l1; /* prefix */
    gm_b16_8 gm_l2; /* key */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_b16_8 t5 = gm_f_hash_text_4aekv10_sso7d0d((void *)NULL, cx, NULL, t4, ((uint64_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_8n626pi_sso7d0d((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = gm_f_unique_fba8sj3_sso7d0d((void *)NULL, cx, NULL, t2, t8);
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
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_layout_of_e6hfj1r F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&(*(gm_tbccvikg6b96e *)gm_out), (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_layout_of_e6hfj1r F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_sso7d0d((void *)&(*(gm_tbccvikg6b96e *)gm_out), (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_054n00d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_linef_054n00d F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sbhb8tp17a257));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(32));
    gm_b0_1 t5 = gm_f_linef_d96evvt((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplbds9vab28sq8), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_054n00d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_linef_054n00d F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sbhb8tp17a257));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(32));
    gm_b0_1 t5 = gm_f_linef_d96evvt_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplbds9vab28sq8), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_0v7c424(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_0v7c424 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq75i0jov46r1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(62));
    gm_b0_1 t4 = gm_f_linef_nlc1tuc((void *)NULL, cx, NULL, t2, &(*(gm_tttl9nsdo1iu6 *)((uint8_t *)a1)), ((void *)&gm_tple4upi9cflnq6), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_0v7c424_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_0v7c424 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq75i0jov46r1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(62));
    gm_b0_1 t4 = gm_f_linef_nlc1tuc_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tttl9nsdo1iu6 *)((uint8_t *)a1)), ((void *)&gm_tple4upi9cflnq6), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_15rt2bu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_15rt2bu F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sa8q5t8i6ht30));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b0_1 t4 = gm_f_linef_9ar5ccv((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl4dkmnviaa508), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_3fol08t(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_3fol08t F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbejm626620qa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(93));
    gm_b0_1 t4 = gm_f_linef_rho83iv((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tpl6gmot6d7lh6n), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_3fol08t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_3fol08t F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbejm626620qa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(93));
    gm_b0_1 t4 = gm_f_linef_rho83iv_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tpl6gmot6d7lh6n), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_98ea3qh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_98ea3qh F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_suptd32i8k1qp));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(25));
    gm_b0_1 t5 = gm_f_linef_7afcl2l((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl0v0dinrpdv6d), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_98ea3qh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_98ea3qh F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_suptd32i8k1qp));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(25));
    gm_b0_1 t5 = gm_f_linef_7afcl2l_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl0v0dinrpdv6d), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bg1q0dr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_bg1q0dr F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4n8c66u7mg94));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b0_1 t4 = gm_f_linef_ao39327((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpli2ivqo4qj5ok), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bg1q0dr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_bg1q0dr F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4n8c66u7mg94));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b0_1 t4 = gm_f_linef_ao39327_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpli2ivqo4qj5ok), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_cehdag9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_linef_cehdag9 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_svstbjrqdnepr));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(17));
    gm_b0_1 t5 = gm_f_linef_9u95itl((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl5a82k57h7h7l), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_cehdag9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_linef_cehdag9 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_svstbjrqdnepr));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(17));
    gm_b0_1 t5 = gm_f_linef_9u95itl_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl5a82k57h7h7l), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_cf5thm0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_cf5thm0 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq3oimi1i4re9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_b0_1 t4 = gm_f_linef_slpvrc7((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplu272587ugnvi), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_cf5thm0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_cf5thm0 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq3oimi1i4re9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_b0_1 t4 = gm_f_linef_slpvrc7_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplu272587ugnvi), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ch11let(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_ch11let F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_seftt830rf80r));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(29));
    gm_b0_1 t5 = gm_f_linef_9379f24((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplv1shkj7l87mc), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ch11let_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_ch11let F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_seftt830rf80r));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(29));
    gm_b0_1 t5 = gm_f_linef_9379f24_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplv1shkj7l87mc), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_e33234c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_e33234c F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc0he2rgu6a2c));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b0_1 t4 = gm_f_linef_g7pd75n((void *)NULL, cx, NULL, t2, &(*(gm_tvi24gafvcime *)((uint8_t *)a1)), ((void *)&gm_tpl63q0okjspir3), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_e33234c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_e33234c F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc0he2rgu6a2c));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b0_1 t4 = gm_f_linef_g7pd75n_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tvi24gafvcime *)((uint8_t *)a1)), ((void *)&gm_tpl63q0okjspir3), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_eu82l49(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_eu82l49 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_saiorleub0000));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b0_1 t4 = gm_f_linef_ao39327((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpln7alt1hrab2m), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_gg3n7rd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_gg3n7rd F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3f8u490f8neh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b0_1 t4 = gm_f_linef_v4quu36((void *)NULL, cx, NULL, t2, &(*(gm_td7tfovebirdn *)((uint8_t *)a1)), ((void *)&gm_tplsfrupsaoln3v), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_gg3n7rd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_gg3n7rd F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3f8u490f8neh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b0_1 t4 = gm_f_linef_v4quu36_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_td7tfovebirdn *)((uint8_t *)a1)), ((void *)&gm_tplsfrupsaoln3v), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i003f3i(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_i003f3i F;
    void * gm_l0; /* fg */
    gm_t2uvipuorh8ng gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s71f9mnst8dn2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(57));
    gm_b0_1 t4 = gm_f_linef_mb588qm((void *)NULL, cx, NULL, t2, &(*(gm_t2uvipuorh8ng *)((uint8_t *)a1)), ((void *)&gm_tpln3iqs8rl9pjm), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i003f3i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_i003f3i F;
    void * gm_l0; /* fg */
    gm_t2uvipuorh8ng gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s71f9mnst8dn2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(57));
    gm_b0_1 t4 = gm_f_linef_mb588qm_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t2uvipuorh8ng *)((uint8_t *)a1)), ((void *)&gm_tpln3iqs8rl9pjm), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i03em5a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_i03em5a F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_shjri07u8kc84));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(26));
    gm_b0_1 t5 = gm_f_linef_7afcl2l((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpltdh9l4qjtpek), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i03em5a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_i03em5a F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_shjri07u8kc84));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(26));
    gm_b0_1 t5 = gm_f_linef_7afcl2l_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpltdh9l4qjtpek), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i5ai2tu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_i5ai2tu F;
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
    gm_b0_1 t4 = gm_f_linef_9ar5ccv((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tple6jpca094i2j), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_i5ai2tu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_i5ai2tu F;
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
    gm_b0_1 t4 = gm_f_linef_9ar5ccv_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tple6jpca094i2j), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_icst3ps(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_icst3ps F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6qop16borqmo));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b0_1 t4 = gm_f_linef_8uttu8h((void *)NULL, cx, NULL, t2, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a1)), ((void *)&gm_tpl0qht8d5me9ih), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_icst3ps_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_icst3ps F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6qop16borqmo));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b0_1 t4 = gm_f_linef_8uttu8h_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a1)), ((void *)&gm_tpl0qht8d5me9ih), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ifns83k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ifns83k F;
    void * gm_l0; /* fg */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sh3f6cabpefdd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b0_1 t4 = gm_f_linef_ro0flsf((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplos649kqnf7fi), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ifns83k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ifns83k F;
    void * gm_l0; /* fg */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sh3f6cabpefdd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b0_1 t4 = gm_f_linef_ro0flsf_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplos649kqnf7fi), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_kofe71a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_kofe71a F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_seednm51oq6em));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(101));
    gm_b0_1 t4 = gm_f_linef_r4nvni4((void *)NULL, cx, NULL, t2, &(*(gm_tm2hqcnc71t1h *)((uint8_t *)a1)), ((void *)&gm_tpllni7ogbav7ln), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_kofe71a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_kofe71a F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_seednm51oq6em));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(101));
    gm_b0_1 t4 = gm_f_linef_r4nvni4_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tm2hqcnc71t1h *)((uint8_t *)a1)), ((void *)&gm_tpllni7ogbav7ln), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_lot5c36(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_lot5c36 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqf3cuedcn484));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b0_1 t4 = gm_f_linef_fa323qa((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl9bim66fl3b37), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_lot5c36_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_lot5c36 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqf3cuedcn484));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b0_1 t4 = gm_f_linef_fa323qa_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl9bim66fl3b37), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_pbofp1r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_pbofp1r F;
    void * gm_l0; /* fg */
    gm_t2uvipuorh8ng gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4eqf9g14kvd6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(65));
    gm_b0_1 t4 = gm_f_linef_mb588qm((void *)NULL, cx, NULL, t2, &(*(gm_t2uvipuorh8ng *)((uint8_t *)a1)), ((void *)&gm_tpl6qn0lh1bihvs), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_pbofp1r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_pbofp1r F;
    void * gm_l0; /* fg */
    gm_t2uvipuorh8ng gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4eqf9g14kvd6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(65));
    gm_b0_1 t4 = gm_f_linef_mb588qm_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t2uvipuorh8ng *)((uint8_t *)a1)), ((void *)&gm_tpl6qn0lh1bihvs), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qg7idri(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_qg7idri F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sufil5dud65av));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b0_1 t4 = gm_f_linef_rosnm2q((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplk1dctbs79mmk), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qg7idri_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_qg7idri F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sufil5dud65av));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b0_1 t4 = gm_f_linef_rosnm2q_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplk1dctbs79mmk), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qqk2cu4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_qqk2cu4 F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si731m8b0sr6s));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_linef_7afcl2l((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpla1fscog446dv), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qqk2cu4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_qqk2cu4 F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si731m8b0sr6s));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_linef_7afcl2l_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpla1fscog446dv), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_r7l9v9r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_linef_r7l9v9r F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sblrthn9kdt6r));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(67));
    gm_b0_1 t5 = gm_f_linef_d96evvt((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl0jj60jomb08c), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_r7l9v9r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_linef_r7l9v9r F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sblrthn9kdt6r));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(67));
    gm_b0_1 t5 = gm_f_linef_d96evvt_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl0jj60jomb08c), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_r8hpipk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_r8hpipk F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si8mfk78m2qdp));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(30));
    gm_b0_1 t5 = gm_f_linef_7afcl2l((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplqf4sdp4e4jgr), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_r8hpipk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_r8hpipk F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si8mfk78m2qdp));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(30));
    gm_b0_1 t5 = gm_f_linef_7afcl2l_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplqf4sdp4e4jgr), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rtonhdu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_rtonhdu F;
    void * gm_l0; /* fg */
    gm_t5hdnnftkup6m gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svuqipdfg8jie));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(42));
    gm_b0_1 t4 = gm_f_linef_768l1lj((void *)NULL, cx, NULL, t2, &(*(gm_t5hdnnftkup6m *)((uint8_t *)a1)), ((void *)&gm_tplkqb8bq1vg3ka), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rtonhdu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_rtonhdu F;
    void * gm_l0; /* fg */
    gm_t5hdnnftkup6m gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svuqipdfg8jie));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(42));
    gm_b0_1 t4 = gm_f_linef_768l1lj_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t5hdnnftkup6m *)((uint8_t *)a1)), ((void *)&gm_tplkqb8bq1vg3ka), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ubknr7g(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ubknr7g F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4a6h3o2n8s33));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(93));
    gm_b0_1 t4 = gm_f_linef_9fi0qm1((void *)NULL, cx, NULL, t2, &(*(gm_t586m754bse2v *)((uint8_t *)a1)), ((void *)&gm_tpll9g0ell7ocpk), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ubknr7g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ubknr7g F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4a6h3o2n8s33));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(93));
    gm_b0_1 t4 = gm_f_linef_9fi0qm1_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t586m754bse2v *)((uint8_t *)a1)), ((void *)&gm_tpll9g0ell7ocpk), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_up3h3jj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_up3h3jj F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s99236k10livu));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(16));
    gm_b0_1 t5 = gm_f_linef_7afcl2l((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplmm5mgnjalbfr), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_up3h3jj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_up3h3jj F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s99236k10livu));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(16));
    gm_b0_1 t5 = gm_f_linef_7afcl2l_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplmm5mgnjalbfr), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_v355qja(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_v355qja F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si731m8b0sr6s));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_linef_9379f24((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpla1fscog446dv), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_v355qja_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_v355qja F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si731m8b0sr6s));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_linef_9379f24_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpla1fscog446dv), t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_offsets_eh6vfle F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_of_e6hfj1r((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_offsets_eh6vfle F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_of_e6hfj1r_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_out_call_uj833o2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_out_call_uj833o2 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* ret */
    gm_b16_8 gm_l2; /* callee */
    gm_b16_8 gm_l3; /* args */
    gm_b16_8 gm_l4; /* r */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_f_result_var_rn01cvq((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t4;
    void * t5 = gm_l0;
    gm_b16_8 t6 = gm_l2;
    gm_b16_8 t7 = gm_l4;
    gm_b16_8 t8 = gm_l3;
    gm_tfeab279c16rr t9;
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t6);
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t7);
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 32), t8);
    gm_b0_1 t10 = gm_f_linef_bg1q0dr((void *)NULL, cx, NULL, t5, &t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = gm_l4;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_out_call_uj833o2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_out_call_uj833o2 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* ret */
    gm_b16_8 gm_l2; /* callee */
    gm_b16_8 gm_l3; /* args */
    gm_b16_8 gm_l4; /* r */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_f_result_var_rn01cvq_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t4;
    void * t5 = gm_l0;
    gm_b16_8 t6 = gm_l2;
    gm_b16_8 t7 = gm_l4;
    gm_b16_8 t8 = gm_l3;
    gm_tfeab279c16rr t9;
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t6);
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t7);
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 32), t8);
    gm_b0_1 t10 = gm_f_linef_bg1q0dr_sso7d0d((void *)NULL, cx, NULL, t5, &t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t11 = gm_l4;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_cty_e8tvhrm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_param_cty_e8tvhrm F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t4) {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sqtc9fffut4s2));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(12));
        gm_l2 = t5;
    } else {
        void * t6 = gm_l0;
        gm_t88rcucg1b7uk t7 = gm_l1;
        gm_b16_8 t8 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t8;
    }
    gm_b16_8 t9 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_cty_e8tvhrm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_param_cty_e8tvhrm F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t4) {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sqtc9fffut4s2));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(12));
        gm_l2 = t5;
    } else {
        void * t6 = gm_l0;
        gm_t88rcucg1b7uk t7 = gm_l1;
        gm_b16_8 t8 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t8;
    }
    gm_b16_8 t9 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_plain_cty_q9lhlci(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_plain_cty_q9lhlci F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* m */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l3;
    {
        {
            void * t4 = gm_l0;
            gm_t88rcucg1b7uk t5 = gm_l1;
            gm_f_mirror_lcjegsf((void *)&gm_l3, (void *)NULL, cx, NULL, t4, t5);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_l2 = t7;
            gm_b16_8 t8 = gm_l2;
            F.ret = t8;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_b16_8 t11 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t9, t10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_plain_cty_q9lhlci_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_plain_cty_q9lhlci F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* m */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l3;
    {
        {
            void * t4 = gm_l0;
            gm_t88rcucg1b7uk t5 = gm_l1;
            gm_f_mirror_lcjegsf_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t4, t5);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_l2 = t7;
            gm_b16_8 t8 = gm_l2;
            F.ret = t8;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_b16_8 t11 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t9, t10);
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
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_bytes_eocneng(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_bytes_eocneng F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t3) + 8) + 8));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_ptr_type_plain_sanetd4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_ptr_type_plain_sanetd4 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 35u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint8_t t5 = gm_f_fn_ptr_type_plain_bi8eu4l((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint8_t gm_f_ptr_type_plain_sanetd4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_ptr_type_plain_sanetd4 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 35u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint8_t t5 = gm_f_fn_ptr_type_plain_bi8eu4l_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_7shfu9u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_put_7shfu9u F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    gm_b16_8 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_f_entry_ciraui2((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_7shfu9u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_put_7shfu9u F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    gm_b16_8 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_f_entry_ciraui2_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_result_var_rn01cvq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_result_var_rn01cvq F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* ret */
    gm_b16_8 gm_l2; /* d */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = (uint8_t)(((((uint8_t *)t4) + 48))[16] != 0);
            if (!t5) {
                goto gm_lb2;
            }
            gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t4) + 48));
            gm_l2 = t6;
            void * t7 = gm_l0;
            gm_th2lqbo77pvsc t8;
            memset(&t8, 0, sizeof t8);
            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t7) + 48), t8);
            gm_b16_8 t9 = gm_l2;
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t10 = gm_l0;
    gm_t88rcucg1b7uk t11 = gm_l1;
    gm_b16_8 t12 = gm_f_tmp_uninit_jr39s5u((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t12;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_result_var_rn01cvq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_result_var_rn01cvq F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* ret */
    gm_b16_8 gm_l2; /* d */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = (uint8_t)(((((uint8_t *)t4) + 48))[16] != 0);
            if (!t5) {
                goto gm_lb2;
            }
            gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t4) + 48));
            gm_l2 = t6;
            void * t7 = gm_l0;
            gm_th2lqbo77pvsc t8;
            memset(&t8, 0, sizeof t8);
            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t7) + 48), t8);
            gm_b16_8 t9 = gm_l2;
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t10 = gm_l0;
    gm_t88rcucg1b7uk t11 = gm_l1;
    gm_b16_8 t12 = gm_f_tmp_uninit_jr39s5u_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t12;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_safe_sb_words_m802ahi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_safe_sb_words_m802ahi F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint64_t t4 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 8));
    if (t6 == 0) gm_trap("division by zero", gm_srcuvj7t66sp6i8, 41, 6);
    uint64_t t7 = (uint64_t)(t4 / t6);
    uint64_t t8 = (t7 > ((uint64_t)1ULL) ? t7 : ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) uint64_t gm_f_safe_sb_words_m802ahi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_safe_sb_words_m802ahi F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint64_t t4 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 8));
    if (t6 == 0) gm_trap("division by zero", gm_srcuvj7t66sp6i8, 41, 6);
    uint64_t t7 = (uint64_t)(t4 / t6);
    uint64_t t8 = (t7 > ((uint64_t)1ULL) ? t7 : ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_len_tr8o01v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_safe_slice_len_tr8o01v F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    gm_b16_8 gm_l3; /* n */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l2;
    uint8_t t3 = gm_f_is_temp_rrllgdr(t2);
    if (t3) {
        gm_b16_8 t4 = gm_l2;
        gm_l3 = t4;
    } else {
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = gm_l1;
        gm_b16_8 t7 = gm_l2;
        gm_b16_8 t8 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t5, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t8;
    }
    gm_b16_8 t9 = gm_l3;
    void * t10 = gm_l0;
    uint64_t t11 = gm_f_ptr_bytes_eocneng(t10);
    gm_t3877pk7lv748 t12;
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t9);
    GM_ST(uint64_t, ((uint8_t *)&t12 + 16), t11);
    gm_b16_8 t13 = gm_f_format_kknqfnf((void *)NULL, cx, NULL, &t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_len_tr8o01v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_safe_slice_len_tr8o01v F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    gm_b16_8 gm_l3; /* n */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l2;
    uint8_t t3 = gm_f_is_temp_rrllgdr(t2);
    if (t3) {
        gm_b16_8 t4 = gm_l2;
        gm_l3 = t4;
    } else {
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = gm_l1;
        gm_b16_8 t7 = gm_l2;
        gm_b16_8 t8 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t5, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t8;
    }
    gm_b16_8 t9 = gm_l3;
    void * t10 = gm_l0;
    uint64_t t11 = gm_f_ptr_bytes_eocneng(t10);
    gm_t3877pk7lv748 t12;
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t9);
    GM_ST(uint64_t, ((uint8_t *)&t12 + 16), t11);
    gm_b16_8 t13 = gm_f_format_kknqfnf_sso7d0d((void *)NULL, cx, NULL, &t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
    F.ret = t14;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_slice_5dt9121 F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* is_const */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    GM_STACK_CHECK(&F, 102u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_tbngattl1fo51 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 4), t4);
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)10ULL));
    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t6 + 8), t5);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_slice_5dt9121 F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* is_const */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    GM_STACK_CHECK(&F, 102u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_tbngattl1fo51 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 4), t4);
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)10ULL));
    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t6 + 8), t5);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_string_ty_j74ff0o F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_f_u8_ty_afkvj25((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t5 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t2, ((uint8_t)1), t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_string_ty_j74ff0o F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_f_u8_ty_afkvj25_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t5 = gm_f_slice_5dt9121_sso7d0d((void *)NULL, cx, NULL, t2, ((uint8_t)1), t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_kk94re3(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_string_ty_kk94re3 F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_kk94re3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_string_ty_kk94re3 F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_string_ty_j74ff0o_sso7d0d((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_8ekedsl(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_8ekedsl F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    void * t5 = (void *)(((uint8_t *)t4) + 8);
    gm_t88rcucg1b7uk t6 = gm_f_unit_ty_vgceilu((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = gm_f_zero_tlk13aa((void *)NULL, cx, NULL, t2, t6);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_8ekedsl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_8ekedsl F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    void * t5 = (void *)(((uint8_t *)t4) + 8);
    gm_t88rcucg1b7uk t6 = gm_f_unit_ty_vgceilu_sso7d0d((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = gm_f_zero_tlk13aa_sso7d0d((void *)NULL, cx, NULL, t2, t6);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_ty_vgceilu F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_ty_vgceilu F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3en7qlk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_3en7qlk F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su4qhq4tf7vke));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(413));
    gm_b0_1 t4 = gm_f_write_qd5c27u((void *)NULL, cx, NULL, t2, &(*(gm_thrf53cmdgq59 *)((uint8_t *)a1)), ((void *)&gm_tploergi022fu92), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3en7qlk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_3en7qlk F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su4qhq4tf7vke));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(413));
    gm_b0_1 t4 = gm_f_write_qd5c27u_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_thrf53cmdgq59 *)((uint8_t *)a1)), ((void *)&gm_tploergi022fu92), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_502hm86(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_502hm86 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqvgecd0v5l54));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(207));
    gm_b0_1 t4 = gm_f_write_hvsp2g7((void *)NULL, cx, NULL, t2, &(*(gm_ti71ll5knnvij *)((uint8_t *)a1)), ((void *)&gm_tplr9ocl0upgsti), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_502hm86_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_502hm86 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqvgecd0v5l54));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(207));
    gm_b0_1 t4 = gm_f_write_hvsp2g7_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_ti71ll5knnvij *)((uint8_t *)a1)), ((void *)&gm_tplr9ocl0upgsti), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6gil7oe(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_6gil7oe F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbvadn8cpbom2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(227));
    gm_b0_1 t4 = gm_f_write_k43dopo((void *)NULL, cx, NULL, t2, &(*(gm_t4h7ujcq6ba5p *)((uint8_t *)a1)), ((void *)&gm_tpl6ue06erksjt1), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6gil7oe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_6gil7oe F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbvadn8cpbom2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(227));
    gm_b0_1 t4 = gm_f_write_k43dopo_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t4h7ujcq6ba5p *)((uint8_t *)a1)), ((void *)&gm_tpl6ue06erksjt1), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6o17mnv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_6o17mnv F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stm46orgt9h8k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(316));
    gm_b0_1 t4 = gm_f_write_isshs6q((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplsthb0beh35ts), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6o17mnv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_6o17mnv F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stm46orgt9h8k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(316));
    gm_b0_1 t4 = gm_f_write_isshs6q_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplsthb0beh35ts), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_7dc0n3a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_7dc0n3a F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq7tob97ji30g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(589));
    gm_b0_1 t4 = gm_f_write_isshs6q((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl5jhqvjrqbu80), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_7dc0n3a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_7dc0n3a F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq7tob97ji30g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(589));
    gm_b0_1 t4 = gm_f_write_isshs6q_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl5jhqvjrqbu80), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fp9dg1h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_fp9dg1h F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s021pqnhopt43));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl5uqj3jbiq5f0), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fp9dg1h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_fp9dg1h F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s021pqnhopt43));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl5uqj3jbiq5f0), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mv65o15(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_mv65o15 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shfuf0tdpqgc0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(319));
    gm_b0_1 t4 = gm_f_write_53s6qp5((void *)NULL, cx, NULL, t2, &(*(gm_tobu7tlrkigeq *)((uint8_t *)a1)), ((void *)&gm_tpl578lpoev0s9s), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mv65o15_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_mv65o15 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shfuf0tdpqgc0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(319));
    gm_b0_1 t4 = gm_f_write_53s6qp5_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tobu7tlrkigeq *)((uint8_t *)a1)), ((void *)&gm_tpl578lpoev0s9s), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_otf2npe(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_otf2npe F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4uh375udgni3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(205));
    gm_b0_1 t4 = gm_f_write_gca9chf((void *)NULL, cx, NULL, t2, &(*(gm_tn96msocmj81h *)((uint8_t *)a1)), ((void *)&gm_tplu9669cm9mqja), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_otf2npe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_otf2npe F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4uh375udgni3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(205));
    gm_b0_1 t4 = gm_f_write_gca9chf_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tn96msocmj81h *)((uint8_t *)a1)), ((void *)&gm_tplu9669cm9mqja), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_pevu7u4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_pevu7u4 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sis7td48ftki1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(650));
    gm_b0_1 t4 = gm_f_write_gosg23k((void *)NULL, cx, NULL, t2, &(*(gm_tpjnu3ebd7fgf *)((uint8_t *)a1)), ((void *)&gm_tplgrl6a3b983mi), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_pevu7u4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_pevu7u4 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sis7td48ftki1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(650));
    gm_b0_1 t4 = gm_f_write_gosg23k_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tpjnu3ebd7fgf *)((uint8_t *)a1)), ((void *)&gm_tplgrl6a3b983mi), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_scdecr6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_scdecr6 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sofgn7ilt7vsg));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(16));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl81nh98hgo1rk), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_scdecr6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_scdecr6 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sofgn7ilt7vsg));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(16));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl81nh98hgo1rk), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_sslo1ir(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_sslo1ir F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjetu5176c70q));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(212));
    gm_b0_1 t4 = gm_f_write_gosg23k((void *)NULL, cx, NULL, t2, &(*(gm_tpjnu3ebd7fgf *)((uint8_t *)a1)), ((void *)&gm_tpl4js09etrrdbl), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_sslo1ir_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_sslo1ir F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjetu5176c70q));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(212));
    gm_b0_1 t4 = gm_f_write_gosg23k_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tpjnu3ebd7fgf *)((uint8_t *)a1)), ((void *)&gm_tpl4js09etrrdbl), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vp4v8ut(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_vp4v8ut F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sofgn7ilt7vsg));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(16));
    gm_b0_1 t5 = gm_f_write_vq1ifl4((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl81nh98hgo1rk), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vp4v8ut_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_vp4v8ut F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sofgn7ilt7vsg));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(16));
    gm_b0_1 t5 = gm_f_write_vq1ifl4_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl81nh98hgo1rk), t4);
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
inline __attribute__((aligned(4))) void gm_f_call_closure_mha9p1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_call_closure_mha9p1e F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* cv */
    gm_t88rcucg1b7uk gm_l2; /* cty */
    gm_b16_8 gm_l3; /* vals */
    gm_b16_8 gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* ret */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_b16_8 gm_l7; /* c */
    gm_b16_8 gm_l8; /* ccx */
    gm_b16_8 gm_l9; /* r */
    GM_STACK_CHECK(&F, 529u);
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
    gm_t6j6smj7qoctu gm_l10;
    gm_t5o0tpv5jka2l gm_l11;
    {
        void * t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_t88rcucg1b7uk t4 = gm_l2;
        gm_f_closure_context_a5dg326((void *)&gm_l10, (void *)NULL, cx, NULL, t2, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
    gm_l7 = t5;
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 16));
    gm_l8 = t6;
    {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l7;
        gm_tnpifv20irnph t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t8);
        gm_b16_8 t10 = gm_f_format_l0bpsnf((void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b16_8 t12 = gm_l7;
        gm_tnpifv20irnph t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
        gm_b16_8 t14 = gm_f_format_eir8aii((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        gm_b16_8 t16 = gm_l8;
        gm_b16_8 t17 = gm_l3;
        gm_b16_8 t18 = gm_l4;
        gm_t88rcucg1b7uk t19 = gm_l5;
        gm_tl874t2atnlh3 t20 = gm_l6;
        gm_f_call_indirect_khk02ee((void *)&gm_l11, (void *)NULL, cx, NULL, t7, t11, t15, t16, t17, t18, t19, ((uint8_t)1), ((uint8_t)0), t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t21) {
    } else {
        gm_t08olq97rscn3 t22 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l11) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t22);
        goto gm_fdone;
    }
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
    gm_l9 = t23;
    void * t24 = gm_l0;
    gm_b0_1 t25 = gm_f_check_unwind_2hji4bl((void *)NULL, cx, NULL, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t26 = gm_l9;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t26);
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
inline __attribute__((aligned(4))) void gm_f_call_closure_mha9p1e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_call_closure_mha9p1e F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* cv */
    gm_t88rcucg1b7uk gm_l2; /* cty */
    gm_b16_8 gm_l3; /* vals */
    gm_b16_8 gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* ret */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_b16_8 gm_l7; /* c */
    gm_b16_8 gm_l8; /* ccx */
    gm_b16_8 gm_l9; /* r */
    GM_STACK_CHECK(&F, 529u);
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
    gm_t6j6smj7qoctu gm_l10;
    gm_t5o0tpv5jka2l gm_l11;
    {
        void * t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_t88rcucg1b7uk t4 = gm_l2;
        gm_f_closure_context_a5dg326_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t2, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
    gm_l7 = t5;
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 16));
    gm_l8 = t6;
    {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l7;
        gm_tnpifv20irnph t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t8);
        gm_b16_8 t10 = gm_f_format_l0bpsnf_sso7d0d((void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b16_8 t12 = gm_l7;
        gm_tnpifv20irnph t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
        gm_b16_8 t14 = gm_f_format_eir8aii_sso7d0d((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        gm_b16_8 t16 = gm_l8;
        gm_b16_8 t17 = gm_l3;
        gm_b16_8 t18 = gm_l4;
        gm_t88rcucg1b7uk t19 = gm_l5;
        gm_tl874t2atnlh3 t20 = gm_l6;
        gm_f_call_indirect_khk02ee_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t7, t11, t15, t16, t17, t18, t19, ((uint8_t)1), ((uint8_t)0), t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t21) {
    } else {
        gm_t08olq97rscn3 t22 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l11) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t22);
        goto gm_fdone;
    }
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
    gm_l9 = t23;
    void * t24 = gm_l0;
    gm_b0_1 t25 = gm_f_check_unwind_2hji4bl_sso7d0d((void *)NULL, cx, NULL, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t26 = gm_l9;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t26);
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
__attribute__((aligned(4))) void gm_f_call_fn_q122g0r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_call_fn_q122g0r F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* rt */
    uint32_t gm_l2; /* f */
    gm_b16_8 gm_l3; /* vals */
    gm_b16_8 gm_l4; /* arg_tys */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* def */
    gm_b16_8 gm_l7; /* env */
    uint32_t gm_l8; /* p */
    uint32_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* <tmp> */
    uint32_t gm_l11; /* l */
    gm_b16_8 gm_l12; /* up */
    uint32_t gm_l13; /* fid */
    gm_b16_8 gm_l14; /* name */
    gm_t9805qtonbsag gm_l15; /* chosen_spec */
    uint32_t gm_l16; /* sn */
    uint32_t gm_l17; /* s */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint32_t gm_l21; /* p */
    gm_b16_8 gm_l22; /* r */
    uint8_t gm_l23; /* foreign_ */
    gm_b16_8 gm_l24; /* ftys */
    uint64_t gm_l25; /* n */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* i */
    gm_t88rcucg1b7uk gm_l30; /* t */
    gm_b16_8 gm_l31; /* call */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    gm_b16_8 gm_l35; /* a */
    gm_b16_8 gm_l36; /* c2 */
    gm_b16_8 gm_l37; /* cx */
    gm_b16_8 gm_l38; /* args */
    gm_b16_8 gm_l39; /* call */
    GM_STACK_CHECK(&F, 3015u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tommf4j9upomc gm_l40;
    gm_t9805qtonbsag gm_l41;
    gm_t5o0tpv5jka2l gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    {
        void * t37 = gm_l0;
        void * t38 = GM_LD(void *, ((uint8_t *)t37));
        uint32_t t39 = gm_l2;
        gm_b0_1 t40 = gm_f_queue_cd51r8c((void *)NULL, cx, NULL, t38, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t41 = gm_l0;
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = GM_LD(void *, ((uint8_t *)t42));
        uint32_t t44 = gm_l2;
        void * t45 = gm_f_func_27r26el((void *)NULL, cx, NULL, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t45;
        gm_b16_8 t46;
        GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s04qus0luoga5));
        GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(4));
        gm_l7 = t46;
        {
            {
                void * t47 = gm_l6;
                uint8_t t48 = (uint8_t)(((((uint8_t *)t47) + 88))[4] != 0);
                if (!t48) {
                    goto gm_lb2;
                }
                uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)t47) + 88));
                gm_l8 = t49;
                gm_l10 = ((uint32_t)0ULL);
                gm_l9 = ((uint32_t)64ULL);
                {
                    for (;;) {
                        uint32_t t50 = gm_l10;
                        uint32_t t51 = gm_l9;
                        uint8_t t52 = (t50 < t51);
                        if (!t52) {
                            goto gm_lb3;
                        }
                        {
                            {
                                {
                                    uint32_t t53 = gm_l10;
                                    gm_l11 = t53;
                                    void * t54 = gm_l0;
                                    uint32_t t55 = gm_l11;
                                    gm_f_frame_up_g8486eu((void *)&gm_l40, (void *)NULL, cx, NULL, t54, t55);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l40));
                                    gm_l12 = t56;
                                    uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)&gm_l40) + 16));
                                    gm_l13 = t57;
                                    uint32_t t58 = gm_l13;
                                    uint32_t t59 = gm_l8;
                                    uint8_t t60 = ((t58 == t59));
                                    if (t60) {
                                        gm_b16_8 t61 = gm_l12;
                                        gm_l7 = t61;
                                        goto gm_lb3;
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 100, 9);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint32_t t62 = gm_l10;
                        uint32_t t63 = (uint32_t)((uint32_t)t62 + (uint32_t)((uint32_t)1ULL));
                        gm_l10 = t63;
                    }
                }
gm_lb3:;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(0));
        gm_l14 = t64;
        gm_t9805qtonbsag t65;
        memset(&t65, 0, sizeof t65);
        gm_l15 = t65;
        {
            {
                void * t66 = gm_l0;
                uint8_t t67 = (uint8_t)(((((uint8_t *)t66) + 40))[4] != 0);
                if (!t67) {
                    goto gm_lb9;
                }
                uint32_t t68 = GM_LD(uint32_t, (((uint8_t *)t66) + 40));
                gm_l16 = t68;
                void * t69 = gm_l0;
                gm_t9805qtonbsag t70;
                memset(&t70, 0, sizeof t70);
                GM_ST(gm_t9805qtonbsag, (((uint8_t *)t69) + 40), t70);
                uint32_t t71 = gm_l16;
                gm_t9805qtonbsag t72;
                GM_ST(uint8_t, (uint8_t *)&t72 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t72 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t72), t71);
                ((uint8_t *)&t72)[4] = 1;
                gm_l15 = t72;
                void * t73 = gm_l0;
                void * t74 = GM_LD(void *, ((uint8_t *)t73));
                uint32_t t75 = gm_l2;
                uint32_t t76 = gm_l16;
                gm_b16_8 t77 = gm_f_queue_spec_khngsmv((void *)NULL, cx, NULL, t74, t75, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l14 = t77;
                goto gm_lb8;
            }
gm_lb9:;
        }
gm_lb8:;
    }
    {
        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
        uint8_t t79 = ((t78 == ((uint64_t)0ULL)));
        if (t79) {
            {
                {
                    void * t80 = gm_l0;
                    uint32_t t81 = gm_l2;
                    gm_t9805qtonbsag t82 = gm_f_passed_spec_rvmvr8h((void *)NULL, cx, NULL, t80, t81);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l41 = t82;
                    uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l41))[4] != 0);
                    if (!t83) {
                        goto gm_lb11;
                    }
                    uint32_t t84 = GM_LD(uint32_t, ((uint8_t *)&gm_l41));
                    gm_l17 = t84;
                    uint32_t t85 = gm_l17;
                    gm_t9805qtonbsag t86;
                    GM_ST(uint8_t, (uint8_t *)&t86 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t86 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t86), t85);
                    ((uint8_t *)&t86)[4] = 1;
                    gm_l15 = t86;
                    void * t87 = gm_l0;
                    void * t88 = GM_LD(void *, ((uint8_t *)t87));
                    uint32_t t89 = gm_l2;
                    uint32_t t90 = gm_l17;
                    gm_b16_8 t91 = gm_f_queue_spec_khngsmv((void *)NULL, cx, NULL, t88, t89, t90);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t91;
                    goto gm_lb10;
                }
gm_lb11:;
                void * t92 = gm_l0;
                void * t93 = GM_LD(void *, ((uint8_t *)t92));
                uint32_t t94 = gm_l2;
                gm_b16_8 t95 = gm_f_callee_name_4k9m9s6((void *)NULL, cx, NULL, t93, t94);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l14 = t95;
            }
gm_lb10:;
        }
        gm_trqfvmjtt4sij t96;
        gm_f_list_nof7vfj((void *)&t96, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l18 = t96;
        void * t97 = gm_l6;
        gm_b16_8 t98 = GM_LD(gm_b16_8, (((uint8_t *)t97) + 32));
        gm_l19 = t98;
        gm_l20 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t99 = gm_l20;
                uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                uint8_t t101 = (t99 < t100);
                if (!t101) {
                    goto gm_lb12;
                }
                {
                    void * t102 = GM_LD(void *, ((uint8_t *)&gm_l19));
                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint64_t t104 = gm_l20;
                    {
                        {
                            uint32_t t105 = GM_LD(uint32_t, (((uint8_t *)t102) + (uintptr_t)t104 * 4));
                            gm_l21 = t105;
                            void * t106 = (void *)((uint8_t *)&F.l18);
                            void * t107 = gm_l6;
                            void * t108 = GM_LD(void *, (((uint8_t *)t107) + 48));
                            uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t107) + 48) + 8));
                            uint32_t t110 = gm_l21;
                            if ((uintptr_t)t110 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t110, t109, gm_srcmeaag4q4qrjl, 124, 36);
                            gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t108) + (uintptr_t)t110 * 40) + 16));
                            gm_b0_1 t112 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t106, t111);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 124, 5);
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t113 = gm_l20;
                uint64_t t114 = (uint64_t)((uint64_t)t113 + (uint64_t)((uint64_t)1ULL));
                gm_l20 = t114;
            }
        }
gm_lb12:;
        gm_b16_8 t115;
        GM_ST(void *, (uint8_t *)&t115, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(0));
        gm_l22 = t115;
        void * t116 = gm_l0;
        void * t117 = GM_LD(void *, ((uint8_t *)t116));
        uint32_t t118 = gm_l2;
        uint8_t t119 = gm_f_is_plain_qr08i40((void *)NULL, cx, NULL, t117, t118);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t119) {
            void * t120 = gm_l6;
            {
                {
                    uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)t120) + 96) + 0));
                    uint8_t t122 = (uint8_t)(t121 == ((uint8_t)3ULL));
                    if (!t122) {
                        goto gm_lb18;
                    }
                    gm_l23 = ((uint8_t)1);
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    gm_l23 = ((uint8_t)0);
                    goto gm_lb17;
                }
gm_lb19:;
                gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 127, 21);
            }
gm_lb17:;
            {
                {
                    void * t123 = gm_l0;
                    void * t124 = GM_LD(void *, ((uint8_t *)t123));
                    uint8_t t125 = GM_LD(uint8_t, ((((uint8_t *)t124) + 1240) + 2));
                    if (!t125) {
                        goto gm_lb21;
                    }
                    uint8_t t126 = gm_l23;
                    if (!t126) {
                        goto gm_lb21;
                    }
                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t129 = (t127 >= t128);
                    if (t129) {
                        gm_b16_8 t130 = gm_l4;
                        gm_l24 = t130;
                    } else {
                        gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                        gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&t131));
                        gm_l24 = t132;
                    }
                    {
                        void * t133 = gm_l0;
                        gm_t88rcucg1b7uk t134 = gm_l1;
                        uint32_t t135 = gm_l2;
                        gm_b16_8 t136 = gm_l3;
                        gm_b16_8 t137 = gm_l24;
                        gm_tl874t2atnlh3 t138 = gm_l5;
                        gm_f_safe_foreign_call_f6mrbu4((void *)&gm_l42, (void *)NULL, cx, NULL, t133, t134, t135, t136, t137, t138);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t139 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
                    if (t139) {
                    } else {
                        gm_t08olq97rscn3 t140 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l42) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t140);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t141 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l42) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t141);
                        goto gm_fdone;
                    }
                }
gm_lb21:;
            }
gm_lb20:;
            uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&F.l18) + 8));
            uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t144 = (t142 < t143 ? t142 : t143);
            gm_l25 = t144;
            {
                gm_trqfvmjtt4sij t145;
                gm_f_list_epvducg((void *)&t145, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l26 = t145;
            }
            gm_l28 = ((uint64_t)0ULL);
            uint64_t t146 = gm_l25;
            gm_l27 = t146;
            {
                for (;;) {
                    uint64_t t147 = gm_l28;
                    uint64_t t148 = gm_l27;
                    uint8_t t149 = (t147 < t148);
                    if (!t149) {
                        goto gm_lb22;
                    }
                    {
                        {
                            {
                                uint64_t t150 = gm_l28;
                                gm_l29 = t150;
                                void * t151 = GM_LD(void *, ((uint8_t *)&F.l18));
                                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&F.l18) + 8));
                                uint64_t t153 = gm_l29;
                                if ((uintptr_t)t153 >= (uintptr_t)(t152)) gm_trap_index((uintptr_t)t153, t152, gm_srcmeaag4q4qrjl, 136, 18);
                                gm_t88rcucg1b7uk t154 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t151) + (uintptr_t)t153 * 4));
                                gm_l30 = t154;
                                void * t155 = gm_l0;
                                void * t156 = GM_LD(void *, ((uint8_t *)t155));
                                uint8_t t157 = GM_LD(uint8_t, ((((uint8_t *)t156) + 1240) + 2));
                                if (t157) {
                                    void * t158 = (void *)((uint8_t *)&F.l26);
                                    void * t159 = gm_l0;
                                    gm_t88rcucg1b7uk t160 = gm_l30;
                                    void * t161 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                    uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t163 = gm_l29;
                                    if ((uintptr_t)t163 >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)t163, t162, gm_srcmeaag4q4qrjl, 138, 43);
                                    gm_b16_8 t164 = GM_LD(gm_b16_8, (((uint8_t *)t161) + (uintptr_t)t163 * 16));
                                    gm_b16_8 t165 = gm_f_gamma_arg_ldsagr2((void *)NULL, cx, NULL, t159, t160, t164);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t166 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t158, t165);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                } else {
                                    {
                                        {
                                            uint8_t t167 = gm_l23;
                                            uint8_t t168 = (uint8_t)!t167;
                                            if (!t168) {
                                                goto gm_lb28;
                                            }
                                            void * t169 = gm_l0;
                                            void * t170 = GM_LD(void *, ((uint8_t *)t169));
                                            void * t171 = (void *)(((uint8_t *)t170) + 8);
                                            gm_t88rcucg1b7uk t172 = gm_l30;
                                            uint8_t t173 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t171, t172);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            if (!t173) {
                                                goto gm_lb28;
                                            }
                                            void * t174 = (void *)((uint8_t *)&F.l26);
                                            void * t175 = gm_l0;
                                            gm_t88rcucg1b7uk t176 = gm_l30;
                                            void * t177 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                            uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                            uint64_t t179 = gm_l29;
                                            if ((uintptr_t)t179 >= (uintptr_t)(t178)) gm_trap_index((uintptr_t)t179, t178, gm_srcmeaag4q4qrjl, 141, 43);
                                            gm_b16_8 t180 = GM_LD(gm_b16_8, (((uint8_t *)t177) + (uintptr_t)t179 * 16));
                                            gm_b16_8 t181 = gm_f_gamma_arg_ldsagr2((void *)NULL, cx, NULL, t175, t176, t180);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t182 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t174, t181);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb27;
                                        }
gm_lb28:;
                                        void * t183 = (void *)((uint8_t *)&F.l26);
                                        void * t184 = gm_l0;
                                        gm_t88rcucg1b7uk t185 = gm_l30;
                                        void * t186 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                        uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint64_t t188 = gm_l29;
                                        if ((uintptr_t)t188 >= (uintptr_t)(t187)) gm_trap_index((uintptr_t)t188, t187, gm_srcmeaag4q4qrjl, 143, 45);
                                        gm_b16_8 t189 = GM_LD(gm_b16_8, (((uint8_t *)t186) + (uintptr_t)t188 * 16));
                                        gm_b16_8 t190 = gm_f_plain_value_e380k1u((void *)NULL, cx, NULL, t184, t185, t189);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t191 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t183, t190);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
gm_lb27:;
                                }
                                goto gm_lb25;
                            }
gm_lb26:;
                            gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 135, 9);
                        }
gm_lb25:;
                    }
gm_lb24:;
                    uint64_t t192 = gm_l28;
                    uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                    gm_l28 = t193;
                }
            }
gm_lb22:;
            void * t194 = (void *)((uint8_t *)&F.l26);
            void * t195 = GM_LD(void *, ((uint8_t *)&gm_l3));
            uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t197 = gm_l25;
            uint64_t t198 = (uintptr_t)t197;
            uint64_t t199 = (uintptr_t)t196;
            if (t198 > t199 || t199 > (uintptr_t)t196) gm_trap_slice(t198, t199, t196, gm_srcmeaag4q4qrjl, 146, 21);
            uint64_t t200 = ((uintptr_t)t196) - (uintptr_t)t197;
            gm_b16_8 t201;
            GM_ST(void *, (uint8_t *)&t201, (void *)(((uint8_t *)t195 + (uintptr_t)t197 * 16)));
            GM_ST(uintptr_t, (uint8_t *)&t201 + 8, (uintptr_t)(t200));
            gm_b0_1 t202 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t194, t201);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_b16_8 t203 = gm_l14;
                gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&t204));
                gm_b16_8 t206;
                GM_ST(void *, (uint8_t *)&t206, (void *)(gm_sg5gdnrith2i6));
                GM_ST(uintptr_t, (uint8_t *)&t206 + 8, (uintptr_t)(2));
                gm_b16_8 t207 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t205, t206);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t208;
                GM_ST(gm_b16_8, ((uint8_t *)&t208 + 0), t203);
                GM_ST(gm_b16_8, ((uint8_t *)&t208 + 16), t207);
                gm_b16_8 t209 = gm_f_format_99gc605((void *)NULL, cx, NULL, &t208);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t210 = GM_LD(gm_b16_8, ((uint8_t *)&t209));
                gm_l31 = t210;
            }
            {
                {
                    uint8_t t211 = gm_l23;
                    uint8_t t212 = (uint8_t)!t211;
                    if (!t212) {
                        goto gm_lb30;
                    }
                    void * t213 = gm_l0;
                    void * t214 = GM_LD(void *, ((uint8_t *)t213));
                    void * t215 = (void *)(((uint8_t *)t214) + 8);
                    void * t216 = gm_l6;
                    gm_t88rcucg1b7uk t217 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t216) + 64));
                    uint8_t t218 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t215, t217);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (!t218) {
                        goto gm_lb30;
                    }
                    gm_trqfvmjtt4sij t219;
                    gm_f_list_uvfu1k1((void *)&t219, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l32 = t219;
                    gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                    gm_l33 = t220;
                    gm_l34 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t221 = gm_l34;
                            uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                            uint8_t t223 = (t221 < t222);
                            if (!t223) {
                                goto gm_lb31;
                            }
                            {
                                void * t224 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                uint64_t t226 = gm_l34;
                                {
                                    {
                                        gm_b16_8 t227 = GM_LD(gm_b16_8, (((uint8_t *)t224) + (uintptr_t)t226 * 16));
                                        gm_l35 = t227;
                                        void * t228 = (void *)((uint8_t *)&F.l32);
                                        gm_b16_8 t229 = gm_l35;
                                        gm_tnpifv20irnph t230;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t230 + 0), t229);
                                        gm_b0_1 t231 = gm_f_write_fp9dg1h((void *)NULL, cx, NULL, t228, t230);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 150, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t232 = gm_l34;
                            uint64_t t233 = (uint64_t)((uint64_t)t232 + (uint64_t)((uint64_t)1ULL));
                            gm_l34 = t233;
                        }
                    }
gm_lb31:;
                    void * t234 = gm_l0;
                    void * t235 = gm_l6;
                    gm_t88rcucg1b7uk t236 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t235) + 64));
                    gm_b16_8 t237 = gm_l14;
                    gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                    gm_b16_8 t239 = GM_LD(gm_b16_8, ((uint8_t *)&t238));
                    gm_b16_8 t240 = gm_f_out_call_uj833o2((void *)NULL, cx, NULL, t234, t236, t237, t239);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t240;
                    goto gm_lb29;
                }
gm_lb30:;
                void * t241 = gm_l0;
                void * t242 = GM_LD(void *, ((uint8_t *)t241));
                void * t243 = (void *)(((uint8_t *)t242) + 8);
                void * t244 = gm_l6;
                gm_t88rcucg1b7uk t245 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t244) + 64));
                uint8_t t246 = gm_f_is_void_vs2outo(t243, GM_CONV(gm_csguankko4lmhd, t245));
                if (t246) {
                    void * t247 = gm_l0;
                    gm_b16_8 t248 = gm_l31;
                    gm_tnpifv20irnph t249;
                    GM_ST(gm_b16_8, ((uint8_t *)&t249 + 0), t248);
                    gm_b0_1 t250 = gm_f_linef_qqk2cu4((void *)NULL, cx, NULL, t247, t249);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t251 = gm_l0;
                    gm_t88rcucg1b7uk t252 = gm_l1;
                    gm_b16_8 t253 = gm_f_zero_tlk13aa((void *)NULL, cx, NULL, t251, t252);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t253;
                } else {
                    void * t254 = gm_l0;
                    void * t255 = GM_LD(void *, ((uint8_t *)t254));
                    uint8_t t256 = GM_LD(uint8_t, ((((uint8_t *)t255) + 1240) + 2));
                    if (t256) {
                        gm_l43 = ((uint8_t)1);
                    } else {
                        uint8_t t257 = gm_l23;
                        uint8_t t258 = (uint8_t)!t257;
                        if (t258) {
                            void * t259 = gm_l0;
                            void * t260 = GM_LD(void *, ((uint8_t *)t259));
                            void * t261 = (void *)(((uint8_t *)t260) + 8);
                            void * t262 = gm_l6;
                            gm_t88rcucg1b7uk t263 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t262) + 64));
                            uint8_t t264 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t261, t263);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l44 = t264;
                        } else {
                            gm_l44 = ((uint8_t)0);
                        }
                        uint8_t t265 = gm_l44;
                        gm_l43 = t265;
                    }
                    uint8_t t266 = gm_l43;
                    if (t266) {
                        gm_b16_8 t267 = gm_l31;
                        gm_l36 = t267;
                    } else {
                        void * t268 = gm_l0;
                        void * t269 = gm_l6;
                        gm_t88rcucg1b7uk t270 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t269) + 64));
                        gm_b16_8 t271 = gm_l31;
                        gm_b16_8 t272 = gm_f_gamma_value_rgbfhcc((void *)NULL, cx, NULL, t268, t270, t271);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l36 = t272;
                    }
                    void * t273 = gm_l0;
                    gm_t88rcucg1b7uk t274 = gm_l1;
                    gm_b16_8 t275 = gm_l36;
                    gm_b16_8 t276 = gm_f_call_result_vg14o5p((void *)NULL, cx, NULL, t273, t274, t275);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t276;
                }
            }
gm_lb29:;
        } else {
            void * t277 = gm_l0;
            gm_b16_8 t278 = GM_LD(gm_b16_8, (((uint8_t *)t277) + 224));
            gm_l37 = t278;
            void * t279 = gm_l0;
            gm_b16_8 t280 = gm_l3;
            gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
            gm_b16_8 t282 = GM_LD(gm_b16_8, ((uint8_t *)&t281));
            gm_b16_8 t283 = gm_f_gamma_args_jb6l3ik((void *)NULL, cx, NULL, t279, t280, t282);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l38 = t283;
            void * t284 = gm_l0;
            void * t285 = GM_LD(void *, ((uint8_t *)t284));
            void * t286 = (void *)(((uint8_t *)t285) + 8);
            void * t287 = gm_l6;
            gm_t88rcucg1b7uk t288 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t287) + 64));
            uint8_t t289 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t286, t288);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t289) {
                void * t290 = gm_l0;
                void * t291 = gm_l6;
                gm_t88rcucg1b7uk t292 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t291) + 64));
                gm_b16_8 t293 = gm_l14;
                gm_b16_8 t294 = gm_l7;
                gm_b16_8 t295 = gm_l37;
                gm_b16_8 t296 = gm_l38;
                gm_tfeab279c16rr t297;
                GM_ST(gm_b16_8, ((uint8_t *)&t297 + 0), t294);
                GM_ST(gm_b16_8, ((uint8_t *)&t297 + 16), t295);
                GM_ST(gm_b16_8, ((uint8_t *)&t297 + 32), t296);
                gm_b16_8 t298 = gm_f_format_0mp0khb((void *)NULL, cx, NULL, &t297);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                gm_b16_8 t300 = gm_f_out_call_uj833o2((void *)NULL, cx, NULL, t290, t292, t293, t299);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t300;
            } else {
                gm_b16_8 t301 = gm_l14;
                gm_b16_8 t302 = gm_l7;
                gm_b16_8 t303 = gm_l37;
                gm_b16_8 t304 = gm_l38;
                gm_t0uuhaljsf410 t305;
                GM_ST(gm_b16_8, ((uint8_t *)&t305 + 0), t301);
                GM_ST(gm_b16_8, ((uint8_t *)&t305 + 16), t302);
                GM_ST(gm_b16_8, ((uint8_t *)&t305 + 32), t303);
                GM_ST(gm_b16_8, ((uint8_t *)&t305 + 48), t304);
                gm_b16_8 t306 = gm_f_format_570tujl((void *)NULL, cx, NULL, &t305);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l39 = t306;
                void * t307 = gm_l0;
                gm_t88rcucg1b7uk t308 = gm_l1;
                gm_b16_8 t309 = gm_l39;
                gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&t309));
                gm_b16_8 t311 = gm_f_call_result_vg14o5p((void *)NULL, cx, NULL, t307, t308, t310);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t311;
            }
        }
    }
    {
        void * t312 = gm_l0;
        void * t313 = GM_LD(void *, ((uint8_t *)t312));
        void * t314 = (void *)(((uint8_t *)t313) + 2808);
        uint32_t t315 = gm_l2;
        gm_t9805qtonbsag t316 = gm_l15;
        uint8_t t317 = gm_f_clone_may_unwind_u69scgj((void *)NULL, cx, NULL, t314, t315, t316);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t317) {
            void * t318 = gm_l0;
            gm_b0_1 t319 = gm_f_check_unwind_2hji4bl((void *)NULL, cx, NULL, t318);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_b16_8 t320 = gm_l22;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t320);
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
__attribute__((aligned(4))) void gm_f_call_fn_q122g0r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_call_fn_q122g0r F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* rt */
    uint32_t gm_l2; /* f */
    gm_b16_8 gm_l3; /* vals */
    gm_b16_8 gm_l4; /* arg_tys */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* def */
    gm_b16_8 gm_l7; /* env */
    uint32_t gm_l8; /* p */
    uint32_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* <tmp> */
    uint32_t gm_l11; /* l */
    gm_b16_8 gm_l12; /* up */
    uint32_t gm_l13; /* fid */
    gm_b16_8 gm_l14; /* name */
    gm_t9805qtonbsag gm_l15; /* chosen_spec */
    uint32_t gm_l16; /* sn */
    uint32_t gm_l17; /* s */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint32_t gm_l21; /* p */
    gm_b16_8 gm_l22; /* r */
    uint8_t gm_l23; /* foreign_ */
    gm_b16_8 gm_l24; /* ftys */
    uint64_t gm_l25; /* n */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* i */
    gm_t88rcucg1b7uk gm_l30; /* t */
    gm_b16_8 gm_l31; /* call */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    gm_b16_8 gm_l35; /* a */
    gm_b16_8 gm_l36; /* c2 */
    gm_b16_8 gm_l37; /* cx */
    gm_b16_8 gm_l38; /* args */
    gm_b16_8 gm_l39; /* call */
    GM_STACK_CHECK(&F, 3015u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tommf4j9upomc gm_l40;
    gm_t9805qtonbsag gm_l41;
    gm_t5o0tpv5jka2l gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    {
        void * t37 = gm_l0;
        void * t38 = GM_LD(void *, ((uint8_t *)t37));
        uint32_t t39 = gm_l2;
        gm_b0_1 t40 = gm_f_queue_cd51r8c_sso7d0d((void *)NULL, cx, NULL, t38, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t41 = gm_l0;
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        void * t43 = GM_LD(void *, ((uint8_t *)t42));
        uint32_t t44 = gm_l2;
        void * t45 = gm_f_func_27r26el_sso7d0d((void *)NULL, cx, NULL, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t45;
        gm_b16_8 t46;
        GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s04qus0luoga5));
        GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(4));
        gm_l7 = t46;
        {
            {
                void * t47 = gm_l6;
                uint8_t t48 = (uint8_t)(((((uint8_t *)t47) + 88))[4] != 0);
                if (!t48) {
                    goto gm_lb2;
                }
                uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)t47) + 88));
                gm_l8 = t49;
                gm_l10 = ((uint32_t)0ULL);
                gm_l9 = ((uint32_t)64ULL);
                {
                    for (;;) {
                        uint32_t t50 = gm_l10;
                        uint32_t t51 = gm_l9;
                        uint8_t t52 = (t50 < t51);
                        if (!t52) {
                            goto gm_lb3;
                        }
                        {
                            {
                                {
                                    uint32_t t53 = gm_l10;
                                    gm_l11 = t53;
                                    void * t54 = gm_l0;
                                    uint32_t t55 = gm_l11;
                                    gm_f_frame_up_g8486eu_sso7d0d((void *)&gm_l40, (void *)NULL, cx, NULL, t54, t55);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l40));
                                    gm_l12 = t56;
                                    uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)&gm_l40) + 16));
                                    gm_l13 = t57;
                                    uint32_t t58 = gm_l13;
                                    uint32_t t59 = gm_l8;
                                    uint8_t t60 = ((t58 == t59));
                                    if (t60) {
                                        gm_b16_8 t61 = gm_l12;
                                        gm_l7 = t61;
                                        goto gm_lb3;
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 100, 9);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint32_t t62 = gm_l10;
                        uint32_t t63 = (uint32_t)((uint32_t)t62 + (uint32_t)((uint32_t)1ULL));
                        gm_l10 = t63;
                    }
                }
gm_lb3:;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(0));
        gm_l14 = t64;
        gm_t9805qtonbsag t65;
        memset(&t65, 0, sizeof t65);
        gm_l15 = t65;
        {
            {
                void * t66 = gm_l0;
                uint8_t t67 = (uint8_t)(((((uint8_t *)t66) + 40))[4] != 0);
                if (!t67) {
                    goto gm_lb9;
                }
                uint32_t t68 = GM_LD(uint32_t, (((uint8_t *)t66) + 40));
                gm_l16 = t68;
                void * t69 = gm_l0;
                gm_t9805qtonbsag t70;
                memset(&t70, 0, sizeof t70);
                GM_ST(gm_t9805qtonbsag, (((uint8_t *)t69) + 40), t70);
                uint32_t t71 = gm_l16;
                gm_t9805qtonbsag t72;
                GM_ST(uint8_t, (uint8_t *)&t72 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t72 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t72), t71);
                ((uint8_t *)&t72)[4] = 1;
                gm_l15 = t72;
                void * t73 = gm_l0;
                void * t74 = GM_LD(void *, ((uint8_t *)t73));
                uint32_t t75 = gm_l2;
                uint32_t t76 = gm_l16;
                gm_b16_8 t77 = gm_f_queue_spec_khngsmv_sso7d0d((void *)NULL, cx, NULL, t74, t75, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l14 = t77;
                goto gm_lb8;
            }
gm_lb9:;
        }
gm_lb8:;
    }
    {
        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
        uint8_t t79 = ((t78 == ((uint64_t)0ULL)));
        if (t79) {
            {
                {
                    void * t80 = gm_l0;
                    uint32_t t81 = gm_l2;
                    gm_t9805qtonbsag t82 = gm_f_passed_spec_rvmvr8h_sso7d0d((void *)NULL, cx, NULL, t80, t81);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l41 = t82;
                    uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l41))[4] != 0);
                    if (!t83) {
                        goto gm_lb11;
                    }
                    uint32_t t84 = GM_LD(uint32_t, ((uint8_t *)&gm_l41));
                    gm_l17 = t84;
                    uint32_t t85 = gm_l17;
                    gm_t9805qtonbsag t86;
                    GM_ST(uint8_t, (uint8_t *)&t86 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t86 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t86), t85);
                    ((uint8_t *)&t86)[4] = 1;
                    gm_l15 = t86;
                    void * t87 = gm_l0;
                    void * t88 = GM_LD(void *, ((uint8_t *)t87));
                    uint32_t t89 = gm_l2;
                    uint32_t t90 = gm_l17;
                    gm_b16_8 t91 = gm_f_queue_spec_khngsmv_sso7d0d((void *)NULL, cx, NULL, t88, t89, t90);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t91;
                    goto gm_lb10;
                }
gm_lb11:;
                void * t92 = gm_l0;
                void * t93 = GM_LD(void *, ((uint8_t *)t92));
                uint32_t t94 = gm_l2;
                gm_b16_8 t95 = gm_f_callee_name_4k9m9s6_sso7d0d((void *)NULL, cx, NULL, t93, t94);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l14 = t95;
            }
gm_lb10:;
        }
        gm_trqfvmjtt4sij t96;
        gm_f_list_nof7vfj_sso7d0d((void *)&t96, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l18 = t96;
        void * t97 = gm_l6;
        gm_b16_8 t98 = GM_LD(gm_b16_8, (((uint8_t *)t97) + 32));
        gm_l19 = t98;
        gm_l20 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t99 = gm_l20;
                uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                uint8_t t101 = (t99 < t100);
                if (!t101) {
                    goto gm_lb12;
                }
                {
                    void * t102 = GM_LD(void *, ((uint8_t *)&gm_l19));
                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint64_t t104 = gm_l20;
                    {
                        {
                            uint32_t t105 = GM_LD(uint32_t, (((uint8_t *)t102) + (uintptr_t)t104 * 4));
                            gm_l21 = t105;
                            void * t106 = (void *)((uint8_t *)&F.l18);
                            void * t107 = gm_l6;
                            void * t108 = GM_LD(void *, (((uint8_t *)t107) + 48));
                            uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t107) + 48) + 8));
                            uint32_t t110 = gm_l21;
                            if ((uintptr_t)t110 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t110, t109, gm_srcmeaag4q4qrjl, 124, 36);
                            gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t108) + (uintptr_t)t110 * 40) + 16));
                            gm_b0_1 t112 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t106, t111);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 124, 5);
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t113 = gm_l20;
                uint64_t t114 = (uint64_t)((uint64_t)t113 + (uint64_t)((uint64_t)1ULL));
                gm_l20 = t114;
            }
        }
gm_lb12:;
        gm_b16_8 t115;
        GM_ST(void *, (uint8_t *)&t115, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(0));
        gm_l22 = t115;
        void * t116 = gm_l0;
        void * t117 = GM_LD(void *, ((uint8_t *)t116));
        uint32_t t118 = gm_l2;
        uint8_t t119 = gm_f_is_plain_qr08i40_sso7d0d((void *)NULL, cx, NULL, t117, t118);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t119) {
            void * t120 = gm_l6;
            {
                {
                    uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)t120) + 96) + 0));
                    uint8_t t122 = (uint8_t)(t121 == ((uint8_t)3ULL));
                    if (!t122) {
                        goto gm_lb18;
                    }
                    gm_l23 = ((uint8_t)1);
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    gm_l23 = ((uint8_t)0);
                    goto gm_lb17;
                }
gm_lb19:;
                gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 127, 21);
            }
gm_lb17:;
            {
                {
                    void * t123 = gm_l0;
                    void * t124 = GM_LD(void *, ((uint8_t *)t123));
                    uint8_t t125 = GM_LD(uint8_t, ((((uint8_t *)t124) + 1240) + 2));
                    if (!t125) {
                        goto gm_lb21;
                    }
                    uint8_t t126 = gm_l23;
                    if (!t126) {
                        goto gm_lb21;
                    }
                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t129 = (t127 >= t128);
                    if (t129) {
                        gm_b16_8 t130 = gm_l4;
                        gm_l24 = t130;
                    } else {
                        gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                        gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&t131));
                        gm_l24 = t132;
                    }
                    {
                        void * t133 = gm_l0;
                        gm_t88rcucg1b7uk t134 = gm_l1;
                        uint32_t t135 = gm_l2;
                        gm_b16_8 t136 = gm_l3;
                        gm_b16_8 t137 = gm_l24;
                        gm_tl874t2atnlh3 t138 = gm_l5;
                        gm_f_safe_foreign_call_f6mrbu4_sso7d0d((void *)&gm_l42, (void *)NULL, cx, NULL, t133, t134, t135, t136, t137, t138);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t139 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
                    if (t139) {
                    } else {
                        gm_t08olq97rscn3 t140 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l42) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t140);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t141 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l42) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t141);
                        goto gm_fdone;
                    }
                }
gm_lb21:;
            }
gm_lb20:;
            uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&F.l18) + 8));
            uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t144 = (t142 < t143 ? t142 : t143);
            gm_l25 = t144;
            {
                gm_trqfvmjtt4sij t145;
                gm_f_list_epvducg_sso7d0d((void *)&t145, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l26 = t145;
            }
            gm_l28 = ((uint64_t)0ULL);
            uint64_t t146 = gm_l25;
            gm_l27 = t146;
            {
                for (;;) {
                    uint64_t t147 = gm_l28;
                    uint64_t t148 = gm_l27;
                    uint8_t t149 = (t147 < t148);
                    if (!t149) {
                        goto gm_lb22;
                    }
                    {
                        {
                            {
                                uint64_t t150 = gm_l28;
                                gm_l29 = t150;
                                void * t151 = GM_LD(void *, ((uint8_t *)&F.l18));
                                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&F.l18) + 8));
                                uint64_t t153 = gm_l29;
                                if ((uintptr_t)t153 >= (uintptr_t)(t152)) gm_trap_index((uintptr_t)t153, t152, gm_srcmeaag4q4qrjl, 136, 18);
                                gm_t88rcucg1b7uk t154 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t151) + (uintptr_t)t153 * 4));
                                gm_l30 = t154;
                                void * t155 = gm_l0;
                                void * t156 = GM_LD(void *, ((uint8_t *)t155));
                                uint8_t t157 = GM_LD(uint8_t, ((((uint8_t *)t156) + 1240) + 2));
                                if (t157) {
                                    void * t158 = (void *)((uint8_t *)&F.l26);
                                    void * t159 = gm_l0;
                                    gm_t88rcucg1b7uk t160 = gm_l30;
                                    void * t161 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                    uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t163 = gm_l29;
                                    if ((uintptr_t)t163 >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)t163, t162, gm_srcmeaag4q4qrjl, 138, 43);
                                    gm_b16_8 t164 = GM_LD(gm_b16_8, (((uint8_t *)t161) + (uintptr_t)t163 * 16));
                                    gm_b16_8 t165 = gm_f_gamma_arg_ldsagr2_sso7d0d((void *)NULL, cx, NULL, t159, t160, t164);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t166 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t158, t165);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                } else {
                                    {
                                        {
                                            uint8_t t167 = gm_l23;
                                            uint8_t t168 = (uint8_t)!t167;
                                            if (!t168) {
                                                goto gm_lb28;
                                            }
                                            void * t169 = gm_l0;
                                            void * t170 = GM_LD(void *, ((uint8_t *)t169));
                                            void * t171 = (void *)(((uint8_t *)t170) + 8);
                                            gm_t88rcucg1b7uk t172 = gm_l30;
                                            uint8_t t173 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t171, t172);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            if (!t173) {
                                                goto gm_lb28;
                                            }
                                            void * t174 = (void *)((uint8_t *)&F.l26);
                                            void * t175 = gm_l0;
                                            gm_t88rcucg1b7uk t176 = gm_l30;
                                            void * t177 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                            uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                            uint64_t t179 = gm_l29;
                                            if ((uintptr_t)t179 >= (uintptr_t)(t178)) gm_trap_index((uintptr_t)t179, t178, gm_srcmeaag4q4qrjl, 141, 43);
                                            gm_b16_8 t180 = GM_LD(gm_b16_8, (((uint8_t *)t177) + (uintptr_t)t179 * 16));
                                            gm_b16_8 t181 = gm_f_gamma_arg_ldsagr2_sso7d0d((void *)NULL, cx, NULL, t175, t176, t180);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t182 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t174, t181);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb27;
                                        }
gm_lb28:;
                                        void * t183 = (void *)((uint8_t *)&F.l26);
                                        void * t184 = gm_l0;
                                        gm_t88rcucg1b7uk t185 = gm_l30;
                                        void * t186 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                        uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint64_t t188 = gm_l29;
                                        if ((uintptr_t)t188 >= (uintptr_t)(t187)) gm_trap_index((uintptr_t)t188, t187, gm_srcmeaag4q4qrjl, 143, 45);
                                        gm_b16_8 t189 = GM_LD(gm_b16_8, (((uint8_t *)t186) + (uintptr_t)t188 * 16));
                                        gm_b16_8 t190 = gm_f_plain_value_e380k1u_sso7d0d((void *)NULL, cx, NULL, t184, t185, t189);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t191 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t183, t190);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
gm_lb27:;
                                }
                                goto gm_lb25;
                            }
gm_lb26:;
                            gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 135, 9);
                        }
gm_lb25:;
                    }
gm_lb24:;
                    uint64_t t192 = gm_l28;
                    uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                    gm_l28 = t193;
                }
            }
gm_lb22:;
            void * t194 = (void *)((uint8_t *)&F.l26);
            void * t195 = GM_LD(void *, ((uint8_t *)&gm_l3));
            uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t197 = gm_l25;
            uint64_t t198 = (uintptr_t)t197;
            uint64_t t199 = (uintptr_t)t196;
            if (t198 > t199 || t199 > (uintptr_t)t196) gm_trap_slice(t198, t199, t196, gm_srcmeaag4q4qrjl, 146, 21);
            uint64_t t200 = ((uintptr_t)t196) - (uintptr_t)t197;
            gm_b16_8 t201;
            GM_ST(void *, (uint8_t *)&t201, (void *)(((uint8_t *)t195 + (uintptr_t)t197 * 16)));
            GM_ST(uintptr_t, (uint8_t *)&t201 + 8, (uintptr_t)(t200));
            gm_b0_1 t202 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t194, t201);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_b16_8 t203 = gm_l14;
                gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&t204));
                gm_b16_8 t206;
                GM_ST(void *, (uint8_t *)&t206, (void *)(gm_sg5gdnrith2i6));
                GM_ST(uintptr_t, (uint8_t *)&t206 + 8, (uintptr_t)(2));
                gm_b16_8 t207 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t205, t206);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6j6smj7qoctu t208;
                GM_ST(gm_b16_8, ((uint8_t *)&t208 + 0), t203);
                GM_ST(gm_b16_8, ((uint8_t *)&t208 + 16), t207);
                gm_b16_8 t209 = gm_f_format_99gc605_sso7d0d((void *)NULL, cx, NULL, &t208);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t210 = GM_LD(gm_b16_8, ((uint8_t *)&t209));
                gm_l31 = t210;
            }
            {
                {
                    uint8_t t211 = gm_l23;
                    uint8_t t212 = (uint8_t)!t211;
                    if (!t212) {
                        goto gm_lb30;
                    }
                    void * t213 = gm_l0;
                    void * t214 = GM_LD(void *, ((uint8_t *)t213));
                    void * t215 = (void *)(((uint8_t *)t214) + 8);
                    void * t216 = gm_l6;
                    gm_t88rcucg1b7uk t217 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t216) + 64));
                    uint8_t t218 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t215, t217);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (!t218) {
                        goto gm_lb30;
                    }
                    gm_trqfvmjtt4sij t219;
                    gm_f_list_uvfu1k1_sso7d0d((void *)&t219, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l32 = t219;
                    gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                    gm_l33 = t220;
                    gm_l34 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t221 = gm_l34;
                            uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                            uint8_t t223 = (t221 < t222);
                            if (!t223) {
                                goto gm_lb31;
                            }
                            {
                                void * t224 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                uint64_t t226 = gm_l34;
                                {
                                    {
                                        gm_b16_8 t227 = GM_LD(gm_b16_8, (((uint8_t *)t224) + (uintptr_t)t226 * 16));
                                        gm_l35 = t227;
                                        void * t228 = (void *)((uint8_t *)&F.l32);
                                        gm_b16_8 t229 = gm_l35;
                                        gm_tnpifv20irnph t230;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t230 + 0), t229);
                                        gm_b0_1 t231 = gm_f_write_fp9dg1h_sso7d0d((void *)NULL, cx, NULL, t228, t230);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 150, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t232 = gm_l34;
                            uint64_t t233 = (uint64_t)((uint64_t)t232 + (uint64_t)((uint64_t)1ULL));
                            gm_l34 = t233;
                        }
                    }
gm_lb31:;
                    void * t234 = gm_l0;
                    void * t235 = gm_l6;
                    gm_t88rcucg1b7uk t236 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t235) + 64));
                    gm_b16_8 t237 = gm_l14;
                    gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                    gm_b16_8 t239 = GM_LD(gm_b16_8, ((uint8_t *)&t238));
                    gm_b16_8 t240 = gm_f_out_call_uj833o2_sso7d0d((void *)NULL, cx, NULL, t234, t236, t237, t239);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t240;
                    goto gm_lb29;
                }
gm_lb30:;
                void * t241 = gm_l0;
                void * t242 = GM_LD(void *, ((uint8_t *)t241));
                void * t243 = (void *)(((uint8_t *)t242) + 8);
                void * t244 = gm_l6;
                gm_t88rcucg1b7uk t245 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t244) + 64));
                uint8_t t246 = gm_f_is_void_vs2outo(t243, GM_CONV(gm_csguankko4lmhd, t245));
                if (t246) {
                    void * t247 = gm_l0;
                    gm_b16_8 t248 = gm_l31;
                    gm_tnpifv20irnph t249;
                    GM_ST(gm_b16_8, ((uint8_t *)&t249 + 0), t248);
                    gm_b0_1 t250 = gm_f_linef_qqk2cu4_sso7d0d((void *)NULL, cx, NULL, t247, t249);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t251 = gm_l0;
                    gm_t88rcucg1b7uk t252 = gm_l1;
                    gm_b16_8 t253 = gm_f_zero_tlk13aa_sso7d0d((void *)NULL, cx, NULL, t251, t252);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t253;
                } else {
                    void * t254 = gm_l0;
                    void * t255 = GM_LD(void *, ((uint8_t *)t254));
                    uint8_t t256 = GM_LD(uint8_t, ((((uint8_t *)t255) + 1240) + 2));
                    if (t256) {
                        gm_l43 = ((uint8_t)1);
                    } else {
                        uint8_t t257 = gm_l23;
                        uint8_t t258 = (uint8_t)!t257;
                        if (t258) {
                            void * t259 = gm_l0;
                            void * t260 = GM_LD(void *, ((uint8_t *)t259));
                            void * t261 = (void *)(((uint8_t *)t260) + 8);
                            void * t262 = gm_l6;
                            gm_t88rcucg1b7uk t263 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t262) + 64));
                            uint8_t t264 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t261, t263);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l44 = t264;
                        } else {
                            gm_l44 = ((uint8_t)0);
                        }
                        uint8_t t265 = gm_l44;
                        gm_l43 = t265;
                    }
                    uint8_t t266 = gm_l43;
                    if (t266) {
                        gm_b16_8 t267 = gm_l31;
                        gm_l36 = t267;
                    } else {
                        void * t268 = gm_l0;
                        void * t269 = gm_l6;
                        gm_t88rcucg1b7uk t270 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t269) + 64));
                        gm_b16_8 t271 = gm_l31;
                        gm_b16_8 t272 = gm_f_gamma_value_rgbfhcc_sso7d0d((void *)NULL, cx, NULL, t268, t270, t271);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l36 = t272;
                    }
                    void * t273 = gm_l0;
                    gm_t88rcucg1b7uk t274 = gm_l1;
                    gm_b16_8 t275 = gm_l36;
                    gm_b16_8 t276 = gm_f_call_result_vg14o5p_sso7d0d((void *)NULL, cx, NULL, t273, t274, t275);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t276;
                }
            }
gm_lb29:;
        } else {
            void * t277 = gm_l0;
            gm_b16_8 t278 = GM_LD(gm_b16_8, (((uint8_t *)t277) + 224));
            gm_l37 = t278;
            void * t279 = gm_l0;
            gm_b16_8 t280 = gm_l3;
            gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
            gm_b16_8 t282 = GM_LD(gm_b16_8, ((uint8_t *)&t281));
            gm_b16_8 t283 = gm_f_gamma_args_jb6l3ik_sso7d0d((void *)NULL, cx, NULL, t279, t280, t282);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l38 = t283;
            void * t284 = gm_l0;
            void * t285 = GM_LD(void *, ((uint8_t *)t284));
            void * t286 = (void *)(((uint8_t *)t285) + 8);
            void * t287 = gm_l6;
            gm_t88rcucg1b7uk t288 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t287) + 64));
            uint8_t t289 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t286, t288);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t289) {
                void * t290 = gm_l0;
                void * t291 = gm_l6;
                gm_t88rcucg1b7uk t292 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t291) + 64));
                gm_b16_8 t293 = gm_l14;
                gm_b16_8 t294 = gm_l7;
                gm_b16_8 t295 = gm_l37;
                gm_b16_8 t296 = gm_l38;
                gm_tfeab279c16rr t297;
                GM_ST(gm_b16_8, ((uint8_t *)&t297 + 0), t294);
                GM_ST(gm_b16_8, ((uint8_t *)&t297 + 16), t295);
                GM_ST(gm_b16_8, ((uint8_t *)&t297 + 32), t296);
                gm_b16_8 t298 = gm_f_format_0mp0khb_sso7d0d((void *)NULL, cx, NULL, &t297);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                gm_b16_8 t300 = gm_f_out_call_uj833o2_sso7d0d((void *)NULL, cx, NULL, t290, t292, t293, t299);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t300;
            } else {
                gm_b16_8 t301 = gm_l14;
                gm_b16_8 t302 = gm_l7;
                gm_b16_8 t303 = gm_l37;
                gm_b16_8 t304 = gm_l38;
                gm_t0uuhaljsf410 t305;
                GM_ST(gm_b16_8, ((uint8_t *)&t305 + 0), t301);
                GM_ST(gm_b16_8, ((uint8_t *)&t305 + 16), t302);
                GM_ST(gm_b16_8, ((uint8_t *)&t305 + 32), t303);
                GM_ST(gm_b16_8, ((uint8_t *)&t305 + 48), t304);
                gm_b16_8 t306 = gm_f_format_570tujl_sso7d0d((void *)NULL, cx, NULL, &t305);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l39 = t306;
                void * t307 = gm_l0;
                gm_t88rcucg1b7uk t308 = gm_l1;
                gm_b16_8 t309 = gm_l39;
                gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&t309));
                gm_b16_8 t311 = gm_f_call_result_vg14o5p_sso7d0d((void *)NULL, cx, NULL, t307, t308, t310);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t311;
            }
        }
    }
    {
        void * t312 = gm_l0;
        void * t313 = GM_LD(void *, ((uint8_t *)t312));
        void * t314 = (void *)(((uint8_t *)t313) + 2808);
        uint32_t t315 = gm_l2;
        gm_t9805qtonbsag t316 = gm_l15;
        uint8_t t317 = gm_f_clone_may_unwind_u69scgj_sso7d0d((void *)NULL, cx, NULL, t314, t315, t316);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t317) {
            void * t318 = gm_l0;
            gm_b0_1 t319 = gm_f_check_unwind_2hji4bl_sso7d0d((void *)NULL, cx, NULL, t318);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_b16_8 t320 = gm_l22;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t320);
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
__attribute__((aligned(4))) void gm_f_call_indirect_khk02ee(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, uint8_t a7, uint8_t a8, gm_tl874t2atnlh3 a9) {
    struct gm_fr_call_indirect_khk02ee F;
    gm_b16_8 gm_l1; /* code */
    gm_b16_8 gm_l2; /* env */
    gm_b16_8 gm_l3; /* cx */
    gm_b16_8 gm_l4; /* vals */
    gm_b16_8 gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* ret */
    uint8_t gm_l7; /* hidden */
    uint8_t gm_l8; /* win64 */
    gm_tl874t2atnlh3 gm_l9; /* span */
    gm_b16_8 gm_l10; /* loc */
    gm_th2lqbo77pvsc gm_l12; /* res */
    uint8_t gm_l13; /* out_ret */
    gm_b16_8 gm_l14; /* sp_ret */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t88rcucg1b7uk gm_l18; /* pt */
    gm_b16_8 gm_l19; /* sp_params */
    gm_b16_8 gm_l20; /* sp_fp */
    gm_b16_8 gm_l22; /* r */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* i */
    gm_b16_8 gm_l26; /* sp_args_str */
    uint64_t gm_l27; /* plain_sig */
    gm_b16_8 gm_l30; /* thunk */
    gm_b16_8 gm_l31; /* comma */
    gm_closure gm_l33; /* plain */
    gm_b16_8 gm_l34; /* fp */
    gm_b16_8 gm_l35; /* args */
    gm_b16_8 gm_l36; /* out */
    gm_b16_8 gm_l37; /* r */
    uint64_t gm_l38; /* hidden_sig */
    gm_b16_8 gm_l39; /* hidden_call */
    gm_b16_8 gm_l40; /* r */
    gm_b16_8 gm_l41; /* plain_ret */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    gm_t88rcucg1b7uk gm_l45; /* p */
    gm_b16_8 gm_l46; /* plain_params */
    gm_b16_8 gm_l47; /* plain_ty */
    gm_b16_8 gm_l48; /* p */
    gm_th2lqbo77pvsc gm_l49; /* res */
    gm_b16_8 gm_l51; /* pargs_str */
    gm_b16_8 gm_l52; /* fp */
    gm_b16_8 gm_l53; /* args */
    gm_b16_8 gm_l54; /* out */
    gm_b16_8 gm_l55; /* r */
    gm_b16_8 gm_l56; /* plain_call */
    gm_b16_8 gm_l57; /* hidden_call */
    gm_th2lqbo77pvsc gm_l58; /* rv */
    gm_b16_8 gm_l59; /* plain_call */
    gm_b16_8 gm_l60; /* r */
    GM_STACK_CHECK(&F, 5670u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_l8 = a8;
    gm_l9 = a9;
    uint8_t gm_l61;
    gm_t6j4d6ei14c2t gm_l62;
    gm_th2lqbo77pvsc gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    {
        void * t44 = F.l0;
        void * t45 = GM_LD(void *, ((uint8_t *)t44));
        uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t45) + 1240) + 2));
        if (t46) {
            {
                void * t47 = F.l0;
                void * t48 = GM_LD(void *, ((uint8_t *)t47));
                gm_tl874t2atnlh3 t49 = gm_l9;
                gm_b16_8 t50 = gm_f_src_loc_lrhtj7i((void *)NULL, cx, NULL, t48, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t50;
                void * t51 = F.l0;
                void * t52 = F.l0;
                void * t53 = GM_LD(void *, ((uint8_t *)t52));
                void * t54 = GM_LD(void *, ((uint8_t *)t53));
                void * t55 = GM_LD(void *, ((uint8_t *)t54));
                void * t56 = (void *)(((uint8_t *)t55) + 8);
                gm_tlehlk3mrhb8h t57;
                memset(&t57, 0, sizeof t57);
                GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)7ULL));
                gm_t88rcucg1b7uk t58 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t56, &t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t59 = gm_l1;
                gm_b16_8 t60 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t51, t58, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l11 = t60;
                memset(&gm_l12, 0, sizeof gm_l12);
                void * t61 = F.l0;
                void * t62 = GM_LD(void *, ((uint8_t *)t61));
                void * t63 = (void *)(((uint8_t *)t62) + 8);
                gm_t88rcucg1b7uk t64 = gm_l6;
                uint8_t t65 = gm_f_is_never_in5ftma(t63, GM_CONV(gm_csguankko4lmhd, t64));
                uint8_t t66 = (uint8_t)!t65;
                if (t66) {
                    void * t67 = F.l0;
                    gm_t88rcucg1b7uk t68 = gm_l6;
                    gm_b16_8 t69 = gm_f_result_var_rn01cvq((void *)NULL, cx, NULL, t67, t68);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l12 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l12 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l12 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l12), t69);
                    ((uint8_t *)&gm_l12)[16] = 1;
                }
                void * t70 = F.l0;
                void * t71 = GM_LD(void *, ((uint8_t *)t70));
                void * t72 = (void *)(((uint8_t *)t71) + 8);
                gm_t88rcucg1b7uk t73 = gm_l6;
                uint8_t t74 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t72, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t74;
                uint8_t t75 = gm_l13;
                if (t75) {
                    gm_l61 = ((uint8_t)1);
                } else {
                    void * t76 = F.l0;
                    void * t77 = GM_LD(void *, ((uint8_t *)t76));
                    void * t78 = (void *)(((uint8_t *)t77) + 8);
                    gm_t88rcucg1b7uk t79 = gm_l6;
                    uint8_t t80 = gm_f_is_void_vs2outo(t78, GM_CONV(gm_csguankko4lmhd, t79));
                    gm_l61 = t80;
                }
                uint8_t t81 = gm_l61;
                if (t81) {
                    gm_b16_8 t82;
                    GM_ST(void *, (uint8_t *)&t82, (void *)(gm_sts5j6f5pkov0));
                    GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(4));
                    gm_l14 = t82;
                } else {
                    void * t83 = F.l0;
                    void * t84 = GM_LD(void *, ((uint8_t *)t83));
                    void * t85 = (void *)(((uint8_t *)t84) + 8);
                    gm_t88rcucg1b7uk t86 = gm_l6;
                    gm_b16_8 t87 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t85, t86);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t87;
                }
                gm_trqfvmjtt4sij t88;
                gm_f_list_epvducg((void *)&t88, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l15 = t88;
                uint8_t t89 = gm_l13;
                if (t89) {
                    void * t90 = (void *)((uint8_t *)&F.l15);
                    gm_b16_8 t91;
                    GM_ST(void *, (uint8_t *)&t91, (void *)(gm_s44ek1gecbajs));
                    GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(6));
                    gm_b0_1 t92 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t90, t91);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                gm_b16_8 t93 = gm_l5;
                gm_l16 = t93;
            }
            {
                gm_l17 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t95 = gm_l17;
                        uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                        uint8_t t97 = (t95 < t96);
                        if (!t97) {
                            goto gm_lb1;
                        }
                        {
                            void * t98 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t100 = gm_l17;
                            {
                                {
                                    gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t98) + (uintptr_t)t100 * 4));
                                    gm_l18 = t101;
                                    void * t102 = (void *)((uint8_t *)&F.l15);
                                    void * t103 = F.l0;
                                    void * t104 = GM_LD(void *, ((uint8_t *)t103));
                                    void * t105 = (void *)(((uint8_t *)t104) + 8);
                                    gm_t88rcucg1b7uk t106 = gm_l18;
                                    gm_b16_8 t107 = gm_f_param_cty_e8tvhrm((void *)NULL, cx, NULL, t105, t106);
                                    if (gm_unw.kind) {
                                        goto gm_ll94;
                                    }
                                    gm_b0_1 t108 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t102, t107);
                                    if (gm_unw.kind) {
                                        goto gm_ll94;
                                    }
                                    goto gm_lb4;
                                }
gm_lb5:;
                                gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 230, 9);
                            }
gm_lb4:;
                        }
gm_lb3:;
                        uint64_t t109 = gm_l17;
                        uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
                        gm_l17 = t110;
                    }
                }
                goto gm_ls111;
gm_ll94:;
                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb1; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb3; }
                }
                goto gm_lad;
gm_ls111:;
gm_lb1:;
                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                uint8_t t113 = ((t112 == ((uint64_t)0ULL)));
                if (t113) {
                    gm_b16_8 t114;
                    GM_ST(void *, (uint8_t *)&t114, (void *)(gm_sts5j6f5pkov0));
                    GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(4));
                    gm_l19 = t114;
                } else {
                    gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                    gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
                    gm_b16_8 t117;
                    GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sg5gdnrith2i6));
                    GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(2));
                    gm_b16_8 t118 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t116, t117);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&t118));
                    gm_l19 = t119;
                }
                gm_b16_8 t120 = gm_l14;
                uint8_t t121 = gm_l8;
                gm_b16_8 t122 = gm_f_conv_attr_m0b89pc(t121);
                gm_b16_8 t123 = gm_l19;
                gm_tfeab279c16rr t124;
                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t120);
                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 16), t122);
                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 32), t123);
                gm_b16_8 t125 = gm_f_format_7tqfnpi((void *)NULL, cx, NULL, &t124);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l20 = t125;
                gm_trqfvmjtt4sij t126;
                gm_f_list_epvducg((void *)&t126, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l21 = t126;
                uint8_t t127 = gm_l13;
                if (t127) {
                    {
                        {
                            uint8_t t128 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                            if (!t128) {
                                goto gm_lb7;
                            }
                            gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                            gm_l22 = t129;
                            void * t130 = (void *)((uint8_t *)&F.l21);
                            gm_b16_8 t131 = gm_l22;
                            gm_tnpifv20irnph t132;
                            GM_ST(gm_b16_8, ((uint8_t *)&t132 + 0), t131);
                            gm_b16_8 t133 = gm_f_format_v55t3k8((void *)NULL, cx, NULL, t132);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&t133));
                            gm_b0_1 t135 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t130, t134);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                    }
gm_lb6:;
                }
                gm_l24 = ((uint64_t)0ULL);
                uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t138 = (t136 < t137 ? t136 : t137);
                gm_l23 = t138;
            }
            {
                {
                    for (;;) {
                        uint64_t t140 = gm_l24;
                        uint64_t t141 = gm_l23;
                        uint8_t t142 = (t140 < t141);
                        if (!t142) {
                            goto gm_lb8;
                        }
                        {
                            {
                                {
                                    uint64_t t143 = gm_l24;
                                    gm_l25 = t143;
                                    void * t144 = (void *)((uint8_t *)&F.l21);
                                    void * t145 = F.l0;
                                    void * t146 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t148 = gm_l25;
                                    if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_srcmeaag4q4qrjl, 237, 71);
                                    gm_t88rcucg1b7uk t149 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t146) + (uintptr_t)t148 * 4));
                                    void * t150 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t152 = gm_l25;
                                    if ((uintptr_t)t152 >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)t152, t151, gm_srcmeaag4q4qrjl, 237, 79);
                                    gm_b16_8 t153 = GM_LD(gm_b16_8, (((uint8_t *)t150) + (uintptr_t)t152 * 16));
                                    gm_b16_8 t154 = gm_f_gamma_arg_ldsagr2((void *)NULL, cx, NULL, t145, t149, t153);
                                    if (gm_unw.kind) {
                                        goto gm_ll139;
                                    }
                                    gm_b0_1 t155 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t144, t154);
                                    if (gm_unw.kind) {
                                        goto gm_ll139;
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 237, 9);
                            }
gm_lb11:;
                        }
gm_lb10:;
                        uint64_t t156 = gm_l24;
                        uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                        gm_l24 = t157;
                    }
                }
                goto gm_ls158;
gm_ll139:;
                if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb8; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb10; }
                }
                goto gm_lad;
gm_ls158:;
gm_lb8:;
                gm_b16_8 t159 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                gm_b16_8 t160 = GM_LD(gm_b16_8, ((uint8_t *)&t159));
                gm_b16_8 t161;
                GM_ST(void *, (uint8_t *)&t161, (void *)(gm_sg5gdnrith2i6));
                GM_ST(uintptr_t, (uint8_t *)&t161 + 8, (uintptr_t)(2));
                gm_b16_8 t162 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t160, t161);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l26 = t162;
                void * t163 = F.l0;
                void * t164 = GM_LD(void *, ((uint8_t *)t163));
                void * t165 = (void *)(((uint8_t *)t164) + 8);
                gm_b16_8 t166 = gm_l5;
                gm_t88rcucg1b7uk t167 = gm_l6;
                uint64_t t168 = gm_f_safe_fn_sig_jtqqroo((void *)NULL, cx, NULL, t165, t166, t167, ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l27 = t168;
                gm_b16_8 t169 = gm_l20;
                gm_b16_8 t170 = F.l11;
                uint64_t t171 = gm_l27;
                gm_b16_8 t172 = gm_l10;
                gm_b16_8 t173 = gm_l26;
                gm_ti71ll5knnvij t174;
                GM_ST(gm_b16_8, ((uint8_t *)&t174 + 0), t169);
                GM_ST(gm_b16_8, ((uint8_t *)&t174 + 16), t170);
                GM_ST(uint64_t, ((uint8_t *)&t174 + 32), t171);
                GM_ST(gm_b16_8, ((uint8_t *)&t174 + 40), t172);
                GM_ST(gm_b16_8, ((uint8_t *)&t174 + 56), t173);
                gm_b16_8 t175 = gm_f_format_gkqvlg7((void *)NULL, cx, NULL, &t174);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l28 = t175;
                gm_b16_8 t176;
                GM_ST(void *, (uint8_t *)&t176, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(0));
                F.l29 = t176;
                {
                    {
                        {
                            void * t177 = F.l0;
                            void * t178 = GM_LD(void *, ((uint8_t *)t177));
                            gm_b16_8 t179 = gm_l5;
                            gm_t88rcucg1b7uk t180 = gm_l6;
                            uint8_t t181 = gm_l8;
                            gm_tl874t2atnlh3 t182 = gm_l9;
                            gm_f_safe_c_pointer_call_n83qh03((void *)&gm_l62, (void *)NULL, cx, NULL, t178, t179, t180, t181, t182);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t183 = (uint8_t)!((((uint8_t *)&gm_l62))[0] != 0);
                        if (t183) {
                        } else {
                            gm_t08olq97rscn3 t184 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l62) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t184);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l63), (((uint8_t *)&gm_l62) + 8), 24);
                        }
                        uint8_t t185 = (uint8_t)((((uint8_t *)&gm_l63))[16] != 0);
                        if (!t185) {
                            goto gm_lb14;
                        }
                        gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l63));
                        gm_l30 = t186;
                        uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                        uint8_t t188 = (t187 > ((uint64_t)0ULL));
                        if (t188) {
                            gm_b16_8 t189;
                            GM_ST(void *, (uint8_t *)&t189, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(2));
                            gm_l31 = t189;
                        } else {
                            gm_b16_8 t190;
                            GM_ST(void *, (uint8_t *)&t190, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t190 + 8, (uintptr_t)(0));
                            gm_l31 = t190;
                        }
                        {
                            gm_b16_8 t191 = gm_l30;
                            gm_b16_8 t192 = gm_l26;
                            gm_b16_8 t193 = gm_l31;
                            gm_b16_8 t194 = F.l11;
                            gm_t0uuhaljsf410 t195;
                            GM_ST(gm_b16_8, ((uint8_t *)&t195 + 0), t191);
                            GM_ST(gm_b16_8, ((uint8_t *)&t195 + 16), t192);
                            GM_ST(gm_b16_8, ((uint8_t *)&t195 + 32), t193);
                            GM_ST(gm_b16_8, ((uint8_t *)&t195 + 48), t194);
                            gm_b16_8 t196 = gm_f_format_bkaem8a((void *)NULL, cx, NULL, &t195);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t197 = GM_LD(gm_b16_8, ((uint8_t *)&t196));
                            F.l29 = t197;
                        }
                        goto gm_lb13;
                    }
gm_lb14:;
                }
gm_lb13:;
            }
            {
                {
                    {
                        {
                            {
                                uint8_t t198 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                                if (t198) {
                                    goto gm_lb18;
                                }
                                gm_l64 = ((uint8_t)0);
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                gm_l64 = ((uint8_t)1);
                                goto gm_lb17;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 247, 26);
                        }
gm_lb17:;
                        uint8_t t199 = gm_l64;
                        if (!t199) {
                            goto gm_lb16;
                        }
                        uint8_t t200 = gm_l13;
                        uint8_t t201 = (uint8_t)!t200;
                        if (!t201) {
                            goto gm_lb16;
                        }
                        void * t202 = F.l0;
                        void * t203 = GM_LD(void *, ((uint8_t *)t202));
                        void * t204 = (void *)(((uint8_t *)t203) + 8);
                        gm_t88rcucg1b7uk t205 = gm_l6;
                        uint8_t t206 = gm_f_is_unit_17uennd(t204, GM_CONV(gm_csguankko4lmhd, t205));
                        uint8_t t207 = (uint8_t)!t206;
                        if (!t207) {
                            goto gm_lb16;
                        }
                        uint8_t t208 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                        if (!t208) gm_trap("unwrap of null", gm_srcmeaag4q4qrjl, 247, 110);
                        gm_b16_8 t209 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                        gm_tnpifv20irnph t210;
                        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 0), t209);
                        gm_b16_8 t211 = gm_f_format_ulcn8fq((void *)NULL, cx, NULL, t210);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&t211));
                        F.l32 = t212;
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_b16_8 t213;
                    GM_ST(void *, (uint8_t *)&t213, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(0));
                    F.l32 = t213;
                }
gm_lb15:;
                gm_closure t214 = ((gm_closure){(void *)gm_f_plain_idt5aiq, (void *)&F.h, cx});
                gm_l33 = t214;
                uint8_t t215 = gm_l7;
                if (t215) {
                    void * t216 = F.l0;
                    gm_t88rcucg1b7uk t217 = gm_l6;
                    gm_b16_8 t218 = gm_l5;
                    gm_b16_8 t219 = gm_f_fn_ptr_type_f9efs3c((void *)NULL, cx, NULL, t216, t217, t218);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l34 = t219;
                    void * t220 = F.l0;
                    gm_b16_8 t221 = gm_l4;
                    gm_b16_8 t222 = gm_l5;
                    gm_b16_8 t223 = gm_f_gamma_args_jb6l3ik((void *)NULL, cx, NULL, t220, t221, t222);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l35 = t223;
                    gm_b16_8 t224;
                    GM_ST(void *, (uint8_t *)&t224, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t224 + 8, (uintptr_t)(0));
                    gm_l36 = t224;
                    {
                        {
                            uint8_t t225 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                            if (!t225) {
                                goto gm_lb21;
                            }
                            gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                            gm_l37 = t226;
                            uint8_t t227 = gm_l13;
                            if (t227) {
                                gm_b16_8 t228 = gm_l37;
                                gm_tnpifv20irnph t229;
                                GM_ST(gm_b16_8, ((uint8_t *)&t229 + 0), t228);
                                gm_b16_8 t230 = gm_f_format_itcjtai((void *)NULL, cx, NULL, t229);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&t230));
                                gm_l36 = t231;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                    }
gm_lb20:;
                    void * t232 = F.l0;
                    void * t233 = GM_LD(void *, ((uint8_t *)t232));
                    void * t234 = (void *)(((uint8_t *)t233) + 8);
                    gm_b16_8 t235 = gm_l5;
                    gm_t88rcucg1b7uk t236 = gm_l6;
                    uint64_t t237 = gm_f_safe_fn_sig_jtqqroo((void *)NULL, cx, NULL, t234, t235, t236, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l38 = t237;
                    gm_b16_8 t238 = gm_l34;
                    gm_b16_8 t239 = F.l11;
                    uint64_t t240 = gm_l38;
                    gm_b16_8 t241 = gm_l10;
                    gm_b16_8 t242 = gm_l36;
                    gm_b16_8 t243 = gm_l2;
                    gm_b16_8 t244 = gm_l3;
                    gm_b16_8 t245 = gm_l35;
                    gm_tugm09l04ds1m t246;
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 0), t238);
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 16), t239);
                    GM_ST(uint64_t, ((uint8_t *)&t246 + 32), t240);
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 40), t241);
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 56), t242);
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 72), t243);
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 88), t244);
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 104), t245);
                    gm_b16_8 t247 = gm_f_format_jqi4sqt((void *)NULL, cx, NULL, &t246);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l39 = t247;
                    void * t248 = F.l0;
                    gm_b16_8 t249 = F.l11;
                    gm_tnpifv20irnph t250;
                    GM_ST(gm_b16_8, ((uint8_t *)&t250 + 0), t249);
                    gm_b0_1 t251 = gm_f_linef_r8hpipk((void *)NULL, cx, NULL, t248, t250);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t252 = F.l0;
                    void * t253 = F.l0;
                    uint64_t t254 = GM_LD(uint64_t, (((uint8_t *)t253) + 168));
                    uint64_t r255; bool o256 = __builtin_add_overflow(t254, ((uint64_t)1ULL), &r255);
                    if (o256) gm_trap("integer overflow in `+`", gm_srcmeaag4q4qrjl, 262, 13);
                    uint64_t t257 = r255;
                    GM_ST(uint64_t, (((uint8_t *)t252) + 168), t257);
                    gm_closure t258 = gm_l33;
                    gm_closure t259 = t258;
                    gm_node *ccx260 = t259.cx;
                    gm_node cn261; { gm_node *f = gm_find(cx, 587034433); if (f) { cn261 = *f; cn261.next = ccx260; ccx260 = &cn261; } }
                    void * t262 = t259.code;
                    gm_b0_1 t263;
                    if (GM_PTR_TAGGED(t262)) {
                        ((void (*)(void))GM_PTR_UNTAG(t262))();
                    } else {
                        t263 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t262)(t259.env, ccx260, NULL);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t264 = F.l0;
                    void * t265 = F.l0;
                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)t265) + 168));
                    uint64_t x269 = t266;
                    uint64_t r267 = (uint64_t)(x269 - ((uint64_t)1ULL)); bool o268 = r267 > x269;
                    if (o268) gm_trap("integer overflow in `-`", gm_srcmeaag4q4qrjl, 264, 13);
                    uint64_t t270 = r267;
                    GM_ST(uint64_t, (((uint8_t *)t264) + 168), t270);
                    void * t271 = F.l0;
                    gm_b16_8 t272;
                    GM_ST(void *, (uint8_t *)&t272, (void *)(gm_s02uuedsru1qu));
                    GM_ST(uintptr_t, (uint8_t *)&t272 + 8, (uintptr_t)(8));
                    gm_b0_1 t273 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t271, t272);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t274 = F.l0;
                    void * t275 = F.l0;
                    uint64_t t276 = GM_LD(uint64_t, (((uint8_t *)t275) + 168));
                    uint64_t r277; bool o278 = __builtin_add_overflow(t276, ((uint64_t)1ULL), &r277);
                    if (o278) gm_trap("integer overflow in `+`", gm_srcmeaag4q4qrjl, 266, 13);
                    uint64_t t279 = r277;
                    GM_ST(uint64_t, (((uint8_t *)t274) + 168), t279);
                    {
                        {
                            {
                                {
                                    uint8_t t280 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                                    if (t280) {
                                        goto gm_lb25;
                                    }
                                    gm_l65 = ((uint8_t)0);
                                    goto gm_lb24;
                                }
gm_lb25:;
                                {
                                    gm_l65 = ((uint8_t)1);
                                    goto gm_lb24;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 267, 16);
                            }
gm_lb24:;
                            uint8_t t281 = gm_l65;
                            if (!t281) {
                                goto gm_lb23;
                            }
                            uint64_t t282 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                            uint8_t t283 = ((t282 == ((uint64_t)0ULL)));
                            if (!t283) {
                                goto gm_lb23;
                            }
                            void * t284 = F.l0;
                            uint8_t t285 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                            if (!t285) gm_trap("unwrap of null", gm_srcmeaag4q4qrjl, 268, 38);
                            gm_b16_8 t286 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                            gm_b16_8 t287 = gm_l39;
                            gm_t6j6smj7qoctu t288;
                            GM_ST(gm_b16_8, ((uint8_t *)&t288 + 0), t286);
                            GM_ST(gm_b16_8, ((uint8_t *)&t288 + 16), t287);
                            gm_b0_1 t289 = gm_f_linef_i5ai2tu((void *)NULL, cx, NULL, t284, &t288);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                        void * t290 = F.l0;
                        gm_b16_8 t291 = gm_l39;
                        gm_tnpifv20irnph t292;
                        GM_ST(gm_b16_8, ((uint8_t *)&t292 + 0), t291);
                        gm_b0_1 t293 = gm_f_linef_v355qja((void *)NULL, cx, NULL, t290, t292);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb22:;
                    void * t294 = F.l0;
                    void * t295 = F.l0;
                    uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)t295) + 168));
                    uint64_t x299 = t296;
                    uint64_t r297 = (uint64_t)(x299 - ((uint64_t)1ULL)); bool o298 = r297 > x299;
                    if (o298) gm_trap("integer overflow in `-`", gm_srcmeaag4q4qrjl, 272, 13);
                    uint64_t t300 = r297;
                    GM_ST(uint64_t, (((uint8_t *)t294) + 168), t300);
                    void * t301 = F.l0;
                    gm_b16_8 t302;
                    GM_ST(void *, (uint8_t *)&t302, (void *)(gm_s2cuflhqkkuaq));
                    GM_ST(uintptr_t, (uint8_t *)&t302 + 8, (uintptr_t)(1));
                    gm_b0_1 t303 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t301, t302);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    gm_closure t304 = gm_l33;
                    gm_closure t305 = t304;
                    gm_node *ccx306 = t305.cx;
                    gm_node cn307; { gm_node *f = gm_find(cx, 587034433); if (f) { cn307 = *f; cn307.next = ccx306; ccx306 = &cn307; } }
                    void * t308 = t305.code;
                    gm_b0_1 t309;
                    if (GM_PTR_TAGGED(t308)) {
                        ((void (*)(void))GM_PTR_UNTAG(t308))();
                    } else {
                        t309 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t308)(t305.env, ccx306, NULL);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            {
                {
                    {
                        uint8_t t310 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                        if (!t310) {
                            goto gm_lb28;
                        }
                        gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                        gm_l40 = t311;
                        void * t312 = F.l0;
                        void * t313 = GM_LD(void *, ((uint8_t *)t312));
                        void * t314 = (void *)(((uint8_t *)t313) + 8);
                        gm_t88rcucg1b7uk t315 = gm_l6;
                        uint8_t t316 = gm_f_is_unit_17uennd(t314, GM_CONV(gm_csguankko4lmhd, t315));
                        uint8_t t317 = (uint8_t)!t316;
                        if (t317) {
                            gm_b16_8 t318 = gm_l40;
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                            ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t318);
                            goto gm_fdone;
                        }
                        goto gm_lb27;
                    }
gm_lb28:;
                }
gm_lb27:;
                void * t319 = F.l0;
                gm_t88rcucg1b7uk t320 = gm_l6;
                gm_b16_8 t321 = gm_f_zero_tlk13aa((void *)NULL, cx, NULL, t319, t320);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t321);
                goto gm_fdone;
            }
        }
    }
    {
        void * t322 = F.l0;
        void * t323 = GM_LD(void *, ((uint8_t *)t322));
        void * t324 = (void *)(((uint8_t *)t323) + 8);
        gm_t88rcucg1b7uk t325 = gm_l6;
        uint8_t t326 = gm_f_is_void_vs2outo(t324, GM_CONV(gm_csguankko4lmhd, t325));
        if (t326) {
            gm_b16_8 t327;
            GM_ST(void *, (uint8_t *)&t327, (void *)(gm_sts5j6f5pkov0));
            GM_ST(uintptr_t, (uint8_t *)&t327 + 8, (uintptr_t)(4));
            gm_l41 = t327;
        } else {
            void * t328 = F.l0;
            void * t329 = GM_LD(void *, ((uint8_t *)t328));
            void * t330 = (void *)(((uint8_t *)t329) + 8);
            gm_t88rcucg1b7uk t331 = gm_l6;
            gm_b16_8 t332 = gm_f_plain_cty_q9lhlci((void *)NULL, cx, NULL, t330, t331);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l41 = t332;
        }
        gm_trqfvmjtt4sij t333;
        gm_f_list_epvducg((void *)&t333, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l42 = t333;
        gm_b16_8 t334 = gm_l5;
        gm_l43 = t334;
        gm_l44 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t336 = gm_l44;
                uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                uint8_t t338 = (t336 < t337);
                if (!t338) {
                    goto gm_lb29;
                }
                {
                    void * t339 = GM_LD(void *, ((uint8_t *)&gm_l43));
                    uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                    uint64_t t341 = gm_l44;
                    {
                        {
                            gm_t88rcucg1b7uk t342 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t339) + (uintptr_t)t341 * 4));
                            gm_l45 = t342;
                            void * t343 = (void *)((uint8_t *)&F.l42);
                            void * t344 = F.l0;
                            void * t345 = GM_LD(void *, ((uint8_t *)t344));
                            void * t346 = (void *)(((uint8_t *)t345) + 8);
                            gm_t88rcucg1b7uk t347 = gm_l45;
                            gm_b16_8 t348 = gm_f_plain_cty_q9lhlci((void *)NULL, cx, NULL, t346, t347);
                            if (gm_unw.kind) {
                                goto gm_ll335;
                            }
                            gm_b0_1 t349 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t343, t348);
                            if (gm_unw.kind) {
                                goto gm_ll335;
                            }
                            goto gm_lb32;
                        }
gm_lb33:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 284, 5);
                    }
gm_lb32:;
                }
gm_lb31:;
                uint64_t t350 = gm_l44;
                uint64_t t351 = (uint64_t)((uint64_t)t350 + (uint64_t)((uint64_t)1ULL));
                gm_l44 = t351;
            }
        }
        goto gm_ls352;
gm_ll335:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb29; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb31; }
        }
        goto gm_lad;
gm_ls352:;
gm_lb29:;
        uint64_t t353 = GM_LD(uint64_t, (((uint8_t *)&F.l42) + 8));
        uint8_t t354 = ((t353 == ((uint64_t)0ULL)));
        if (t354) {
            gm_b16_8 t355;
            GM_ST(void *, (uint8_t *)&t355, (void *)(gm_sts5j6f5pkov0));
            GM_ST(uintptr_t, (uint8_t *)&t355 + 8, (uintptr_t)(4));
            gm_l46 = t355;
        } else {
            gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
            gm_b16_8 t357 = GM_LD(gm_b16_8, ((uint8_t *)&t356));
            gm_b16_8 t358;
            GM_ST(void *, (uint8_t *)&t358, (void *)(gm_sg5gdnrith2i6));
            GM_ST(uintptr_t, (uint8_t *)&t358 + 8, (uintptr_t)(2));
            gm_b16_8 t359 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t357, t358);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t360 = GM_LD(gm_b16_8, ((uint8_t *)&t359));
            gm_l46 = t360;
        }
        gm_b16_8 t361 = gm_l41;
        uint8_t t362 = gm_l8;
        gm_b16_8 t363 = gm_f_conv_attr_m0b89pc(t362);
        gm_b16_8 t364 = gm_l46;
        gm_tfeab279c16rr t365;
        GM_ST(gm_b16_8, ((uint8_t *)&t365 + 0), t361);
        GM_ST(gm_b16_8, ((uint8_t *)&t365 + 16), t363);
        GM_ST(gm_b16_8, ((uint8_t *)&t365 + 32), t364);
        gm_b16_8 t366 = gm_f_format_7tqfnpi((void *)NULL, cx, NULL, &t365);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l47 = t366;
        void * t367 = F.l0;
        void * t368 = F.l0;
        void * t369 = GM_LD(void *, ((uint8_t *)t368));
        void * t370 = GM_LD(void *, ((uint8_t *)t369));
        void * t371 = GM_LD(void *, ((uint8_t *)t370));
        void * t372 = (void *)(((uint8_t *)t371) + 8);
        gm_tlehlk3mrhb8h t373;
        memset(&t373, 0, sizeof t373);
        GM_ST(uint8_t, ((uint8_t *)&t373 + 0), ((uint8_t)7ULL));
        gm_t88rcucg1b7uk t374 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t372, &t373);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t375 = gm_l1;
        gm_b16_8 t376 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t367, t374, t375);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l48 = t376;
    }
    {
        memset(&gm_l49, 0, sizeof gm_l49);
        void * t377 = F.l0;
        void * t378 = GM_LD(void *, ((uint8_t *)t377));
        void * t379 = (void *)(((uint8_t *)t378) + 8);
        gm_t88rcucg1b7uk t380 = gm_l6;
        uint8_t t381 = gm_f_is_never_in5ftma(t379, GM_CONV(gm_csguankko4lmhd, t380));
        uint8_t t382 = (uint8_t)!t381;
        if (t382) {
            void * t383 = F.l0;
            gm_t88rcucg1b7uk t384 = gm_l6;
            gm_b16_8 t385 = gm_f_result_var_rn01cvq((void *)NULL, cx, NULL, t383, t384);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l49 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l49 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l49 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l49), t385);
            ((uint8_t *)&gm_l49)[16] = 1;
        }
        void * t386 = F.l0;
        gm_b16_8 t387 = gm_l4;
        gm_b16_8 t388 = gm_l5;
        gm_f_plain_args_o7acjm5((void *)&F.l50, (void *)NULL, cx, NULL, t386, t387, t388);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t389 = GM_LD(gm_b16_8, ((uint8_t *)&F.l50));
        gm_b16_8 t390 = GM_LD(gm_b16_8, ((uint8_t *)&t389));
        gm_b16_8 t391;
        GM_ST(void *, (uint8_t *)&t391, (void *)(gm_sg5gdnrith2i6));
        GM_ST(uintptr_t, (uint8_t *)&t391 + 8, (uintptr_t)(2));
        gm_b16_8 t392 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t390, t391);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l51 = t392;
        uint8_t t393 = gm_l7;
        if (t393) {
            void * t394 = F.l0;
            gm_t88rcucg1b7uk t395 = gm_l6;
            gm_b16_8 t396 = gm_l5;
            gm_b16_8 t397 = gm_f_fn_ptr_type_f9efs3c((void *)NULL, cx, NULL, t394, t395, t396);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l52 = t397;
            void * t398 = F.l0;
            gm_b16_8 t399 = gm_l4;
            gm_b16_8 t400 = gm_l5;
            gm_b16_8 t401 = gm_f_gamma_args_jb6l3ik((void *)NULL, cx, NULL, t398, t399, t400);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l53 = t401;
            gm_b16_8 t402;
            GM_ST(void *, (uint8_t *)&t402, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t402 + 8, (uintptr_t)(0));
            gm_l54 = t402;
            {
                {
                    uint8_t t403 = (uint8_t)((((uint8_t *)&gm_l49))[16] != 0);
                    if (!t403) {
                        goto gm_lb35;
                    }
                    gm_b16_8 t404 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l49));
                    gm_l55 = t404;
                    void * t405 = F.l0;
                    void * t406 = GM_LD(void *, ((uint8_t *)t405));
                    void * t407 = (void *)(((uint8_t *)t406) + 8);
                    gm_t88rcucg1b7uk t408 = gm_l6;
                    uint8_t t409 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t407, t408);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t409) {
                        gm_b16_8 t410 = gm_l55;
                        gm_tnpifv20irnph t411;
                        GM_ST(gm_b16_8, ((uint8_t *)&t411 + 0), t410);
                        gm_b16_8 t412 = gm_f_format_itcjtai((void *)NULL, cx, NULL, t411);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t413 = GM_LD(gm_b16_8, ((uint8_t *)&t412));
                        gm_l54 = t413;
                    }
                    goto gm_lb34;
                }
gm_lb35:;
            }
gm_lb34:;
            {
                void * t414 = F.l0;
                gm_t88rcucg1b7uk t415 = gm_l6;
                gm_b16_8 t416 = gm_l47;
                gm_b16_8 t417 = gm_l48;
                gm_b16_8 t418 = gm_l51;
                gm_tfeab279c16rr t419;
                GM_ST(gm_b16_8, ((uint8_t *)&t419 + 0), t416);
                GM_ST(gm_b16_8, ((uint8_t *)&t419 + 16), t417);
                GM_ST(gm_b16_8, ((uint8_t *)&t419 + 32), t418);
                gm_b16_8 t420 = gm_f_format_35to3im((void *)NULL, cx, NULL, &t419);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t421 = GM_LD(gm_b16_8, ((uint8_t *)&t420));
                gm_b16_8 t422 = gm_f_gamma_value_rgbfhcc((void *)NULL, cx, NULL, t414, t415, t421);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l56 = t422;
            }
            {
                gm_b16_8 t423 = gm_l52;
                gm_b16_8 t424 = gm_l48;
                gm_b16_8 t425 = gm_l54;
                gm_b16_8 t426 = gm_l2;
                gm_b16_8 t427 = gm_l3;
                gm_b16_8 t428 = gm_l53;
                gm_tif3elqk01bdl t429;
                GM_ST(gm_b16_8, ((uint8_t *)&t429 + 0), t423);
                GM_ST(gm_b16_8, ((uint8_t *)&t429 + 16), t424);
                GM_ST(gm_b16_8, ((uint8_t *)&t429 + 32), t425);
                GM_ST(gm_b16_8, ((uint8_t *)&t429 + 48), t426);
                GM_ST(gm_b16_8, ((uint8_t *)&t429 + 64), t427);
                GM_ST(gm_b16_8, ((uint8_t *)&t429 + 80), t428);
                gm_b16_8 t430 = gm_f_format_lc73epv((void *)NULL, cx, NULL, &t429);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l57 = t430;
            }
            void * t431 = F.l0;
            gm_b16_8 t432 = gm_l48;
            gm_tnpifv20irnph t433;
            GM_ST(gm_b16_8, ((uint8_t *)&t433 + 0), t432);
            gm_b0_1 t434 = gm_f_linef_98ea3qh((void *)NULL, cx, NULL, t431, t433);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t435 = F.l0;
            void * t436 = F.l0;
            uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)t436) + 168));
            uint64_t r438; bool o439 = __builtin_add_overflow(t437, ((uint64_t)1ULL), &r438);
            if (o439) gm_trap("integer overflow in `+`", gm_srcmeaag4q4qrjl, 302, 9);
            uint64_t t440 = r438;
            GM_ST(uint64_t, (((uint8_t *)t435) + 168), t440);
            {
                void * t441 = F.l0;
                gm_t88rcucg1b7uk t442 = gm_l6;
                gm_b16_8 t443 = gm_l56;
                gm_b0_1 t444 = gm_f_calls_emit_plain_euobq8f((void *)NULL, cx, NULL, t441, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l49)), t442, t443);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t445 = F.l0;
            void * t446 = F.l0;
            uint64_t t447 = GM_LD(uint64_t, (((uint8_t *)t446) + 168));
            uint64_t x450 = t447;
            uint64_t r448 = (uint64_t)(x450 - ((uint64_t)1ULL)); bool o449 = r448 > x450;
            if (o449) gm_trap("integer overflow in `-`", gm_srcmeaag4q4qrjl, 304, 9);
            uint64_t t451 = r448;
            GM_ST(uint64_t, (((uint8_t *)t445) + 168), t451);
            void * t452 = F.l0;
            gm_b16_8 t453;
            GM_ST(void *, (uint8_t *)&t453, (void *)(gm_s02uuedsru1qu));
            GM_ST(uintptr_t, (uint8_t *)&t453 + 8, (uintptr_t)(8));
            gm_b0_1 t454 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t452, t453);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t455 = F.l0;
            void * t456 = F.l0;
            uint64_t t457 = GM_LD(uint64_t, (((uint8_t *)t456) + 168));
            uint64_t r458; bool o459 = __builtin_add_overflow(t457, ((uint64_t)1ULL), &r458);
            if (o459) gm_trap("integer overflow in `+`", gm_srcmeaag4q4qrjl, 306, 9);
            uint64_t t460 = r458;
            GM_ST(uint64_t, (((uint8_t *)t455) + 168), t460);
            {
                memmove(((uint8_t *)&gm_l58), ((uint8_t *)&gm_l49), 24);
            }
            {
                {
                    {
                        {
                            uint8_t t461 = (uint8_t)((((uint8_t *)&gm_l58))[16] != 0);
                            if (t461) {
                                goto gm_lb39;
                            }
                            gm_l66 = ((uint8_t)0);
                            goto gm_lb38;
                        }
gm_lb39:;
                        {
                            gm_l66 = ((uint8_t)1);
                            goto gm_lb38;
                        }
gm_lb40:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 308, 12);
                    }
gm_lb38:;
                    uint8_t t462 = gm_l66;
                    if (!t462) {
                        goto gm_lb37;
                    }
                    uint64_t t463 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                    uint8_t t464 = ((t463 == ((uint64_t)0ULL)));
                    if (!t464) {
                        goto gm_lb37;
                    }
                    void * t465 = F.l0;
                    uint8_t t466 = (uint8_t)((((uint8_t *)&gm_l58))[16] != 0);
                    if (!t466) gm_trap("unwrap of null", gm_srcmeaag4q4qrjl, 309, 34);
                    gm_b16_8 t467 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l58));
                    gm_b16_8 t468 = gm_l57;
                    gm_t6j6smj7qoctu t469;
                    GM_ST(gm_b16_8, ((uint8_t *)&t469 + 0), t467);
                    GM_ST(gm_b16_8, ((uint8_t *)&t469 + 16), t468);
                    gm_b0_1 t470 = gm_f_linef_i5ai2tu((void *)NULL, cx, NULL, t465, &t469);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb36;
                }
gm_lb37:;
                void * t471 = F.l0;
                gm_b16_8 t472 = gm_l57;
                gm_tnpifv20irnph t473;
                GM_ST(gm_b16_8, ((uint8_t *)&t473 + 0), t472);
                gm_b0_1 t474 = gm_f_linef_v355qja((void *)NULL, cx, NULL, t471, t473);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb36:;
            void * t475 = F.l0;
            void * t476 = F.l0;
            uint64_t t477 = GM_LD(uint64_t, (((uint8_t *)t476) + 168));
            uint64_t x480 = t477;
            uint64_t r478 = (uint64_t)(x480 - ((uint64_t)1ULL)); bool o479 = r478 > x480;
            if (o479) gm_trap("integer overflow in `-`", gm_srcmeaag4q4qrjl, 313, 9);
            uint64_t t481 = r478;
            GM_ST(uint64_t, (((uint8_t *)t475) + 168), t481);
            void * t482 = F.l0;
            gm_b16_8 t483;
            GM_ST(void *, (uint8_t *)&t483, (void *)(gm_s2cuflhqkkuaq));
            GM_ST(uintptr_t, (uint8_t *)&t483 + 8, (uintptr_t)(1));
            gm_b0_1 t484 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t482, t483);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            {
                void * t485 = F.l0;
                gm_t88rcucg1b7uk t486 = gm_l6;
                gm_b16_8 t487 = gm_l47;
                gm_b16_8 t488 = gm_l48;
                gm_b16_8 t489 = gm_l51;
                gm_tfeab279c16rr t490;
                GM_ST(gm_b16_8, ((uint8_t *)&t490 + 0), t487);
                GM_ST(gm_b16_8, ((uint8_t *)&t490 + 16), t488);
                GM_ST(gm_b16_8, ((uint8_t *)&t490 + 32), t489);
                gm_b16_8 t491 = gm_f_format_lqj9u6r((void *)NULL, cx, NULL, &t490);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t492 = GM_LD(gm_b16_8, ((uint8_t *)&t491));
                gm_b16_8 t493 = gm_f_gamma_value_rgbfhcc((void *)NULL, cx, NULL, t485, t486, t492);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l59 = t493;
            }
            {
                void * t494 = F.l0;
                gm_t88rcucg1b7uk t495 = gm_l6;
                gm_b16_8 t496 = gm_l59;
                gm_b0_1 t497 = gm_f_calls_emit_plain_euobq8f((void *)NULL, cx, NULL, t494, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l49)), t495, t496);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
    }
    {
        {
            {
                uint8_t t498 = (uint8_t)((((uint8_t *)&gm_l49))[16] != 0);
                if (!t498) {
                    goto gm_lb42;
                }
                gm_b16_8 t499 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l49));
                gm_l60 = t499;
                void * t500 = F.l0;
                void * t501 = GM_LD(void *, ((uint8_t *)t500));
                void * t502 = (void *)(((uint8_t *)t501) + 8);
                gm_t88rcucg1b7uk t503 = gm_l6;
                uint8_t t504 = gm_f_is_unit_17uennd(t502, GM_CONV(gm_csguankko4lmhd, t503));
                uint8_t t505 = (uint8_t)!t504;
                if (t505) {
                    gm_b16_8 t506 = gm_l60;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t506);
                    goto gm_fdone;
                }
                goto gm_lb41;
            }
gm_lb42:;
        }
gm_lb41:;
        void * t507 = F.l0;
        gm_t88rcucg1b7uk t508 = gm_l6;
        gm_b16_8 t509 = gm_f_zero_tlk13aa((void *)NULL, cx, NULL, t507, t508);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t509);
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
__attribute__((aligned(4))) void gm_f_call_indirect_khk02ee_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, uint8_t a7, uint8_t a8, gm_tl874t2atnlh3 a9) {
    struct gm_fr_call_indirect_khk02ee F;
    gm_b16_8 gm_l1; /* code */
    gm_b16_8 gm_l2; /* env */
    gm_b16_8 gm_l3; /* cx */
    gm_b16_8 gm_l4; /* vals */
    gm_b16_8 gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* ret */
    uint8_t gm_l7; /* hidden */
    uint8_t gm_l8; /* win64 */
    gm_tl874t2atnlh3 gm_l9; /* span */
    gm_b16_8 gm_l10; /* loc */
    gm_th2lqbo77pvsc gm_l12; /* res */
    uint8_t gm_l13; /* out_ret */
    gm_b16_8 gm_l14; /* sp_ret */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t88rcucg1b7uk gm_l18; /* pt */
    gm_b16_8 gm_l19; /* sp_params */
    gm_b16_8 gm_l20; /* sp_fp */
    gm_b16_8 gm_l22; /* r */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* i */
    gm_b16_8 gm_l26; /* sp_args_str */
    uint64_t gm_l27; /* plain_sig */
    gm_b16_8 gm_l30; /* thunk */
    gm_b16_8 gm_l31; /* comma */
    gm_closure gm_l33; /* plain */
    gm_b16_8 gm_l34; /* fp */
    gm_b16_8 gm_l35; /* args */
    gm_b16_8 gm_l36; /* out */
    gm_b16_8 gm_l37; /* r */
    uint64_t gm_l38; /* hidden_sig */
    gm_b16_8 gm_l39; /* hidden_call */
    gm_b16_8 gm_l40; /* r */
    gm_b16_8 gm_l41; /* plain_ret */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    gm_t88rcucg1b7uk gm_l45; /* p */
    gm_b16_8 gm_l46; /* plain_params */
    gm_b16_8 gm_l47; /* plain_ty */
    gm_b16_8 gm_l48; /* p */
    gm_th2lqbo77pvsc gm_l49; /* res */
    gm_b16_8 gm_l51; /* pargs_str */
    gm_b16_8 gm_l52; /* fp */
    gm_b16_8 gm_l53; /* args */
    gm_b16_8 gm_l54; /* out */
    gm_b16_8 gm_l55; /* r */
    gm_b16_8 gm_l56; /* plain_call */
    gm_b16_8 gm_l57; /* hidden_call */
    gm_th2lqbo77pvsc gm_l58; /* rv */
    gm_b16_8 gm_l59; /* plain_call */
    gm_b16_8 gm_l60; /* r */
    GM_STACK_CHECK(&F, 5670u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_l8 = a8;
    gm_l9 = a9;
    uint8_t gm_l61;
    gm_t6j4d6ei14c2t gm_l62;
    gm_th2lqbo77pvsc gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    {
        void * t44 = F.l0;
        void * t45 = GM_LD(void *, ((uint8_t *)t44));
        uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t45) + 1240) + 2));
        if (t46) {
            {
                void * t47 = F.l0;
                void * t48 = GM_LD(void *, ((uint8_t *)t47));
                gm_tl874t2atnlh3 t49 = gm_l9;
                gm_b16_8 t50 = gm_f_src_loc_lrhtj7i_sso7d0d((void *)NULL, cx, NULL, t48, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t50;
                void * t51 = F.l0;
                void * t52 = F.l0;
                void * t53 = GM_LD(void *, ((uint8_t *)t52));
                void * t54 = GM_LD(void *, ((uint8_t *)t53));
                void * t55 = GM_LD(void *, ((uint8_t *)t54));
                void * t56 = (void *)(((uint8_t *)t55) + 8);
                gm_tlehlk3mrhb8h t57;
                memset(&t57, 0, sizeof t57);
                GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)7ULL));
                gm_t88rcucg1b7uk t58 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t56, &t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t59 = gm_l1;
                gm_b16_8 t60 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t51, t58, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l11 = t60;
                memset(&gm_l12, 0, sizeof gm_l12);
                void * t61 = F.l0;
                void * t62 = GM_LD(void *, ((uint8_t *)t61));
                void * t63 = (void *)(((uint8_t *)t62) + 8);
                gm_t88rcucg1b7uk t64 = gm_l6;
                uint8_t t65 = gm_f_is_never_in5ftma(t63, GM_CONV(gm_csguankko4lmhd, t64));
                uint8_t t66 = (uint8_t)!t65;
                if (t66) {
                    void * t67 = F.l0;
                    gm_t88rcucg1b7uk t68 = gm_l6;
                    gm_b16_8 t69 = gm_f_result_var_rn01cvq_sso7d0d((void *)NULL, cx, NULL, t67, t68);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l12 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l12 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l12 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l12), t69);
                    ((uint8_t *)&gm_l12)[16] = 1;
                }
                void * t70 = F.l0;
                void * t71 = GM_LD(void *, ((uint8_t *)t70));
                void * t72 = (void *)(((uint8_t *)t71) + 8);
                gm_t88rcucg1b7uk t73 = gm_l6;
                uint8_t t74 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t72, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t74;
                uint8_t t75 = gm_l13;
                if (t75) {
                    gm_l61 = ((uint8_t)1);
                } else {
                    void * t76 = F.l0;
                    void * t77 = GM_LD(void *, ((uint8_t *)t76));
                    void * t78 = (void *)(((uint8_t *)t77) + 8);
                    gm_t88rcucg1b7uk t79 = gm_l6;
                    uint8_t t80 = gm_f_is_void_vs2outo(t78, GM_CONV(gm_csguankko4lmhd, t79));
                    gm_l61 = t80;
                }
                uint8_t t81 = gm_l61;
                if (t81) {
                    gm_b16_8 t82;
                    GM_ST(void *, (uint8_t *)&t82, (void *)(gm_sts5j6f5pkov0));
                    GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(4));
                    gm_l14 = t82;
                } else {
                    void * t83 = F.l0;
                    void * t84 = GM_LD(void *, ((uint8_t *)t83));
                    void * t85 = (void *)(((uint8_t *)t84) + 8);
                    gm_t88rcucg1b7uk t86 = gm_l6;
                    gm_b16_8 t87 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t85, t86);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t87;
                }
                gm_trqfvmjtt4sij t88;
                gm_f_list_epvducg_sso7d0d((void *)&t88, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l15 = t88;
                uint8_t t89 = gm_l13;
                if (t89) {
                    void * t90 = (void *)((uint8_t *)&F.l15);
                    gm_b16_8 t91;
                    GM_ST(void *, (uint8_t *)&t91, (void *)(gm_s44ek1gecbajs));
                    GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(6));
                    gm_b0_1 t92 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t90, t91);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                gm_b16_8 t93 = gm_l5;
                gm_l16 = t93;
            }
            {
                gm_l17 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t95 = gm_l17;
                        uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                        uint8_t t97 = (t95 < t96);
                        if (!t97) {
                            goto gm_lb1;
                        }
                        {
                            void * t98 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t100 = gm_l17;
                            {
                                {
                                    gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t98) + (uintptr_t)t100 * 4));
                                    gm_l18 = t101;
                                    void * t102 = (void *)((uint8_t *)&F.l15);
                                    void * t103 = F.l0;
                                    void * t104 = GM_LD(void *, ((uint8_t *)t103));
                                    void * t105 = (void *)(((uint8_t *)t104) + 8);
                                    gm_t88rcucg1b7uk t106 = gm_l18;
                                    gm_b16_8 t107 = gm_f_param_cty_e8tvhrm_sso7d0d((void *)NULL, cx, NULL, t105, t106);
                                    if (gm_unw.kind) {
                                        goto gm_ll94;
                                    }
                                    gm_b0_1 t108 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t102, t107);
                                    if (gm_unw.kind) {
                                        goto gm_ll94;
                                    }
                                    goto gm_lb4;
                                }
gm_lb5:;
                                gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 230, 9);
                            }
gm_lb4:;
                        }
gm_lb3:;
                        uint64_t t109 = gm_l17;
                        uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
                        gm_l17 = t110;
                    }
                }
                goto gm_ls111;
gm_ll94:;
                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb1; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb3; }
                }
                goto gm_lad;
gm_ls111:;
gm_lb1:;
                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                uint8_t t113 = ((t112 == ((uint64_t)0ULL)));
                if (t113) {
                    gm_b16_8 t114;
                    GM_ST(void *, (uint8_t *)&t114, (void *)(gm_sts5j6f5pkov0));
                    GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(4));
                    gm_l19 = t114;
                } else {
                    gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                    gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
                    gm_b16_8 t117;
                    GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sg5gdnrith2i6));
                    GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(2));
                    gm_b16_8 t118 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t116, t117);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&t118));
                    gm_l19 = t119;
                }
                gm_b16_8 t120 = gm_l14;
                uint8_t t121 = gm_l8;
                gm_b16_8 t122 = gm_f_conv_attr_m0b89pc(t121);
                gm_b16_8 t123 = gm_l19;
                gm_tfeab279c16rr t124;
                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t120);
                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 16), t122);
                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 32), t123);
                gm_b16_8 t125 = gm_f_format_7tqfnpi_sso7d0d((void *)NULL, cx, NULL, &t124);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l20 = t125;
                gm_trqfvmjtt4sij t126;
                gm_f_list_epvducg_sso7d0d((void *)&t126, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l21 = t126;
                uint8_t t127 = gm_l13;
                if (t127) {
                    {
                        {
                            uint8_t t128 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                            if (!t128) {
                                goto gm_lb7;
                            }
                            gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                            gm_l22 = t129;
                            void * t130 = (void *)((uint8_t *)&F.l21);
                            gm_b16_8 t131 = gm_l22;
                            gm_tnpifv20irnph t132;
                            GM_ST(gm_b16_8, ((uint8_t *)&t132 + 0), t131);
                            gm_b16_8 t133 = gm_f_format_v55t3k8_sso7d0d((void *)NULL, cx, NULL, t132);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&t133));
                            gm_b0_1 t135 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t130, t134);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                    }
gm_lb6:;
                }
                gm_l24 = ((uint64_t)0ULL);
                uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t138 = (t136 < t137 ? t136 : t137);
                gm_l23 = t138;
            }
            {
                {
                    for (;;) {
                        uint64_t t140 = gm_l24;
                        uint64_t t141 = gm_l23;
                        uint8_t t142 = (t140 < t141);
                        if (!t142) {
                            goto gm_lb8;
                        }
                        {
                            {
                                {
                                    uint64_t t143 = gm_l24;
                                    gm_l25 = t143;
                                    void * t144 = (void *)((uint8_t *)&F.l21);
                                    void * t145 = F.l0;
                                    void * t146 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t148 = gm_l25;
                                    if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_srcmeaag4q4qrjl, 237, 71);
                                    gm_t88rcucg1b7uk t149 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t146) + (uintptr_t)t148 * 4));
                                    void * t150 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t152 = gm_l25;
                                    if ((uintptr_t)t152 >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)t152, t151, gm_srcmeaag4q4qrjl, 237, 79);
                                    gm_b16_8 t153 = GM_LD(gm_b16_8, (((uint8_t *)t150) + (uintptr_t)t152 * 16));
                                    gm_b16_8 t154 = gm_f_gamma_arg_ldsagr2_sso7d0d((void *)NULL, cx, NULL, t145, t149, t153);
                                    if (gm_unw.kind) {
                                        goto gm_ll139;
                                    }
                                    gm_b0_1 t155 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t144, t154);
                                    if (gm_unw.kind) {
                                        goto gm_ll139;
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 237, 9);
                            }
gm_lb11:;
                        }
gm_lb10:;
                        uint64_t t156 = gm_l24;
                        uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                        gm_l24 = t157;
                    }
                }
                goto gm_ls158;
gm_ll139:;
                if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb8; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb10; }
                }
                goto gm_lad;
gm_ls158:;
gm_lb8:;
                gm_b16_8 t159 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                gm_b16_8 t160 = GM_LD(gm_b16_8, ((uint8_t *)&t159));
                gm_b16_8 t161;
                GM_ST(void *, (uint8_t *)&t161, (void *)(gm_sg5gdnrith2i6));
                GM_ST(uintptr_t, (uint8_t *)&t161 + 8, (uintptr_t)(2));
                gm_b16_8 t162 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t160, t161);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l26 = t162;
                void * t163 = F.l0;
                void * t164 = GM_LD(void *, ((uint8_t *)t163));
                void * t165 = (void *)(((uint8_t *)t164) + 8);
                gm_b16_8 t166 = gm_l5;
                gm_t88rcucg1b7uk t167 = gm_l6;
                uint64_t t168 = gm_f_safe_fn_sig_jtqqroo_sso7d0d((void *)NULL, cx, NULL, t165, t166, t167, ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l27 = t168;
                gm_b16_8 t169 = gm_l20;
                gm_b16_8 t170 = F.l11;
                uint64_t t171 = gm_l27;
                gm_b16_8 t172 = gm_l10;
                gm_b16_8 t173 = gm_l26;
                gm_ti71ll5knnvij t174;
                GM_ST(gm_b16_8, ((uint8_t *)&t174 + 0), t169);
                GM_ST(gm_b16_8, ((uint8_t *)&t174 + 16), t170);
                GM_ST(uint64_t, ((uint8_t *)&t174 + 32), t171);
                GM_ST(gm_b16_8, ((uint8_t *)&t174 + 40), t172);
                GM_ST(gm_b16_8, ((uint8_t *)&t174 + 56), t173);
                gm_b16_8 t175 = gm_f_format_gkqvlg7_sso7d0d((void *)NULL, cx, NULL, &t174);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l28 = t175;
                gm_b16_8 t176;
                GM_ST(void *, (uint8_t *)&t176, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(0));
                F.l29 = t176;
                {
                    {
                        {
                            void * t177 = F.l0;
                            void * t178 = GM_LD(void *, ((uint8_t *)t177));
                            gm_b16_8 t179 = gm_l5;
                            gm_t88rcucg1b7uk t180 = gm_l6;
                            uint8_t t181 = gm_l8;
                            gm_tl874t2atnlh3 t182 = gm_l9;
                            gm_f_safe_c_pointer_call_n83qh03_sso7d0d((void *)&gm_l62, (void *)NULL, cx, NULL, t178, t179, t180, t181, t182);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t183 = (uint8_t)!((((uint8_t *)&gm_l62))[0] != 0);
                        if (t183) {
                        } else {
                            gm_t08olq97rscn3 t184 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l62) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t184);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l63), (((uint8_t *)&gm_l62) + 8), 24);
                        }
                        uint8_t t185 = (uint8_t)((((uint8_t *)&gm_l63))[16] != 0);
                        if (!t185) {
                            goto gm_lb14;
                        }
                        gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l63));
                        gm_l30 = t186;
                        uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                        uint8_t t188 = (t187 > ((uint64_t)0ULL));
                        if (t188) {
                            gm_b16_8 t189;
                            GM_ST(void *, (uint8_t *)&t189, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(2));
                            gm_l31 = t189;
                        } else {
                            gm_b16_8 t190;
                            GM_ST(void *, (uint8_t *)&t190, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t190 + 8, (uintptr_t)(0));
                            gm_l31 = t190;
                        }
                        {
                            gm_b16_8 t191 = gm_l30;
                            gm_b16_8 t192 = gm_l26;
                            gm_b16_8 t193 = gm_l31;
                            gm_b16_8 t194 = F.l11;
                            gm_t0uuhaljsf410 t195;
                            GM_ST(gm_b16_8, ((uint8_t *)&t195 + 0), t191);
                            GM_ST(gm_b16_8, ((uint8_t *)&t195 + 16), t192);
                            GM_ST(gm_b16_8, ((uint8_t *)&t195 + 32), t193);
                            GM_ST(gm_b16_8, ((uint8_t *)&t195 + 48), t194);
                            gm_b16_8 t196 = gm_f_format_bkaem8a_sso7d0d((void *)NULL, cx, NULL, &t195);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t197 = GM_LD(gm_b16_8, ((uint8_t *)&t196));
                            F.l29 = t197;
                        }
                        goto gm_lb13;
                    }
gm_lb14:;
                }
gm_lb13:;
            }
            {
                {
                    {
                        {
                            {
                                uint8_t t198 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                                if (t198) {
                                    goto gm_lb18;
                                }
                                gm_l64 = ((uint8_t)0);
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                gm_l64 = ((uint8_t)1);
                                goto gm_lb17;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 247, 26);
                        }
gm_lb17:;
                        uint8_t t199 = gm_l64;
                        if (!t199) {
                            goto gm_lb16;
                        }
                        uint8_t t200 = gm_l13;
                        uint8_t t201 = (uint8_t)!t200;
                        if (!t201) {
                            goto gm_lb16;
                        }
                        void * t202 = F.l0;
                        void * t203 = GM_LD(void *, ((uint8_t *)t202));
                        void * t204 = (void *)(((uint8_t *)t203) + 8);
                        gm_t88rcucg1b7uk t205 = gm_l6;
                        uint8_t t206 = gm_f_is_unit_17uennd(t204, GM_CONV(gm_csguankko4lmhd, t205));
                        uint8_t t207 = (uint8_t)!t206;
                        if (!t207) {
                            goto gm_lb16;
                        }
                        uint8_t t208 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                        if (!t208) gm_trap("unwrap of null", gm_srcmeaag4q4qrjl, 247, 110);
                        gm_b16_8 t209 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                        gm_tnpifv20irnph t210;
                        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 0), t209);
                        gm_b16_8 t211 = gm_f_format_ulcn8fq_sso7d0d((void *)NULL, cx, NULL, t210);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&t211));
                        F.l32 = t212;
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_b16_8 t213;
                    GM_ST(void *, (uint8_t *)&t213, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(0));
                    F.l32 = t213;
                }
gm_lb15:;
                gm_closure t214 = ((gm_closure){(void *)gm_f_plain_idt5aiq, (void *)&F.h, cx});
                gm_l33 = t214;
                uint8_t t215 = gm_l7;
                if (t215) {
                    void * t216 = F.l0;
                    gm_t88rcucg1b7uk t217 = gm_l6;
                    gm_b16_8 t218 = gm_l5;
                    gm_b16_8 t219 = gm_f_fn_ptr_type_f9efs3c_sso7d0d((void *)NULL, cx, NULL, t216, t217, t218);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l34 = t219;
                    void * t220 = F.l0;
                    gm_b16_8 t221 = gm_l4;
                    gm_b16_8 t222 = gm_l5;
                    gm_b16_8 t223 = gm_f_gamma_args_jb6l3ik_sso7d0d((void *)NULL, cx, NULL, t220, t221, t222);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l35 = t223;
                    gm_b16_8 t224;
                    GM_ST(void *, (uint8_t *)&t224, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t224 + 8, (uintptr_t)(0));
                    gm_l36 = t224;
                    {
                        {
                            uint8_t t225 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                            if (!t225) {
                                goto gm_lb21;
                            }
                            gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                            gm_l37 = t226;
                            uint8_t t227 = gm_l13;
                            if (t227) {
                                gm_b16_8 t228 = gm_l37;
                                gm_tnpifv20irnph t229;
                                GM_ST(gm_b16_8, ((uint8_t *)&t229 + 0), t228);
                                gm_b16_8 t230 = gm_f_format_itcjtai_sso7d0d((void *)NULL, cx, NULL, t229);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&t230));
                                gm_l36 = t231;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                    }
gm_lb20:;
                    void * t232 = F.l0;
                    void * t233 = GM_LD(void *, ((uint8_t *)t232));
                    void * t234 = (void *)(((uint8_t *)t233) + 8);
                    gm_b16_8 t235 = gm_l5;
                    gm_t88rcucg1b7uk t236 = gm_l6;
                    uint64_t t237 = gm_f_safe_fn_sig_jtqqroo_sso7d0d((void *)NULL, cx, NULL, t234, t235, t236, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l38 = t237;
                    gm_b16_8 t238 = gm_l34;
                    gm_b16_8 t239 = F.l11;
                    uint64_t t240 = gm_l38;
                    gm_b16_8 t241 = gm_l10;
                    gm_b16_8 t242 = gm_l36;
                    gm_b16_8 t243 = gm_l2;
                    gm_b16_8 t244 = gm_l3;
                    gm_b16_8 t245 = gm_l35;
                    gm_tugm09l04ds1m t246;
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 0), t238);
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 16), t239);
                    GM_ST(uint64_t, ((uint8_t *)&t246 + 32), t240);
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 40), t241);
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 56), t242);
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 72), t243);
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 88), t244);
                    GM_ST(gm_b16_8, ((uint8_t *)&t246 + 104), t245);
                    gm_b16_8 t247 = gm_f_format_jqi4sqt_sso7d0d((void *)NULL, cx, NULL, &t246);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l39 = t247;
                    void * t248 = F.l0;
                    gm_b16_8 t249 = F.l11;
                    gm_tnpifv20irnph t250;
                    GM_ST(gm_b16_8, ((uint8_t *)&t250 + 0), t249);
                    gm_b0_1 t251 = gm_f_linef_r8hpipk_sso7d0d((void *)NULL, cx, NULL, t248, t250);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t252 = F.l0;
                    void * t253 = F.l0;
                    uint64_t t254 = GM_LD(uint64_t, (((uint8_t *)t253) + 168));
                    uint64_t r255; bool o256 = __builtin_add_overflow(t254, ((uint64_t)1ULL), &r255);
                    if (o256) gm_trap("integer overflow in `+`", gm_srcmeaag4q4qrjl, 262, 13);
                    uint64_t t257 = r255;
                    GM_ST(uint64_t, (((uint8_t *)t252) + 168), t257);
                    gm_closure t258 = gm_l33;
                    gm_closure t259 = t258;
                    gm_node *ccx260 = t259.cx;
                    gm_node cn261; { gm_node *f = gm_find(cx, 587034433); if (f) { cn261 = *f; cn261.next = ccx260; ccx260 = &cn261; } }
                    void * t262 = t259.code;
                    gm_b0_1 t263;
                    if (GM_PTR_TAGGED(t262)) {
                        ((void (*)(void))GM_PTR_UNTAG(t262))();
                    } else {
                        t263 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t262)(t259.env, ccx260, NULL);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t264 = F.l0;
                    void * t265 = F.l0;
                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)t265) + 168));
                    uint64_t x269 = t266;
                    uint64_t r267 = (uint64_t)(x269 - ((uint64_t)1ULL)); bool o268 = r267 > x269;
                    if (o268) gm_trap("integer overflow in `-`", gm_srcmeaag4q4qrjl, 264, 13);
                    uint64_t t270 = r267;
                    GM_ST(uint64_t, (((uint8_t *)t264) + 168), t270);
                    void * t271 = F.l0;
                    gm_b16_8 t272;
                    GM_ST(void *, (uint8_t *)&t272, (void *)(gm_s02uuedsru1qu));
                    GM_ST(uintptr_t, (uint8_t *)&t272 + 8, (uintptr_t)(8));
                    gm_b0_1 t273 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t271, t272);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t274 = F.l0;
                    void * t275 = F.l0;
                    uint64_t t276 = GM_LD(uint64_t, (((uint8_t *)t275) + 168));
                    uint64_t r277; bool o278 = __builtin_add_overflow(t276, ((uint64_t)1ULL), &r277);
                    if (o278) gm_trap("integer overflow in `+`", gm_srcmeaag4q4qrjl, 266, 13);
                    uint64_t t279 = r277;
                    GM_ST(uint64_t, (((uint8_t *)t274) + 168), t279);
                    {
                        {
                            {
                                {
                                    uint8_t t280 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                                    if (t280) {
                                        goto gm_lb25;
                                    }
                                    gm_l65 = ((uint8_t)0);
                                    goto gm_lb24;
                                }
gm_lb25:;
                                {
                                    gm_l65 = ((uint8_t)1);
                                    goto gm_lb24;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 267, 16);
                            }
gm_lb24:;
                            uint8_t t281 = gm_l65;
                            if (!t281) {
                                goto gm_lb23;
                            }
                            uint64_t t282 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                            uint8_t t283 = ((t282 == ((uint64_t)0ULL)));
                            if (!t283) {
                                goto gm_lb23;
                            }
                            void * t284 = F.l0;
                            uint8_t t285 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                            if (!t285) gm_trap("unwrap of null", gm_srcmeaag4q4qrjl, 268, 38);
                            gm_b16_8 t286 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                            gm_b16_8 t287 = gm_l39;
                            gm_t6j6smj7qoctu t288;
                            GM_ST(gm_b16_8, ((uint8_t *)&t288 + 0), t286);
                            GM_ST(gm_b16_8, ((uint8_t *)&t288 + 16), t287);
                            gm_b0_1 t289 = gm_f_linef_i5ai2tu_sso7d0d((void *)NULL, cx, NULL, t284, &t288);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                        void * t290 = F.l0;
                        gm_b16_8 t291 = gm_l39;
                        gm_tnpifv20irnph t292;
                        GM_ST(gm_b16_8, ((uint8_t *)&t292 + 0), t291);
                        gm_b0_1 t293 = gm_f_linef_v355qja_sso7d0d((void *)NULL, cx, NULL, t290, t292);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb22:;
                    void * t294 = F.l0;
                    void * t295 = F.l0;
                    uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)t295) + 168));
                    uint64_t x299 = t296;
                    uint64_t r297 = (uint64_t)(x299 - ((uint64_t)1ULL)); bool o298 = r297 > x299;
                    if (o298) gm_trap("integer overflow in `-`", gm_srcmeaag4q4qrjl, 272, 13);
                    uint64_t t300 = r297;
                    GM_ST(uint64_t, (((uint8_t *)t294) + 168), t300);
                    void * t301 = F.l0;
                    gm_b16_8 t302;
                    GM_ST(void *, (uint8_t *)&t302, (void *)(gm_s2cuflhqkkuaq));
                    GM_ST(uintptr_t, (uint8_t *)&t302 + 8, (uintptr_t)(1));
                    gm_b0_1 t303 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t301, t302);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    gm_closure t304 = gm_l33;
                    gm_closure t305 = t304;
                    gm_node *ccx306 = t305.cx;
                    gm_node cn307; { gm_node *f = gm_find(cx, 587034433); if (f) { cn307 = *f; cn307.next = ccx306; ccx306 = &cn307; } }
                    void * t308 = t305.code;
                    gm_b0_1 t309;
                    if (GM_PTR_TAGGED(t308)) {
                        ((void (*)(void))GM_PTR_UNTAG(t308))();
                    } else {
                        t309 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t308)(t305.env, ccx306, NULL);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            {
                {
                    {
                        uint8_t t310 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                        if (!t310) {
                            goto gm_lb28;
                        }
                        gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                        gm_l40 = t311;
                        void * t312 = F.l0;
                        void * t313 = GM_LD(void *, ((uint8_t *)t312));
                        void * t314 = (void *)(((uint8_t *)t313) + 8);
                        gm_t88rcucg1b7uk t315 = gm_l6;
                        uint8_t t316 = gm_f_is_unit_17uennd(t314, GM_CONV(gm_csguankko4lmhd, t315));
                        uint8_t t317 = (uint8_t)!t316;
                        if (t317) {
                            gm_b16_8 t318 = gm_l40;
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                            ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t318);
                            goto gm_fdone;
                        }
                        goto gm_lb27;
                    }
gm_lb28:;
                }
gm_lb27:;
                void * t319 = F.l0;
                gm_t88rcucg1b7uk t320 = gm_l6;
                gm_b16_8 t321 = gm_f_zero_tlk13aa_sso7d0d((void *)NULL, cx, NULL, t319, t320);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t321);
                goto gm_fdone;
            }
        }
    }
    {
        void * t322 = F.l0;
        void * t323 = GM_LD(void *, ((uint8_t *)t322));
        void * t324 = (void *)(((uint8_t *)t323) + 8);
        gm_t88rcucg1b7uk t325 = gm_l6;
        uint8_t t326 = gm_f_is_void_vs2outo(t324, GM_CONV(gm_csguankko4lmhd, t325));
        if (t326) {
            gm_b16_8 t327;
            GM_ST(void *, (uint8_t *)&t327, (void *)(gm_sts5j6f5pkov0));
            GM_ST(uintptr_t, (uint8_t *)&t327 + 8, (uintptr_t)(4));
            gm_l41 = t327;
        } else {
            void * t328 = F.l0;
            void * t329 = GM_LD(void *, ((uint8_t *)t328));
            void * t330 = (void *)(((uint8_t *)t329) + 8);
            gm_t88rcucg1b7uk t331 = gm_l6;
            gm_b16_8 t332 = gm_f_plain_cty_q9lhlci_sso7d0d((void *)NULL, cx, NULL, t330, t331);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l41 = t332;
        }
        gm_trqfvmjtt4sij t333;
        gm_f_list_epvducg_sso7d0d((void *)&t333, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l42 = t333;
        gm_b16_8 t334 = gm_l5;
        gm_l43 = t334;
        gm_l44 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t336 = gm_l44;
                uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                uint8_t t338 = (t336 < t337);
                if (!t338) {
                    goto gm_lb29;
                }
                {
                    void * t339 = GM_LD(void *, ((uint8_t *)&gm_l43));
                    uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                    uint64_t t341 = gm_l44;
                    {
                        {
                            gm_t88rcucg1b7uk t342 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t339) + (uintptr_t)t341 * 4));
                            gm_l45 = t342;
                            void * t343 = (void *)((uint8_t *)&F.l42);
                            void * t344 = F.l0;
                            void * t345 = GM_LD(void *, ((uint8_t *)t344));
                            void * t346 = (void *)(((uint8_t *)t345) + 8);
                            gm_t88rcucg1b7uk t347 = gm_l45;
                            gm_b16_8 t348 = gm_f_plain_cty_q9lhlci_sso7d0d((void *)NULL, cx, NULL, t346, t347);
                            if (gm_unw.kind) {
                                goto gm_ll335;
                            }
                            gm_b0_1 t349 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t343, t348);
                            if (gm_unw.kind) {
                                goto gm_ll335;
                            }
                            goto gm_lb32;
                        }
gm_lb33:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 284, 5);
                    }
gm_lb32:;
                }
gm_lb31:;
                uint64_t t350 = gm_l44;
                uint64_t t351 = (uint64_t)((uint64_t)t350 + (uint64_t)((uint64_t)1ULL));
                gm_l44 = t351;
            }
        }
        goto gm_ls352;
gm_ll335:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb29; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb31; }
        }
        goto gm_lad;
gm_ls352:;
gm_lb29:;
        uint64_t t353 = GM_LD(uint64_t, (((uint8_t *)&F.l42) + 8));
        uint8_t t354 = ((t353 == ((uint64_t)0ULL)));
        if (t354) {
            gm_b16_8 t355;
            GM_ST(void *, (uint8_t *)&t355, (void *)(gm_sts5j6f5pkov0));
            GM_ST(uintptr_t, (uint8_t *)&t355 + 8, (uintptr_t)(4));
            gm_l46 = t355;
        } else {
            gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
            gm_b16_8 t357 = GM_LD(gm_b16_8, ((uint8_t *)&t356));
            gm_b16_8 t358;
            GM_ST(void *, (uint8_t *)&t358, (void *)(gm_sg5gdnrith2i6));
            GM_ST(uintptr_t, (uint8_t *)&t358 + 8, (uintptr_t)(2));
            gm_b16_8 t359 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t357, t358);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t360 = GM_LD(gm_b16_8, ((uint8_t *)&t359));
            gm_l46 = t360;
        }
        gm_b16_8 t361 = gm_l41;
        uint8_t t362 = gm_l8;
        gm_b16_8 t363 = gm_f_conv_attr_m0b89pc(t362);
        gm_b16_8 t364 = gm_l46;
        gm_tfeab279c16rr t365;
        GM_ST(gm_b16_8, ((uint8_t *)&t365 + 0), t361);
        GM_ST(gm_b16_8, ((uint8_t *)&t365 + 16), t363);
        GM_ST(gm_b16_8, ((uint8_t *)&t365 + 32), t364);
        gm_b16_8 t366 = gm_f_format_7tqfnpi_sso7d0d((void *)NULL, cx, NULL, &t365);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l47 = t366;
        void * t367 = F.l0;
        void * t368 = F.l0;
        void * t369 = GM_LD(void *, ((uint8_t *)t368));
        void * t370 = GM_LD(void *, ((uint8_t *)t369));
        void * t371 = GM_LD(void *, ((uint8_t *)t370));
        void * t372 = (void *)(((uint8_t *)t371) + 8);
        gm_tlehlk3mrhb8h t373;
        memset(&t373, 0, sizeof t373);
        GM_ST(uint8_t, ((uint8_t *)&t373 + 0), ((uint8_t)7ULL));
        gm_t88rcucg1b7uk t374 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t372, &t373);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t375 = gm_l1;
        gm_b16_8 t376 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t367, t374, t375);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l48 = t376;
    }
    {
        memset(&gm_l49, 0, sizeof gm_l49);
        void * t377 = F.l0;
        void * t378 = GM_LD(void *, ((uint8_t *)t377));
        void * t379 = (void *)(((uint8_t *)t378) + 8);
        gm_t88rcucg1b7uk t380 = gm_l6;
        uint8_t t381 = gm_f_is_never_in5ftma(t379, GM_CONV(gm_csguankko4lmhd, t380));
        uint8_t t382 = (uint8_t)!t381;
        if (t382) {
            void * t383 = F.l0;
            gm_t88rcucg1b7uk t384 = gm_l6;
            gm_b16_8 t385 = gm_f_result_var_rn01cvq_sso7d0d((void *)NULL, cx, NULL, t383, t384);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l49 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l49 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l49 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l49), t385);
            ((uint8_t *)&gm_l49)[16] = 1;
        }
        void * t386 = F.l0;
        gm_b16_8 t387 = gm_l4;
        gm_b16_8 t388 = gm_l5;
        gm_f_plain_args_o7acjm5_sso7d0d((void *)&F.l50, (void *)NULL, cx, NULL, t386, t387, t388);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t389 = GM_LD(gm_b16_8, ((uint8_t *)&F.l50));
        gm_b16_8 t390 = GM_LD(gm_b16_8, ((uint8_t *)&t389));
        gm_b16_8 t391;
        GM_ST(void *, (uint8_t *)&t391, (void *)(gm_sg5gdnrith2i6));
        GM_ST(uintptr_t, (uint8_t *)&t391 + 8, (uintptr_t)(2));
        gm_b16_8 t392 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t390, t391);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l51 = t392;
        uint8_t t393 = gm_l7;
        if (t393) {
            void * t394 = F.l0;
            gm_t88rcucg1b7uk t395 = gm_l6;
            gm_b16_8 t396 = gm_l5;
            gm_b16_8 t397 = gm_f_fn_ptr_type_f9efs3c_sso7d0d((void *)NULL, cx, NULL, t394, t395, t396);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l52 = t397;
            void * t398 = F.l0;
            gm_b16_8 t399 = gm_l4;
            gm_b16_8 t400 = gm_l5;
            gm_b16_8 t401 = gm_f_gamma_args_jb6l3ik_sso7d0d((void *)NULL, cx, NULL, t398, t399, t400);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l53 = t401;
            gm_b16_8 t402;
            GM_ST(void *, (uint8_t *)&t402, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t402 + 8, (uintptr_t)(0));
            gm_l54 = t402;
            {
                {
                    uint8_t t403 = (uint8_t)((((uint8_t *)&gm_l49))[16] != 0);
                    if (!t403) {
                        goto gm_lb35;
                    }
                    gm_b16_8 t404 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l49));
                    gm_l55 = t404;
                    void * t405 = F.l0;
                    void * t406 = GM_LD(void *, ((uint8_t *)t405));
                    void * t407 = (void *)(((uint8_t *)t406) + 8);
                    gm_t88rcucg1b7uk t408 = gm_l6;
                    uint8_t t409 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t407, t408);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t409) {
                        gm_b16_8 t410 = gm_l55;
                        gm_tnpifv20irnph t411;
                        GM_ST(gm_b16_8, ((uint8_t *)&t411 + 0), t410);
                        gm_b16_8 t412 = gm_f_format_itcjtai_sso7d0d((void *)NULL, cx, NULL, t411);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t413 = GM_LD(gm_b16_8, ((uint8_t *)&t412));
                        gm_l54 = t413;
                    }
                    goto gm_lb34;
                }
gm_lb35:;
            }
gm_lb34:;
            {
                void * t414 = F.l0;
                gm_t88rcucg1b7uk t415 = gm_l6;
                gm_b16_8 t416 = gm_l47;
                gm_b16_8 t417 = gm_l48;
                gm_b16_8 t418 = gm_l51;
                gm_tfeab279c16rr t419;
                GM_ST(gm_b16_8, ((uint8_t *)&t419 + 0), t416);
                GM_ST(gm_b16_8, ((uint8_t *)&t419 + 16), t417);
                GM_ST(gm_b16_8, ((uint8_t *)&t419 + 32), t418);
                gm_b16_8 t420 = gm_f_format_35to3im_sso7d0d((void *)NULL, cx, NULL, &t419);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t421 = GM_LD(gm_b16_8, ((uint8_t *)&t420));
                gm_b16_8 t422 = gm_f_gamma_value_rgbfhcc_sso7d0d((void *)NULL, cx, NULL, t414, t415, t421);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l56 = t422;
            }
            {
                gm_b16_8 t423 = gm_l52;
                gm_b16_8 t424 = gm_l48;
                gm_b16_8 t425 = gm_l54;
                gm_b16_8 t426 = gm_l2;
                gm_b16_8 t427 = gm_l3;
                gm_b16_8 t428 = gm_l53;
                gm_tif3elqk01bdl t429;
                GM_ST(gm_b16_8, ((uint8_t *)&t429 + 0), t423);
                GM_ST(gm_b16_8, ((uint8_t *)&t429 + 16), t424);
                GM_ST(gm_b16_8, ((uint8_t *)&t429 + 32), t425);
                GM_ST(gm_b16_8, ((uint8_t *)&t429 + 48), t426);
                GM_ST(gm_b16_8, ((uint8_t *)&t429 + 64), t427);
                GM_ST(gm_b16_8, ((uint8_t *)&t429 + 80), t428);
                gm_b16_8 t430 = gm_f_format_lc73epv_sso7d0d((void *)NULL, cx, NULL, &t429);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l57 = t430;
            }
            void * t431 = F.l0;
            gm_b16_8 t432 = gm_l48;
            gm_tnpifv20irnph t433;
            GM_ST(gm_b16_8, ((uint8_t *)&t433 + 0), t432);
            gm_b0_1 t434 = gm_f_linef_98ea3qh_sso7d0d((void *)NULL, cx, NULL, t431, t433);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t435 = F.l0;
            void * t436 = F.l0;
            uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)t436) + 168));
            uint64_t r438; bool o439 = __builtin_add_overflow(t437, ((uint64_t)1ULL), &r438);
            if (o439) gm_trap("integer overflow in `+`", gm_srcmeaag4q4qrjl, 302, 9);
            uint64_t t440 = r438;
            GM_ST(uint64_t, (((uint8_t *)t435) + 168), t440);
            {
                void * t441 = F.l0;
                gm_t88rcucg1b7uk t442 = gm_l6;
                gm_b16_8 t443 = gm_l56;
                gm_b0_1 t444 = gm_f_calls_emit_plain_euobq8f_sso7d0d((void *)NULL, cx, NULL, t441, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l49)), t442, t443);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t445 = F.l0;
            void * t446 = F.l0;
            uint64_t t447 = GM_LD(uint64_t, (((uint8_t *)t446) + 168));
            uint64_t x450 = t447;
            uint64_t r448 = (uint64_t)(x450 - ((uint64_t)1ULL)); bool o449 = r448 > x450;
            if (o449) gm_trap("integer overflow in `-`", gm_srcmeaag4q4qrjl, 304, 9);
            uint64_t t451 = r448;
            GM_ST(uint64_t, (((uint8_t *)t445) + 168), t451);
            void * t452 = F.l0;
            gm_b16_8 t453;
            GM_ST(void *, (uint8_t *)&t453, (void *)(gm_s02uuedsru1qu));
            GM_ST(uintptr_t, (uint8_t *)&t453 + 8, (uintptr_t)(8));
            gm_b0_1 t454 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t452, t453);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t455 = F.l0;
            void * t456 = F.l0;
            uint64_t t457 = GM_LD(uint64_t, (((uint8_t *)t456) + 168));
            uint64_t r458; bool o459 = __builtin_add_overflow(t457, ((uint64_t)1ULL), &r458);
            if (o459) gm_trap("integer overflow in `+`", gm_srcmeaag4q4qrjl, 306, 9);
            uint64_t t460 = r458;
            GM_ST(uint64_t, (((uint8_t *)t455) + 168), t460);
            {
                memmove(((uint8_t *)&gm_l58), ((uint8_t *)&gm_l49), 24);
            }
            {
                {
                    {
                        {
                            uint8_t t461 = (uint8_t)((((uint8_t *)&gm_l58))[16] != 0);
                            if (t461) {
                                goto gm_lb39;
                            }
                            gm_l66 = ((uint8_t)0);
                            goto gm_lb38;
                        }
gm_lb39:;
                        {
                            gm_l66 = ((uint8_t)1);
                            goto gm_lb38;
                        }
gm_lb40:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 308, 12);
                    }
gm_lb38:;
                    uint8_t t462 = gm_l66;
                    if (!t462) {
                        goto gm_lb37;
                    }
                    uint64_t t463 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                    uint8_t t464 = ((t463 == ((uint64_t)0ULL)));
                    if (!t464) {
                        goto gm_lb37;
                    }
                    void * t465 = F.l0;
                    uint8_t t466 = (uint8_t)((((uint8_t *)&gm_l58))[16] != 0);
                    if (!t466) gm_trap("unwrap of null", gm_srcmeaag4q4qrjl, 309, 34);
                    gm_b16_8 t467 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l58));
                    gm_b16_8 t468 = gm_l57;
                    gm_t6j6smj7qoctu t469;
                    GM_ST(gm_b16_8, ((uint8_t *)&t469 + 0), t467);
                    GM_ST(gm_b16_8, ((uint8_t *)&t469 + 16), t468);
                    gm_b0_1 t470 = gm_f_linef_i5ai2tu_sso7d0d((void *)NULL, cx, NULL, t465, &t469);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb36;
                }
gm_lb37:;
                void * t471 = F.l0;
                gm_b16_8 t472 = gm_l57;
                gm_tnpifv20irnph t473;
                GM_ST(gm_b16_8, ((uint8_t *)&t473 + 0), t472);
                gm_b0_1 t474 = gm_f_linef_v355qja_sso7d0d((void *)NULL, cx, NULL, t471, t473);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb36:;
            void * t475 = F.l0;
            void * t476 = F.l0;
            uint64_t t477 = GM_LD(uint64_t, (((uint8_t *)t476) + 168));
            uint64_t x480 = t477;
            uint64_t r478 = (uint64_t)(x480 - ((uint64_t)1ULL)); bool o479 = r478 > x480;
            if (o479) gm_trap("integer overflow in `-`", gm_srcmeaag4q4qrjl, 313, 9);
            uint64_t t481 = r478;
            GM_ST(uint64_t, (((uint8_t *)t475) + 168), t481);
            void * t482 = F.l0;
            gm_b16_8 t483;
            GM_ST(void *, (uint8_t *)&t483, (void *)(gm_s2cuflhqkkuaq));
            GM_ST(uintptr_t, (uint8_t *)&t483 + 8, (uintptr_t)(1));
            gm_b0_1 t484 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t482, t483);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            {
                void * t485 = F.l0;
                gm_t88rcucg1b7uk t486 = gm_l6;
                gm_b16_8 t487 = gm_l47;
                gm_b16_8 t488 = gm_l48;
                gm_b16_8 t489 = gm_l51;
                gm_tfeab279c16rr t490;
                GM_ST(gm_b16_8, ((uint8_t *)&t490 + 0), t487);
                GM_ST(gm_b16_8, ((uint8_t *)&t490 + 16), t488);
                GM_ST(gm_b16_8, ((uint8_t *)&t490 + 32), t489);
                gm_b16_8 t491 = gm_f_format_lqj9u6r_sso7d0d((void *)NULL, cx, NULL, &t490);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t492 = GM_LD(gm_b16_8, ((uint8_t *)&t491));
                gm_b16_8 t493 = gm_f_gamma_value_rgbfhcc_sso7d0d((void *)NULL, cx, NULL, t485, t486, t492);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l59 = t493;
            }
            {
                void * t494 = F.l0;
                gm_t88rcucg1b7uk t495 = gm_l6;
                gm_b16_8 t496 = gm_l59;
                gm_b0_1 t497 = gm_f_calls_emit_plain_euobq8f_sso7d0d((void *)NULL, cx, NULL, t494, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l49)), t495, t496);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
    }
    {
        {
            {
                uint8_t t498 = (uint8_t)((((uint8_t *)&gm_l49))[16] != 0);
                if (!t498) {
                    goto gm_lb42;
                }
                gm_b16_8 t499 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l49));
                gm_l60 = t499;
                void * t500 = F.l0;
                void * t501 = GM_LD(void *, ((uint8_t *)t500));
                void * t502 = (void *)(((uint8_t *)t501) + 8);
                gm_t88rcucg1b7uk t503 = gm_l6;
                uint8_t t504 = gm_f_is_unit_17uennd(t502, GM_CONV(gm_csguankko4lmhd, t503));
                uint8_t t505 = (uint8_t)!t504;
                if (t505) {
                    gm_b16_8 t506 = gm_l60;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t506);
                    goto gm_fdone;
                }
                goto gm_lb41;
            }
gm_lb42:;
        }
gm_lb41:;
        void * t507 = F.l0;
        gm_t88rcucg1b7uk t508 = gm_l6;
        gm_b16_8 t509 = gm_f_zero_tlk13aa_sso7d0d((void *)NULL, cx, NULL, t507, t508);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t509);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_call_result_vg14o5p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_call_result_vg14o5p F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* ret */
    gm_b16_8 gm_l2; /* call */
    GM_STACK_CHECK(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_never_in5ftma(t4, GM_CONV(gm_csguankko4lmhd, t5));
    if (t6) {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l2;
        gm_tnpifv20irnph t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t8);
        gm_b0_1 t10 = gm_f_linef_qqk2cu4((void *)NULL, cx, NULL, t7, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t11 = gm_l0;
        gm_t88rcucg1b7uk t12 = gm_l1;
        gm_b16_8 t13 = gm_f_zero_tlk13aa((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t13;
        goto gm_fret;
    }
    void * t14 = gm_l0;
    gm_t88rcucg1b7uk t15 = gm_l1;
    gm_b16_8 t16 = gm_l2;
    gm_b16_8 t17 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t14, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t17;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_call_result_vg14o5p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_call_result_vg14o5p F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* ret */
    gm_b16_8 gm_l2; /* call */
    GM_STACK_CHECK(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_never_in5ftma(t4, GM_CONV(gm_csguankko4lmhd, t5));
    if (t6) {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l2;
        gm_tnpifv20irnph t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t8);
        gm_b0_1 t10 = gm_f_linef_qqk2cu4_sso7d0d((void *)NULL, cx, NULL, t7, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t11 = gm_l0;
        gm_t88rcucg1b7uk t12 = gm_l1;
        gm_b16_8 t13 = gm_f_zero_tlk13aa_sso7d0d((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t13;
        goto gm_fret;
    }
    void * t14 = gm_l0;
    gm_t88rcucg1b7uk t15 = gm_l1;
    gm_b16_8 t16 = gm_l2;
    gm_b16_8 t17 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t14, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t17;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_call_site_8n74to1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_call_site_8n74to1 F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 130u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, ((uint8_t *)t4));
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)t5) + 1240) + 1));
            if (!t6) {
                goto gm_lb2;
            }
            gm_tl874t2atnlh3 t7 = gm_l1;
            gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
            uint8_t t9 = (!gm_eqff85ac10o3(((uint8_t *)&t7), ((uint8_t *)&t8)));
            if (!t9) {
                goto gm_lb2;
            }
            void * t10 = gm_l0;
            void * t11 = gm_l0;
            void * t12 = GM_LD(void *, ((uint8_t *)t11));
            gm_tl874t2atnlh3 t13 = gm_l1;
            gm_b16_8 t14 = gm_f_src_loc_lrhtj7i((void *)NULL, cx, NULL, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t15;
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
            gm_b0_1 t16 = gm_f_linef_up3h3jj((void *)NULL, cx, NULL, t10, t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_call_site_8n74to1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_call_site_8n74to1 F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 130u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, ((uint8_t *)t4));
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)t5) + 1240) + 1));
            if (!t6) {
                goto gm_lb2;
            }
            gm_tl874t2atnlh3 t7 = gm_l1;
            gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
            uint8_t t9 = (!gm_eqff85ac10o3(((uint8_t *)&t7), ((uint8_t *)&t8)));
            if (!t9) {
                goto gm_lb2;
            }
            void * t10 = gm_l0;
            void * t11 = gm_l0;
            void * t12 = GM_LD(void *, ((uint8_t *)t11));
            gm_tl874t2atnlh3 t13 = gm_l1;
            gm_b16_8 t14 = gm_f_src_loc_lrhtj7i_sso7d0d((void *)NULL, cx, NULL, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t15;
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
            gm_b0_1 t16 = gm_f_linef_up3h3jj_sso7d0d((void *)NULL, cx, NULL, t10, t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_calls_emit_plain_euobq8f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_calls_emit_plain_euobq8f F;
    void * gm_l0; /* fg */
    gm_th2lqbo77pvsc gm_l1; /* res */
    gm_t88rcucg1b7uk gm_l2; /* ret */
    gm_b16_8 gm_l3; /* plain_call */
    gm_b16_8 gm_l4; /* r */
    GM_STACK_CHECK(&F, 227u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l1))[16] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
            gm_l4 = t5;
            void * t6 = gm_l0;
            void * t7 = GM_LD(void *, ((uint8_t *)t6));
            void * t8 = (void *)(((uint8_t *)t7) + 8);
            gm_t88rcucg1b7uk t9 = gm_l2;
            uint8_t t10 = gm_f_is_unit_17uennd(t8, GM_CONV(gm_csguankko4lmhd, t9));
            uint8_t t11 = (uint8_t)!t10;
            if (t11) {
                void * t12 = gm_l0;
                gm_b16_8 t13 = gm_l4;
                gm_b16_8 t14 = gm_l3;
                gm_t6j6smj7qoctu t15;
                GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t13);
                GM_ST(gm_b16_8, ((uint8_t *)&t15 + 16), t14);
                gm_b0_1 t16 = gm_f_linef_uu8i6ue((void *)NULL, cx, NULL, t12, &t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t17 = gm_l0;
    gm_b16_8 t18 = gm_l3;
    gm_tnpifv20irnph t19;
    GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t18);
    gm_b0_1 t20 = gm_f_linef_qqk2cu4((void *)NULL, cx, NULL, t17, t19);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_calls_emit_plain_euobq8f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_calls_emit_plain_euobq8f F;
    void * gm_l0; /* fg */
    gm_th2lqbo77pvsc gm_l1; /* res */
    gm_t88rcucg1b7uk gm_l2; /* ret */
    gm_b16_8 gm_l3; /* plain_call */
    gm_b16_8 gm_l4; /* r */
    GM_STACK_CHECK(&F, 227u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l1))[16] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
            gm_l4 = t5;
            void * t6 = gm_l0;
            void * t7 = GM_LD(void *, ((uint8_t *)t6));
            void * t8 = (void *)(((uint8_t *)t7) + 8);
            gm_t88rcucg1b7uk t9 = gm_l2;
            uint8_t t10 = gm_f_is_unit_17uennd(t8, GM_CONV(gm_csguankko4lmhd, t9));
            uint8_t t11 = (uint8_t)!t10;
            if (t11) {
                void * t12 = gm_l0;
                gm_b16_8 t13 = gm_l4;
                gm_b16_8 t14 = gm_l3;
                gm_t6j6smj7qoctu t15;
                GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t13);
                GM_ST(gm_b16_8, ((uint8_t *)&t15 + 16), t14);
                gm_b0_1 t16 = gm_f_linef_uu8i6ue_sso7d0d((void *)NULL, cx, NULL, t12, &t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t17 = gm_l0;
    gm_b16_8 t18 = gm_l3;
    gm_tnpifv20irnph t19;
    GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t18);
    gm_b0_1 t20 = gm_f_linef_qqk2cu4_sso7d0d((void *)NULL, cx, NULL, t17, t19);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_calls_native_set_iq1d80t(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_calls_native_set_iq1d80t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_closure_context_a5dg326(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_closure_context_a5dg326 F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* cv */
    gm_t88rcucg1b7uk gm_l2; /* cty */
    gm_b16_8 gm_l4; /* c */
    gm_b16_8 gm_l5; /* ccx */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tiilmfd16v3fc gm_l8; /* eff */
    uint32_t gm_l9; /* id */
    gm_b16_8 gm_l10; /* n */
    GM_STACK_CHECK(&F, 827u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t6j6smj7qoctu gm_l11;
    gm_tlehlk3mrhb8h gm_l12;
    {
        {
            {
                void * t9 = gm_l0;
                void * t10 = GM_LD(void *, ((uint8_t *)t9));
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                gm_t88rcucg1b7uk t12 = gm_l2;
                gm_f_kind_ghvav22((void *)&gm_l12, t11, GM_CONV(gm_csguankko4lmhd, t12));
            }
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)15ULL));
            if (!t14) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l12) + 8), 48);
            }
            void * t15 = gm_l0;
            gm_t88rcucg1b7uk t16 = gm_l2;
            gm_b16_8 t17 = gm_l1;
            gm_b16_8 t18 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t15, t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t18;
            void * t19 = gm_l0;
            uint32_t t20 = gm_f_fresh_5kokjmg(t19);
            gm_t88rcucg1b7uk t21;
            GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t20);
            gm_b16_8 t22 = gm_f_format_qr5c6un((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t22;
            {
                void * t23 = gm_l0;
                gm_b16_8 t24 = gm_l5;
                gm_b16_8 t25 = gm_l4;
                gm_t6j6smj7qoctu t26;
                GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t24);
                GM_ST(gm_b16_8, ((uint8_t *)&t26 + 16), t25);
                gm_b0_1 t27 = gm_f_linef_lot5c36((void *)NULL, cx, NULL, t23, &t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 24));
            gm_l6 = t28;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t29 = gm_l7;
                    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t31 = (t29 < t30);
                    if (!t31) {
                        goto gm_lb3;
                    }
                    {
                        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t34 = gm_l7;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&gm_l8), (((uint8_t *)t32) + (uintptr_t)t34 * 24), 24);
                                }
                                void * t35 = gm_l0;
                                void * t36 = GM_LD(void *, ((uint8_t *)t35));
                                void * t37 = (void *)((uint8_t *)&gm_l8);
                                uint32_t t38 = gm_f_effect_id_5588nqa((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l9 = t38;
                                void * t39 = gm_l0;
                                uint32_t t40 = gm_f_fresh_5kokjmg(t39);
                                gm_t88rcucg1b7uk t41;
                                GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t40);
                                gm_b16_8 t42 = gm_f_format_mgf81l5((void *)NULL, cx, NULL, t41);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l10 = t42;
                                {
                                    void * t43 = gm_l0;
                                    gm_b16_8 t44 = gm_l10;
                                    void * t45 = gm_l0;
                                    gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t45) + 224));
                                    uint32_t t47 = gm_l9;
                                    gm_b16_8 t48 = gm_l10;
                                    gm_b16_8 t49 = gm_l10;
                                    gm_b16_8 t50 = gm_l5;
                                    gm_b16_8 t51 = gm_l5;
                                    gm_b16_8 t52 = gm_l10;
                                    gm_t586m754bse2v t53;
                                    GM_ST(uint32_t, (uint8_t *)&t53 + 36, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t44);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 16), t46);
                                    GM_ST(uint32_t, ((uint8_t *)&t53 + 32), t47);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 40), t48);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 56), t49);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 72), t50);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 88), t51);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 104), t52);
                                    gm_b0_1 t54 = gm_f_linef_ubknr7g((void *)NULL, cx, NULL, t43, &t53);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 179, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t55 = gm_l7;
                    uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t56;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t57 = gm_l4;
                gm_b16_8 t58 = gm_l5;
                gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l11 + 0), t57);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l11 + 16), t59);
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("reached `@unreachable()`", gm_srcmeaag4q4qrjl, 175, 39);
        gm_l11 = GM_ZERO(gm_t6j6smj7qoctu);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l11), 32);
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
inline __attribute__((aligned(4))) void gm_f_closure_context_a5dg326_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_closure_context_a5dg326 F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* cv */
    gm_t88rcucg1b7uk gm_l2; /* cty */
    gm_b16_8 gm_l4; /* c */
    gm_b16_8 gm_l5; /* ccx */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tiilmfd16v3fc gm_l8; /* eff */
    uint32_t gm_l9; /* id */
    gm_b16_8 gm_l10; /* n */
    GM_STACK_CHECK(&F, 827u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t6j6smj7qoctu gm_l11;
    gm_tlehlk3mrhb8h gm_l12;
    {
        {
            {
                void * t9 = gm_l0;
                void * t10 = GM_LD(void *, ((uint8_t *)t9));
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                gm_t88rcucg1b7uk t12 = gm_l2;
                gm_f_kind_ghvav22((void *)&gm_l12, t11, GM_CONV(gm_csguankko4lmhd, t12));
            }
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)15ULL));
            if (!t14) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l12) + 8), 48);
            }
            void * t15 = gm_l0;
            gm_t88rcucg1b7uk t16 = gm_l2;
            gm_b16_8 t17 = gm_l1;
            gm_b16_8 t18 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t15, t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t18;
            void * t19 = gm_l0;
            uint32_t t20 = gm_f_fresh_5kokjmg(t19);
            gm_t88rcucg1b7uk t21;
            GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t20);
            gm_b16_8 t22 = gm_f_format_qr5c6un_sso7d0d((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t22;
            {
                void * t23 = gm_l0;
                gm_b16_8 t24 = gm_l5;
                gm_b16_8 t25 = gm_l4;
                gm_t6j6smj7qoctu t26;
                GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t24);
                GM_ST(gm_b16_8, ((uint8_t *)&t26 + 16), t25);
                gm_b0_1 t27 = gm_f_linef_lot5c36_sso7d0d((void *)NULL, cx, NULL, t23, &t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 24));
            gm_l6 = t28;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t29 = gm_l7;
                    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t31 = (t29 < t30);
                    if (!t31) {
                        goto gm_lb3;
                    }
                    {
                        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t34 = gm_l7;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&gm_l8), (((uint8_t *)t32) + (uintptr_t)t34 * 24), 24);
                                }
                                void * t35 = gm_l0;
                                void * t36 = GM_LD(void *, ((uint8_t *)t35));
                                void * t37 = (void *)((uint8_t *)&gm_l8);
                                uint32_t t38 = gm_f_effect_id_5588nqa_sso7d0d((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l9 = t38;
                                void * t39 = gm_l0;
                                uint32_t t40 = gm_f_fresh_5kokjmg(t39);
                                gm_t88rcucg1b7uk t41;
                                GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t40);
                                gm_b16_8 t42 = gm_f_format_mgf81l5_sso7d0d((void *)NULL, cx, NULL, t41);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l10 = t42;
                                {
                                    void * t43 = gm_l0;
                                    gm_b16_8 t44 = gm_l10;
                                    void * t45 = gm_l0;
                                    gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t45) + 224));
                                    uint32_t t47 = gm_l9;
                                    gm_b16_8 t48 = gm_l10;
                                    gm_b16_8 t49 = gm_l10;
                                    gm_b16_8 t50 = gm_l5;
                                    gm_b16_8 t51 = gm_l5;
                                    gm_b16_8 t52 = gm_l10;
                                    gm_t586m754bse2v t53;
                                    GM_ST(uint32_t, (uint8_t *)&t53 + 36, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t44);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 16), t46);
                                    GM_ST(uint32_t, ((uint8_t *)&t53 + 32), t47);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 40), t48);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 56), t49);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 72), t50);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 88), t51);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t53 + 104), t52);
                                    gm_b0_1 t54 = gm_f_linef_ubknr7g_sso7d0d((void *)NULL, cx, NULL, t43, &t53);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 179, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t55 = gm_l7;
                    uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t56;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t57 = gm_l4;
                gm_b16_8 t58 = gm_l5;
                gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l11 + 0), t57);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l11 + 16), t59);
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("reached `@unreachable()`", gm_srcmeaag4q4qrjl, 175, 39);
        gm_l11 = GM_ZERO(gm_t6j6smj7qoctu);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l11), 32);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_equal_hcuag9d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_equal_hcuag9d F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* a */
    gm_b16_8 gm_l3; /* b */
    gm_t5v8n6qrn4rh4 gm_l4; /* r */
    gm_b16_8 gm_l5; /* f */
    gm_b16_8 gm_l6; /* va */
    gm_b16_8 gm_l7; /* vb */
    GM_STACK_CHECK(&F, 867u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        void * t4 = gm_l0;
        void * t5 = GM_LD(void *, ((uint8_t *)t4));
        void * t6 = (void *)(((uint8_t *)t5) + 8);
        gm_t88rcucg1b7uk t7 = gm_l1;
        gm_f_repr_53quqki((void *)&gm_l4, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t8 = gm_l0;
            void * t9 = GM_LD(void *, ((uint8_t *)t8));
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 1240) + 2));
            if (!t10) {
                goto gm_lb2;
            }
            {
                gm_t5v8n6qrn4rh4 t11 = GM_LD(gm_t5v8n6qrn4rh4, ((uint8_t *)&gm_l4));
                uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
                uint8_t t13 = (uint8_t)((t12 == ((uint8_t)3ULL)));
                if (!t13) {
                    goto gm_lb2;
                }
            }
            {
                gm_b16_8 t14 = gm_l2;
                gm_b16_8 t15 = gm_l3;
                gm_t6j6smj7qoctu t16;
                GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t14);
                GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t15);
                gm_b16_8 t17 = gm_f_format_0kr1son((void *)NULL, cx, NULL, &t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
                F.ret = t18;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_t5v8n6qrn4rh4 t19 = GM_LD(gm_t5v8n6qrn4rh4, ((uint8_t *)&gm_l4));
        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
        uint8_t t21 = (uint8_t)((t20 == ((uint8_t)6ULL)));
        gm_t5v8n6qrn4rh4 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)6ULL));
        if (t21) {
            void * t23 = gm_l0;
            void * t24 = GM_LD(void *, ((uint8_t *)t23));
            void * t25 = (void *)(((uint8_t *)t24) + 2200);
            void * t26 = gm_l0;
            void * t27 = GM_LD(void *, ((uint8_t *)t26));
            void * t28 = (void *)(((uint8_t *)t27) + 8);
            gm_t88rcucg1b7uk t29 = gm_l1;
            gm_b16_8 t30 = gm_f_eq_fn_5udvcnu((void *)NULL, cx, NULL, t25, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t30;
            void * t31 = gm_l0;
            void * t32 = GM_LD(void *, ((uint8_t *)t31));
            uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t32) + 1240) + 2));
            if (t33) {
                void * t34 = gm_l0;
                gm_t88rcucg1b7uk t35 = gm_l1;
                gm_b16_8 t36 = gm_l2;
                gm_b16_8 t37 = gm_f_safe_sview_2almlfl((void *)NULL, cx, NULL, t34, t35, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t37;
            } else {
                void * t38 = gm_l0;
                gm_t88rcucg1b7uk t39 = gm_l1;
                gm_b16_8 t40 = gm_l2;
                gm_b16_8 t41 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t38, t39, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t41;
            }
            void * t42 = gm_l0;
            void * t43 = GM_LD(void *, ((uint8_t *)t42));
            uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t43) + 1240) + 2));
            if (t44) {
                void * t45 = gm_l0;
                gm_t88rcucg1b7uk t46 = gm_l1;
                gm_b16_8 t47 = gm_l3;
                gm_b16_8 t48 = gm_f_safe_sview_2almlfl((void *)NULL, cx, NULL, t45, t46, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t48;
            } else {
                void * t49 = gm_l0;
                gm_t88rcucg1b7uk t50 = gm_l1;
                gm_b16_8 t51 = gm_l3;
                gm_b16_8 t52 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t49, t50, t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t52;
            }
            gm_b16_8 t53 = gm_l5;
            gm_b16_8 t54 = gm_l6;
            gm_b16_8 t55 = gm_l7;
            gm_tfeab279c16rr t56;
            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t53);
            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t54);
            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 32), t55);
            gm_b16_8 t57 = gm_f_format_ht2r43m((void *)NULL, cx, NULL, &t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
            F.ret = t58;
            goto gm_fret;
        }
    }
    {
        gm_b16_8 t59 = gm_l2;
        gm_b16_8 t60 = gm_l3;
        gm_t6j6smj7qoctu t61;
        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t59);
        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 16), t60);
        gm_b16_8 t62 = gm_f_format_6m84e0r((void *)NULL, cx, NULL, &t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
        F.ret = t63;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_equal_hcuag9d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_equal_hcuag9d F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* a */
    gm_b16_8 gm_l3; /* b */
    gm_t5v8n6qrn4rh4 gm_l4; /* r */
    gm_b16_8 gm_l5; /* f */
    gm_b16_8 gm_l6; /* va */
    gm_b16_8 gm_l7; /* vb */
    GM_STACK_CHECK(&F, 867u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        void * t4 = gm_l0;
        void * t5 = GM_LD(void *, ((uint8_t *)t4));
        void * t6 = (void *)(((uint8_t *)t5) + 8);
        gm_t88rcucg1b7uk t7 = gm_l1;
        gm_f_repr_53quqki_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t8 = gm_l0;
            void * t9 = GM_LD(void *, ((uint8_t *)t8));
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 1240) + 2));
            if (!t10) {
                goto gm_lb2;
            }
            {
                gm_t5v8n6qrn4rh4 t11 = GM_LD(gm_t5v8n6qrn4rh4, ((uint8_t *)&gm_l4));
                uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
                uint8_t t13 = (uint8_t)((t12 == ((uint8_t)3ULL)));
                if (!t13) {
                    goto gm_lb2;
                }
            }
            {
                gm_b16_8 t14 = gm_l2;
                gm_b16_8 t15 = gm_l3;
                gm_t6j6smj7qoctu t16;
                GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t14);
                GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t15);
                gm_b16_8 t17 = gm_f_format_0kr1son_sso7d0d((void *)NULL, cx, NULL, &t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
                F.ret = t18;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_t5v8n6qrn4rh4 t19 = GM_LD(gm_t5v8n6qrn4rh4, ((uint8_t *)&gm_l4));
        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
        uint8_t t21 = (uint8_t)((t20 == ((uint8_t)6ULL)));
        gm_t5v8n6qrn4rh4 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)6ULL));
        if (t21) {
            void * t23 = gm_l0;
            void * t24 = GM_LD(void *, ((uint8_t *)t23));
            void * t25 = (void *)(((uint8_t *)t24) + 2200);
            void * t26 = gm_l0;
            void * t27 = GM_LD(void *, ((uint8_t *)t26));
            void * t28 = (void *)(((uint8_t *)t27) + 8);
            gm_t88rcucg1b7uk t29 = gm_l1;
            gm_b16_8 t30 = gm_f_eq_fn_5udvcnu_sso7d0d((void *)NULL, cx, NULL, t25, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t30;
            void * t31 = gm_l0;
            void * t32 = GM_LD(void *, ((uint8_t *)t31));
            uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t32) + 1240) + 2));
            if (t33) {
                void * t34 = gm_l0;
                gm_t88rcucg1b7uk t35 = gm_l1;
                gm_b16_8 t36 = gm_l2;
                gm_b16_8 t37 = gm_f_safe_sview_2almlfl_sso7d0d((void *)NULL, cx, NULL, t34, t35, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t37;
            } else {
                void * t38 = gm_l0;
                gm_t88rcucg1b7uk t39 = gm_l1;
                gm_b16_8 t40 = gm_l2;
                gm_b16_8 t41 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t38, t39, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t41;
            }
            void * t42 = gm_l0;
            void * t43 = GM_LD(void *, ((uint8_t *)t42));
            uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t43) + 1240) + 2));
            if (t44) {
                void * t45 = gm_l0;
                gm_t88rcucg1b7uk t46 = gm_l1;
                gm_b16_8 t47 = gm_l3;
                gm_b16_8 t48 = gm_f_safe_sview_2almlfl_sso7d0d((void *)NULL, cx, NULL, t45, t46, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t48;
            } else {
                void * t49 = gm_l0;
                gm_t88rcucg1b7uk t50 = gm_l1;
                gm_b16_8 t51 = gm_l3;
                gm_b16_8 t52 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t49, t50, t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t52;
            }
            gm_b16_8 t53 = gm_l5;
            gm_b16_8 t54 = gm_l6;
            gm_b16_8 t55 = gm_l7;
            gm_tfeab279c16rr t56;
            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t53);
            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t54);
            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 32), t55);
            gm_b16_8 t57 = gm_f_format_ht2r43m_sso7d0d((void *)NULL, cx, NULL, &t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
            F.ret = t58;
            goto gm_fret;
        }
    }
    {
        gm_b16_8 t59 = gm_l2;
        gm_b16_8 t60 = gm_l3;
        gm_t6j6smj7qoctu t61;
        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t59);
        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 16), t60);
        gm_b16_8 t62 = gm_f_format_6m84e0r_sso7d0d((void *)NULL, cx, NULL, &t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
        F.ret = t63;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_fn_format_stub_53r45gt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fn_format_stub_53r45gt F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* sink */
    gm_b16_8 gm_l2; /* key */
    gm_b16_8 gm_l3; /* f */
    gm_b16_8 gm_l4; /* f */
    gm_b16_8 gm_l5; /* head */
    gm_b16_8 gm_l6; /* head */
    GM_STACK_CHECK(&F, 810u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l7;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sk8csn7us23m3));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_l2 = t4;
    {
        {
            void * t5 = gm_l0;
            void * t6 = GM_LD(void *, ((uint8_t *)t5));
            void * t7 = (void *)(((uint8_t *)t6) + 1328);
            gm_b16_8 t8 = gm_l2;
            gm_f_get_e3joqcc((void *)&gm_l7, t7, t8);
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
            gm_l3 = t10;
            gm_b16_8 t11 = gm_l3;
            F.ret = t11;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    void * t14 = (void *)(((uint8_t *)t13) + 1392);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sl8of2tnl835f));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(5));
    gm_b16_8 t16 = gm_l2;
    gm_b16_8 t17 = gm_f_keyed_h72lrop((void *)NULL, cx, NULL, t14, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t17;
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    void * t20 = (void *)(((uint8_t *)t19) + 1328);
    gm_b16_8 t21 = gm_l2;
    gm_b16_8 t22 = gm_l4;
    gm_b0_1 t23 = gm_f_put_7shfu9u((void *)NULL, cx, NULL, t20, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t25) + 1240) + 2));
    if (t26) {
        gm_b16_8 t27 = gm_l4;
        gm_tnpifv20irnph t28;
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t27);
        gm_b16_8 t29 = gm_f_format_nv0oocf((void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t29;
        void * t30 = gm_l0;
        void * t31 = GM_LD(void *, ((uint8_t *)t30));
        void * t32 = (void *)(((uint8_t *)t31) + 2200);
        gm_b16_8 t33 = gm_l5;
        gm_tnpifv20irnph t34;
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t33);
        gm_b0_1 t35 = gm_f_write_vp4v8ut((void *)NULL, cx, NULL, t32, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t36 = gm_l0;
        void * t37 = GM_LD(void *, ((uint8_t *)t36));
        void * t38 = (void *)((((uint8_t *)t37) + 2200) + 40);
        gm_b16_8 t39 = gm_l5;
        gm_b16_8 t40 = gm_l1;
        gm_t6j6smj7qoctu t41;
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t39);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 16), t40);
        gm_b0_1 t42 = gm_f_write_7dc0n3a((void *)NULL, cx, NULL, t38, &t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t43 = gm_l4;
        F.ret = t43;
        goto gm_fret;
    }
    gm_b16_8 t44 = gm_l4;
    gm_tnpifv20irnph t45;
    GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t44);
    gm_b16_8 t46 = gm_f_format_n1vqu08((void *)NULL, cx, NULL, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t46;
    void * t47 = gm_l0;
    void * t48 = GM_LD(void *, ((uint8_t *)t47));
    void * t49 = (void *)(((uint8_t *)t48) + 2200);
    gm_b16_8 t50 = gm_l6;
    gm_tnpifv20irnph t51;
    GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t50);
    gm_b0_1 t52 = gm_f_write_vp4v8ut((void *)NULL, cx, NULL, t49, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t53 = gm_l0;
    void * t54 = GM_LD(void *, ((uint8_t *)t53));
    void * t55 = (void *)((((uint8_t *)t54) + 2200) + 40);
    gm_b16_8 t56 = gm_l6;
    gm_b16_8 t57 = gm_l1;
    gm_t6j6smj7qoctu t58;
    GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t56);
    GM_ST(gm_b16_8, ((uint8_t *)&t58 + 16), t57);
    gm_b0_1 t59 = gm_f_write_6o17mnv((void *)NULL, cx, NULL, t55, &t58);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t60 = gm_l4;
    F.ret = t60;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_fn_format_stub_53r45gt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fn_format_stub_53r45gt F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* sink */
    gm_b16_8 gm_l2; /* key */
    gm_b16_8 gm_l3; /* f */
    gm_b16_8 gm_l4; /* f */
    gm_b16_8 gm_l5; /* head */
    gm_b16_8 gm_l6; /* head */
    GM_STACK_CHECK(&F, 810u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l7;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sk8csn7us23m3));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_l2 = t4;
    {
        {
            void * t5 = gm_l0;
            void * t6 = GM_LD(void *, ((uint8_t *)t5));
            void * t7 = (void *)(((uint8_t *)t6) + 1328);
            gm_b16_8 t8 = gm_l2;
            gm_f_get_e3joqcc((void *)&gm_l7, t7, t8);
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
            gm_l3 = t10;
            gm_b16_8 t11 = gm_l3;
            F.ret = t11;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    void * t14 = (void *)(((uint8_t *)t13) + 1392);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sl8of2tnl835f));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(5));
    gm_b16_8 t16 = gm_l2;
    gm_b16_8 t17 = gm_f_keyed_h72lrop_sso7d0d((void *)NULL, cx, NULL, t14, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t17;
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    void * t20 = (void *)(((uint8_t *)t19) + 1328);
    gm_b16_8 t21 = gm_l2;
    gm_b16_8 t22 = gm_l4;
    gm_b0_1 t23 = gm_f_put_7shfu9u_sso7d0d((void *)NULL, cx, NULL, t20, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t25) + 1240) + 2));
    if (t26) {
        gm_b16_8 t27 = gm_l4;
        gm_tnpifv20irnph t28;
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t27);
        gm_b16_8 t29 = gm_f_format_nv0oocf_sso7d0d((void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t29;
        void * t30 = gm_l0;
        void * t31 = GM_LD(void *, ((uint8_t *)t30));
        void * t32 = (void *)(((uint8_t *)t31) + 2200);
        gm_b16_8 t33 = gm_l5;
        gm_tnpifv20irnph t34;
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t33);
        gm_b0_1 t35 = gm_f_write_vp4v8ut_sso7d0d((void *)NULL, cx, NULL, t32, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t36 = gm_l0;
        void * t37 = GM_LD(void *, ((uint8_t *)t36));
        void * t38 = (void *)((((uint8_t *)t37) + 2200) + 40);
        gm_b16_8 t39 = gm_l5;
        gm_b16_8 t40 = gm_l1;
        gm_t6j6smj7qoctu t41;
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t39);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 16), t40);
        gm_b0_1 t42 = gm_f_write_7dc0n3a_sso7d0d((void *)NULL, cx, NULL, t38, &t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t43 = gm_l4;
        F.ret = t43;
        goto gm_fret;
    }
    gm_b16_8 t44 = gm_l4;
    gm_tnpifv20irnph t45;
    GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t44);
    gm_b16_8 t46 = gm_f_format_n1vqu08_sso7d0d((void *)NULL, cx, NULL, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t46;
    void * t47 = gm_l0;
    void * t48 = GM_LD(void *, ((uint8_t *)t47));
    void * t49 = (void *)(((uint8_t *)t48) + 2200);
    gm_b16_8 t50 = gm_l6;
    gm_tnpifv20irnph t51;
    GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t50);
    gm_b0_1 t52 = gm_f_write_vp4v8ut_sso7d0d((void *)NULL, cx, NULL, t49, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t53 = gm_l0;
    void * t54 = GM_LD(void *, ((uint8_t *)t53));
    void * t55 = (void *)((((uint8_t *)t54) + 2200) + 40);
    gm_b16_8 t56 = gm_l6;
    gm_b16_8 t57 = gm_l1;
    gm_t6j6smj7qoctu t58;
    GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t56);
    GM_ST(gm_b16_8, ((uint8_t *)&t58 + 16), t57);
    gm_b0_1 t59 = gm_f_write_6o17mnv_sso7d0d((void *)NULL, cx, NULL, t55, &t58);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t60 = gm_l4;
    F.ret = t60;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_fn_ptr_type_f9efs3c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_fn_ptr_type_f9efs3c F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* ret */
    gm_b16_8 gm_l2; /* params */
    gm_b16_8 gm_l3; /* r */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t88rcucg1b7uk gm_l8; /* p */
    GM_STACK_CHECK(&F, 682u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(0));
    gm_l3 = t7;
    {
        gm_trqfvmjtt4sij t8;
        gm_f_list_epvducg((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t8;
    }
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_t88rcucg1b7uk t12 = gm_l1;
    uint8_t t13 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t13) {
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sts5j6f5pkov0));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(4));
        gm_l3 = t14;
        void * t15 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_s44ek1gecbajs));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(6));
        gm_b0_1 t17 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t18 = gm_l0;
        void * t19 = GM_LD(void *, ((uint8_t *)t18));
        void * t20 = (void *)(((uint8_t *)t19) + 8);
        gm_t88rcucg1b7uk t21 = gm_l1;
        gm_b16_8 t22 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t22;
    }
    {
        void * t23 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_s44ek1gecbajs));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(6));
        gm_b16_8 t25;
        GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sono5n5lrjd7h));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(9));
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sono5n5lrjd7h));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(9));
        gm_t9bmh80edou9c t27;
        GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t24);
        GM_ST(gm_b16_8, ((uint8_t *)&t27 + 16), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t27 + 32), t26);
        F.l5 = t27;
        void * t28 = (void *)((uint8_t *)&F.l5);
        uint64_t t29 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t28 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
        gm_b0_1 t31 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t23, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t32 = gm_l2;
    gm_l6 = t32;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t33 = gm_l7;
            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t35 = (t33 < t34);
            if (!t35) {
                goto gm_lb1;
            }
            {
                void * t36 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t38 = gm_l7;
                {
                    {
                        gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t36) + (uintptr_t)t38 * 4));
                        gm_l8 = t39;
                        void * t40 = (void *)((uint8_t *)&F.l4);
                        void * t41 = gm_l0;
                        void * t42 = GM_LD(void *, ((uint8_t *)t41));
                        void * t43 = (void *)(((uint8_t *)t42) + 8);
                        gm_t88rcucg1b7uk t44 = gm_l8;
                        gm_b16_8 t45 = gm_f_param_cty_e8tvhrm((void *)NULL, cx, NULL, t43, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t46 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t40, t45);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 25, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l7;
            uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t48;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t49 = gm_l3;
        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
        gm_b16_8 t52;
        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_sg5gdnrith2i6));
        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(2));
        gm_b16_8 t53 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t51, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t54;
        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t49);
        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t53);
        gm_b16_8 t55 = gm_f_format_p19pl6n((void *)NULL, cx, NULL, &t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
        F.ret = t56;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_fn_ptr_type_f9efs3c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_fn_ptr_type_f9efs3c F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* ret */
    gm_b16_8 gm_l2; /* params */
    gm_b16_8 gm_l3; /* r */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t88rcucg1b7uk gm_l8; /* p */
    GM_STACK_CHECK(&F, 682u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(0));
    gm_l3 = t7;
    {
        gm_trqfvmjtt4sij t8;
        gm_f_list_epvducg_sso7d0d((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t8;
    }
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_t88rcucg1b7uk t12 = gm_l1;
    uint8_t t13 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t13) {
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sts5j6f5pkov0));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(4));
        gm_l3 = t14;
        void * t15 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_s44ek1gecbajs));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(6));
        gm_b0_1 t17 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t18 = gm_l0;
        void * t19 = GM_LD(void *, ((uint8_t *)t18));
        void * t20 = (void *)(((uint8_t *)t19) + 8);
        gm_t88rcucg1b7uk t21 = gm_l1;
        gm_b16_8 t22 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t22;
    }
    {
        void * t23 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_s44ek1gecbajs));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(6));
        gm_b16_8 t25;
        GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sono5n5lrjd7h));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(9));
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sono5n5lrjd7h));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(9));
        gm_t9bmh80edou9c t27;
        GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t24);
        GM_ST(gm_b16_8, ((uint8_t *)&t27 + 16), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t27 + 32), t26);
        F.l5 = t27;
        void * t28 = (void *)((uint8_t *)&F.l5);
        uint64_t t29 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t28 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
        gm_b0_1 t31 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t23, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t32 = gm_l2;
    gm_l6 = t32;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t33 = gm_l7;
            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t35 = (t33 < t34);
            if (!t35) {
                goto gm_lb1;
            }
            {
                void * t36 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t38 = gm_l7;
                {
                    {
                        gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t36) + (uintptr_t)t38 * 4));
                        gm_l8 = t39;
                        void * t40 = (void *)((uint8_t *)&F.l4);
                        void * t41 = gm_l0;
                        void * t42 = GM_LD(void *, ((uint8_t *)t41));
                        void * t43 = (void *)(((uint8_t *)t42) + 8);
                        gm_t88rcucg1b7uk t44 = gm_l8;
                        gm_b16_8 t45 = gm_f_param_cty_e8tvhrm_sso7d0d((void *)NULL, cx, NULL, t43, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t46 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t40, t45);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 25, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l7;
            uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t48;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t49 = gm_l3;
        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
        gm_b16_8 t52;
        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_sg5gdnrith2i6));
        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(2));
        gm_b16_8 t53 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t51, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t54;
        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t49);
        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t53);
        gm_b16_8 t55 = gm_f_format_p19pl6n_sso7d0d((void *)NULL, cx, NULL, &t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
        F.ret = t56;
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
inline __attribute__((aligned(4))) uint8_t gm_f_fn_ptr_type_plain_bi8eu4l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_fn_ptr_type_plain_bi8eu4l F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l3; /* inner */
    GM_STACK_CHECK(&F, 142u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_f_kind_ghvav22((void *)&gm_l5, t7, GM_CONV(gm_csguankko4lmhd, t8));
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)16ULL));
            if (!t10) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l5) + 8), 48);
            void * t11 = gm_l0;
            void * t12 = GM_LD(void *, ((uint8_t *)t11));
            void * t13 = (void *)(((uint8_t *)&F.l2) + 24);
            uint8_t t14 = gm_f_within_sys_rr62ope(t12, t13);
            gm_l4 = t14;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)13ULL));
            if (!t16) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
            gm_l3 = t17;
            void * t18 = gm_l0;
            gm_t88rcucg1b7uk t19 = gm_l3;
            uint8_t t20 = gm_f_fn_ptr_type_plain_bi8eu4l((void *)NULL, cx, NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t20;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 202, 68);
    }
gm_lb1:;
    uint8_t t21 = gm_l4;
    F.ret = t21;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_ptr_type_plain_bi8eu4l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_fn_ptr_type_plain_bi8eu4l F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l3; /* inner */
    GM_STACK_CHECK(&F, 142u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_f_kind_ghvav22((void *)&gm_l5, t7, GM_CONV(gm_csguankko4lmhd, t8));
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)16ULL));
            if (!t10) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l5) + 8), 48);
            void * t11 = gm_l0;
            void * t12 = GM_LD(void *, ((uint8_t *)t11));
            void * t13 = (void *)(((uint8_t *)&F.l2) + 24);
            uint8_t t14 = gm_f_within_sys_rr62ope(t12, t13);
            gm_l4 = t14;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)13ULL));
            if (!t16) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
            gm_l3 = t17;
            void * t18 = gm_l0;
            gm_t88rcucg1b7uk t19 = gm_l3;
            uint8_t t20 = gm_f_fn_ptr_type_plain_bi8eu4l_sso7d0d((void *)NULL, cx, NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t20;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 202, 68);
    }
gm_lb1:;
    uint8_t t21 = gm_l4;
    F.ret = t21;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_sink_stub_5ipff9h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_fn_sink_stub_5ipff9h F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* str_ty */
    gm_b16_8 gm_l2; /* key */
    gm_b16_8 gm_l3; /* f */
    gm_b16_8 gm_l4; /* f */
    gm_t88rcucg1b7uk gm_l5; /* unit_ty */
    gm_tnqk2qt7j42o9 gm_l6; /* tys */
    gm_b16_8 gm_l7; /* pt */
    uint64_t gm_l8; /* w */
    gm_b16_8 gm_l9; /* head */
    uint64_t gm_l10; /* plain_sig */
    uint64_t gm_l11; /* hidden_sig */
    gm_b16_8 gm_l12; /* plain */
    gm_b16_8 gm_l13; /* hidden */
    gm_b16_8 gm_l14; /* head */
    gm_b16_8 gm_l15; /* plain */
    gm_b16_8 gm_l16; /* hidden */
    GM_STACK_CHECK(&F, 1818u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l17;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0aqhubr4upni));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(6));
    gm_l2 = t4;
    {
        {
            void * t5 = gm_l0;
            void * t6 = GM_LD(void *, ((uint8_t *)t5));
            void * t7 = (void *)(((uint8_t *)t6) + 1328);
            gm_b16_8 t8 = gm_l2;
            gm_f_get_e3joqcc((void *)&gm_l17, t7, t8);
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
            gm_l3 = t10;
            gm_b16_8 t11 = gm_l3;
            F.ret = t11;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    void * t14 = (void *)(((uint8_t *)t13) + 1392);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sl8of2tnl835f));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(5));
    gm_b16_8 t16 = gm_l2;
    gm_b16_8 t17 = gm_f_keyed_h72lrop((void *)NULL, cx, NULL, t14, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t17;
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    void * t20 = (void *)(((uint8_t *)t19) + 1328);
    gm_b16_8 t21 = gm_l2;
    gm_b16_8 t22 = gm_l4;
    gm_b0_1 t23 = gm_f_put_7shfu9u((void *)NULL, cx, NULL, t20, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    void * t26 = (void *)(((uint8_t *)t25) + 8);
    gm_t88rcucg1b7uk t27 = gm_f_unit_ty_vgceilu((void *)NULL, cx, NULL, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t27;
    gm_t88rcucg1b7uk t28 = gm_l1;
    gm_tnqk2qt7j42o9 t29;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t29 + 0), t28);
    gm_l6 = t29;
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, ((uint8_t *)t30));
    void * t32 = (void *)(((uint8_t *)t31) + 8);
    gm_t88rcucg1b7uk t33 = gm_l1;
    gm_b16_8 t34 = gm_f_param_cty_e8tvhrm((void *)NULL, cx, NULL, t32, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t34;
    void * t35 = gm_l0;
    void * t36 = GM_LD(void *, ((uint8_t *)t35));
    uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t36) + 1240) + 2));
    if (t37) {
        void * t38 = gm_l0;
        void * t39 = GM_LD(void *, ((uint8_t *)t38));
        void * t40 = (void *)(((uint8_t *)t39) + 8);
        gm_t88rcucg1b7uk t41 = gm_l1;
        uint64_t t42 = gm_f_safe_sb_words_m802ahi((void *)NULL, cx, NULL, t40, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t42;
        gm_b16_8 t43 = gm_l4;
        gm_tnpifv20irnph t44;
        GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t43);
        gm_b16_8 t45 = gm_f_format_s34tb5s((void *)NULL, cx, NULL, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t45;
        void * t46 = gm_l0;
        void * t47 = GM_LD(void *, ((uint8_t *)t46));
        void * t48 = (void *)(((uint8_t *)t47) + 2200);
        gm_b16_8 t49 = gm_l9;
        gm_tnpifv20irnph t50;
        GM_ST(gm_b16_8, ((uint8_t *)&t50 + 0), t49);
        gm_b0_1 t51 = gm_f_write_vp4v8ut((void *)NULL, cx, NULL, t48, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t52 = gm_l0;
        void * t53 = GM_LD(void *, ((uint8_t *)t52));
        void * t54 = (void *)(((uint8_t *)t53) + 8);
        void * t55 = (void *)((uint8_t *)&gm_l6);
        uint64_t t56 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t57;
        GM_ST(void *, (uint8_t *)&t57, (void *)(((uint8_t *)t55 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(t56));
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
        gm_t88rcucg1b7uk t59 = gm_l5;
        uint64_t t60 = gm_f_safe_fn_sig_jtqqroo((void *)NULL, cx, NULL, t54, t58, t59, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t60;
        void * t61 = gm_l0;
        void * t62 = GM_LD(void *, ((uint8_t *)t61));
        void * t63 = (void *)(((uint8_t *)t62) + 8);
        void * t64 = (void *)((uint8_t *)&gm_l6);
        uint64_t t65 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t66;
        GM_ST(void *, (uint8_t *)&t66, (void *)(((uint8_t *)t64 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(t65));
        gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
        gm_t88rcucg1b7uk t68 = gm_l5;
        uint64_t t69 = gm_f_safe_fn_sig_jtqqroo((void *)NULL, cx, NULL, t63, t67, t68, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t69;
        {
            gm_b16_8 t70 = gm_l7;
            uint64_t t71 = gm_l10;
            gm_t3877pk7lv748 t72;
            GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t70);
            GM_ST(uint64_t, ((uint8_t *)&t72 + 16), t71);
            gm_b16_8 t73 = gm_f_format_vint18q((void *)NULL, cx, NULL, &t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t73;
        }
        {
            void * t74 = gm_l0;
            gm_t88rcucg1b7uk t75 = gm_l5;
            void * t76 = (void *)((uint8_t *)&gm_l6);
            uint64_t t77 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t78;
            GM_ST(void *, (uint8_t *)&t78, (void *)(((uint8_t *)t76 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(t77));
            gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
            gm_b16_8 t80 = gm_f_fn_ptr_type_f9efs3c((void *)NULL, cx, NULL, t74, t75, t79);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t81 = gm_l11;
            gm_t3877pk7lv748 t82;
            GM_ST(gm_b16_8, ((uint8_t *)&t82 + 0), t80);
            GM_ST(uint64_t, ((uint8_t *)&t82 + 16), t81);
            gm_b16_8 t83 = gm_f_format_nn9ka8h((void *)NULL, cx, NULL, &t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t83;
        }
        {
            void * t84 = gm_l0;
            void * t85 = GM_LD(void *, ((uint8_t *)t84));
            void * t86 = (void *)((((uint8_t *)t85) + 2200) + 40);
            gm_b16_8 t87 = gm_l9;
            gm_b16_8 t88 = gm_l7;
            uint64_t t89 = gm_l8;
            void * t90 = gm_l0;
            uint64_t t91 = gm_f_ptr_bytes_eocneng(t90);
            gm_b16_8 t92 = gm_l12;
            gm_b16_8 t93 = gm_l13;
            gm_t4h7ujcq6ba5p t94;
            GM_ST(gm_b16_8, ((uint8_t *)&t94 + 0), t87);
            GM_ST(gm_b16_8, ((uint8_t *)&t94 + 16), t88);
            GM_ST(uint64_t, ((uint8_t *)&t94 + 32), t89);
            GM_ST(uint64_t, ((uint8_t *)&t94 + 40), t91);
            GM_ST(gm_b16_8, ((uint8_t *)&t94 + 48), t92);
            GM_ST(gm_b16_8, ((uint8_t *)&t94 + 64), t93);
            gm_b0_1 t95 = gm_f_write_6gil7oe((void *)NULL, cx, NULL, t86, &t94);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_b16_8 t96 = gm_l4;
        F.ret = t96;
        goto gm_fret;
    }
    gm_b16_8 t97 = gm_l4;
    gm_tnpifv20irnph t98;
    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t97);
    gm_b16_8 t99 = gm_f_format_01h4tbj((void *)NULL, cx, NULL, t98);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t99;
    void * t100 = gm_l0;
    void * t101 = GM_LD(void *, ((uint8_t *)t100));
    void * t102 = (void *)(((uint8_t *)t101) + 2200);
    gm_b16_8 t103 = gm_l14;
    gm_tnpifv20irnph t104;
    GM_ST(gm_b16_8, ((uint8_t *)&t104 + 0), t103);
    gm_b0_1 t105 = gm_f_write_vp4v8ut((void *)NULL, cx, NULL, t102, t104);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t106 = gm_l0;
        void * t107 = GM_LD(void *, ((uint8_t *)t106));
        void * t108 = (void *)(((uint8_t *)t107) + 8);
        gm_t88rcucg1b7uk t109 = gm_l1;
        gm_b16_8 t110 = gm_f_plain_cty_q9lhlci((void *)NULL, cx, NULL, t108, t109);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t111 = gm_l0;
        gm_t88rcucg1b7uk t112 = gm_l1;
        gm_b16_8 t113;
        GM_ST(void *, (uint8_t *)&t113, (void *)(gm_so78814tnt5g5));
        GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(1));
        gm_b16_8 t114 = gm_f_plain_value_e380k1u((void *)NULL, cx, NULL, t111, t112, t113);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t115;
        GM_ST(gm_b16_8, ((uint8_t *)&t115 + 0), t110);
        GM_ST(gm_b16_8, ((uint8_t *)&t115 + 16), t114);
        gm_b16_8 t116 = gm_f_format_drnt54k((void *)NULL, cx, NULL, &t115);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t116;
    }
    void * t117 = gm_l0;
    gm_t88rcucg1b7uk t118 = gm_l5;
    void * t119 = (void *)((uint8_t *)&gm_l6);
    uint64_t t120 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t121;
    GM_ST(void *, (uint8_t *)&t121, (void *)(((uint8_t *)t119 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(t120));
    gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&t121));
    gm_b16_8 t123 = gm_f_fn_ptr_type_f9efs3c((void *)NULL, cx, NULL, t117, t118, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t124;
    GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t123);
    gm_b16_8 t125 = gm_f_format_5p0qm94((void *)NULL, cx, NULL, t124);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t125;
    {
        void * t126 = gm_l0;
        void * t127 = GM_LD(void *, ((uint8_t *)t126));
        void * t128 = (void *)((((uint8_t *)t127) + 2200) + 40);
        gm_b16_8 t129 = gm_l14;
        gm_b16_8 t130 = gm_l7;
        void * t131 = gm_l0;
        uint64_t t132 = gm_f_ptr_bytes_eocneng(t131);
        gm_b16_8 t133 = gm_l15;
        gm_b16_8 t134 = gm_l16;
        gm_ti71ll5knnvij t135;
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 0), t129);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 16), t130);
        GM_ST(uint64_t, ((uint8_t *)&t135 + 32), t132);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 40), t133);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 56), t134);
        gm_b0_1 t136 = gm_f_write_502hm86((void *)NULL, cx, NULL, t128, &t135);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t137 = gm_l4;
    F.ret = t137;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_sink_stub_5ipff9h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_fn_sink_stub_5ipff9h F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* str_ty */
    gm_b16_8 gm_l2; /* key */
    gm_b16_8 gm_l3; /* f */
    gm_b16_8 gm_l4; /* f */
    gm_t88rcucg1b7uk gm_l5; /* unit_ty */
    gm_tnqk2qt7j42o9 gm_l6; /* tys */
    gm_b16_8 gm_l7; /* pt */
    uint64_t gm_l8; /* w */
    gm_b16_8 gm_l9; /* head */
    uint64_t gm_l10; /* plain_sig */
    uint64_t gm_l11; /* hidden_sig */
    gm_b16_8 gm_l12; /* plain */
    gm_b16_8 gm_l13; /* hidden */
    gm_b16_8 gm_l14; /* head */
    gm_b16_8 gm_l15; /* plain */
    gm_b16_8 gm_l16; /* hidden */
    GM_STACK_CHECK(&F, 1818u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l17;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0aqhubr4upni));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(6));
    gm_l2 = t4;
    {
        {
            void * t5 = gm_l0;
            void * t6 = GM_LD(void *, ((uint8_t *)t5));
            void * t7 = (void *)(((uint8_t *)t6) + 1328);
            gm_b16_8 t8 = gm_l2;
            gm_f_get_e3joqcc((void *)&gm_l17, t7, t8);
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
            gm_l3 = t10;
            gm_b16_8 t11 = gm_l3;
            F.ret = t11;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    void * t14 = (void *)(((uint8_t *)t13) + 1392);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sl8of2tnl835f));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(5));
    gm_b16_8 t16 = gm_l2;
    gm_b16_8 t17 = gm_f_keyed_h72lrop_sso7d0d((void *)NULL, cx, NULL, t14, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t17;
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    void * t20 = (void *)(((uint8_t *)t19) + 1328);
    gm_b16_8 t21 = gm_l2;
    gm_b16_8 t22 = gm_l4;
    gm_b0_1 t23 = gm_f_put_7shfu9u_sso7d0d((void *)NULL, cx, NULL, t20, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    void * t26 = (void *)(((uint8_t *)t25) + 8);
    gm_t88rcucg1b7uk t27 = gm_f_unit_ty_vgceilu_sso7d0d((void *)NULL, cx, NULL, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t27;
    gm_t88rcucg1b7uk t28 = gm_l1;
    gm_tnqk2qt7j42o9 t29;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t29 + 0), t28);
    gm_l6 = t29;
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, ((uint8_t *)t30));
    void * t32 = (void *)(((uint8_t *)t31) + 8);
    gm_t88rcucg1b7uk t33 = gm_l1;
    gm_b16_8 t34 = gm_f_param_cty_e8tvhrm_sso7d0d((void *)NULL, cx, NULL, t32, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t34;
    void * t35 = gm_l0;
    void * t36 = GM_LD(void *, ((uint8_t *)t35));
    uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t36) + 1240) + 2));
    if (t37) {
        void * t38 = gm_l0;
        void * t39 = GM_LD(void *, ((uint8_t *)t38));
        void * t40 = (void *)(((uint8_t *)t39) + 8);
        gm_t88rcucg1b7uk t41 = gm_l1;
        uint64_t t42 = gm_f_safe_sb_words_m802ahi_sso7d0d((void *)NULL, cx, NULL, t40, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t42;
        gm_b16_8 t43 = gm_l4;
        gm_tnpifv20irnph t44;
        GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t43);
        gm_b16_8 t45 = gm_f_format_s34tb5s_sso7d0d((void *)NULL, cx, NULL, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t45;
        void * t46 = gm_l0;
        void * t47 = GM_LD(void *, ((uint8_t *)t46));
        void * t48 = (void *)(((uint8_t *)t47) + 2200);
        gm_b16_8 t49 = gm_l9;
        gm_tnpifv20irnph t50;
        GM_ST(gm_b16_8, ((uint8_t *)&t50 + 0), t49);
        gm_b0_1 t51 = gm_f_write_vp4v8ut_sso7d0d((void *)NULL, cx, NULL, t48, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t52 = gm_l0;
        void * t53 = GM_LD(void *, ((uint8_t *)t52));
        void * t54 = (void *)(((uint8_t *)t53) + 8);
        void * t55 = (void *)((uint8_t *)&gm_l6);
        uint64_t t56 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t57;
        GM_ST(void *, (uint8_t *)&t57, (void *)(((uint8_t *)t55 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(t56));
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
        gm_t88rcucg1b7uk t59 = gm_l5;
        uint64_t t60 = gm_f_safe_fn_sig_jtqqroo_sso7d0d((void *)NULL, cx, NULL, t54, t58, t59, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t60;
        void * t61 = gm_l0;
        void * t62 = GM_LD(void *, ((uint8_t *)t61));
        void * t63 = (void *)(((uint8_t *)t62) + 8);
        void * t64 = (void *)((uint8_t *)&gm_l6);
        uint64_t t65 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t66;
        GM_ST(void *, (uint8_t *)&t66, (void *)(((uint8_t *)t64 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(t65));
        gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
        gm_t88rcucg1b7uk t68 = gm_l5;
        uint64_t t69 = gm_f_safe_fn_sig_jtqqroo_sso7d0d((void *)NULL, cx, NULL, t63, t67, t68, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t69;
        {
            gm_b16_8 t70 = gm_l7;
            uint64_t t71 = gm_l10;
            gm_t3877pk7lv748 t72;
            GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t70);
            GM_ST(uint64_t, ((uint8_t *)&t72 + 16), t71);
            gm_b16_8 t73 = gm_f_format_vint18q_sso7d0d((void *)NULL, cx, NULL, &t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t73;
        }
        {
            void * t74 = gm_l0;
            gm_t88rcucg1b7uk t75 = gm_l5;
            void * t76 = (void *)((uint8_t *)&gm_l6);
            uint64_t t77 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t78;
            GM_ST(void *, (uint8_t *)&t78, (void *)(((uint8_t *)t76 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(t77));
            gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
            gm_b16_8 t80 = gm_f_fn_ptr_type_f9efs3c_sso7d0d((void *)NULL, cx, NULL, t74, t75, t79);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t81 = gm_l11;
            gm_t3877pk7lv748 t82;
            GM_ST(gm_b16_8, ((uint8_t *)&t82 + 0), t80);
            GM_ST(uint64_t, ((uint8_t *)&t82 + 16), t81);
            gm_b16_8 t83 = gm_f_format_nn9ka8h_sso7d0d((void *)NULL, cx, NULL, &t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t83;
        }
        {
            void * t84 = gm_l0;
            void * t85 = GM_LD(void *, ((uint8_t *)t84));
            void * t86 = (void *)((((uint8_t *)t85) + 2200) + 40);
            gm_b16_8 t87 = gm_l9;
            gm_b16_8 t88 = gm_l7;
            uint64_t t89 = gm_l8;
            void * t90 = gm_l0;
            uint64_t t91 = gm_f_ptr_bytes_eocneng(t90);
            gm_b16_8 t92 = gm_l12;
            gm_b16_8 t93 = gm_l13;
            gm_t4h7ujcq6ba5p t94;
            GM_ST(gm_b16_8, ((uint8_t *)&t94 + 0), t87);
            GM_ST(gm_b16_8, ((uint8_t *)&t94 + 16), t88);
            GM_ST(uint64_t, ((uint8_t *)&t94 + 32), t89);
            GM_ST(uint64_t, ((uint8_t *)&t94 + 40), t91);
            GM_ST(gm_b16_8, ((uint8_t *)&t94 + 48), t92);
            GM_ST(gm_b16_8, ((uint8_t *)&t94 + 64), t93);
            gm_b0_1 t95 = gm_f_write_6gil7oe_sso7d0d((void *)NULL, cx, NULL, t86, &t94);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_b16_8 t96 = gm_l4;
        F.ret = t96;
        goto gm_fret;
    }
    gm_b16_8 t97 = gm_l4;
    gm_tnpifv20irnph t98;
    GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t97);
    gm_b16_8 t99 = gm_f_format_01h4tbj_sso7d0d((void *)NULL, cx, NULL, t98);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t99;
    void * t100 = gm_l0;
    void * t101 = GM_LD(void *, ((uint8_t *)t100));
    void * t102 = (void *)(((uint8_t *)t101) + 2200);
    gm_b16_8 t103 = gm_l14;
    gm_tnpifv20irnph t104;
    GM_ST(gm_b16_8, ((uint8_t *)&t104 + 0), t103);
    gm_b0_1 t105 = gm_f_write_vp4v8ut_sso7d0d((void *)NULL, cx, NULL, t102, t104);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t106 = gm_l0;
        void * t107 = GM_LD(void *, ((uint8_t *)t106));
        void * t108 = (void *)(((uint8_t *)t107) + 8);
        gm_t88rcucg1b7uk t109 = gm_l1;
        gm_b16_8 t110 = gm_f_plain_cty_q9lhlci_sso7d0d((void *)NULL, cx, NULL, t108, t109);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t111 = gm_l0;
        gm_t88rcucg1b7uk t112 = gm_l1;
        gm_b16_8 t113;
        GM_ST(void *, (uint8_t *)&t113, (void *)(gm_so78814tnt5g5));
        GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(1));
        gm_b16_8 t114 = gm_f_plain_value_e380k1u_sso7d0d((void *)NULL, cx, NULL, t111, t112, t113);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t115;
        GM_ST(gm_b16_8, ((uint8_t *)&t115 + 0), t110);
        GM_ST(gm_b16_8, ((uint8_t *)&t115 + 16), t114);
        gm_b16_8 t116 = gm_f_format_drnt54k_sso7d0d((void *)NULL, cx, NULL, &t115);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t116;
    }
    void * t117 = gm_l0;
    gm_t88rcucg1b7uk t118 = gm_l5;
    void * t119 = (void *)((uint8_t *)&gm_l6);
    uint64_t t120 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t121;
    GM_ST(void *, (uint8_t *)&t121, (void *)(((uint8_t *)t119 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(t120));
    gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&t121));
    gm_b16_8 t123 = gm_f_fn_ptr_type_f9efs3c_sso7d0d((void *)NULL, cx, NULL, t117, t118, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t124;
    GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t123);
    gm_b16_8 t125 = gm_f_format_5p0qm94_sso7d0d((void *)NULL, cx, NULL, t124);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t125;
    {
        void * t126 = gm_l0;
        void * t127 = GM_LD(void *, ((uint8_t *)t126));
        void * t128 = (void *)((((uint8_t *)t127) + 2200) + 40);
        gm_b16_8 t129 = gm_l14;
        gm_b16_8 t130 = gm_l7;
        void * t131 = gm_l0;
        uint64_t t132 = gm_f_ptr_bytes_eocneng(t131);
        gm_b16_8 t133 = gm_l15;
        gm_b16_8 t134 = gm_l16;
        gm_ti71ll5knnvij t135;
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 0), t129);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 16), t130);
        GM_ST(uint64_t, ((uint8_t *)&t135 + 32), t132);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 40), t133);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 56), t134);
        gm_b0_1 t136 = gm_f_write_502hm86_sso7d0d((void *)NULL, cx, NULL, t128, &t135);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t137 = gm_l4;
    F.ret = t137;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_gamma_arg_ldsagr2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_gamma_arg_ldsagr2 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    gm_b16_8 gm_l3; /* n */
    GM_STACK_CHECK(&F, 298u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l4;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t7 = (uint8_t)!t6;
    if (t7) {
        gm_b16_8 t8 = gm_l2;
        F.ret = t8;
        goto gm_fret;
    }
    gm_b16_8 t9 = gm_l2;
    uint8_t t10 = gm_f_is_temp_rrllgdr(t9);
    if (t10) {
        gm_l4 = ((uint8_t)1);
    } else {
        gm_b16_8 t11 = gm_l2;
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_somhu4vltiil1));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(3));
        uint8_t t13 = gm_f_starts_with_6vvt01e(t11, t12);
        gm_l4 = t13;
    }
    uint8_t t14 = gm_l4;
    if (t14) {
        gm_b16_8 t15 = gm_l2;
        gm_l3 = t15;
    } else {
        void * t16 = gm_l0;
        gm_t88rcucg1b7uk t17 = gm_l1;
        gm_b16_8 t18 = gm_l2;
        gm_b16_8 t19 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t16, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t19;
    }
    gm_b16_8 t20 = gm_l3;
    gm_tnpifv20irnph t21;
    GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
    gm_b16_8 t22 = gm_f_format_h6b2ofo((void *)NULL, cx, NULL, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_gamma_arg_ldsagr2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_gamma_arg_ldsagr2 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    gm_b16_8 gm_l3; /* n */
    GM_STACK_CHECK(&F, 298u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l4;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t7 = (uint8_t)!t6;
    if (t7) {
        gm_b16_8 t8 = gm_l2;
        F.ret = t8;
        goto gm_fret;
    }
    gm_b16_8 t9 = gm_l2;
    uint8_t t10 = gm_f_is_temp_rrllgdr(t9);
    if (t10) {
        gm_l4 = ((uint8_t)1);
    } else {
        gm_b16_8 t11 = gm_l2;
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_somhu4vltiil1));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(3));
        uint8_t t13 = gm_f_starts_with_6vvt01e(t11, t12);
        gm_l4 = t13;
    }
    uint8_t t14 = gm_l4;
    if (t14) {
        gm_b16_8 t15 = gm_l2;
        gm_l3 = t15;
    } else {
        void * t16 = gm_l0;
        gm_t88rcucg1b7uk t17 = gm_l1;
        gm_b16_8 t18 = gm_l2;
        gm_b16_8 t19 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t16, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t19;
    }
    gm_b16_8 t20 = gm_l3;
    gm_tnpifv20irnph t21;
    GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t20);
    gm_b16_8 t22 = gm_f_format_h6b2ofo_sso7d0d((void *)NULL, cx, NULL, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_gamma_args_jb6l3ik(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_gamma_args_jb6l3ik F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* vals */
    gm_b16_8 gm_l2; /* tys */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t7;
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t10 = (t8 < t9 ? t8 : t9);
    gm_l4 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l5;
            uint64_t t12 = gm_l4;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l5;
                        gm_l6 = t14;
                        void * t15 = (void *)((uint8_t *)&F.l3);
                        void * t16 = gm_l0;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l6;
                        if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcmeaag4q4qrjl, 61, 72);
                        gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t17) + (uintptr_t)t19 * 4));
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t23 = gm_l6;
                        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcmeaag4q4qrjl, 61, 80);
                        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)t21) + (uintptr_t)t23 * 16));
                        gm_b16_8 t25 = gm_f_gamma_arg_ldsagr2((void *)NULL, cx, NULL, t16, t20, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t26;
                        GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t25);
                        gm_b0_1 t27 = gm_f_write_fp9dg1h((void *)NULL, cx, NULL, t15, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 61, 5);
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
    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
    F.ret = t31;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_gamma_args_jb6l3ik_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_gamma_args_jb6l3ik F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* vals */
    gm_b16_8 gm_l2; /* tys */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t7;
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t10 = (t8 < t9 ? t8 : t9);
    gm_l4 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l5;
            uint64_t t12 = gm_l4;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l5;
                        gm_l6 = t14;
                        void * t15 = (void *)((uint8_t *)&F.l3);
                        void * t16 = gm_l0;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l6;
                        if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcmeaag4q4qrjl, 61, 72);
                        gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t17) + (uintptr_t)t19 * 4));
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t23 = gm_l6;
                        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcmeaag4q4qrjl, 61, 80);
                        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)t21) + (uintptr_t)t23 * 16));
                        gm_b16_8 t25 = gm_f_gamma_arg_ldsagr2_sso7d0d((void *)NULL, cx, NULL, t16, t20, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t26;
                        GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t25);
                        gm_b0_1 t27 = gm_f_write_fp9dg1h_sso7d0d((void *)NULL, cx, NULL, t15, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 61, 5);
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
    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
    F.ret = t31;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_gamma_value_rgbfhcc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_gamma_value_rgbfhcc F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    GM_STACK_CHECK(&F, 255u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    gm_th2lqbo77pvsc gm_l4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_f_mirror_lcjegsf((void *)&gm_l4, (void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
            if (t9) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 37, 8);
    }
gm_lb1:;
    uint8_t t10 = gm_l3;
    if (t10) {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        void * t13 = (void *)(((uint8_t *)t12) + 8);
        gm_t88rcucg1b7uk t14 = gm_l1;
        gm_b16_8 t15 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t16 = gm_l2;
        gm_t6j6smj7qoctu t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b16_8 t18 = gm_f_format_3s8s1g6((void *)NULL, cx, NULL, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
        F.ret = t19;
        goto gm_fret;
    }
    gm_b16_8 t20 = gm_l2;
    F.ret = t20;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_gamma_value_rgbfhcc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_gamma_value_rgbfhcc F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    GM_STACK_CHECK(&F, 255u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    gm_th2lqbo77pvsc gm_l4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_f_mirror_lcjegsf_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
            if (t9) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 37, 8);
    }
gm_lb1:;
    uint8_t t10 = gm_l3;
    if (t10) {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        void * t13 = (void *)(((uint8_t *)t12) + 8);
        gm_t88rcucg1b7uk t14 = gm_l1;
        gm_b16_8 t15 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t16 = gm_l2;
        gm_t6j6smj7qoctu t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b16_8 t18 = gm_f_format_3s8s1g6_sso7d0d((void *)NULL, cx, NULL, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
        F.ret = t19;
        goto gm_fret;
    }
    gm_b16_8 t20 = gm_l2;
    F.ret = t20;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_native_op_r81a4at(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, const void * a4, gm_t88rcucg1b7uk a5) {
    struct gm_fr_native_op_r81a4at F;
    void * gm_l0; /* fg */
    void * gm_l1; /* effect_ */
    uint32_t gm_l2; /* op */
    gm_b16_8 gm_l3; /* vals */
    gm_th2lqbo77pvsc gm_l4; /* res */
    gm_t88rcucg1b7uk gm_l5; /* ret */
    gm_tk8ebsa8coi4p gm_l6; /* amb */
    uint64_t gm_l7; /* p */
    gm_t88rcucg1b7uk gm_l8; /* str_ty */
    gm_b16_8 gm_l9; /* f */
    gm_b16_8 gm_l10; /* sp */
    gm_b16_8 gm_l11; /* sn */
    uint32_t gm_l12; /* k */
    gm_b16_8 gm_l13; /* u */
    gm_b16_8 gm_l14; /* s */
    gm_b16_8 gm_l15; /* s */
    gm_b16_8 gm_l16; /* sp */
    gm_b16_8 gm_l17; /* sn */
    uint32_t gm_l18; /* k */
    gm_b16_8 gm_l19; /* s */
    gm_b16_8 gm_l20; /* some */
    gm_b16_8 gm_l21; /* none */
    GM_STACK_CHECK(&F, 2462u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&gm_l4, a4, sizeof gm_l4);
    gm_l5 = a5;
    gm_tqgtd5gtgj65s gm_l22;
    uint8_t gm_l23;
    uint32_t gm_l24;
    gm_tqgtd5gtgj65s gm_l25;
    uint8_t gm_l26;
    gm_tqgtd5gtgj65s gm_l27;
    gm_tqgtd5gtgj65s gm_l28;
    {
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, ((uint8_t *)t8));
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        memmove(((uint8_t *)&gm_l6), (((uint8_t *)t10) + 48), 32);
        void * t11 = gm_l0;
        uint64_t t12 = gm_f_ptr_bytes_eocneng(t11);
        gm_l7 = t12;
        void * t13 = gm_l0;
        void * t14 = GM_LD(void *, ((uint8_t *)t13));
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_t88rcucg1b7uk t16 = gm_f_string_ty_kk94re3((void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t16;
        {
            {
                {
                    gm_t9805qtonbsag t17 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&gm_l6));
                    void * t18 = gm_l1;
                    uint32_t t19 = GM_LD(uint32_t, ((uint8_t *)t18));
                    gm_t9805qtonbsag t20;
                    GM_ST(uint8_t, (uint8_t *)&t20 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t20 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t20), t19);
                    ((uint8_t *)&t20)[4] = 1;
                    uint8_t t21 = (gm_eqkricceou4u(((uint8_t *)&t17), ((uint8_t *)&t20)));
                    if (t21) {
                        gm_l23 = ((uint8_t)1);
                    } else {
                        gm_t9805qtonbsag t22 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l6) + 8));
                        void * t23 = gm_l1;
                        uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)t23));
                        gm_t9805qtonbsag t25;
                        GM_ST(uint8_t, (uint8_t *)&t25 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t25 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t25), t24);
                        ((uint8_t *)&t25)[4] = 1;
                        uint8_t t26 = (gm_eqkricceou4u(((uint8_t *)&t22), ((uint8_t *)&t25)));
                        gm_l23 = t26;
                    }
                    uint8_t t27 = gm_l23;
                    if (!t27) {
                        goto gm_lb2;
                    }
                    uint32_t t28 = gm_l2;
                    uint8_t t29 = ((t28 == ((uint32_t)1ULL)));
                    if (!t29) {
                        goto gm_lb2;
                    }
                    {
                        void * t30 = gm_l0;
                        void * t31 = gm_l0;
                        gm_t9805qtonbsag t32 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&gm_l6));
                        void * t33 = gm_l1;
                        uint32_t t34 = GM_LD(uint32_t, ((uint8_t *)t33));
                        gm_t9805qtonbsag t35;
                        GM_ST(uint8_t, (uint8_t *)&t35 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t35 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t35), t34);
                        ((uint8_t *)&t35)[4] = 1;
                        uint8_t t36 = (gm_eqkricceou4u(((uint8_t *)&t32), ((uint8_t *)&t35)));
                        gm_th2lqbo77pvsc t37 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
                        if (t36) {
                            gm_l24 = ((uint32_t)1ULL);
                        } else {
                            gm_l24 = ((uint32_t)2ULL);
                        }
                        uint32_t t38 = gm_l24;
                        gm_t88rcucg1b7uk t39 = gm_l5;
                        gm_b16_8 t40 = gm_f_native_terminal_uq2eptv((void *)NULL, cx, NULL, t31, t38, t39);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t41 = gm_f_calls_native_set_iq1d80t((void *)NULL, cx, NULL, t30, &t37, t40);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memset(&gm_l22, 0, sizeof gm_l22);
                        ((uint8_t *)&gm_l22)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l22 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                gm_t9805qtonbsag t42 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&gm_l6));
                void * t43 = gm_l1;
                uint32_t t44 = GM_LD(uint32_t, ((uint8_t *)t43));
                gm_t9805qtonbsag t45;
                GM_ST(uint8_t, (uint8_t *)&t45 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t45 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t45), t44);
                ((uint8_t *)&t45)[4] = 1;
                uint8_t t46 = (gm_eqkricceou4u(((uint8_t *)&t42), ((uint8_t *)&t45)));
                if (t46) {
                    gm_l26 = ((uint8_t)1);
                } else {
                    gm_t9805qtonbsag t47 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l6) + 8));
                    void * t48 = gm_l1;
                    uint32_t t49 = GM_LD(uint32_t, ((uint8_t *)t48));
                    gm_t9805qtonbsag t50;
                    GM_ST(uint8_t, (uint8_t *)&t50 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t50 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t50), t49);
                    ((uint8_t *)&t50)[4] = 1;
                    uint8_t t51 = (gm_eqkricceou4u(((uint8_t *)&t47), ((uint8_t *)&t50)));
                    gm_l26 = t51;
                }
                uint8_t t52 = gm_l26;
                if (t52) {
                    gm_t9805qtonbsag t53 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&gm_l6));
                    void * t54 = gm_l1;
                    uint32_t t55 = GM_LD(uint32_t, ((uint8_t *)t54));
                    gm_t9805qtonbsag t56;
                    GM_ST(uint8_t, (uint8_t *)&t56 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t56 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t56), t55);
                    ((uint8_t *)&t56)[4] = 1;
                    uint8_t t57 = (gm_eqkricceou4u(((uint8_t *)&t53), ((uint8_t *)&t56)));
                    if (t57) {
                        gm_b16_8 t58;
                        GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s9u3cqhrfmcru));
                        GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(12));
                        gm_l9 = t58;
                    } else {
                        gm_b16_8 t59;
                        GM_ST(void *, (uint8_t *)&t59, (void *)(gm_sqi7tb51umq69));
                        GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(12));
                        gm_l9 = t59;
                    }
                    void * t60 = gm_l0;
                    void * t61 = GM_LD(void *, ((uint8_t *)t60));
                    uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t61) + 1240) + 2));
                    if (t62) {
                        void * t63 = gm_l0;
                        gm_t88rcucg1b7uk t64 = gm_l8;
                        void * t65 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t66)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t66, gm_srcmeaag4q4qrjl, 553, 45);
                        gm_b16_8 t67 = GM_LD(gm_b16_8, (((uint8_t *)t65) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t68 = gm_f_safe_slice_ptr_ts9m8if((void *)NULL, cx, NULL, t63, t64, t67);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l10 = t68;
                        void * t69 = gm_l0;
                        gm_t88rcucg1b7uk t70 = gm_l8;
                        void * t71 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t72)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t72, gm_srcmeaag4q4qrjl, 554, 45);
                        gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)t71) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t74 = gm_f_safe_slice_len_tr8o01v((void *)NULL, cx, NULL, t69, t70, t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l11 = t74;
                        void * t75 = gm_l0;
                        uint32_t t76 = gm_f_fresh_5kokjmg(t75);
                        gm_l12 = t76;
                        {
                            void * t77 = gm_l0;
                            uint32_t t78 = gm_l12;
                            gm_b16_8 t79 = gm_l10;
                            uint32_t t80 = gm_l12;
                            gm_b16_8 t81 = gm_l11;
                            gm_tvi24gafvcime t82;
                            GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t82 + 28, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t82 + 0), t78);
                            GM_ST(gm_b16_8, ((uint8_t *)&t82 + 8), t79);
                            GM_ST(uint32_t, ((uint8_t *)&t82 + 24), t80);
                            GM_ST(gm_b16_8, ((uint8_t *)&t82 + 32), t81);
                            gm_b0_1 t83 = gm_f_linef_e33234c((void *)NULL, cx, NULL, t77, &t82);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t84 = gm_l0;
                            gm_b16_8 t85 = gm_l9;
                            uint32_t t86 = gm_l12;
                            uint32_t t87 = gm_l12;
                            gm_t5hdnnftkup6m t88;
                            GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t85);
                            GM_ST(uint32_t, ((uint8_t *)&t88 + 16), t86);
                            GM_ST(uint32_t, ((uint8_t *)&t88 + 20), t87);
                            gm_b0_1 t89 = gm_f_linef_rtonhdu((void *)NULL, cx, NULL, t84, &t88);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    } else {
                        void * t90 = gm_l0;
                        gm_b16_8 t91 = gm_l9;
                        void * t92 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t93, gm_srcmeaag4q4qrjl, 559, 91);
                        gm_b16_8 t94 = GM_LD(gm_b16_8, (((uint8_t *)t92) + (uintptr_t)((uint64_t)0ULL) * 16));
                        void * t95 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t96)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t96, gm_srcmeaag4q4qrjl, 559, 100);
                        gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)t95) + (uintptr_t)((uint64_t)0ULL) * 16));
                        uint64_t t98 = gm_l7;
                        gm_tttl9nsdo1iu6 t99;
                        GM_ST(gm_b16_8, ((uint8_t *)&t99 + 0), t91);
                        GM_ST(gm_b16_8, ((uint8_t *)&t99 + 16), t94);
                        GM_ST(gm_b16_8, ((uint8_t *)&t99 + 32), t97);
                        GM_ST(uint64_t, ((uint8_t *)&t99 + 48), t98);
                        gm_b0_1 t100 = gm_f_linef_0v7c424((void *)NULL, cx, NULL, t90, &t99);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t101 = gm_l0;
                    gm_b16_8 t102 = gm_f_unit_8ekedsl((void *)NULL, cx, NULL, t101);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l13 = t102;
                    {
                        void * t103 = gm_l0;
                        gm_b16_8 t104 = gm_l13;
                        gm_b0_1 t105 = gm_f_calls_native_set_iq1d80t((void *)NULL, cx, NULL, t103, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l4)), t104);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memset(&gm_l25, 0, sizeof gm_l25);
                        ((uint8_t *)&gm_l25)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l25 + 8), GM_ZERO(gm_b0_1));
                    }
                } else {
                    {
                        {
                            uint32_t t106 = gm_l2;
                            uint8_t t107 = ((t106 == ((uint32_t)0ULL)));
                            if (!t107) {
                                goto gm_lb4;
                            }
                            void * t108 = gm_l0;
                            void * t109 = GM_LD(void *, ((uint8_t *)t108));
                            uint8_t t110 = GM_LD(uint8_t, ((((uint8_t *)t109) + 1240) + 2));
                            if (t110) {
                                void * t111 = gm_l0;
                                gm_b16_8 t112;
                                GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sk8kb6i47rud8));
                                GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(43));
                                gm_b0_1 t113 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t111, t112);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t114 = gm_l0;
                                gm_t88rcucg1b7uk t115 = gm_l5;
                                gm_b16_8 t116;
                                GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sp5b2hbslij9l));
                                GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(4));
                                gm_b16_8 t117;
                                GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sb6j3egm9oljk));
                                GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(4));
                                gm_b16_8 t118 = gm_f_safe_make_slice_taas3q7((void *)NULL, cx, NULL, t114, t115, t116, t117);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l14 = t118;
                                {
                                    void * t119 = gm_l0;
                                    gm_b16_8 t120 = gm_l14;
                                    gm_b0_1 t121 = gm_f_calls_native_set_iq1d80t((void *)NULL, cx, NULL, t119, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l4)), t120);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    memset(&gm_l28, 0, sizeof gm_l28);
                                    ((uint8_t *)&gm_l28)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l28 + 8), GM_ZERO(gm_b0_1));
                                }
                            } else {
                                void * t122 = gm_l0;
                                gm_b16_8 t123;
                                GM_ST(void *, (uint8_t *)&t123, (void *)(gm_s9go9vvkpcjpd));
                                GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(47));
                                gm_b0_1 t124 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t122, t123);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t125 = gm_l0;
                                gm_t88rcucg1b7uk t126 = gm_l5;
                                gm_b16_8 t127;
                                GM_ST(void *, (uint8_t *)&t127, (void *)(gm_sp5b2hbslij9l));
                                GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(4));
                                gm_b16_8 t128;
                                GM_ST(void *, (uint8_t *)&t128, (void *)(gm_sb6j3egm9oljk));
                                GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(4));
                                gm_b16_8 t129 = gm_f_make_slice_sa50efe((void *)NULL, cx, NULL, t125, t126, t127, t128);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l15 = t129;
                                {
                                    void * t130 = gm_l0;
                                    gm_b16_8 t131 = gm_l15;
                                    gm_b0_1 t132 = gm_f_calls_native_set_iq1d80t((void *)NULL, cx, NULL, t130, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l4)), t131);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    memset(&gm_l28, 0, sizeof gm_l28);
                                    ((uint8_t *)&gm_l28)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l28 + 8), GM_ZERO(gm_b0_1));
                                }
                            }
                            memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l28), 40);
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint32_t t133 = gm_l2;
                            uint8_t t134 = ((t133 == ((uint32_t)1ULL)));
                            if (!t134) {
                                goto gm_lb5;
                            }
                            void * t135 = gm_l0;
                            void * t136 = GM_LD(void *, ((uint8_t *)t135));
                            uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t136) + 1240) + 2));
                            if (t137) {
                                void * t138 = gm_l0;
                                gm_t88rcucg1b7uk t139 = gm_l8;
                                void * t140 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t141, gm_srcmeaag4q4qrjl, 578, 53);
                                gm_b16_8 t142 = GM_LD(gm_b16_8, (((uint8_t *)t140) + (uintptr_t)((uint64_t)0ULL) * 16));
                                gm_b16_8 t143 = gm_f_safe_slice_ptr_ts9m8if((void *)NULL, cx, NULL, t138, t139, t142);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l16 = t143;
                                void * t144 = gm_l0;
                                gm_t88rcucg1b7uk t145 = gm_l8;
                                void * t146 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t147, gm_srcmeaag4q4qrjl, 579, 53);
                                gm_b16_8 t148 = GM_LD(gm_b16_8, (((uint8_t *)t146) + (uintptr_t)((uint64_t)0ULL) * 16));
                                gm_b16_8 t149 = gm_f_safe_slice_len_tr8o01v((void *)NULL, cx, NULL, t144, t145, t148);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l17 = t149;
                                void * t150 = gm_l0;
                                uint32_t t151 = gm_f_fresh_5kokjmg(t150);
                                gm_l18 = t151;
                                void * t152 = gm_l0;
                                uint32_t t153 = gm_l18;
                                gm_b16_8 t154 = gm_l16;
                                uint32_t t155 = gm_l18;
                                gm_b16_8 t156 = gm_l17;
                                uint32_t t157 = gm_l18;
                                uint32_t t158 = gm_l18;
                                uint32_t t159 = gm_l18;
                                gm_tm2hqcnc71t1h t160;
                                GM_ST(uint32_t, (uint8_t *)&t160 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t160 + 28, 0);
                                GM_ST(uint32_t, (uint8_t *)&t160 + 60, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t160 + 0), t153);
                                GM_ST(gm_b16_8, ((uint8_t *)&t160 + 8), t154);
                                GM_ST(uint32_t, ((uint8_t *)&t160 + 24), t155);
                                GM_ST(gm_b16_8, ((uint8_t *)&t160 + 32), t156);
                                GM_ST(uint32_t, ((uint8_t *)&t160 + 48), t157);
                                GM_ST(uint32_t, ((uint8_t *)&t160 + 52), t158);
                                GM_ST(uint32_t, ((uint8_t *)&t160 + 56), t159);
                                gm_b0_1 t161 = gm_f_linef_kofe71a((void *)NULL, cx, NULL, t152, &t160);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t162 = gm_l0;
                                gm_b16_8 t163;
                                GM_ST(void *, (uint8_t *)&t163, (void *)(gm_smms0tkjusago));
                                GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(23));
                                gm_b0_1 t164 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t162, t163);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t165 = gm_l0;
                                uint32_t t166 = gm_l18;
                                uint32_t t167 = gm_l18;
                                gm_tcc1rq4n1avb2 t168;
                                GM_ST(uint32_t, ((uint8_t *)&t168 + 0), t166);
                                GM_ST(uint32_t, ((uint8_t *)&t168 + 4), t167);
                                gm_b0_1 t169 = gm_f_linef_r7l9v9r((void *)NULL, cx, NULL, t165, t168);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t170 = gm_l0;
                                gm_b16_8 t171;
                                GM_ST(void *, (uint8_t *)&t171, (void *)(gm_su2c9m69n1vjb));
                                GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(30));
                                gm_b0_1 t172 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t170, t171);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t173 = gm_l0;
                                void * t174 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t175, gm_srcmeaag4q4qrjl, 586, 127);
                                gm_b16_8 t176 = GM_LD(gm_b16_8, (((uint8_t *)t174) + (uintptr_t)((uint64_t)0ULL) * 16));
                                void * t177 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t178)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t178, gm_srcmeaag4q4qrjl, 586, 136);
                                gm_b16_8 t179 = GM_LD(gm_b16_8, (((uint8_t *)t177) + (uintptr_t)((uint64_t)0ULL) * 16));
                                uint64_t t180 = gm_l7;
                                gm_tftksr4op114e t181;
                                GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t176);
                                GM_ST(gm_b16_8, ((uint8_t *)&t181 + 16), t179);
                                GM_ST(uint64_t, ((uint8_t *)&t181 + 32), t180);
                                gm_b0_1 t182 = gm_f_linef_3fol08t((void *)NULL, cx, NULL, t173, &t181);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t183 = gm_l0;
                            void * t184 = GM_LD(void *, ((uint8_t *)t183));
                            uint8_t t185 = GM_LD(uint8_t, ((((uint8_t *)t184) + 1240) + 2));
                            if (t185) {
                                void * t186 = gm_l0;
                                gm_t88rcucg1b7uk t187 = gm_l8;
                                gm_b16_8 t188;
                                GM_ST(void *, (uint8_t *)&t188, (void *)(gm_sc4r4l9k6f577));
                                GM_ST(uintptr_t, (uint8_t *)&t188 + 8, (uintptr_t)(2));
                                gm_b16_8 t189;
                                GM_ST(void *, (uint8_t *)&t189, (void *)(gm_s3jl3afv8nlvv));
                                GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(3));
                                gm_b16_8 t190 = gm_f_safe_make_slice_taas3q7((void *)NULL, cx, NULL, t186, t187, t188, t189);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l19 = t190;
                            } else {
                                void * t191 = gm_l0;
                                gm_t88rcucg1b7uk t192 = gm_l8;
                                gm_b16_8 t193;
                                GM_ST(void *, (uint8_t *)&t193, (void *)(gm_sc4r4l9k6f577));
                                GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(2));
                                gm_b16_8 t194;
                                GM_ST(void *, (uint8_t *)&t194, (void *)(gm_s3jl3afv8nlvv));
                                GM_ST(uintptr_t, (uint8_t *)&t194 + 8, (uintptr_t)(3));
                                gm_b16_8 t195 = gm_f_make_slice_sa50efe((void *)NULL, cx, NULL, t191, t192, t193, t194);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l19 = t195;
                            }
                            void * t196 = gm_l0;
                            gm_t88rcucg1b7uk t197 = gm_l5;
                            gm_b16_8 t198 = gm_l19;
                            gm_b16_8 t199 = gm_f_make_some_9aqq928((void *)NULL, cx, NULL, t196, t197, t198);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l20 = t199;
                            void * t200 = gm_l0;
                            gm_t88rcucg1b7uk t201 = gm_l5;
                            gm_b16_8 t202 = gm_f_make_none_v2s8s0l((void *)NULL, cx, NULL, t200, t201);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l21 = t202;
                            {
                                void * t203 = gm_l0;
                                gm_b16_8 t204 = gm_l20;
                                gm_b16_8 t205 = gm_l21;
                                gm_t6j6smj7qoctu t206;
                                GM_ST(gm_b16_8, ((uint8_t *)&t206 + 0), t204);
                                GM_ST(gm_b16_8, ((uint8_t *)&t206 + 16), t205);
                                gm_th2lqbo77pvsc t207 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
                                gm_b16_8 t208 = gm_f_format_g55p0hj((void *)NULL, cx, NULL, &t206);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t209 = GM_LD(gm_b16_8, ((uint8_t *)&t208));
                                gm_b0_1 t210 = gm_f_calls_native_set_iq1d80t((void *)NULL, cx, NULL, t203, &t207, t209);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                memset(&gm_l27, 0, sizeof gm_l27);
                                ((uint8_t *)&gm_l27)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l27 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            void * t211 = gm_l0;
                            void * t212 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t213)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t213, gm_srcmeaag4q4qrjl, 594, 56);
                            gm_b16_8 t214 = GM_LD(gm_b16_8, (((uint8_t *)t212) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_tnpifv20irnph t215;
                            GM_ST(gm_b16_8, ((uint8_t *)&t215 + 0), t214);
                            gm_b0_1 t216 = gm_f_linef_i03em5a((void *)NULL, cx, NULL, t211, t215);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t217 = gm_l0;
                            gm_b16_8 t218;
                            GM_ST(void *, (uint8_t *)&t218, (void *)(gm_s04qus0luoga5));
                            GM_ST(uintptr_t, (uint8_t *)&t218 + 8, (uintptr_t)(4));
                            gm_b16_8 t219;
                            GM_ST(void *, (uint8_t *)&t219, (void *)(gm_sicgmpca63jln));
                            GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(1));
                            gm_b16_8 t220;
                            GM_ST(void *, (uint8_t *)&t220, (void *)(gm_svubtddeidu1d));
                            GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(1));
                            gm_t9qkh0rsooc8d t221;
                            GM_ST(uint8_t, ((uint8_t *)&t221 + 0), ((uint8_t)3ULL));
                            gm_b0_1 t222 = gm_f_start_exit_m57dnn5((void *)NULL, cx, NULL, t217, t221, t218, t219, t220);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memset(&gm_l27, 0, sizeof gm_l27);
                            ((uint8_t *)&gm_l27)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l27 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb3;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 564, 9);
                    }
gm_lb3:;
                    memmove(((uint8_t *)&gm_l25), ((uint8_t *)&gm_l27), 40);
                }
            }
            {
                memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l25), 40);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l22), 40);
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
__attribute__((aligned(4))) void gm_f_native_op_r81a4at_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, const void * a4, gm_t88rcucg1b7uk a5) {
    struct gm_fr_native_op_r81a4at F;
    void * gm_l0; /* fg */
    void * gm_l1; /* effect_ */
    uint32_t gm_l2; /* op */
    gm_b16_8 gm_l3; /* vals */
    gm_th2lqbo77pvsc gm_l4; /* res */
    gm_t88rcucg1b7uk gm_l5; /* ret */
    gm_tk8ebsa8coi4p gm_l6; /* amb */
    uint64_t gm_l7; /* p */
    gm_t88rcucg1b7uk gm_l8; /* str_ty */
    gm_b16_8 gm_l9; /* f */
    gm_b16_8 gm_l10; /* sp */
    gm_b16_8 gm_l11; /* sn */
    uint32_t gm_l12; /* k */
    gm_b16_8 gm_l13; /* u */
    gm_b16_8 gm_l14; /* s */
    gm_b16_8 gm_l15; /* s */
    gm_b16_8 gm_l16; /* sp */
    gm_b16_8 gm_l17; /* sn */
    uint32_t gm_l18; /* k */
    gm_b16_8 gm_l19; /* s */
    gm_b16_8 gm_l20; /* some */
    gm_b16_8 gm_l21; /* none */
    GM_STACK_CHECK(&F, 2462u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&gm_l4, a4, sizeof gm_l4);
    gm_l5 = a5;
    gm_tqgtd5gtgj65s gm_l22;
    uint8_t gm_l23;
    uint32_t gm_l24;
    gm_tqgtd5gtgj65s gm_l25;
    uint8_t gm_l26;
    gm_tqgtd5gtgj65s gm_l27;
    gm_tqgtd5gtgj65s gm_l28;
    {
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, ((uint8_t *)t8));
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        memmove(((uint8_t *)&gm_l6), (((uint8_t *)t10) + 48), 32);
        void * t11 = gm_l0;
        uint64_t t12 = gm_f_ptr_bytes_eocneng(t11);
        gm_l7 = t12;
        void * t13 = gm_l0;
        void * t14 = GM_LD(void *, ((uint8_t *)t13));
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_t88rcucg1b7uk t16 = gm_f_string_ty_kk94re3_sso7d0d((void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t16;
        {
            {
                {
                    gm_t9805qtonbsag t17 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&gm_l6));
                    void * t18 = gm_l1;
                    uint32_t t19 = GM_LD(uint32_t, ((uint8_t *)t18));
                    gm_t9805qtonbsag t20;
                    GM_ST(uint8_t, (uint8_t *)&t20 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t20 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t20), t19);
                    ((uint8_t *)&t20)[4] = 1;
                    uint8_t t21 = (gm_eqkricceou4u(((uint8_t *)&t17), ((uint8_t *)&t20)));
                    if (t21) {
                        gm_l23 = ((uint8_t)1);
                    } else {
                        gm_t9805qtonbsag t22 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l6) + 8));
                        void * t23 = gm_l1;
                        uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)t23));
                        gm_t9805qtonbsag t25;
                        GM_ST(uint8_t, (uint8_t *)&t25 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t25 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t25), t24);
                        ((uint8_t *)&t25)[4] = 1;
                        uint8_t t26 = (gm_eqkricceou4u(((uint8_t *)&t22), ((uint8_t *)&t25)));
                        gm_l23 = t26;
                    }
                    uint8_t t27 = gm_l23;
                    if (!t27) {
                        goto gm_lb2;
                    }
                    uint32_t t28 = gm_l2;
                    uint8_t t29 = ((t28 == ((uint32_t)1ULL)));
                    if (!t29) {
                        goto gm_lb2;
                    }
                    {
                        void * t30 = gm_l0;
                        void * t31 = gm_l0;
                        gm_t9805qtonbsag t32 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&gm_l6));
                        void * t33 = gm_l1;
                        uint32_t t34 = GM_LD(uint32_t, ((uint8_t *)t33));
                        gm_t9805qtonbsag t35;
                        GM_ST(uint8_t, (uint8_t *)&t35 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t35 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t35), t34);
                        ((uint8_t *)&t35)[4] = 1;
                        uint8_t t36 = (gm_eqkricceou4u(((uint8_t *)&t32), ((uint8_t *)&t35)));
                        gm_th2lqbo77pvsc t37 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
                        if (t36) {
                            gm_l24 = ((uint32_t)1ULL);
                        } else {
                            gm_l24 = ((uint32_t)2ULL);
                        }
                        uint32_t t38 = gm_l24;
                        gm_t88rcucg1b7uk t39 = gm_l5;
                        gm_b16_8 t40 = gm_f_native_terminal_uq2eptv_sso7d0d((void *)NULL, cx, NULL, t31, t38, t39);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t41 = gm_f_calls_native_set_iq1d80t_sso7d0d((void *)NULL, cx, NULL, t30, &t37, t40);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memset(&gm_l22, 0, sizeof gm_l22);
                        ((uint8_t *)&gm_l22)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l22 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                gm_t9805qtonbsag t42 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&gm_l6));
                void * t43 = gm_l1;
                uint32_t t44 = GM_LD(uint32_t, ((uint8_t *)t43));
                gm_t9805qtonbsag t45;
                GM_ST(uint8_t, (uint8_t *)&t45 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t45 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t45), t44);
                ((uint8_t *)&t45)[4] = 1;
                uint8_t t46 = (gm_eqkricceou4u(((uint8_t *)&t42), ((uint8_t *)&t45)));
                if (t46) {
                    gm_l26 = ((uint8_t)1);
                } else {
                    gm_t9805qtonbsag t47 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l6) + 8));
                    void * t48 = gm_l1;
                    uint32_t t49 = GM_LD(uint32_t, ((uint8_t *)t48));
                    gm_t9805qtonbsag t50;
                    GM_ST(uint8_t, (uint8_t *)&t50 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t50 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t50), t49);
                    ((uint8_t *)&t50)[4] = 1;
                    uint8_t t51 = (gm_eqkricceou4u(((uint8_t *)&t47), ((uint8_t *)&t50)));
                    gm_l26 = t51;
                }
                uint8_t t52 = gm_l26;
                if (t52) {
                    gm_t9805qtonbsag t53 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&gm_l6));
                    void * t54 = gm_l1;
                    uint32_t t55 = GM_LD(uint32_t, ((uint8_t *)t54));
                    gm_t9805qtonbsag t56;
                    GM_ST(uint8_t, (uint8_t *)&t56 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t56 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t56), t55);
                    ((uint8_t *)&t56)[4] = 1;
                    uint8_t t57 = (gm_eqkricceou4u(((uint8_t *)&t53), ((uint8_t *)&t56)));
                    if (t57) {
                        gm_b16_8 t58;
                        GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s9u3cqhrfmcru));
                        GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(12));
                        gm_l9 = t58;
                    } else {
                        gm_b16_8 t59;
                        GM_ST(void *, (uint8_t *)&t59, (void *)(gm_sqi7tb51umq69));
                        GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(12));
                        gm_l9 = t59;
                    }
                    void * t60 = gm_l0;
                    void * t61 = GM_LD(void *, ((uint8_t *)t60));
                    uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t61) + 1240) + 2));
                    if (t62) {
                        void * t63 = gm_l0;
                        gm_t88rcucg1b7uk t64 = gm_l8;
                        void * t65 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t66)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t66, gm_srcmeaag4q4qrjl, 553, 45);
                        gm_b16_8 t67 = GM_LD(gm_b16_8, (((uint8_t *)t65) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t68 = gm_f_safe_slice_ptr_ts9m8if_sso7d0d((void *)NULL, cx, NULL, t63, t64, t67);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l10 = t68;
                        void * t69 = gm_l0;
                        gm_t88rcucg1b7uk t70 = gm_l8;
                        void * t71 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t72)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t72, gm_srcmeaag4q4qrjl, 554, 45);
                        gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)t71) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t74 = gm_f_safe_slice_len_tr8o01v_sso7d0d((void *)NULL, cx, NULL, t69, t70, t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l11 = t74;
                        void * t75 = gm_l0;
                        uint32_t t76 = gm_f_fresh_5kokjmg(t75);
                        gm_l12 = t76;
                        {
                            void * t77 = gm_l0;
                            uint32_t t78 = gm_l12;
                            gm_b16_8 t79 = gm_l10;
                            uint32_t t80 = gm_l12;
                            gm_b16_8 t81 = gm_l11;
                            gm_tvi24gafvcime t82;
                            GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t82 + 28, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t82 + 0), t78);
                            GM_ST(gm_b16_8, ((uint8_t *)&t82 + 8), t79);
                            GM_ST(uint32_t, ((uint8_t *)&t82 + 24), t80);
                            GM_ST(gm_b16_8, ((uint8_t *)&t82 + 32), t81);
                            gm_b0_1 t83 = gm_f_linef_e33234c_sso7d0d((void *)NULL, cx, NULL, t77, &t82);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t84 = gm_l0;
                            gm_b16_8 t85 = gm_l9;
                            uint32_t t86 = gm_l12;
                            uint32_t t87 = gm_l12;
                            gm_t5hdnnftkup6m t88;
                            GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t85);
                            GM_ST(uint32_t, ((uint8_t *)&t88 + 16), t86);
                            GM_ST(uint32_t, ((uint8_t *)&t88 + 20), t87);
                            gm_b0_1 t89 = gm_f_linef_rtonhdu_sso7d0d((void *)NULL, cx, NULL, t84, &t88);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    } else {
                        void * t90 = gm_l0;
                        gm_b16_8 t91 = gm_l9;
                        void * t92 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t93, gm_srcmeaag4q4qrjl, 559, 91);
                        gm_b16_8 t94 = GM_LD(gm_b16_8, (((uint8_t *)t92) + (uintptr_t)((uint64_t)0ULL) * 16));
                        void * t95 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t96)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t96, gm_srcmeaag4q4qrjl, 559, 100);
                        gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)t95) + (uintptr_t)((uint64_t)0ULL) * 16));
                        uint64_t t98 = gm_l7;
                        gm_tttl9nsdo1iu6 t99;
                        GM_ST(gm_b16_8, ((uint8_t *)&t99 + 0), t91);
                        GM_ST(gm_b16_8, ((uint8_t *)&t99 + 16), t94);
                        GM_ST(gm_b16_8, ((uint8_t *)&t99 + 32), t97);
                        GM_ST(uint64_t, ((uint8_t *)&t99 + 48), t98);
                        gm_b0_1 t100 = gm_f_linef_0v7c424_sso7d0d((void *)NULL, cx, NULL, t90, &t99);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t101 = gm_l0;
                    gm_b16_8 t102 = gm_f_unit_8ekedsl_sso7d0d((void *)NULL, cx, NULL, t101);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l13 = t102;
                    {
                        void * t103 = gm_l0;
                        gm_b16_8 t104 = gm_l13;
                        gm_b0_1 t105 = gm_f_calls_native_set_iq1d80t_sso7d0d((void *)NULL, cx, NULL, t103, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l4)), t104);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memset(&gm_l25, 0, sizeof gm_l25);
                        ((uint8_t *)&gm_l25)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l25 + 8), GM_ZERO(gm_b0_1));
                    }
                } else {
                    {
                        {
                            uint32_t t106 = gm_l2;
                            uint8_t t107 = ((t106 == ((uint32_t)0ULL)));
                            if (!t107) {
                                goto gm_lb4;
                            }
                            void * t108 = gm_l0;
                            void * t109 = GM_LD(void *, ((uint8_t *)t108));
                            uint8_t t110 = GM_LD(uint8_t, ((((uint8_t *)t109) + 1240) + 2));
                            if (t110) {
                                void * t111 = gm_l0;
                                gm_b16_8 t112;
                                GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sk8kb6i47rud8));
                                GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(43));
                                gm_b0_1 t113 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t111, t112);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t114 = gm_l0;
                                gm_t88rcucg1b7uk t115 = gm_l5;
                                gm_b16_8 t116;
                                GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sp5b2hbslij9l));
                                GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(4));
                                gm_b16_8 t117;
                                GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sb6j3egm9oljk));
                                GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(4));
                                gm_b16_8 t118 = gm_f_safe_make_slice_taas3q7_sso7d0d((void *)NULL, cx, NULL, t114, t115, t116, t117);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l14 = t118;
                                {
                                    void * t119 = gm_l0;
                                    gm_b16_8 t120 = gm_l14;
                                    gm_b0_1 t121 = gm_f_calls_native_set_iq1d80t_sso7d0d((void *)NULL, cx, NULL, t119, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l4)), t120);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    memset(&gm_l28, 0, sizeof gm_l28);
                                    ((uint8_t *)&gm_l28)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l28 + 8), GM_ZERO(gm_b0_1));
                                }
                            } else {
                                void * t122 = gm_l0;
                                gm_b16_8 t123;
                                GM_ST(void *, (uint8_t *)&t123, (void *)(gm_s9go9vvkpcjpd));
                                GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(47));
                                gm_b0_1 t124 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t122, t123);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t125 = gm_l0;
                                gm_t88rcucg1b7uk t126 = gm_l5;
                                gm_b16_8 t127;
                                GM_ST(void *, (uint8_t *)&t127, (void *)(gm_sp5b2hbslij9l));
                                GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(4));
                                gm_b16_8 t128;
                                GM_ST(void *, (uint8_t *)&t128, (void *)(gm_sb6j3egm9oljk));
                                GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(4));
                                gm_b16_8 t129 = gm_f_make_slice_sa50efe_sso7d0d((void *)NULL, cx, NULL, t125, t126, t127, t128);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l15 = t129;
                                {
                                    void * t130 = gm_l0;
                                    gm_b16_8 t131 = gm_l15;
                                    gm_b0_1 t132 = gm_f_calls_native_set_iq1d80t_sso7d0d((void *)NULL, cx, NULL, t130, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l4)), t131);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    memset(&gm_l28, 0, sizeof gm_l28);
                                    ((uint8_t *)&gm_l28)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l28 + 8), GM_ZERO(gm_b0_1));
                                }
                            }
                            memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l28), 40);
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint32_t t133 = gm_l2;
                            uint8_t t134 = ((t133 == ((uint32_t)1ULL)));
                            if (!t134) {
                                goto gm_lb5;
                            }
                            void * t135 = gm_l0;
                            void * t136 = GM_LD(void *, ((uint8_t *)t135));
                            uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t136) + 1240) + 2));
                            if (t137) {
                                void * t138 = gm_l0;
                                gm_t88rcucg1b7uk t139 = gm_l8;
                                void * t140 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t141, gm_srcmeaag4q4qrjl, 578, 53);
                                gm_b16_8 t142 = GM_LD(gm_b16_8, (((uint8_t *)t140) + (uintptr_t)((uint64_t)0ULL) * 16));
                                gm_b16_8 t143 = gm_f_safe_slice_ptr_ts9m8if_sso7d0d((void *)NULL, cx, NULL, t138, t139, t142);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l16 = t143;
                                void * t144 = gm_l0;
                                gm_t88rcucg1b7uk t145 = gm_l8;
                                void * t146 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t147, gm_srcmeaag4q4qrjl, 579, 53);
                                gm_b16_8 t148 = GM_LD(gm_b16_8, (((uint8_t *)t146) + (uintptr_t)((uint64_t)0ULL) * 16));
                                gm_b16_8 t149 = gm_f_safe_slice_len_tr8o01v_sso7d0d((void *)NULL, cx, NULL, t144, t145, t148);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l17 = t149;
                                void * t150 = gm_l0;
                                uint32_t t151 = gm_f_fresh_5kokjmg(t150);
                                gm_l18 = t151;
                                void * t152 = gm_l0;
                                uint32_t t153 = gm_l18;
                                gm_b16_8 t154 = gm_l16;
                                uint32_t t155 = gm_l18;
                                gm_b16_8 t156 = gm_l17;
                                uint32_t t157 = gm_l18;
                                uint32_t t158 = gm_l18;
                                uint32_t t159 = gm_l18;
                                gm_tm2hqcnc71t1h t160;
                                GM_ST(uint32_t, (uint8_t *)&t160 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t160 + 28, 0);
                                GM_ST(uint32_t, (uint8_t *)&t160 + 60, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t160 + 0), t153);
                                GM_ST(gm_b16_8, ((uint8_t *)&t160 + 8), t154);
                                GM_ST(uint32_t, ((uint8_t *)&t160 + 24), t155);
                                GM_ST(gm_b16_8, ((uint8_t *)&t160 + 32), t156);
                                GM_ST(uint32_t, ((uint8_t *)&t160 + 48), t157);
                                GM_ST(uint32_t, ((uint8_t *)&t160 + 52), t158);
                                GM_ST(uint32_t, ((uint8_t *)&t160 + 56), t159);
                                gm_b0_1 t161 = gm_f_linef_kofe71a_sso7d0d((void *)NULL, cx, NULL, t152, &t160);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t162 = gm_l0;
                                gm_b16_8 t163;
                                GM_ST(void *, (uint8_t *)&t163, (void *)(gm_smms0tkjusago));
                                GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(23));
                                gm_b0_1 t164 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t162, t163);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t165 = gm_l0;
                                uint32_t t166 = gm_l18;
                                uint32_t t167 = gm_l18;
                                gm_tcc1rq4n1avb2 t168;
                                GM_ST(uint32_t, ((uint8_t *)&t168 + 0), t166);
                                GM_ST(uint32_t, ((uint8_t *)&t168 + 4), t167);
                                gm_b0_1 t169 = gm_f_linef_r7l9v9r_sso7d0d((void *)NULL, cx, NULL, t165, t168);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t170 = gm_l0;
                                gm_b16_8 t171;
                                GM_ST(void *, (uint8_t *)&t171, (void *)(gm_su2c9m69n1vjb));
                                GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(30));
                                gm_b0_1 t172 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t170, t171);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t173 = gm_l0;
                                void * t174 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t175, gm_srcmeaag4q4qrjl, 586, 127);
                                gm_b16_8 t176 = GM_LD(gm_b16_8, (((uint8_t *)t174) + (uintptr_t)((uint64_t)0ULL) * 16));
                                void * t177 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t178)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t178, gm_srcmeaag4q4qrjl, 586, 136);
                                gm_b16_8 t179 = GM_LD(gm_b16_8, (((uint8_t *)t177) + (uintptr_t)((uint64_t)0ULL) * 16));
                                uint64_t t180 = gm_l7;
                                gm_tftksr4op114e t181;
                                GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t176);
                                GM_ST(gm_b16_8, ((uint8_t *)&t181 + 16), t179);
                                GM_ST(uint64_t, ((uint8_t *)&t181 + 32), t180);
                                gm_b0_1 t182 = gm_f_linef_3fol08t_sso7d0d((void *)NULL, cx, NULL, t173, &t181);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t183 = gm_l0;
                            void * t184 = GM_LD(void *, ((uint8_t *)t183));
                            uint8_t t185 = GM_LD(uint8_t, ((((uint8_t *)t184) + 1240) + 2));
                            if (t185) {
                                void * t186 = gm_l0;
                                gm_t88rcucg1b7uk t187 = gm_l8;
                                gm_b16_8 t188;
                                GM_ST(void *, (uint8_t *)&t188, (void *)(gm_sc4r4l9k6f577));
                                GM_ST(uintptr_t, (uint8_t *)&t188 + 8, (uintptr_t)(2));
                                gm_b16_8 t189;
                                GM_ST(void *, (uint8_t *)&t189, (void *)(gm_s3jl3afv8nlvv));
                                GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(3));
                                gm_b16_8 t190 = gm_f_safe_make_slice_taas3q7_sso7d0d((void *)NULL, cx, NULL, t186, t187, t188, t189);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l19 = t190;
                            } else {
                                void * t191 = gm_l0;
                                gm_t88rcucg1b7uk t192 = gm_l8;
                                gm_b16_8 t193;
                                GM_ST(void *, (uint8_t *)&t193, (void *)(gm_sc4r4l9k6f577));
                                GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(2));
                                gm_b16_8 t194;
                                GM_ST(void *, (uint8_t *)&t194, (void *)(gm_s3jl3afv8nlvv));
                                GM_ST(uintptr_t, (uint8_t *)&t194 + 8, (uintptr_t)(3));
                                gm_b16_8 t195 = gm_f_make_slice_sa50efe_sso7d0d((void *)NULL, cx, NULL, t191, t192, t193, t194);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l19 = t195;
                            }
                            void * t196 = gm_l0;
                            gm_t88rcucg1b7uk t197 = gm_l5;
                            gm_b16_8 t198 = gm_l19;
                            gm_b16_8 t199 = gm_f_make_some_9aqq928_sso7d0d((void *)NULL, cx, NULL, t196, t197, t198);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l20 = t199;
                            void * t200 = gm_l0;
                            gm_t88rcucg1b7uk t201 = gm_l5;
                            gm_b16_8 t202 = gm_f_make_none_v2s8s0l_sso7d0d((void *)NULL, cx, NULL, t200, t201);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l21 = t202;
                            {
                                void * t203 = gm_l0;
                                gm_b16_8 t204 = gm_l20;
                                gm_b16_8 t205 = gm_l21;
                                gm_t6j6smj7qoctu t206;
                                GM_ST(gm_b16_8, ((uint8_t *)&t206 + 0), t204);
                                GM_ST(gm_b16_8, ((uint8_t *)&t206 + 16), t205);
                                gm_th2lqbo77pvsc t207 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
                                gm_b16_8 t208 = gm_f_format_g55p0hj_sso7d0d((void *)NULL, cx, NULL, &t206);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t209 = GM_LD(gm_b16_8, ((uint8_t *)&t208));
                                gm_b0_1 t210 = gm_f_calls_native_set_iq1d80t_sso7d0d((void *)NULL, cx, NULL, t203, &t207, t209);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                memset(&gm_l27, 0, sizeof gm_l27);
                                ((uint8_t *)&gm_l27)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l27 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            void * t211 = gm_l0;
                            void * t212 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t213)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t213, gm_srcmeaag4q4qrjl, 594, 56);
                            gm_b16_8 t214 = GM_LD(gm_b16_8, (((uint8_t *)t212) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_tnpifv20irnph t215;
                            GM_ST(gm_b16_8, ((uint8_t *)&t215 + 0), t214);
                            gm_b0_1 t216 = gm_f_linef_i03em5a_sso7d0d((void *)NULL, cx, NULL, t211, t215);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t217 = gm_l0;
                            gm_b16_8 t218;
                            GM_ST(void *, (uint8_t *)&t218, (void *)(gm_s04qus0luoga5));
                            GM_ST(uintptr_t, (uint8_t *)&t218 + 8, (uintptr_t)(4));
                            gm_b16_8 t219;
                            GM_ST(void *, (uint8_t *)&t219, (void *)(gm_sicgmpca63jln));
                            GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(1));
                            gm_b16_8 t220;
                            GM_ST(void *, (uint8_t *)&t220, (void *)(gm_svubtddeidu1d));
                            GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(1));
                            gm_t9qkh0rsooc8d t221;
                            GM_ST(uint8_t, ((uint8_t *)&t221 + 0), ((uint8_t)3ULL));
                            gm_b0_1 t222 = gm_f_start_exit_m57dnn5_sso7d0d((void *)NULL, cx, NULL, t217, t221, t218, t219, t220);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memset(&gm_l27, 0, sizeof gm_l27);
                            ((uint8_t *)&gm_l27)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l27 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb3;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 564, 9);
                    }
gm_lb3:;
                    memmove(((uint8_t *)&gm_l25), ((uint8_t *)&gm_l27), 40);
                }
            }
            {
                memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l25), 40);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l22), 40);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_native_terminal_uq2eptv(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_native_terminal_uq2eptv F;
    void * gm_l0; /* fg */
    uint32_t gm_l1; /* fd */
    gm_t88rcucg1b7uk gm_l2; /* ret */
    gm_t88rcucg1b7uk gm_l3; /* inner */
    uint32_t gm_l4; /* k */
    gm_b16_8 gm_l5; /* b */
    gm_b16_8 gm_l6; /* offs */
    uint64_t gm_l7; /* tag */
    GM_STACK_CHECK(&F, 690u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    gm_b16_8 gm_l10;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = GM_LD(void *, ((uint8_t *)t4));
                void * t6 = (void *)(((uint8_t *)t5) + 8);
                gm_t88rcucg1b7uk t7 = gm_l2;
                gm_f_kind_ghvav22((void *)&gm_l9, t6, GM_CONV(gm_csguankko4lmhd, t7));
            }
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)13ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l9) + 8));
            gm_l3 = t10;
            void * t11 = gm_l0;
            uint32_t t12 = gm_f_fresh_5kokjmg(t11);
            gm_l4 = t12;
            void * t13 = gm_l0;
            uint32_t t14 = gm_l4;
            uint32_t t15 = gm_l1;
            gm_tcc1rq4n1avb2 t16;
            GM_ST(uint32_t, ((uint8_t *)&t16 + 0), t14);
            GM_ST(uint32_t, ((uint8_t *)&t16 + 4), t15);
            gm_b0_1 t17 = gm_f_linef_054n00d((void *)NULL, cx, NULL, t13, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t18 = gm_l0;
            gm_t88rcucg1b7uk t19 = gm_l2;
            gm_b16_8 t20 = gm_f_blob_d5apnrc((void *)NULL, cx, NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t20;
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, ((uint8_t *)t21));
            void * t23 = (void *)(((uint8_t *)t22) + 8);
            gm_t88rcucg1b7uk t24 = gm_l3;
            gm_b16_8 t25 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t23, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t25;
            void * t26 = gm_l0;
            void * t27 = GM_LD(void *, ((uint8_t *)t26));
            void * t28 = (void *)(((uint8_t *)t27) + 8);
            gm_t88rcucg1b7uk t29 = gm_l2;
            gm_b16_8 t30 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t30;
            void * t31 = GM_LD(void *, ((uint8_t *)&gm_l10));
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t32, gm_srcmeaag4q4qrjl, 534, 12);
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t31) + (uintptr_t)((uint64_t)1ULL) * 8));
            gm_l7 = t33;
            void * t34 = gm_l0;
            uint32_t t35 = gm_l4;
            gm_t88rcucg1b7uk t36;
            GM_ST(uint32_t, ((uint8_t *)&t36 + 0), t35);
            gm_b0_1 t37 = gm_f_linef_cehdag9((void *)NULL, cx, NULL, t34, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t38 = gm_l0;
                gm_b16_8 t39 = gm_l5;
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t41, gm_srcmeaag4q4qrjl, 536, 86);
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)t40) + (uintptr_t)((uint64_t)0ULL) * 8));
                uint32_t t43 = gm_l4;
                gm_t2uvipuorh8ng t44;
                GM_ST(uint32_t, (uint8_t *)&t44 + 28, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t39);
                GM_ST(uint64_t, ((uint8_t *)&t44 + 16), t42);
                GM_ST(uint32_t, ((uint8_t *)&t44 + 24), t43);
                gm_b0_1 t45 = gm_f_linef_pbofp1r((void *)NULL, cx, NULL, t38, &t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t46 = gm_l0;
                gm_b16_8 t47 = gm_l5;
                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t49, gm_srcmeaag4q4qrjl, 537, 78);
                uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)t48) + (uintptr_t)((uint64_t)1ULL) * 8));
                uint32_t t51 = gm_l4;
                gm_t2uvipuorh8ng t52;
                GM_ST(uint32_t, (uint8_t *)&t52 + 28, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t52 + 0), t47);
                GM_ST(uint64_t, ((uint8_t *)&t52 + 16), t50);
                GM_ST(uint32_t, ((uint8_t *)&t52 + 24), t51);
                gm_b0_1 t53 = gm_f_linef_i003f3i((void *)NULL, cx, NULL, t46, &t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t54 = gm_l0;
                gm_b16_8 t55 = gm_l5;
                uint64_t t56 = gm_l7;
                gm_t3877pk7lv748 t57;
                GM_ST(gm_b16_8, ((uint8_t *)&t57 + 0), t55);
                GM_ST(uint64_t, ((uint8_t *)&t57 + 16), t56);
                gm_b0_1 t58 = gm_f_linef_ifns83k((void *)NULL, cx, NULL, t54, &t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t59 = gm_l0;
            gm_b16_8 t60;
            GM_ST(void *, (uint8_t *)&t60, (void *)(gm_s2cuflhqkkuaq));
            GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(1));
            gm_b0_1 t61 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t59, t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t62 = gm_l5;
            gm_l8 = t62;
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("reached `@unreachable()`", gm_srcmeaag4q4qrjl, 529, 47);
        gm_l8 = GM_ZERO(gm_b16_8);
    }
gm_lb1:;
    gm_b16_8 t63 = gm_l8;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_native_terminal_uq2eptv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_native_terminal_uq2eptv F;
    void * gm_l0; /* fg */
    uint32_t gm_l1; /* fd */
    gm_t88rcucg1b7uk gm_l2; /* ret */
    gm_t88rcucg1b7uk gm_l3; /* inner */
    uint32_t gm_l4; /* k */
    gm_b16_8 gm_l5; /* b */
    gm_b16_8 gm_l6; /* offs */
    uint64_t gm_l7; /* tag */
    GM_STACK_CHECK(&F, 690u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    gm_b16_8 gm_l10;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = GM_LD(void *, ((uint8_t *)t4));
                void * t6 = (void *)(((uint8_t *)t5) + 8);
                gm_t88rcucg1b7uk t7 = gm_l2;
                gm_f_kind_ghvav22((void *)&gm_l9, t6, GM_CONV(gm_csguankko4lmhd, t7));
            }
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)13ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l9) + 8));
            gm_l3 = t10;
            void * t11 = gm_l0;
            uint32_t t12 = gm_f_fresh_5kokjmg(t11);
            gm_l4 = t12;
            void * t13 = gm_l0;
            uint32_t t14 = gm_l4;
            uint32_t t15 = gm_l1;
            gm_tcc1rq4n1avb2 t16;
            GM_ST(uint32_t, ((uint8_t *)&t16 + 0), t14);
            GM_ST(uint32_t, ((uint8_t *)&t16 + 4), t15);
            gm_b0_1 t17 = gm_f_linef_054n00d_sso7d0d((void *)NULL, cx, NULL, t13, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t18 = gm_l0;
            gm_t88rcucg1b7uk t19 = gm_l2;
            gm_b16_8 t20 = gm_f_blob_d5apnrc_sso7d0d((void *)NULL, cx, NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t20;
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, ((uint8_t *)t21));
            void * t23 = (void *)(((uint8_t *)t22) + 8);
            gm_t88rcucg1b7uk t24 = gm_l3;
            gm_b16_8 t25 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t23, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t25;
            void * t26 = gm_l0;
            void * t27 = GM_LD(void *, ((uint8_t *)t26));
            void * t28 = (void *)(((uint8_t *)t27) + 8);
            gm_t88rcucg1b7uk t29 = gm_l2;
            gm_b16_8 t30 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t30;
            void * t31 = GM_LD(void *, ((uint8_t *)&gm_l10));
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t32, gm_srcmeaag4q4qrjl, 534, 12);
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t31) + (uintptr_t)((uint64_t)1ULL) * 8));
            gm_l7 = t33;
            void * t34 = gm_l0;
            uint32_t t35 = gm_l4;
            gm_t88rcucg1b7uk t36;
            GM_ST(uint32_t, ((uint8_t *)&t36 + 0), t35);
            gm_b0_1 t37 = gm_f_linef_cehdag9_sso7d0d((void *)NULL, cx, NULL, t34, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t38 = gm_l0;
                gm_b16_8 t39 = gm_l5;
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t41, gm_srcmeaag4q4qrjl, 536, 86);
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)t40) + (uintptr_t)((uint64_t)0ULL) * 8));
                uint32_t t43 = gm_l4;
                gm_t2uvipuorh8ng t44;
                GM_ST(uint32_t, (uint8_t *)&t44 + 28, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t39);
                GM_ST(uint64_t, ((uint8_t *)&t44 + 16), t42);
                GM_ST(uint32_t, ((uint8_t *)&t44 + 24), t43);
                gm_b0_1 t45 = gm_f_linef_pbofp1r_sso7d0d((void *)NULL, cx, NULL, t38, &t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t46 = gm_l0;
                gm_b16_8 t47 = gm_l5;
                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t49, gm_srcmeaag4q4qrjl, 537, 78);
                uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)t48) + (uintptr_t)((uint64_t)1ULL) * 8));
                uint32_t t51 = gm_l4;
                gm_t2uvipuorh8ng t52;
                GM_ST(uint32_t, (uint8_t *)&t52 + 28, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t52 + 0), t47);
                GM_ST(uint64_t, ((uint8_t *)&t52 + 16), t50);
                GM_ST(uint32_t, ((uint8_t *)&t52 + 24), t51);
                gm_b0_1 t53 = gm_f_linef_i003f3i_sso7d0d((void *)NULL, cx, NULL, t46, &t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t54 = gm_l0;
                gm_b16_8 t55 = gm_l5;
                uint64_t t56 = gm_l7;
                gm_t3877pk7lv748 t57;
                GM_ST(gm_b16_8, ((uint8_t *)&t57 + 0), t55);
                GM_ST(uint64_t, ((uint8_t *)&t57 + 16), t56);
                gm_b0_1 t58 = gm_f_linef_ifns83k_sso7d0d((void *)NULL, cx, NULL, t54, &t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t59 = gm_l0;
            gm_b16_8 t60;
            GM_ST(void *, (uint8_t *)&t60, (void *)(gm_s2cuflhqkkuaq));
            GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(1));
            gm_b0_1 t61 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t59, t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t62 = gm_l5;
            gm_l8 = t62;
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("reached `@unreachable()`", gm_srcmeaag4q4qrjl, 529, 47);
        gm_l8 = GM_ZERO(gm_b16_8);
    }
gm_lb1:;
    gm_b16_8 t63 = gm_l8;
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_out_call_uj833o2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_out_call_uj833o2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_out_stub_ils4a69(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5) {
    struct gm_fr_out_stub_ils4a69 F;
    void * gm_l0; /* fg */
    void * gm_l1; /* effect_ */
    uint32_t gm_l2; /* id */
    uint32_t gm_l3; /* op */
    gm_b16_8 gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* ret */
    gm_tk8ebsa8coi4p gm_l6; /* amb */
    gm_b16_8 gm_l7; /* writer */
    gm_b16_8 gm_l8; /* fp */
    gm_b16_8 gm_l9; /* pt */
    uint64_t gm_l10; /* p */
    gm_b16_8 gm_l11; /* name */
    gm_b16_8 gm_l12; /* key */
    gm_b16_8 gm_l13; /* f */
    gm_b16_8 gm_l14; /* f */
    gm_b16_8 gm_l15; /* sig */
    uint64_t gm_l16; /* w */
    GM_STACK_CHECK(&F, 1659u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    gm_th2lqbo77pvsc gm_l20;
    {
        void * t4 = gm_l0;
        void * t5 = GM_LD(void *, ((uint8_t *)t4));
        void * t6 = GM_LD(void *, ((uint8_t *)t5));
        memmove(((uint8_t *)&gm_l6), (((uint8_t *)t6) + 48), 32);
    }
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(0));
    gm_l7 = t7;
    gm_t9805qtonbsag t8 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&gm_l6));
    void * t9 = gm_l1;
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)t9));
    gm_t9805qtonbsag t11;
    GM_ST(uint8_t, (uint8_t *)&t11 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t11 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t11), t10);
    ((uint8_t *)&t11)[4] = 1;
    uint8_t t12 = (gm_eqkricceou4u(((uint8_t *)&t8), ((uint8_t *)&t11)));
    if (t12) {
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s9u3cqhrfmcru));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(12));
        gm_l7 = t13;
    } else {
        gm_t9805qtonbsag t14 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l6) + 8));
        void * t15 = gm_l1;
        uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)t15));
        gm_t9805qtonbsag t17;
        GM_ST(uint8_t, (uint8_t *)&t17 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t17 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t17), t16);
        ((uint8_t *)&t17)[4] = 1;
        uint8_t t18 = (gm_eqkricceou4u(((uint8_t *)&t14), ((uint8_t *)&t17)));
        if (t18) {
            gm_b16_8 t19;
            GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sqi7tb51umq69));
            GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(12));
            gm_l7 = t19;
        } else {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
    }
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_t88rcucg1b7uk t23 = gm_l5;
    uint8_t t24 = gm_f_is_unit_17uennd(t22, GM_CONV(gm_csguankko4lmhd, t23));
    uint8_t t25 = (uint8_t)!t24;
    if (t25) {
        gm_l19 = ((uint8_t)1);
    } else {
        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t27 = (!(t26 == ((uint64_t)1ULL)));
        gm_l19 = t27;
    }
    uint8_t t28 = gm_l19;
    if (t28) {
        gm_l18 = ((uint8_t)1);
    } else {
        void * t29 = gm_l0;
        void * t30 = GM_LD(void *, ((uint8_t *)t29));
        void * t31 = (void *)(((uint8_t *)t30) + 8);
        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t33, gm_srcmeaag4q4qrjl, 390, 71);
        gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t32) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint8_t t35 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t31, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t35;
    }
    uint8_t t36 = gm_l18;
    if (t36) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t37 = gm_l0;
        void * t38 = GM_LD(void *, ((uint8_t *)t37));
        void * t39 = GM_LD(void *, ((uint8_t *)t38));
        void * t40 = gm_l1;
        uint32_t t41 = GM_LD(uint32_t, ((uint8_t *)t40));
        uint32_t t42 = gm_l3;
        uint8_t t43 = gm_f_is_ctl_j1i86ke(t39, t41, t42);
        gm_l17 = t43;
    }
    uint8_t t44 = gm_l17;
    if (t44) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t45 = gm_l0;
    gm_t88rcucg1b7uk t46 = gm_l5;
    gm_b16_8 t47 = gm_l4;
    gm_b16_8 t48 = gm_f_fn_ptr_type_f9efs3c((void *)NULL, cx, NULL, t45, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t48;
    void * t49 = gm_l0;
    void * t50 = GM_LD(void *, ((uint8_t *)t49));
    void * t51 = (void *)(((uint8_t *)t50) + 8);
    void * t52 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t53, gm_srcmeaag4q4qrjl, 394, 29);
    gm_t88rcucg1b7uk t54 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t52) + (uintptr_t)((uint64_t)0ULL) * 4));
    gm_b16_8 t55 = gm_f_param_cty_e8tvhrm((void *)NULL, cx, NULL, t51, t54);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t55;
    void * t56 = gm_l0;
    uint64_t t57 = gm_f_ptr_bytes_eocneng(t56);
    gm_l10 = t57;
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    void * t60 = GM_LD(void *, ((uint8_t *)t59));
    void * t61 = GM_LD(void *, ((uint8_t *)t60));
    void * t62 = (void *)(((uint8_t *)t61) + 8);
    void * t63 = gm_l1;
    uint32_t t64 = GM_LD(uint32_t, ((uint8_t *)t63));
    gm_b16_8 t65 = gm_f_effect_name_prpp0ip(t62, t64);
    gm_l11 = t65;
    {
        uint32_t t66 = gm_l2;
        uint32_t t67 = gm_l3;
        gm_b16_8 t68 = gm_l7;
        gm_b16_8 t69 = gm_l9;
        gm_tgat3d8836orb t70;
        GM_ST(uint32_t, ((uint8_t *)&t70 + 0), t66);
        GM_ST(uint32_t, ((uint8_t *)&t70 + 4), t67);
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 8), t68);
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 24), t69);
        gm_b16_8 t71 = gm_f_format_nivudut((void *)NULL, cx, NULL, &t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t71;
    }
    {
        {
            {
                void * t72 = gm_l0;
                void * t73 = GM_LD(void *, ((uint8_t *)t72));
                void * t74 = (void *)(((uint8_t *)t73) + 1328);
                gm_b16_8 t75 = gm_l12;
                gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                gm_f_get_e3joqcc((void *)&gm_l20, t74, t76);
            }
            uint8_t t77 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
            if (!t77) {
                goto gm_lb2;
            }
            gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
            gm_l13 = t78;
            {
                gm_b16_8 t79 = gm_l13;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t79);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t80 = gm_l0;
    void * t81 = GM_LD(void *, ((uint8_t *)t80));
    void * t82 = (void *)(((uint8_t *)t81) + 1392);
    gm_b16_8 t83;
    GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sl8of2tnl835f));
    GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(5));
    gm_b16_8 t84 = gm_l12;
    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
    gm_b16_8 t86 = gm_f_keyed_h72lrop((void *)NULL, cx, NULL, t82, t83, t85);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t86;
    void * t87 = gm_l0;
    void * t88 = GM_LD(void *, ((uint8_t *)t87));
    void * t89 = (void *)(((uint8_t *)t88) + 1328);
    gm_b16_8 t90 = gm_l12;
    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
    gm_b16_8 t92 = gm_l14;
    gm_b0_1 t93 = gm_f_put_7shfu9u((void *)NULL, cx, NULL, t89, t91, t92);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t94 = gm_l14;
        gm_b16_8 t95 = gm_l9;
        gm_t6j6smj7qoctu t96;
        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t94);
        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 16), t95);
        gm_b16_8 t97 = gm_f_format_3o89hhj((void *)NULL, cx, NULL, &t96);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t97;
    }
    void * t98 = gm_l0;
    void * t99 = GM_LD(void *, ((uint8_t *)t98));
    void * t100 = (void *)(((uint8_t *)t99) + 2200);
    gm_b16_8 t101 = gm_l15;
    gm_tnpifv20irnph t102;
    GM_ST(gm_b16_8, ((uint8_t *)&t102 + 0), t101);
    gm_b0_1 t103 = gm_f_write_vp4v8ut((void *)NULL, cx, NULL, t100, t102);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t104 = gm_l0;
    void * t105 = GM_LD(void *, ((uint8_t *)t104));
    uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t105) + 1240) + 2));
    if (t106) {
        void * t107 = gm_l0;
        void * t108 = GM_LD(void *, ((uint8_t *)t107));
        void * t109 = (void *)(((uint8_t *)t108) + 8);
        void * t110 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t111, gm_srcmeaag4q4qrjl, 404, 36);
        gm_t88rcucg1b7uk t112 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t110) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint64_t t113 = gm_f_safe_sb_words_m802ahi((void *)NULL, cx, NULL, t109, t112);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t113;
        void * t114 = gm_l0;
        void * t115 = GM_LD(void *, ((uint8_t *)t114));
        void * t116 = (void *)((((uint8_t *)t115) + 2200) + 40);
        gm_b16_8 t117 = gm_l15;
        uint32_t t118 = gm_l2;
        gm_b16_8 t119 = gm_l11;
        uint64_t t120 = gm_l16;
        uint64_t t121 = gm_l10;
        gm_b16_8 t122 = gm_l7;
        gm_b16_8 t123 = gm_l8;
        uint32_t t124 = gm_l3;
        gm_thrf53cmdgq59 t125;
        GM_ST(uint32_t, (uint8_t *)&t125 + 20, 0);
        GM_ST(uint32_t, (uint8_t *)&t125 + 92, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t125 + 0), t117);
        GM_ST(uint32_t, ((uint8_t *)&t125 + 16), t118);
        GM_ST(gm_b16_8, ((uint8_t *)&t125 + 24), t119);
        GM_ST(uint64_t, ((uint8_t *)&t125 + 40), t120);
        GM_ST(uint64_t, ((uint8_t *)&t125 + 48), t121);
        GM_ST(gm_b16_8, ((uint8_t *)&t125 + 56), t122);
        GM_ST(gm_b16_8, ((uint8_t *)&t125 + 72), t123);
        GM_ST(uint32_t, ((uint8_t *)&t125 + 88), t124);
        gm_b0_1 t126 = gm_f_write_3en7qlk((void *)NULL, cx, NULL, t116, &t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t127 = gm_l0;
        void * t128 = GM_LD(void *, ((uint8_t *)t127));
        void * t129 = (void *)((((uint8_t *)t128) + 2200) + 40);
        gm_b16_8 t130 = gm_l15;
        uint32_t t131 = gm_l2;
        gm_b16_8 t132 = gm_l11;
        gm_b16_8 t133 = gm_l7;
        uint64_t t134 = gm_l10;
        gm_b16_8 t135 = gm_l8;
        uint32_t t136 = gm_l3;
        gm_tobu7tlrkigeq t137;
        GM_ST(uint32_t, (uint8_t *)&t137 + 20, 0);
        GM_ST(uint32_t, (uint8_t *)&t137 + 84, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t137 + 0), t130);
        GM_ST(uint32_t, ((uint8_t *)&t137 + 16), t131);
        GM_ST(gm_b16_8, ((uint8_t *)&t137 + 24), t132);
        GM_ST(gm_b16_8, ((uint8_t *)&t137 + 40), t133);
        GM_ST(uint64_t, ((uint8_t *)&t137 + 56), t134);
        GM_ST(gm_b16_8, ((uint8_t *)&t137 + 64), t135);
        GM_ST(uint32_t, ((uint8_t *)&t137 + 80), t136);
        gm_b0_1 t138 = gm_f_write_mv65o15((void *)NULL, cx, NULL, t129, &t137);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t139 = gm_l14;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t139);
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
__attribute__((aligned(4))) void gm_f_out_stub_ils4a69_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5) {
    struct gm_fr_out_stub_ils4a69 F;
    void * gm_l0; /* fg */
    void * gm_l1; /* effect_ */
    uint32_t gm_l2; /* id */
    uint32_t gm_l3; /* op */
    gm_b16_8 gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* ret */
    gm_tk8ebsa8coi4p gm_l6; /* amb */
    gm_b16_8 gm_l7; /* writer */
    gm_b16_8 gm_l8; /* fp */
    gm_b16_8 gm_l9; /* pt */
    uint64_t gm_l10; /* p */
    gm_b16_8 gm_l11; /* name */
    gm_b16_8 gm_l12; /* key */
    gm_b16_8 gm_l13; /* f */
    gm_b16_8 gm_l14; /* f */
    gm_b16_8 gm_l15; /* sig */
    uint64_t gm_l16; /* w */
    GM_STACK_CHECK(&F, 1659u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    gm_th2lqbo77pvsc gm_l20;
    {
        void * t4 = gm_l0;
        void * t5 = GM_LD(void *, ((uint8_t *)t4));
        void * t6 = GM_LD(void *, ((uint8_t *)t5));
        memmove(((uint8_t *)&gm_l6), (((uint8_t *)t6) + 48), 32);
    }
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(0));
    gm_l7 = t7;
    gm_t9805qtonbsag t8 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&gm_l6));
    void * t9 = gm_l1;
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)t9));
    gm_t9805qtonbsag t11;
    GM_ST(uint8_t, (uint8_t *)&t11 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t11 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t11), t10);
    ((uint8_t *)&t11)[4] = 1;
    uint8_t t12 = (gm_eqkricceou4u(((uint8_t *)&t8), ((uint8_t *)&t11)));
    if (t12) {
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s9u3cqhrfmcru));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(12));
        gm_l7 = t13;
    } else {
        gm_t9805qtonbsag t14 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l6) + 8));
        void * t15 = gm_l1;
        uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)t15));
        gm_t9805qtonbsag t17;
        GM_ST(uint8_t, (uint8_t *)&t17 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t17 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t17), t16);
        ((uint8_t *)&t17)[4] = 1;
        uint8_t t18 = (gm_eqkricceou4u(((uint8_t *)&t14), ((uint8_t *)&t17)));
        if (t18) {
            gm_b16_8 t19;
            GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sqi7tb51umq69));
            GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(12));
            gm_l7 = t19;
        } else {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
    }
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_t88rcucg1b7uk t23 = gm_l5;
    uint8_t t24 = gm_f_is_unit_17uennd(t22, GM_CONV(gm_csguankko4lmhd, t23));
    uint8_t t25 = (uint8_t)!t24;
    if (t25) {
        gm_l19 = ((uint8_t)1);
    } else {
        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t27 = (!(t26 == ((uint64_t)1ULL)));
        gm_l19 = t27;
    }
    uint8_t t28 = gm_l19;
    if (t28) {
        gm_l18 = ((uint8_t)1);
    } else {
        void * t29 = gm_l0;
        void * t30 = GM_LD(void *, ((uint8_t *)t29));
        void * t31 = (void *)(((uint8_t *)t30) + 8);
        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t33, gm_srcmeaag4q4qrjl, 390, 71);
        gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t32) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint8_t t35 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t31, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t35;
    }
    uint8_t t36 = gm_l18;
    if (t36) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t37 = gm_l0;
        void * t38 = GM_LD(void *, ((uint8_t *)t37));
        void * t39 = GM_LD(void *, ((uint8_t *)t38));
        void * t40 = gm_l1;
        uint32_t t41 = GM_LD(uint32_t, ((uint8_t *)t40));
        uint32_t t42 = gm_l3;
        uint8_t t43 = gm_f_is_ctl_j1i86ke(t39, t41, t42);
        gm_l17 = t43;
    }
    uint8_t t44 = gm_l17;
    if (t44) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t45 = gm_l0;
    gm_t88rcucg1b7uk t46 = gm_l5;
    gm_b16_8 t47 = gm_l4;
    gm_b16_8 t48 = gm_f_fn_ptr_type_f9efs3c_sso7d0d((void *)NULL, cx, NULL, t45, t46, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t48;
    void * t49 = gm_l0;
    void * t50 = GM_LD(void *, ((uint8_t *)t49));
    void * t51 = (void *)(((uint8_t *)t50) + 8);
    void * t52 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t53, gm_srcmeaag4q4qrjl, 394, 29);
    gm_t88rcucg1b7uk t54 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t52) + (uintptr_t)((uint64_t)0ULL) * 4));
    gm_b16_8 t55 = gm_f_param_cty_e8tvhrm_sso7d0d((void *)NULL, cx, NULL, t51, t54);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t55;
    void * t56 = gm_l0;
    uint64_t t57 = gm_f_ptr_bytes_eocneng(t56);
    gm_l10 = t57;
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    void * t60 = GM_LD(void *, ((uint8_t *)t59));
    void * t61 = GM_LD(void *, ((uint8_t *)t60));
    void * t62 = (void *)(((uint8_t *)t61) + 8);
    void * t63 = gm_l1;
    uint32_t t64 = GM_LD(uint32_t, ((uint8_t *)t63));
    gm_b16_8 t65 = gm_f_effect_name_prpp0ip(t62, t64);
    gm_l11 = t65;
    {
        uint32_t t66 = gm_l2;
        uint32_t t67 = gm_l3;
        gm_b16_8 t68 = gm_l7;
        gm_b16_8 t69 = gm_l9;
        gm_tgat3d8836orb t70;
        GM_ST(uint32_t, ((uint8_t *)&t70 + 0), t66);
        GM_ST(uint32_t, ((uint8_t *)&t70 + 4), t67);
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 8), t68);
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 24), t69);
        gm_b16_8 t71 = gm_f_format_nivudut_sso7d0d((void *)NULL, cx, NULL, &t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t71;
    }
    {
        {
            {
                void * t72 = gm_l0;
                void * t73 = GM_LD(void *, ((uint8_t *)t72));
                void * t74 = (void *)(((uint8_t *)t73) + 1328);
                gm_b16_8 t75 = gm_l12;
                gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                gm_f_get_e3joqcc((void *)&gm_l20, t74, t76);
            }
            uint8_t t77 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
            if (!t77) {
                goto gm_lb2;
            }
            gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
            gm_l13 = t78;
            {
                gm_b16_8 t79 = gm_l13;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t79);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t80 = gm_l0;
    void * t81 = GM_LD(void *, ((uint8_t *)t80));
    void * t82 = (void *)(((uint8_t *)t81) + 1392);
    gm_b16_8 t83;
    GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sl8of2tnl835f));
    GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(5));
    gm_b16_8 t84 = gm_l12;
    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
    gm_b16_8 t86 = gm_f_keyed_h72lrop_sso7d0d((void *)NULL, cx, NULL, t82, t83, t85);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t86;
    void * t87 = gm_l0;
    void * t88 = GM_LD(void *, ((uint8_t *)t87));
    void * t89 = (void *)(((uint8_t *)t88) + 1328);
    gm_b16_8 t90 = gm_l12;
    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
    gm_b16_8 t92 = gm_l14;
    gm_b0_1 t93 = gm_f_put_7shfu9u_sso7d0d((void *)NULL, cx, NULL, t89, t91, t92);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t94 = gm_l14;
        gm_b16_8 t95 = gm_l9;
        gm_t6j6smj7qoctu t96;
        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t94);
        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 16), t95);
        gm_b16_8 t97 = gm_f_format_3o89hhj_sso7d0d((void *)NULL, cx, NULL, &t96);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t97;
    }
    void * t98 = gm_l0;
    void * t99 = GM_LD(void *, ((uint8_t *)t98));
    void * t100 = (void *)(((uint8_t *)t99) + 2200);
    gm_b16_8 t101 = gm_l15;
    gm_tnpifv20irnph t102;
    GM_ST(gm_b16_8, ((uint8_t *)&t102 + 0), t101);
    gm_b0_1 t103 = gm_f_write_vp4v8ut_sso7d0d((void *)NULL, cx, NULL, t100, t102);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t104 = gm_l0;
    void * t105 = GM_LD(void *, ((uint8_t *)t104));
    uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t105) + 1240) + 2));
    if (t106) {
        void * t107 = gm_l0;
        void * t108 = GM_LD(void *, ((uint8_t *)t107));
        void * t109 = (void *)(((uint8_t *)t108) + 8);
        void * t110 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t111, gm_srcmeaag4q4qrjl, 404, 36);
        gm_t88rcucg1b7uk t112 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t110) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint64_t t113 = gm_f_safe_sb_words_m802ahi_sso7d0d((void *)NULL, cx, NULL, t109, t112);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t113;
        void * t114 = gm_l0;
        void * t115 = GM_LD(void *, ((uint8_t *)t114));
        void * t116 = (void *)((((uint8_t *)t115) + 2200) + 40);
        gm_b16_8 t117 = gm_l15;
        uint32_t t118 = gm_l2;
        gm_b16_8 t119 = gm_l11;
        uint64_t t120 = gm_l16;
        uint64_t t121 = gm_l10;
        gm_b16_8 t122 = gm_l7;
        gm_b16_8 t123 = gm_l8;
        uint32_t t124 = gm_l3;
        gm_thrf53cmdgq59 t125;
        GM_ST(uint32_t, (uint8_t *)&t125 + 20, 0);
        GM_ST(uint32_t, (uint8_t *)&t125 + 92, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t125 + 0), t117);
        GM_ST(uint32_t, ((uint8_t *)&t125 + 16), t118);
        GM_ST(gm_b16_8, ((uint8_t *)&t125 + 24), t119);
        GM_ST(uint64_t, ((uint8_t *)&t125 + 40), t120);
        GM_ST(uint64_t, ((uint8_t *)&t125 + 48), t121);
        GM_ST(gm_b16_8, ((uint8_t *)&t125 + 56), t122);
        GM_ST(gm_b16_8, ((uint8_t *)&t125 + 72), t123);
        GM_ST(uint32_t, ((uint8_t *)&t125 + 88), t124);
        gm_b0_1 t126 = gm_f_write_3en7qlk_sso7d0d((void *)NULL, cx, NULL, t116, &t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t127 = gm_l0;
        void * t128 = GM_LD(void *, ((uint8_t *)t127));
        void * t129 = (void *)((((uint8_t *)t128) + 2200) + 40);
        gm_b16_8 t130 = gm_l15;
        uint32_t t131 = gm_l2;
        gm_b16_8 t132 = gm_l11;
        gm_b16_8 t133 = gm_l7;
        uint64_t t134 = gm_l10;
        gm_b16_8 t135 = gm_l8;
        uint32_t t136 = gm_l3;
        gm_tobu7tlrkigeq t137;
        GM_ST(uint32_t, (uint8_t *)&t137 + 20, 0);
        GM_ST(uint32_t, (uint8_t *)&t137 + 84, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t137 + 0), t130);
        GM_ST(uint32_t, ((uint8_t *)&t137 + 16), t131);
        GM_ST(gm_b16_8, ((uint8_t *)&t137 + 24), t132);
        GM_ST(gm_b16_8, ((uint8_t *)&t137 + 40), t133);
        GM_ST(uint64_t, ((uint8_t *)&t137 + 56), t134);
        GM_ST(gm_b16_8, ((uint8_t *)&t137 + 64), t135);
        GM_ST(uint32_t, ((uint8_t *)&t137 + 80), t136);
        gm_b0_1 t138 = gm_f_write_mv65o15_sso7d0d((void *)NULL, cx, NULL, t129, &t137);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t139 = gm_l14;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t139);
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
__attribute__((aligned(4))) void gm_f_perform_t77ghfg(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3, gm_b16_8 a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6) {
    struct gm_fr_perform_t77ghfg F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* effect_ */
    uint32_t gm_l3; /* op */
    gm_b16_8 gm_l4; /* vals */
    gm_b16_8 gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* ret */
    uint32_t gm_l7; /* id */
    gm_b16_8 gm_l8; /* r */
    gm_b16_8 gm_l9; /* r */
    gm_b16_8 gm_l10; /* n */
    gm_b16_8 gm_l11; /* cx */
    gm_b16_8 gm_l12; /* loc */
    gm_b16_8 gm_l13; /* name */
    gm_th2lqbo77pvsc gm_l14; /* res */
    gm_b16_8 gm_l15; /* fp */
    gm_b16_8 gm_l16; /* args */
    gm_b16_8 gm_l17; /* out */
    gm_b16_8 gm_l18; /* r */
    gm_b16_8 gm_l19; /* clause_call */
    gm_tk8ebsa8coi4p gm_l20; /* amb */
    uint8_t gm_l21; /* native */
    gm_th2lqbo77pvsc gm_l22; /* rv */
    gm_b16_8 gm_l23; /* r */
    GM_STACK_CHECK(&F, 2292u);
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
    gm_th2lqbo77pvsc gm_l24;
    gm_th2lqbo77pvsc gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    gm_tqgtd5gtgj65s gm_l28;
    uint8_t gm_l29;
    {
        void * t15 = gm_l0;
        void * t16 = GM_LD(void *, ((uint8_t *)t15));
        void * t17 = gm_l2;
        uint32_t t18 = gm_f_effect_id_5588nqa((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t18;
        {
            {
                {
                    void * t19 = gm_l0;
                    void * t20 = gm_l2;
                    uint32_t t21 = gm_l3;
                    gm_b16_8 t22 = gm_l4;
                    gm_b16_8 t23 = gm_l5;
                    gm_t88rcucg1b7uk t24 = gm_l6;
                    gm_f_direct_perform_vc33l18((void *)&gm_l24, (void *)NULL, cx, NULL, t19, t20, t21, t22, t23, t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l24))[16] != 0);
                if (!t25) {
                    goto gm_lb2;
                }
                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                gm_l8 = t26;
                {
                    gm_b16_8 t27 = gm_l8;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t27);
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                {
                    void * t28 = gm_l0;
                    gm_tl874t2atnlh3 t29 = gm_l1;
                    void * t30 = gm_l2;
                    uint32_t t31 = gm_l7;
                    uint32_t t32 = gm_l3;
                    gm_b16_8 t33 = gm_l4;
                    gm_b16_8 t34 = gm_l5;
                    gm_t88rcucg1b7uk t35 = gm_l6;
                    gm_f_stub_perform_m3dbb7g((void *)&gm_l25, (void *)NULL, cx, NULL, t28, t29, t30, t31, t32, t33, t34, t35);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t36 = (uint8_t)((((uint8_t *)&gm_l25))[16] != 0);
                if (!t36) {
                    goto gm_lb4;
                }
                gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l25));
                gm_l9 = t37;
                {
                    gm_b16_8 t38 = gm_l9;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t38);
                    goto gm_fdone;
                }
            }
gm_lb4:;
        }
gm_lb3:;
        void * t39 = gm_l0;
        uint32_t t40 = gm_f_fresh_5kokjmg(t39);
        gm_t88rcucg1b7uk t41;
        GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t40);
        gm_b16_8 t42 = gm_f_format_r9dvh2e((void *)NULL, cx, NULL, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t42;
        void * t43 = gm_l0;
        gm_b16_8 t44 = GM_LD(gm_b16_8, (((uint8_t *)t43) + 224));
        gm_l11 = t44;
        void * t45 = gm_l0;
        void * t46 = GM_LD(void *, ((uint8_t *)t45));
        gm_tl874t2atnlh3 t47 = gm_l1;
        gm_b16_8 t48 = gm_f_src_loc_lrhtj7i((void *)NULL, cx, NULL, t46, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t48;
        void * t49 = gm_l0;
        void * t50 = GM_LD(void *, ((uint8_t *)t49));
        void * t51 = GM_LD(void *, ((uint8_t *)t50));
        void * t52 = GM_LD(void *, ((uint8_t *)t51));
        void * t53 = (void *)(((uint8_t *)t52) + 8);
        void * t54 = gm_l2;
        uint32_t t55 = GM_LD(uint32_t, ((uint8_t *)t54));
        gm_b16_8 t56 = gm_f_effect_name_prpp0ip(t53, t55);
        gm_l13 = t56;
        void * t57 = gm_l0;
        gm_b16_8 t58 = gm_l10;
        gm_b16_8 t59 = gm_l11;
        uint32_t t60 = gm_l7;
        gm_td7tfovebirdn t61;
        GM_ST(uint32_t, (uint8_t *)&t61 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t58);
        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 16), t59);
        GM_ST(uint32_t, ((uint8_t *)&t61 + 32), t60);
        gm_b0_1 t62 = gm_f_linef_gg3n7rd((void *)NULL, cx, NULL, t57, &t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t63 = gm_l0;
        gm_b16_8 t64 = gm_l10;
        gm_b16_8 t65 = gm_l13;
        gm_b16_8 t66 = gm_l12;
        gm_tfeab279c16rr t67;
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t64);
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 16), t65);
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 32), t66);
        gm_b0_1 t68 = gm_f_linef_qg7idri((void *)NULL, cx, NULL, t63, &t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t69 = gm_l0;
        void * t70 = GM_LD(void *, ((uint8_t *)t69));
        void * t71 = GM_LD(void *, ((uint8_t *)t70));
        void * t72 = gm_l2;
        uint32_t t73 = GM_LD(uint32_t, ((uint8_t *)t72));
        uint32_t t74 = gm_l3;
        uint8_t t75 = gm_f_is_ctl_j1i86ke(t71, t73, t74);
        if (t75) {
            void * t76 = gm_l0;
            gm_b16_8 t77 = gm_l10;
            gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
            uint32_t t79 = gm_l3;
            gm_b16_8 t80 = gm_l4;
            gm_b16_8 t81 = gm_l5;
            gm_t88rcucg1b7uk t82 = gm_l6;
            gm_f_ctl_perform_be6h6eo((void *)&(*(gm_t5o0tpv5jka2l *)gm_out), (void *)NULL, cx, NULL, t76, t78, t79, t80, t81, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
        memset(&gm_l14, 0, sizeof gm_l14);
        void * t83 = gm_l0;
        void * t84 = GM_LD(void *, ((uint8_t *)t83));
        void * t85 = (void *)(((uint8_t *)t84) + 8);
        gm_t88rcucg1b7uk t86 = gm_l6;
        uint8_t t87 = gm_f_is_never_in5ftma(t85, GM_CONV(gm_csguankko4lmhd, t86));
        uint8_t t88 = (uint8_t)!t87;
        if (t88) {
            void * t89 = gm_l0;
            gm_t88rcucg1b7uk t90 = gm_l6;
            gm_b16_8 t91 = gm_f_result_var_rn01cvq((void *)NULL, cx, NULL, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l14 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l14 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l14 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l14), t91);
            ((uint8_t *)&gm_l14)[16] = 1;
        }
        void * t92 = gm_l0;
        gm_t88rcucg1b7uk t93 = gm_l6;
        gm_b16_8 t94 = gm_l5;
        gm_b16_8 t95 = gm_f_fn_ptr_type_f9efs3c((void *)NULL, cx, NULL, t92, t93, t94);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t95;
        void * t96 = gm_l0;
        gm_b16_8 t97 = gm_l4;
        gm_b16_8 t98 = gm_l5;
        gm_b16_8 t99 = gm_f_gamma_args_jb6l3ik((void *)NULL, cx, NULL, t96, t97, t98);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t99;
        gm_b16_8 t100;
        GM_ST(void *, (uint8_t *)&t100, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(0));
        gm_l17 = t100;
        {
            {
                uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                if (!t101) {
                    goto gm_lb6;
                }
                gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                gm_l18 = t102;
                void * t103 = gm_l0;
                void * t104 = GM_LD(void *, ((uint8_t *)t103));
                void * t105 = (void *)(((uint8_t *)t104) + 8);
                gm_t88rcucg1b7uk t106 = gm_l6;
                uint8_t t107 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t105, t106);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (t107) {
                    gm_b16_8 t108 = gm_l18;
                    gm_tnpifv20irnph t109;
                    GM_ST(gm_b16_8, ((uint8_t *)&t109 + 0), t108);
                    gm_b16_8 t110 = gm_f_format_itcjtai((void *)NULL, cx, NULL, t109);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                    gm_l17 = t111;
                }
                goto gm_lb5;
            }
gm_lb6:;
        }
gm_lb5:;
    }
    {
        gm_b16_8 t112 = gm_l15;
        gm_b16_8 t113 = gm_l10;
        uint32_t t114 = gm_l3;
        gm_b16_8 t115 = gm_l17;
        gm_b16_8 t116 = gm_l10;
        gm_b16_8 t117 = gm_l10;
        gm_b16_8 t118 = gm_l10;
        gm_b16_8 t119 = gm_l16;
        gm_t586m754bse2v t120;
        GM_ST(uint32_t, (uint8_t *)&t120 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 0), t112);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 16), t113);
        GM_ST(uint32_t, ((uint8_t *)&t120 + 32), t114);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 40), t115);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 56), t116);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 72), t117);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 88), t118);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 104), t119);
        gm_b16_8 t121 = gm_f_format_18tu4v6((void *)NULL, cx, NULL, &t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l19 = t121;
        void * t122 = gm_l0;
        void * t123 = GM_LD(void *, ((uint8_t *)t122));
        void * t124 = GM_LD(void *, ((uint8_t *)t123));
        memmove(((uint8_t *)&gm_l20), (((uint8_t *)t124) + 48), 32);
        gm_t9805qtonbsag t125 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&gm_l20));
        void * t126 = gm_l2;
        uint32_t t127 = GM_LD(uint32_t, ((uint8_t *)t126));
        gm_t9805qtonbsag t128;
        GM_ST(uint8_t, (uint8_t *)&t128 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t128 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t128), t127);
        ((uint8_t *)&t128)[4] = 1;
        uint8_t t129 = (gm_eqkricceou4u(((uint8_t *)&t125), ((uint8_t *)&t128)));
        if (t129) {
            gm_l27 = ((uint8_t)1);
        } else {
            gm_t9805qtonbsag t130 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l20) + 8));
            void * t131 = gm_l2;
            uint32_t t132 = GM_LD(uint32_t, ((uint8_t *)t131));
            gm_t9805qtonbsag t133;
            GM_ST(uint8_t, (uint8_t *)&t133 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t133 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t133), t132);
            ((uint8_t *)&t133)[4] = 1;
            uint8_t t134 = (gm_eqkricceou4u(((uint8_t *)&t130), ((uint8_t *)&t133)));
            gm_l27 = t134;
        }
        uint8_t t135 = gm_l27;
        if (t135) {
            gm_l26 = ((uint8_t)1);
        } else {
            gm_t9805qtonbsag t136 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l20) + 16));
            void * t137 = gm_l2;
            uint32_t t138 = GM_LD(uint32_t, ((uint8_t *)t137));
            gm_t9805qtonbsag t139;
            GM_ST(uint8_t, (uint8_t *)&t139 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t139 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t139), t138);
            ((uint8_t *)&t139)[4] = 1;
            uint8_t t140 = (gm_eqkricceou4u(((uint8_t *)&t136), ((uint8_t *)&t139)));
            gm_l26 = t140;
        }
        uint8_t t141 = gm_l26;
        gm_l21 = t141;
        uint8_t t142 = gm_l21;
        if (t142) {
            void * t143 = gm_l0;
            gm_b16_8 t144 = gm_l10;
            gm_tnpifv20irnph t145;
            GM_ST(gm_b16_8, ((uint8_t *)&t145 + 0), t144);
            gm_b0_1 t146 = gm_f_linef_ch11let((void *)NULL, cx, NULL, t143, t145);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t147 = gm_l0;
            void * t148 = gm_l0;
            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)t148) + 168));
            uint64_t r150; bool o151 = __builtin_add_overflow(t149, ((uint64_t)1ULL), &r150);
            if (o151) gm_trap("integer overflow in `+`", gm_srcmeaag4q4qrjl, 354, 9);
            uint64_t t152 = r150;
            GM_ST(uint64_t, (((uint8_t *)t147) + 168), t152);
            {
                void * t153 = gm_l0;
                void * t154 = gm_l2;
                uint32_t t155 = gm_l3;
                gm_b16_8 t156 = gm_l4;
                gm_t88rcucg1b7uk t157 = gm_l6;
                gm_th2lqbo77pvsc t158 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l14));
                gm_f_native_op_r81a4at((void *)&gm_l28, (void *)NULL, cx, NULL, t153, t154, t155, t156, &t158, t157);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t159 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
            if (t159) {
            } else {
                gm_t08olq97rscn3 t160 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l28) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t160);
                goto gm_fdone;
            }
            void * t161 = gm_l0;
            void * t162 = gm_l0;
            uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)t162) + 168));
            uint64_t x166 = t163;
            uint64_t r164 = (uint64_t)(x166 - ((uint64_t)1ULL)); bool o165 = r164 > x166;
            if (o165) gm_trap("integer overflow in `-`", gm_srcmeaag4q4qrjl, 356, 9);
            uint64_t t167 = r164;
            GM_ST(uint64_t, (((uint8_t *)t161) + 168), t167);
            void * t168 = gm_l0;
            gm_b16_8 t169;
            GM_ST(void *, (uint8_t *)&t169, (void *)(gm_s02uuedsru1qu));
            GM_ST(uintptr_t, (uint8_t *)&t169 + 8, (uintptr_t)(8));
            gm_b0_1 t170 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t168, t169);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t171 = gm_l0;
            void * t172 = gm_l0;
            uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)t172) + 168));
            uint64_t r174; bool o175 = __builtin_add_overflow(t173, ((uint64_t)1ULL), &r174);
            if (o175) gm_trap("integer overflow in `+`", gm_srcmeaag4q4qrjl, 358, 9);
            uint64_t t176 = r174;
            GM_ST(uint64_t, (((uint8_t *)t171) + 168), t176);
        }
    }
    {
        memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l14), 24);
        {
            {
                {
                    {
                        uint8_t t177 = (uint8_t)((((uint8_t *)&gm_l22))[16] != 0);
                        if (t177) {
                            goto gm_lb10;
                        }
                        gm_l29 = ((uint8_t)0);
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        gm_l29 = ((uint8_t)1);
                        goto gm_lb9;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 361, 8);
                }
gm_lb9:;
                uint8_t t178 = gm_l29;
                if (!t178) {
                    goto gm_lb8;
                }
                uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t180 = ((t179 == ((uint64_t)0ULL)));
                if (!t180) {
                    goto gm_lb8;
                }
                void * t181 = gm_l0;
                uint8_t t182 = (uint8_t)((((uint8_t *)&gm_l22))[16] != 0);
                if (!t182) gm_trap("unwrap of null", gm_srcmeaag4q4qrjl, 362, 30);
                gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
                gm_b16_8 t184 = gm_l19;
                gm_t6j6smj7qoctu t185;
                GM_ST(gm_b16_8, ((uint8_t *)&t185 + 0), t183);
                GM_ST(gm_b16_8, ((uint8_t *)&t185 + 16), t184);
                gm_b0_1 t186 = gm_f_linef_i5ai2tu((void *)NULL, cx, NULL, t181, &t185);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb7;
            }
gm_lb8:;
            void * t187 = gm_l0;
            gm_b16_8 t188 = gm_l19;
            gm_tnpifv20irnph t189;
            GM_ST(gm_b16_8, ((uint8_t *)&t189 + 0), t188);
            gm_b0_1 t190 = gm_f_linef_v355qja((void *)NULL, cx, NULL, t187, t189);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
gm_lb7:;
        uint8_t t191 = gm_l21;
        if (t191) {
            void * t192 = gm_l0;
            void * t193 = gm_l0;
            uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)t193) + 168));
            uint64_t x197 = t194;
            uint64_t r195 = (uint64_t)(x197 - ((uint64_t)1ULL)); bool o196 = r195 > x197;
            if (o196) gm_trap("integer overflow in `-`", gm_srcmeaag4q4qrjl, 367, 9);
            uint64_t t198 = r195;
            GM_ST(uint64_t, (((uint8_t *)t192) + 168), t198);
            void * t199 = gm_l0;
            gm_b16_8 t200;
            GM_ST(void *, (uint8_t *)&t200, (void *)(gm_s2cuflhqkkuaq));
            GM_ST(uintptr_t, (uint8_t *)&t200 + 8, (uintptr_t)(1));
            gm_b0_1 t201 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t199, t200);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t202 = gm_l0;
        gm_b0_1 t203 = gm_f_check_unwind_2hji4bl((void *)NULL, cx, NULL, t202);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t204 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                if (!t204) {
                    goto gm_lb13;
                }
                gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                gm_l23 = t205;
                gm_b16_8 t206 = gm_l23;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t206);
                goto gm_fdone;
            }
gm_lb13:;
        }
gm_lb12:;
        void * t207 = gm_l0;
        gm_t88rcucg1b7uk t208 = gm_l6;
        gm_b16_8 t209 = gm_f_zero_tlk13aa((void *)NULL, cx, NULL, t207, t208);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t209);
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
__attribute__((aligned(4))) void gm_f_perform_t77ghfg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3, gm_b16_8 a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6) {
    struct gm_fr_perform_t77ghfg F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* effect_ */
    uint32_t gm_l3; /* op */
    gm_b16_8 gm_l4; /* vals */
    gm_b16_8 gm_l5; /* tys */
    gm_t88rcucg1b7uk gm_l6; /* ret */
    uint32_t gm_l7; /* id */
    gm_b16_8 gm_l8; /* r */
    gm_b16_8 gm_l9; /* r */
    gm_b16_8 gm_l10; /* n */
    gm_b16_8 gm_l11; /* cx */
    gm_b16_8 gm_l12; /* loc */
    gm_b16_8 gm_l13; /* name */
    gm_th2lqbo77pvsc gm_l14; /* res */
    gm_b16_8 gm_l15; /* fp */
    gm_b16_8 gm_l16; /* args */
    gm_b16_8 gm_l17; /* out */
    gm_b16_8 gm_l18; /* r */
    gm_b16_8 gm_l19; /* clause_call */
    gm_tk8ebsa8coi4p gm_l20; /* amb */
    uint8_t gm_l21; /* native */
    gm_th2lqbo77pvsc gm_l22; /* rv */
    gm_b16_8 gm_l23; /* r */
    GM_STACK_CHECK(&F, 2292u);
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
    gm_th2lqbo77pvsc gm_l24;
    gm_th2lqbo77pvsc gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    gm_tqgtd5gtgj65s gm_l28;
    uint8_t gm_l29;
    {
        void * t15 = gm_l0;
        void * t16 = GM_LD(void *, ((uint8_t *)t15));
        void * t17 = gm_l2;
        uint32_t t18 = gm_f_effect_id_5588nqa_sso7d0d((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t18;
        {
            {
                {
                    void * t19 = gm_l0;
                    void * t20 = gm_l2;
                    uint32_t t21 = gm_l3;
                    gm_b16_8 t22 = gm_l4;
                    gm_b16_8 t23 = gm_l5;
                    gm_t88rcucg1b7uk t24 = gm_l6;
                    gm_f_direct_perform_vc33l18_sso7d0d((void *)&gm_l24, (void *)NULL, cx, NULL, t19, t20, t21, t22, t23, t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l24))[16] != 0);
                if (!t25) {
                    goto gm_lb2;
                }
                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                gm_l8 = t26;
                {
                    gm_b16_8 t27 = gm_l8;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t27);
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                {
                    void * t28 = gm_l0;
                    gm_tl874t2atnlh3 t29 = gm_l1;
                    void * t30 = gm_l2;
                    uint32_t t31 = gm_l7;
                    uint32_t t32 = gm_l3;
                    gm_b16_8 t33 = gm_l4;
                    gm_b16_8 t34 = gm_l5;
                    gm_t88rcucg1b7uk t35 = gm_l6;
                    gm_f_stub_perform_m3dbb7g_sso7d0d((void *)&gm_l25, (void *)NULL, cx, NULL, t28, t29, t30, t31, t32, t33, t34, t35);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t36 = (uint8_t)((((uint8_t *)&gm_l25))[16] != 0);
                if (!t36) {
                    goto gm_lb4;
                }
                gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l25));
                gm_l9 = t37;
                {
                    gm_b16_8 t38 = gm_l9;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                    ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t38);
                    goto gm_fdone;
                }
            }
gm_lb4:;
        }
gm_lb3:;
        void * t39 = gm_l0;
        uint32_t t40 = gm_f_fresh_5kokjmg(t39);
        gm_t88rcucg1b7uk t41;
        GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t40);
        gm_b16_8 t42 = gm_f_format_r9dvh2e_sso7d0d((void *)NULL, cx, NULL, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t42;
        void * t43 = gm_l0;
        gm_b16_8 t44 = GM_LD(gm_b16_8, (((uint8_t *)t43) + 224));
        gm_l11 = t44;
        void * t45 = gm_l0;
        void * t46 = GM_LD(void *, ((uint8_t *)t45));
        gm_tl874t2atnlh3 t47 = gm_l1;
        gm_b16_8 t48 = gm_f_src_loc_lrhtj7i_sso7d0d((void *)NULL, cx, NULL, t46, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t48;
        void * t49 = gm_l0;
        void * t50 = GM_LD(void *, ((uint8_t *)t49));
        void * t51 = GM_LD(void *, ((uint8_t *)t50));
        void * t52 = GM_LD(void *, ((uint8_t *)t51));
        void * t53 = (void *)(((uint8_t *)t52) + 8);
        void * t54 = gm_l2;
        uint32_t t55 = GM_LD(uint32_t, ((uint8_t *)t54));
        gm_b16_8 t56 = gm_f_effect_name_prpp0ip(t53, t55);
        gm_l13 = t56;
        void * t57 = gm_l0;
        gm_b16_8 t58 = gm_l10;
        gm_b16_8 t59 = gm_l11;
        uint32_t t60 = gm_l7;
        gm_td7tfovebirdn t61;
        GM_ST(uint32_t, (uint8_t *)&t61 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t58);
        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 16), t59);
        GM_ST(uint32_t, ((uint8_t *)&t61 + 32), t60);
        gm_b0_1 t62 = gm_f_linef_gg3n7rd_sso7d0d((void *)NULL, cx, NULL, t57, &t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t63 = gm_l0;
        gm_b16_8 t64 = gm_l10;
        gm_b16_8 t65 = gm_l13;
        gm_b16_8 t66 = gm_l12;
        gm_tfeab279c16rr t67;
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t64);
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 16), t65);
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 32), t66);
        gm_b0_1 t68 = gm_f_linef_qg7idri_sso7d0d((void *)NULL, cx, NULL, t63, &t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t69 = gm_l0;
        void * t70 = GM_LD(void *, ((uint8_t *)t69));
        void * t71 = GM_LD(void *, ((uint8_t *)t70));
        void * t72 = gm_l2;
        uint32_t t73 = GM_LD(uint32_t, ((uint8_t *)t72));
        uint32_t t74 = gm_l3;
        uint8_t t75 = gm_f_is_ctl_j1i86ke(t71, t73, t74);
        if (t75) {
            void * t76 = gm_l0;
            gm_b16_8 t77 = gm_l10;
            gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
            uint32_t t79 = gm_l3;
            gm_b16_8 t80 = gm_l4;
            gm_b16_8 t81 = gm_l5;
            gm_t88rcucg1b7uk t82 = gm_l6;
            gm_f_ctl_perform_be6h6eo_sso7d0d((void *)&(*(gm_t5o0tpv5jka2l *)gm_out), (void *)NULL, cx, NULL, t76, t78, t79, t80, t81, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
        memset(&gm_l14, 0, sizeof gm_l14);
        void * t83 = gm_l0;
        void * t84 = GM_LD(void *, ((uint8_t *)t83));
        void * t85 = (void *)(((uint8_t *)t84) + 8);
        gm_t88rcucg1b7uk t86 = gm_l6;
        uint8_t t87 = gm_f_is_never_in5ftma(t85, GM_CONV(gm_csguankko4lmhd, t86));
        uint8_t t88 = (uint8_t)!t87;
        if (t88) {
            void * t89 = gm_l0;
            gm_t88rcucg1b7uk t90 = gm_l6;
            gm_b16_8 t91 = gm_f_result_var_rn01cvq_sso7d0d((void *)NULL, cx, NULL, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l14 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l14 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l14 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l14), t91);
            ((uint8_t *)&gm_l14)[16] = 1;
        }
        void * t92 = gm_l0;
        gm_t88rcucg1b7uk t93 = gm_l6;
        gm_b16_8 t94 = gm_l5;
        gm_b16_8 t95 = gm_f_fn_ptr_type_f9efs3c_sso7d0d((void *)NULL, cx, NULL, t92, t93, t94);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t95;
        void * t96 = gm_l0;
        gm_b16_8 t97 = gm_l4;
        gm_b16_8 t98 = gm_l5;
        gm_b16_8 t99 = gm_f_gamma_args_jb6l3ik_sso7d0d((void *)NULL, cx, NULL, t96, t97, t98);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t99;
        gm_b16_8 t100;
        GM_ST(void *, (uint8_t *)&t100, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(0));
        gm_l17 = t100;
        {
            {
                uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                if (!t101) {
                    goto gm_lb6;
                }
                gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                gm_l18 = t102;
                void * t103 = gm_l0;
                void * t104 = GM_LD(void *, ((uint8_t *)t103));
                void * t105 = (void *)(((uint8_t *)t104) + 8);
                gm_t88rcucg1b7uk t106 = gm_l6;
                uint8_t t107 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t105, t106);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (t107) {
                    gm_b16_8 t108 = gm_l18;
                    gm_tnpifv20irnph t109;
                    GM_ST(gm_b16_8, ((uint8_t *)&t109 + 0), t108);
                    gm_b16_8 t110 = gm_f_format_itcjtai_sso7d0d((void *)NULL, cx, NULL, t109);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                    gm_l17 = t111;
                }
                goto gm_lb5;
            }
gm_lb6:;
        }
gm_lb5:;
    }
    {
        gm_b16_8 t112 = gm_l15;
        gm_b16_8 t113 = gm_l10;
        uint32_t t114 = gm_l3;
        gm_b16_8 t115 = gm_l17;
        gm_b16_8 t116 = gm_l10;
        gm_b16_8 t117 = gm_l10;
        gm_b16_8 t118 = gm_l10;
        gm_b16_8 t119 = gm_l16;
        gm_t586m754bse2v t120;
        GM_ST(uint32_t, (uint8_t *)&t120 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 0), t112);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 16), t113);
        GM_ST(uint32_t, ((uint8_t *)&t120 + 32), t114);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 40), t115);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 56), t116);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 72), t117);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 88), t118);
        GM_ST(gm_b16_8, ((uint8_t *)&t120 + 104), t119);
        gm_b16_8 t121 = gm_f_format_18tu4v6_sso7d0d((void *)NULL, cx, NULL, &t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l19 = t121;
        void * t122 = gm_l0;
        void * t123 = GM_LD(void *, ((uint8_t *)t122));
        void * t124 = GM_LD(void *, ((uint8_t *)t123));
        memmove(((uint8_t *)&gm_l20), (((uint8_t *)t124) + 48), 32);
        gm_t9805qtonbsag t125 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&gm_l20));
        void * t126 = gm_l2;
        uint32_t t127 = GM_LD(uint32_t, ((uint8_t *)t126));
        gm_t9805qtonbsag t128;
        GM_ST(uint8_t, (uint8_t *)&t128 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t128 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t128), t127);
        ((uint8_t *)&t128)[4] = 1;
        uint8_t t129 = (gm_eqkricceou4u(((uint8_t *)&t125), ((uint8_t *)&t128)));
        if (t129) {
            gm_l27 = ((uint8_t)1);
        } else {
            gm_t9805qtonbsag t130 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l20) + 8));
            void * t131 = gm_l2;
            uint32_t t132 = GM_LD(uint32_t, ((uint8_t *)t131));
            gm_t9805qtonbsag t133;
            GM_ST(uint8_t, (uint8_t *)&t133 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t133 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t133), t132);
            ((uint8_t *)&t133)[4] = 1;
            uint8_t t134 = (gm_eqkricceou4u(((uint8_t *)&t130), ((uint8_t *)&t133)));
            gm_l27 = t134;
        }
        uint8_t t135 = gm_l27;
        if (t135) {
            gm_l26 = ((uint8_t)1);
        } else {
            gm_t9805qtonbsag t136 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l20) + 16));
            void * t137 = gm_l2;
            uint32_t t138 = GM_LD(uint32_t, ((uint8_t *)t137));
            gm_t9805qtonbsag t139;
            GM_ST(uint8_t, (uint8_t *)&t139 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t139 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t139), t138);
            ((uint8_t *)&t139)[4] = 1;
            uint8_t t140 = (gm_eqkricceou4u(((uint8_t *)&t136), ((uint8_t *)&t139)));
            gm_l26 = t140;
        }
        uint8_t t141 = gm_l26;
        gm_l21 = t141;
        uint8_t t142 = gm_l21;
        if (t142) {
            void * t143 = gm_l0;
            gm_b16_8 t144 = gm_l10;
            gm_tnpifv20irnph t145;
            GM_ST(gm_b16_8, ((uint8_t *)&t145 + 0), t144);
            gm_b0_1 t146 = gm_f_linef_ch11let_sso7d0d((void *)NULL, cx, NULL, t143, t145);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t147 = gm_l0;
            void * t148 = gm_l0;
            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)t148) + 168));
            uint64_t r150; bool o151 = __builtin_add_overflow(t149, ((uint64_t)1ULL), &r150);
            if (o151) gm_trap("integer overflow in `+`", gm_srcmeaag4q4qrjl, 354, 9);
            uint64_t t152 = r150;
            GM_ST(uint64_t, (((uint8_t *)t147) + 168), t152);
            {
                void * t153 = gm_l0;
                void * t154 = gm_l2;
                uint32_t t155 = gm_l3;
                gm_b16_8 t156 = gm_l4;
                gm_t88rcucg1b7uk t157 = gm_l6;
                gm_th2lqbo77pvsc t158 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l14));
                gm_f_native_op_r81a4at_sso7d0d((void *)&gm_l28, (void *)NULL, cx, NULL, t153, t154, t155, t156, &t158, t157);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t159 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
            if (t159) {
            } else {
                gm_t08olq97rscn3 t160 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l28) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t160);
                goto gm_fdone;
            }
            void * t161 = gm_l0;
            void * t162 = gm_l0;
            uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)t162) + 168));
            uint64_t x166 = t163;
            uint64_t r164 = (uint64_t)(x166 - ((uint64_t)1ULL)); bool o165 = r164 > x166;
            if (o165) gm_trap("integer overflow in `-`", gm_srcmeaag4q4qrjl, 356, 9);
            uint64_t t167 = r164;
            GM_ST(uint64_t, (((uint8_t *)t161) + 168), t167);
            void * t168 = gm_l0;
            gm_b16_8 t169;
            GM_ST(void *, (uint8_t *)&t169, (void *)(gm_s02uuedsru1qu));
            GM_ST(uintptr_t, (uint8_t *)&t169 + 8, (uintptr_t)(8));
            gm_b0_1 t170 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t168, t169);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t171 = gm_l0;
            void * t172 = gm_l0;
            uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)t172) + 168));
            uint64_t r174; bool o175 = __builtin_add_overflow(t173, ((uint64_t)1ULL), &r174);
            if (o175) gm_trap("integer overflow in `+`", gm_srcmeaag4q4qrjl, 358, 9);
            uint64_t t176 = r174;
            GM_ST(uint64_t, (((uint8_t *)t171) + 168), t176);
        }
    }
    {
        memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l14), 24);
        {
            {
                {
                    {
                        uint8_t t177 = (uint8_t)((((uint8_t *)&gm_l22))[16] != 0);
                        if (t177) {
                            goto gm_lb10;
                        }
                        gm_l29 = ((uint8_t)0);
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        gm_l29 = ((uint8_t)1);
                        goto gm_lb9;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 361, 8);
                }
gm_lb9:;
                uint8_t t178 = gm_l29;
                if (!t178) {
                    goto gm_lb8;
                }
                uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t180 = ((t179 == ((uint64_t)0ULL)));
                if (!t180) {
                    goto gm_lb8;
                }
                void * t181 = gm_l0;
                uint8_t t182 = (uint8_t)((((uint8_t *)&gm_l22))[16] != 0);
                if (!t182) gm_trap("unwrap of null", gm_srcmeaag4q4qrjl, 362, 30);
                gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
                gm_b16_8 t184 = gm_l19;
                gm_t6j6smj7qoctu t185;
                GM_ST(gm_b16_8, ((uint8_t *)&t185 + 0), t183);
                GM_ST(gm_b16_8, ((uint8_t *)&t185 + 16), t184);
                gm_b0_1 t186 = gm_f_linef_i5ai2tu_sso7d0d((void *)NULL, cx, NULL, t181, &t185);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb7;
            }
gm_lb8:;
            void * t187 = gm_l0;
            gm_b16_8 t188 = gm_l19;
            gm_tnpifv20irnph t189;
            GM_ST(gm_b16_8, ((uint8_t *)&t189 + 0), t188);
            gm_b0_1 t190 = gm_f_linef_v355qja_sso7d0d((void *)NULL, cx, NULL, t187, t189);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
gm_lb7:;
        uint8_t t191 = gm_l21;
        if (t191) {
            void * t192 = gm_l0;
            void * t193 = gm_l0;
            uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)t193) + 168));
            uint64_t x197 = t194;
            uint64_t r195 = (uint64_t)(x197 - ((uint64_t)1ULL)); bool o196 = r195 > x197;
            if (o196) gm_trap("integer overflow in `-`", gm_srcmeaag4q4qrjl, 367, 9);
            uint64_t t198 = r195;
            GM_ST(uint64_t, (((uint8_t *)t192) + 168), t198);
            void * t199 = gm_l0;
            gm_b16_8 t200;
            GM_ST(void *, (uint8_t *)&t200, (void *)(gm_s2cuflhqkkuaq));
            GM_ST(uintptr_t, (uint8_t *)&t200 + 8, (uintptr_t)(1));
            gm_b0_1 t201 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t199, t200);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t202 = gm_l0;
        gm_b0_1 t203 = gm_f_check_unwind_2hji4bl_sso7d0d((void *)NULL, cx, NULL, t202);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t204 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                if (!t204) {
                    goto gm_lb13;
                }
                gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                gm_l23 = t205;
                gm_b16_8 t206 = gm_l23;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t206);
                goto gm_fdone;
            }
gm_lb13:;
        }
gm_lb12:;
        void * t207 = gm_l0;
        gm_t88rcucg1b7uk t208 = gm_l6;
        gm_b16_8 t209 = gm_f_zero_tlk13aa_sso7d0d((void *)NULL, cx, NULL, t207, t208);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t209);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_piece_stub_m8mb7rc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_piece_stub_m8mb7rc F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* core */
    uint8_t gm_l2; /* kind */
    gm_t88rcucg1b7uk gm_l3; /* str_ty */
    gm_b16_8 gm_l4; /* kind_text */
    gm_b16_8 gm_l5; /* key */
    gm_b16_8 gm_l6; /* f */
    gm_b16_8 gm_l7; /* f */
    gm_b16_8 gm_l8; /* pt */
    uint64_t gm_l9; /* p */
    gm_b16_8 gm_l10; /* loc */
    uint64_t gm_l11; /* w */
    gm_b16_8 gm_l12; /* head */
    gm_b16_8 gm_l13; /* head */
    gm_b16_8 gm_l14; /* head */
    gm_b16_8 gm_l15; /* pre */
    gm_b16_8 gm_l16; /* data */
    gm_b16_8 gm_l17; /* len */
    gm_b16_8 gm_l18; /* call */
    gm_b16_8 gm_l19; /* post */
    GM_STACK_CHECK(&F, 2151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l20;
    uint8_t t4 = gm_l2;
    uint8_t t5 = ((t4 == ((uint8_t)115ULL)));
    if (t5) {
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_s03pmf867dcsr));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(1));
        gm_l4 = t6;
    } else {
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_slq58vfha8k9h));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(1));
        gm_l4 = t7;
    }
    {
        gm_b16_8 t8 = gm_l1;
        gm_b16_8 t9 = gm_l4;
        gm_t6j6smj7qoctu t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 16), t9);
        gm_b16_8 t11 = gm_f_format_jp1qc7o((void *)NULL, cx, NULL, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t11;
    }
    {
        {
            void * t12 = gm_l0;
            void * t13 = GM_LD(void *, ((uint8_t *)t12));
            void * t14 = (void *)(((uint8_t *)t13) + 1328);
            gm_b16_8 t15 = gm_l5;
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
            gm_f_get_e3joqcc((void *)&gm_l20, t14, t16);
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
            if (!t17) {
                goto gm_lb2;
            }
            gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
            gm_l6 = t18;
            gm_b16_8 t19 = gm_l6;
            F.ret = t19;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    void * t22 = (void *)(((uint8_t *)t21) + 1392);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sl8of2tnl835f));
    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(5));
    gm_b16_8 t24 = gm_l5;
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
    gm_b16_8 t26 = gm_f_keyed_h72lrop((void *)NULL, cx, NULL, t22, t23, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t26;
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, ((uint8_t *)t27));
    void * t29 = (void *)(((uint8_t *)t28) + 1328);
    gm_b16_8 t30 = gm_l5;
    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
    gm_b16_8 t32 = gm_l7;
    gm_b0_1 t33 = gm_f_put_7shfu9u((void *)NULL, cx, NULL, t29, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t34 = gm_l0;
    void * t35 = GM_LD(void *, ((uint8_t *)t34));
    void * t36 = (void *)(((uint8_t *)t35) + 8);
    gm_t88rcucg1b7uk t37 = gm_l3;
    gm_b16_8 t38 = gm_f_param_cty_e8tvhrm((void *)NULL, cx, NULL, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t38;
    void * t39 = gm_l0;
    uint64_t t40 = gm_f_ptr_bytes_eocneng(t39);
    gm_l9 = t40;
    gm_b16_8 t41;
    GM_ST(void *, (uint8_t *)&t41, (void *)(gm_st6to3kuud2ge));
    GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(45));
    gm_l10 = t41;
    void * t42 = gm_l0;
    void * t43 = GM_LD(void *, ((uint8_t *)t42));
    uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t43) + 1240) + 2));
    if (t44) {
        void * t45 = gm_l0;
        void * t46 = GM_LD(void *, ((uint8_t *)t45));
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_t88rcucg1b7uk t48 = gm_l3;
        uint64_t t49 = gm_f_safe_sb_words_m802ahi((void *)NULL, cx, NULL, t47, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t49;
        uint8_t t50 = gm_l2;
        uint8_t t51 = ((t50 == ((uint8_t)115ULL)));
        if (t51) {
            {
                gm_b16_8 t52 = gm_l7;
                gm_b16_8 t53 = gm_l10;
                gm_t6j6smj7qoctu t54;
                GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t52);
                GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t53);
                gm_b16_8 t55 = gm_f_format_bba8rjb((void *)NULL, cx, NULL, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t55;
            }
            void * t56 = gm_l0;
            void * t57 = GM_LD(void *, ((uint8_t *)t56));
            void * t58 = (void *)(((uint8_t *)t57) + 2200);
            gm_b16_8 t59 = gm_l12;
            gm_tnpifv20irnph t60;
            GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t59);
            gm_b0_1 t61 = gm_f_write_vp4v8ut((void *)NULL, cx, NULL, t58, t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t62 = gm_l0;
                void * t63 = GM_LD(void *, ((uint8_t *)t62));
                void * t64 = (void *)((((uint8_t *)t63) + 2200) + 40);
                gm_b16_8 t65 = gm_l12;
                gm_b16_8 t66 = gm_l8;
                uint64_t t67 = gm_l11;
                uint64_t t68 = gm_l9;
                gm_b16_8 t69 = gm_l1;
                gm_tpjnu3ebd7fgf t70;
                GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t65);
                GM_ST(gm_b16_8, ((uint8_t *)&t70 + 16), t66);
                GM_ST(uint64_t, ((uint8_t *)&t70 + 32), t67);
                GM_ST(uint64_t, ((uint8_t *)&t70 + 40), t68);
                GM_ST(gm_b16_8, ((uint8_t *)&t70 + 48), t69);
                gm_b0_1 t71 = gm_f_write_sslo1ir((void *)NULL, cx, NULL, t64, &t70);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        } else {
            {
                gm_b16_8 t72 = gm_l7;
                gm_b16_8 t73 = gm_l10;
                gm_t6j6smj7qoctu t74;
                GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t72);
                GM_ST(gm_b16_8, ((uint8_t *)&t74 + 16), t73);
                gm_b16_8 t75 = gm_f_format_c0par3h((void *)NULL, cx, NULL, &t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t75;
            }
            void * t76 = gm_l0;
            void * t77 = GM_LD(void *, ((uint8_t *)t76));
            void * t78 = (void *)(((uint8_t *)t77) + 2200);
            gm_b16_8 t79 = gm_l13;
            gm_tnpifv20irnph t80;
            GM_ST(gm_b16_8, ((uint8_t *)&t80 + 0), t79);
            gm_b0_1 t81 = gm_f_write_vp4v8ut((void *)NULL, cx, NULL, t78, t80);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t82 = gm_l0;
                void * t83 = GM_LD(void *, ((uint8_t *)t82));
                void * t84 = (void *)((((uint8_t *)t83) + 2200) + 40);
                gm_b16_8 t85 = gm_l13;
                gm_b16_8 t86 = gm_l8;
                uint64_t t87 = gm_l11;
                uint64_t t88 = gm_l9;
                gm_b16_8 t89 = gm_l1;
                gm_tpjnu3ebd7fgf t90;
                GM_ST(gm_b16_8, ((uint8_t *)&t90 + 0), t85);
                GM_ST(gm_b16_8, ((uint8_t *)&t90 + 16), t86);
                GM_ST(uint64_t, ((uint8_t *)&t90 + 32), t87);
                GM_ST(uint64_t, ((uint8_t *)&t90 + 40), t88);
                GM_ST(gm_b16_8, ((uint8_t *)&t90 + 48), t89);
                gm_b0_1 t91 = gm_f_write_pevu7u4((void *)NULL, cx, NULL, t84, &t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
        gm_b16_8 t92 = gm_l7;
        F.ret = t92;
        goto gm_fret;
    }
    gm_b16_8 t93;
    GM_ST(void *, (uint8_t *)&t93, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(0));
    gm_l14 = t93;
    uint8_t t94 = gm_l2;
    uint8_t t95 = ((t94 == ((uint8_t)115ULL)));
    if (t95) {
        gm_b16_8 t96 = gm_l7;
        gm_b16_8 t97 = gm_l10;
        gm_t6j6smj7qoctu t98;
        GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t96);
        GM_ST(gm_b16_8, ((uint8_t *)&t98 + 16), t97);
        gm_b16_8 t99 = gm_f_format_ru16275((void *)NULL, cx, NULL, &t98);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
        gm_l14 = t100;
    } else {
        gm_b16_8 t101 = gm_l7;
        gm_b16_8 t102 = gm_l10;
        gm_t6j6smj7qoctu t103;
        GM_ST(gm_b16_8, ((uint8_t *)&t103 + 0), t101);
        GM_ST(gm_b16_8, ((uint8_t *)&t103 + 16), t102);
        gm_b16_8 t104 = gm_f_format_37aah2s((void *)NULL, cx, NULL, &t103);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&t104));
        gm_l14 = t105;
    }
    void * t106 = gm_l0;
    void * t107 = GM_LD(void *, ((uint8_t *)t106));
    void * t108 = (void *)(((uint8_t *)t107) + 2200);
    gm_b16_8 t109 = gm_l14;
    gm_tnpifv20irnph t110;
    GM_ST(gm_b16_8, ((uint8_t *)&t110 + 0), t109);
    gm_b0_1 t111 = gm_f_write_scdecr6((void *)NULL, cx, NULL, t108, t110);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t112;
    GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(0));
    gm_l15 = t112;
    gm_b16_8 t113;
    GM_ST(void *, (uint8_t *)&t113, (void *)(gm_stafskn6bv24f));
    GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(1));
    gm_l16 = t113;
    gm_b16_8 t114;
    GM_ST(void *, (uint8_t *)&t114, (void *)(gm_smnfu5n5pum1l));
    GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(1));
    gm_l17 = t114;
    gm_b16_8 t115;
    GM_ST(void *, (uint8_t *)&t115, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(0));
    gm_l18 = t115;
    gm_b16_8 t116;
    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(0));
    gm_l19 = t116;
    uint8_t t117 = gm_l2;
    uint8_t t118 = (!(t117 == ((uint8_t)115ULL)));
    if (t118) {
        gm_b16_8 t119;
        GM_ST(void *, (uint8_t *)&t119, (void *)(gm_siihmb4jo3dsn));
        GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(124));
        gm_l15 = t119;
        gm_b16_8 t120;
        GM_ST(void *, (uint8_t *)&t120, (void *)(gm_s8o6lm1cn4eo5));
        GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(2));
        gm_l16 = t120;
        gm_b16_8 t121;
        GM_ST(void *, (uint8_t *)&t121, (void *)(gm_s579fb7l5l6df));
        GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(2));
        gm_l17 = t121;
        gm_b16_8 t122;
        GM_ST(void *, (uint8_t *)&t122, (void *)(gm_s3vqae7u5ljtm));
        GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(13));
        gm_l18 = t122;
        gm_b16_8 t123;
        GM_ST(void *, (uint8_t *)&t123, (void *)(gm_spsh7mv5lihcc));
        GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(33));
        gm_l19 = t123;
    }
    {
        void * t124 = gm_l0;
        void * t125 = GM_LD(void *, ((uint8_t *)t124));
        void * t126 = (void *)((((uint8_t *)t125) + 2200) + 40);
        gm_b16_8 t127 = gm_l14;
        gm_b16_8 t128 = gm_l15;
        gm_b16_8 t129 = gm_l8;
        gm_b16_8 t130 = gm_l16;
        uint64_t t131 = gm_l9;
        gm_b16_8 t132 = gm_l17;
        gm_b16_8 t133 = gm_l18;
        gm_b16_8 t134 = gm_l1;
        gm_b16_8 t135 = gm_l19;
        gm_tn96msocmj81h t136;
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 0), t127);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 16), t128);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 32), t129);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 48), t130);
        GM_ST(uint64_t, ((uint8_t *)&t136 + 64), t131);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 72), t132);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 88), t133);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 104), t134);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 120), t135);
        gm_b0_1 t137 = gm_f_write_otf2npe((void *)NULL, cx, NULL, t126, &t136);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t138 = gm_l7;
    F.ret = t138;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_piece_stub_m8mb7rc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_piece_stub_m8mb7rc F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* core */
    uint8_t gm_l2; /* kind */
    gm_t88rcucg1b7uk gm_l3; /* str_ty */
    gm_b16_8 gm_l4; /* kind_text */
    gm_b16_8 gm_l5; /* key */
    gm_b16_8 gm_l6; /* f */
    gm_b16_8 gm_l7; /* f */
    gm_b16_8 gm_l8; /* pt */
    uint64_t gm_l9; /* p */
    gm_b16_8 gm_l10; /* loc */
    uint64_t gm_l11; /* w */
    gm_b16_8 gm_l12; /* head */
    gm_b16_8 gm_l13; /* head */
    gm_b16_8 gm_l14; /* head */
    gm_b16_8 gm_l15; /* pre */
    gm_b16_8 gm_l16; /* data */
    gm_b16_8 gm_l17; /* len */
    gm_b16_8 gm_l18; /* call */
    gm_b16_8 gm_l19; /* post */
    GM_STACK_CHECK(&F, 2151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l20;
    uint8_t t4 = gm_l2;
    uint8_t t5 = ((t4 == ((uint8_t)115ULL)));
    if (t5) {
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_s03pmf867dcsr));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(1));
        gm_l4 = t6;
    } else {
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_slq58vfha8k9h));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(1));
        gm_l4 = t7;
    }
    {
        gm_b16_8 t8 = gm_l1;
        gm_b16_8 t9 = gm_l4;
        gm_t6j6smj7qoctu t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 16), t9);
        gm_b16_8 t11 = gm_f_format_jp1qc7o_sso7d0d((void *)NULL, cx, NULL, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t11;
    }
    {
        {
            void * t12 = gm_l0;
            void * t13 = GM_LD(void *, ((uint8_t *)t12));
            void * t14 = (void *)(((uint8_t *)t13) + 1328);
            gm_b16_8 t15 = gm_l5;
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
            gm_f_get_e3joqcc((void *)&gm_l20, t14, t16);
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
            if (!t17) {
                goto gm_lb2;
            }
            gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
            gm_l6 = t18;
            gm_b16_8 t19 = gm_l6;
            F.ret = t19;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    void * t22 = (void *)(((uint8_t *)t21) + 1392);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sl8of2tnl835f));
    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(5));
    gm_b16_8 t24 = gm_l5;
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
    gm_b16_8 t26 = gm_f_keyed_h72lrop_sso7d0d((void *)NULL, cx, NULL, t22, t23, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t26;
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, ((uint8_t *)t27));
    void * t29 = (void *)(((uint8_t *)t28) + 1328);
    gm_b16_8 t30 = gm_l5;
    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
    gm_b16_8 t32 = gm_l7;
    gm_b0_1 t33 = gm_f_put_7shfu9u_sso7d0d((void *)NULL, cx, NULL, t29, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t34 = gm_l0;
    void * t35 = GM_LD(void *, ((uint8_t *)t34));
    void * t36 = (void *)(((uint8_t *)t35) + 8);
    gm_t88rcucg1b7uk t37 = gm_l3;
    gm_b16_8 t38 = gm_f_param_cty_e8tvhrm_sso7d0d((void *)NULL, cx, NULL, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t38;
    void * t39 = gm_l0;
    uint64_t t40 = gm_f_ptr_bytes_eocneng(t39);
    gm_l9 = t40;
    gm_b16_8 t41;
    GM_ST(void *, (uint8_t *)&t41, (void *)(gm_st6to3kuud2ge));
    GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(45));
    gm_l10 = t41;
    void * t42 = gm_l0;
    void * t43 = GM_LD(void *, ((uint8_t *)t42));
    uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t43) + 1240) + 2));
    if (t44) {
        void * t45 = gm_l0;
        void * t46 = GM_LD(void *, ((uint8_t *)t45));
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_t88rcucg1b7uk t48 = gm_l3;
        uint64_t t49 = gm_f_safe_sb_words_m802ahi_sso7d0d((void *)NULL, cx, NULL, t47, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t49;
        uint8_t t50 = gm_l2;
        uint8_t t51 = ((t50 == ((uint8_t)115ULL)));
        if (t51) {
            {
                gm_b16_8 t52 = gm_l7;
                gm_b16_8 t53 = gm_l10;
                gm_t6j6smj7qoctu t54;
                GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t52);
                GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t53);
                gm_b16_8 t55 = gm_f_format_bba8rjb_sso7d0d((void *)NULL, cx, NULL, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t55;
            }
            void * t56 = gm_l0;
            void * t57 = GM_LD(void *, ((uint8_t *)t56));
            void * t58 = (void *)(((uint8_t *)t57) + 2200);
            gm_b16_8 t59 = gm_l12;
            gm_tnpifv20irnph t60;
            GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t59);
            gm_b0_1 t61 = gm_f_write_vp4v8ut_sso7d0d((void *)NULL, cx, NULL, t58, t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t62 = gm_l0;
                void * t63 = GM_LD(void *, ((uint8_t *)t62));
                void * t64 = (void *)((((uint8_t *)t63) + 2200) + 40);
                gm_b16_8 t65 = gm_l12;
                gm_b16_8 t66 = gm_l8;
                uint64_t t67 = gm_l11;
                uint64_t t68 = gm_l9;
                gm_b16_8 t69 = gm_l1;
                gm_tpjnu3ebd7fgf t70;
                GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t65);
                GM_ST(gm_b16_8, ((uint8_t *)&t70 + 16), t66);
                GM_ST(uint64_t, ((uint8_t *)&t70 + 32), t67);
                GM_ST(uint64_t, ((uint8_t *)&t70 + 40), t68);
                GM_ST(gm_b16_8, ((uint8_t *)&t70 + 48), t69);
                gm_b0_1 t71 = gm_f_write_sslo1ir_sso7d0d((void *)NULL, cx, NULL, t64, &t70);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        } else {
            {
                gm_b16_8 t72 = gm_l7;
                gm_b16_8 t73 = gm_l10;
                gm_t6j6smj7qoctu t74;
                GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t72);
                GM_ST(gm_b16_8, ((uint8_t *)&t74 + 16), t73);
                gm_b16_8 t75 = gm_f_format_c0par3h_sso7d0d((void *)NULL, cx, NULL, &t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t75;
            }
            void * t76 = gm_l0;
            void * t77 = GM_LD(void *, ((uint8_t *)t76));
            void * t78 = (void *)(((uint8_t *)t77) + 2200);
            gm_b16_8 t79 = gm_l13;
            gm_tnpifv20irnph t80;
            GM_ST(gm_b16_8, ((uint8_t *)&t80 + 0), t79);
            gm_b0_1 t81 = gm_f_write_vp4v8ut_sso7d0d((void *)NULL, cx, NULL, t78, t80);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t82 = gm_l0;
                void * t83 = GM_LD(void *, ((uint8_t *)t82));
                void * t84 = (void *)((((uint8_t *)t83) + 2200) + 40);
                gm_b16_8 t85 = gm_l13;
                gm_b16_8 t86 = gm_l8;
                uint64_t t87 = gm_l11;
                uint64_t t88 = gm_l9;
                gm_b16_8 t89 = gm_l1;
                gm_tpjnu3ebd7fgf t90;
                GM_ST(gm_b16_8, ((uint8_t *)&t90 + 0), t85);
                GM_ST(gm_b16_8, ((uint8_t *)&t90 + 16), t86);
                GM_ST(uint64_t, ((uint8_t *)&t90 + 32), t87);
                GM_ST(uint64_t, ((uint8_t *)&t90 + 40), t88);
                GM_ST(gm_b16_8, ((uint8_t *)&t90 + 48), t89);
                gm_b0_1 t91 = gm_f_write_pevu7u4_sso7d0d((void *)NULL, cx, NULL, t84, &t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
        gm_b16_8 t92 = gm_l7;
        F.ret = t92;
        goto gm_fret;
    }
    gm_b16_8 t93;
    GM_ST(void *, (uint8_t *)&t93, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(0));
    gm_l14 = t93;
    uint8_t t94 = gm_l2;
    uint8_t t95 = ((t94 == ((uint8_t)115ULL)));
    if (t95) {
        gm_b16_8 t96 = gm_l7;
        gm_b16_8 t97 = gm_l10;
        gm_t6j6smj7qoctu t98;
        GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t96);
        GM_ST(gm_b16_8, ((uint8_t *)&t98 + 16), t97);
        gm_b16_8 t99 = gm_f_format_ru16275_sso7d0d((void *)NULL, cx, NULL, &t98);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
        gm_l14 = t100;
    } else {
        gm_b16_8 t101 = gm_l7;
        gm_b16_8 t102 = gm_l10;
        gm_t6j6smj7qoctu t103;
        GM_ST(gm_b16_8, ((uint8_t *)&t103 + 0), t101);
        GM_ST(gm_b16_8, ((uint8_t *)&t103 + 16), t102);
        gm_b16_8 t104 = gm_f_format_37aah2s_sso7d0d((void *)NULL, cx, NULL, &t103);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&t104));
        gm_l14 = t105;
    }
    void * t106 = gm_l0;
    void * t107 = GM_LD(void *, ((uint8_t *)t106));
    void * t108 = (void *)(((uint8_t *)t107) + 2200);
    gm_b16_8 t109 = gm_l14;
    gm_tnpifv20irnph t110;
    GM_ST(gm_b16_8, ((uint8_t *)&t110 + 0), t109);
    gm_b0_1 t111 = gm_f_write_scdecr6_sso7d0d((void *)NULL, cx, NULL, t108, t110);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t112;
    GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(0));
    gm_l15 = t112;
    gm_b16_8 t113;
    GM_ST(void *, (uint8_t *)&t113, (void *)(gm_stafskn6bv24f));
    GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(1));
    gm_l16 = t113;
    gm_b16_8 t114;
    GM_ST(void *, (uint8_t *)&t114, (void *)(gm_smnfu5n5pum1l));
    GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(1));
    gm_l17 = t114;
    gm_b16_8 t115;
    GM_ST(void *, (uint8_t *)&t115, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(0));
    gm_l18 = t115;
    gm_b16_8 t116;
    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(0));
    gm_l19 = t116;
    uint8_t t117 = gm_l2;
    uint8_t t118 = (!(t117 == ((uint8_t)115ULL)));
    if (t118) {
        gm_b16_8 t119;
        GM_ST(void *, (uint8_t *)&t119, (void *)(gm_siihmb4jo3dsn));
        GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(124));
        gm_l15 = t119;
        gm_b16_8 t120;
        GM_ST(void *, (uint8_t *)&t120, (void *)(gm_s8o6lm1cn4eo5));
        GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(2));
        gm_l16 = t120;
        gm_b16_8 t121;
        GM_ST(void *, (uint8_t *)&t121, (void *)(gm_s579fb7l5l6df));
        GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(2));
        gm_l17 = t121;
        gm_b16_8 t122;
        GM_ST(void *, (uint8_t *)&t122, (void *)(gm_s3vqae7u5ljtm));
        GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(13));
        gm_l18 = t122;
        gm_b16_8 t123;
        GM_ST(void *, (uint8_t *)&t123, (void *)(gm_spsh7mv5lihcc));
        GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(33));
        gm_l19 = t123;
    }
    {
        void * t124 = gm_l0;
        void * t125 = GM_LD(void *, ((uint8_t *)t124));
        void * t126 = (void *)((((uint8_t *)t125) + 2200) + 40);
        gm_b16_8 t127 = gm_l14;
        gm_b16_8 t128 = gm_l15;
        gm_b16_8 t129 = gm_l8;
        gm_b16_8 t130 = gm_l16;
        uint64_t t131 = gm_l9;
        gm_b16_8 t132 = gm_l17;
        gm_b16_8 t133 = gm_l18;
        gm_b16_8 t134 = gm_l1;
        gm_b16_8 t135 = gm_l19;
        gm_tn96msocmj81h t136;
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 0), t127);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 16), t128);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 32), t129);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 48), t130);
        GM_ST(uint64_t, ((uint8_t *)&t136 + 64), t131);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 72), t132);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 88), t133);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 104), t134);
        GM_ST(gm_b16_8, ((uint8_t *)&t136 + 120), t135);
        gm_b0_1 t137 = gm_f_write_otf2npe_sso7d0d((void *)NULL, cx, NULL, t126, &t136);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t138 = gm_l7;
    F.ret = t138;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_plain_args_o7acjm5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_plain_args_o7acjm5 F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* vals */
    gm_b16_8 gm_l2; /* tys */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 269u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_epvducg((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t10 = (t8 < t9 ? t8 : t9);
    gm_l4 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l5;
            uint64_t t12 = gm_l4;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l5;
                        gm_l6 = t14;
                        void * t15 = (void *)((uint8_t *)&F.l3);
                        void * t16 = gm_l0;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l6;
                        if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcmeaag4q4qrjl, 44, 65);
                        gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t17) + (uintptr_t)t19 * 4));
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t23 = gm_l6;
                        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcmeaag4q4qrjl, 44, 73);
                        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)t21) + (uintptr_t)t23 * 16));
                        gm_b16_8 t25 = gm_f_plain_value_e380k1u((void *)NULL, cx, NULL, t16, t20, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t26 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t15, t25);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 44, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t27 = gm_l5;
            uint64_t t28 = (uint64_t)((uint64_t)t27 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t28;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 40);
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
inline __attribute__((aligned(4))) void gm_f_plain_args_o7acjm5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_plain_args_o7acjm5 F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* vals */
    gm_b16_8 gm_l2; /* tys */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK(&F, 269u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_epvducg_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t10 = (t8 < t9 ? t8 : t9);
    gm_l4 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l5;
            uint64_t t12 = gm_l4;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l5;
                        gm_l6 = t14;
                        void * t15 = (void *)((uint8_t *)&F.l3);
                        void * t16 = gm_l0;
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t19 = gm_l6;
                        if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcmeaag4q4qrjl, 44, 65);
                        gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t17) + (uintptr_t)t19 * 4));
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t23 = gm_l6;
                        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcmeaag4q4qrjl, 44, 73);
                        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)t21) + (uintptr_t)t23 * 16));
                        gm_b16_8 t25 = gm_f_plain_value_e380k1u_sso7d0d((void *)NULL, cx, NULL, t16, t20, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t26 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t15, t25);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcmeaag4q4qrjl, 44, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t27 = gm_l5;
            uint64_t t28 = (uint64_t)((uint64_t)t27 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t28;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_plain_idt5aiq(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_plain_idt5aiq F;
    GM_STACK_CHECK(&F, 185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_call_indirect_khk02ee *)((&F.h)->up))->l29) + 8));
    uint8_t t3 = (t2 > ((uint64_t)0ULL));
    if (t3) {
        void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_call_indirect_khk02ee *)((&F.h)->up))->l0));
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_call_indirect_khk02ee *)((&F.h)->up))->l11));
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_call_indirect_khk02ee *)((&F.h)->up))->l32));
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_call_indirect_khk02ee *)((&F.h)->up))->l29));
        gm_tfeab279c16rr t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t6);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 32), t7);
        gm_b0_1 t9 = gm_f_linef_eu82l49((void *)NULL, cx, NULL, t4, &t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_call_indirect_khk02ee *)((&F.h)->up))->l0));
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_call_indirect_khk02ee *)((&F.h)->up))->l32));
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_call_indirect_khk02ee *)((&F.h)->up))->l28));
    gm_t6j6smj7qoctu t13;
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t11);
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 16), t12);
    gm_b0_1 t14 = gm_f_linef_15rt2bu((void *)NULL, cx, NULL, t10, &t13);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_plain_value_e380k1u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_plain_value_e380k1u F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    gm_b16_8 gm_l3; /* m */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l4;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = GM_LD(void *, ((uint8_t *)t4));
                void * t6 = (void *)(((uint8_t *)t5) + 8);
                gm_t88rcucg1b7uk t7 = gm_l1;
                gm_f_mirror_lcjegsf((void *)&gm_l4, (void *)NULL, cx, NULL, t6, t7);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            gm_l3 = t9;
            {
                gm_b16_8 t10 = gm_l3;
                gm_b16_8 t11 = gm_l2;
                gm_t6j6smj7qoctu t12;
                GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t10);
                GM_ST(gm_b16_8, ((uint8_t *)&t12 + 16), t11);
                gm_b16_8 t13 = gm_f_format_3s8s1g6((void *)NULL, cx, NULL, &t12);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
                F.ret = t14;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t15 = gm_l2;
    F.ret = t15;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_plain_value_e380k1u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_plain_value_e380k1u F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    gm_b16_8 gm_l3; /* m */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l4;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = GM_LD(void *, ((uint8_t *)t4));
                void * t6 = (void *)(((uint8_t *)t5) + 8);
                gm_t88rcucg1b7uk t7 = gm_l1;
                gm_f_mirror_lcjegsf_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t6, t7);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            gm_l3 = t9;
            {
                gm_b16_8 t10 = gm_l3;
                gm_b16_8 t11 = gm_l2;
                gm_t6j6smj7qoctu t12;
                GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t10);
                GM_ST(gm_b16_8, ((uint8_t *)&t12 + 16), t11);
                gm_b16_8 t13 = gm_f_format_3s8s1g6_sso7d0d((void *)NULL, cx, NULL, &t12);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
                F.ret = t14;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t15 = gm_l2;
    F.ret = t15;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_ptr_type_plain_sanetd4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) uint8_t gm_f_ptr_type_plain_sanetd4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_result_var_rn01cvq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_result_var_rn01cvq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_stub_perform_m3dbb7g(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3, uint32_t a4, gm_b16_8 a5, gm_b16_8 a6, gm_t88rcucg1b7uk a7) {
    struct gm_fr_stub_perform_m3dbb7g F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* effect_ */
    uint32_t gm_l3; /* id */
    uint32_t gm_l4; /* op */
    gm_b16_8 gm_l5; /* vals */
    gm_b16_8 gm_l6; /* tys */
    gm_t88rcucg1b7uk gm_l7; /* ret */
    gm_b16_8 gm_l8; /* f */
    gm_b16_8 gm_l9; /* cx */
    gm_b16_8 gm_l10; /* loc */
    GM_STACK_CHECK(&F, 461u);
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
    gm_th2lqbo77pvsc gm_l11;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l2;
        uint32_t t4 = gm_l3;
        uint32_t t5 = gm_l4;
        gm_b16_8 t6 = gm_l6;
        gm_t88rcucg1b7uk t7 = gm_l7;
        gm_f_out_stub_ils4a69((void *)&gm_l11, (void *)NULL, cx, NULL, t2, t3, t4, t5, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
    if (t8) {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
        gm_l8 = t9;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 224));
    gm_l9 = t11;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    gm_tl874t2atnlh3 t14 = gm_l1;
    gm_b16_8 t15 = gm_f_src_loc_lrhtj7i((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t15;
    {
        void * t16 = gm_l0;
        gm_b16_8 t17 = gm_l8;
        gm_b16_8 t18 = gm_l9;
        void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t20, gm_srcmeaag4q4qrjl, 517, 40);
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t19) + (uintptr_t)((uint64_t)0ULL) * 16));
        gm_b16_8 t22 = gm_l10;
        gm_t0uuhaljsf410 t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t17);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 32), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 48), t22);
        gm_b0_1 t24 = gm_f_linef_icst3ps((void *)NULL, cx, NULL, t16, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t25 = gm_l0;
    gm_b0_1 t26 = gm_f_check_unwind_2hji4bl((void *)NULL, cx, NULL, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t27 = gm_l0;
        gm_t88rcucg1b7uk t28 = gm_l7;
        gm_b16_8 t29 = gm_f_zero_tlk13aa((void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t29);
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
inline __attribute__((aligned(4))) void gm_f_stub_perform_m3dbb7g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3, uint32_t a4, gm_b16_8 a5, gm_b16_8 a6, gm_t88rcucg1b7uk a7) {
    struct gm_fr_stub_perform_m3dbb7g F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* effect_ */
    uint32_t gm_l3; /* id */
    uint32_t gm_l4; /* op */
    gm_b16_8 gm_l5; /* vals */
    gm_b16_8 gm_l6; /* tys */
    gm_t88rcucg1b7uk gm_l7; /* ret */
    gm_b16_8 gm_l8; /* f */
    gm_b16_8 gm_l9; /* cx */
    gm_b16_8 gm_l10; /* loc */
    GM_STACK_CHECK(&F, 461u);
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
    gm_th2lqbo77pvsc gm_l11;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l2;
        uint32_t t4 = gm_l3;
        uint32_t t5 = gm_l4;
        gm_b16_8 t6 = gm_l6;
        gm_t88rcucg1b7uk t7 = gm_l7;
        gm_f_out_stub_ils4a69_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t2, t3, t4, t5, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
    if (t8) {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
        gm_l8 = t9;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 224));
    gm_l9 = t11;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    gm_tl874t2atnlh3 t14 = gm_l1;
    gm_b16_8 t15 = gm_f_src_loc_lrhtj7i_sso7d0d((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t15;
    {
        void * t16 = gm_l0;
        gm_b16_8 t17 = gm_l8;
        gm_b16_8 t18 = gm_l9;
        void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t20, gm_srcmeaag4q4qrjl, 517, 40);
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t19) + (uintptr_t)((uint64_t)0ULL) * 16));
        gm_b16_8 t22 = gm_l10;
        gm_t0uuhaljsf410 t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t17);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 32), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 48), t22);
        gm_b0_1 t24 = gm_f_linef_icst3ps_sso7d0d((void *)NULL, cx, NULL, t16, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t25 = gm_l0;
    gm_b0_1 t26 = gm_f_check_unwind_2hji4bl_sso7d0d((void *)NULL, cx, NULL, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t27 = gm_l0;
        gm_t88rcucg1b7uk t28 = gm_l7;
        gm_b16_8 t29 = gm_f_zero_tlk13aa_sso7d0d((void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t29);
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
