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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c8nggig81m0_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgopk5hprtb_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_chb68ggkfpc_t;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kilp8uf9em3_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint16_t f0; uint16_t f1; uint16_t f2; uint16_t f3; uint16_t f4; } gm_tdbjst0cng0lo;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { uint64_t f0; void * f1; gm_t88rcucg1b7uk f2; gm_t9805qtonbsag f3; uint8_t pe[4]; } gm_t9710lf0s8d2q;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_tl874t2atnlh3 f1; } gm_tbvif938ns15l;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tdbjst0cng0lo) == 10 && _Alignof(gm_tdbjst0cng0lo) == 2 && offsetof(gm_tdbjst0cng0lo, f0) == 0 && offsetof(gm_tdbjst0cng0lo, f1) == 2 && offsetof(gm_tdbjst0cng0lo, f2) == 4 && offsetof(gm_tdbjst0cng0lo, f3) == 6 && offsetof(gm_tdbjst0cng0lo, f4) == 8, "layout of `(u16, u16, u16, u16, u16)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_tdgfduqjheqdm;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_tb31k5l794t7p f0; uint8_t f1; uint8_t pe[7]; } gm_tgmjda3f8g6hg;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; } gm_thognv9odov03;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tf5srh4mp4b3i f1; uint8_t f2; uint8_t pe[7]; } gm_tjpqvfd72o62u;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[3]; gm_tl874t2atnlh3 f3; gm_t9qkh0rsooc8d f4; uint8_t pe[3]; } gm_tmb01slovb6mb;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
typedef struct { void * f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t7bjbmukv26e7;
typedef struct { gm_tbvif938ns15l f0; uint8_t f1; uint8_t pe[3]; } gm_t84dv0cg48dut;
typedef struct { gm_tjpqvfd72o62u f0; uint8_t f1; uint8_t pe[7]; } gm_t8cc1mtbrhlpt;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t9710lf0s8d2q) == 32 && _Alignof(gm_t9710lf0s8d2q) == 8 && offsetof(gm_t9710lf0s8d2q, f0) == 0 && offsetof(gm_t9710lf0s8d2q, f1) == 8 && offsetof(gm_t9710lf0s8d2q, f2) == 16 && offsetof(gm_t9710lf0s8d2q, f3) == 20, "layout of `PendingConst`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tbvif938ns15l) == 16 && _Alignof(gm_tbvif938ns15l) == 4 && offsetof(gm_tbvif938ns15l, f0) == 0 && offsetof(gm_tbvif938ns15l, f1) == 4, "layout of `(win64: bool, span: Span)`");
typedef struct { gm_tibupt4dmcqai f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; gm_t79rbdv4rafe5 f2; uint8_t f3; uint8_t pe[7]; } gm_tcfiotghd1s5k;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tdgfduqjheqdm) == 64 && _Alignof(gm_tdgfduqjheqdm) == 8 && offsetof(gm_tdgfduqjheqdm, f0) == 0 && offsetof(gm_tdgfduqjheqdm, f1) == 8 && offsetof(gm_tdgfduqjheqdm, f2) == 24 && offsetof(gm_tdgfduqjheqdm, f3) == 40 && offsetof(gm_tdgfduqjheqdm, f4) == 48 && offsetof(gm_tdgfduqjheqdm, f5) == 56, "layout of `FnDef`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tgmjda3f8g6hg) == 24 && _Alignof(gm_tgmjda3f8g6hg) == 8 && offsetof(gm_tgmjda3f8g6hg, f0) == 0 && offsetof(gm_tgmjda3f8g6hg, f1) == 16, "layout of `?(u32, usize)`");
typedef struct { uint64_t f0; gm_t5v0c8ia6a5mo f1; } gm_tgsvmddj3e85e;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thognv9odov03) == 40 && _Alignof(gm_thognv9odov03) == 8 && offsetof(gm_thognv9odov03, f0) == 0 && offsetof(gm_thognv9odov03, f1) == 8 && offsetof(gm_thognv9odov03, f2) == 24, "layout of `ForeignFn`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
_Static_assert(sizeof(gm_tjpqvfd72o62u) == 32 && _Alignof(gm_tjpqvfd72o62u) == 8 && offsetof(gm_tjpqvfd72o62u, f0) == 0 && offsetof(gm_tjpqvfd72o62u, f1) == 8 && offsetof(gm_tjpqvfd72o62u, f2) == 24, "layout of `SoaInfo`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; void * f2; gm_th2lqbo77pvsc f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_tlivgedjs5ps3;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tmb01slovb6mb) == 40 && _Alignof(gm_tmb01slovb6mb) == 8 && offsetof(gm_tmb01slovb6mb, f0) == 0 && offsetof(gm_tmb01slovb6mb, f1) == 16 && offsetof(gm_tmb01slovb6mb, f2) == 20 && offsetof(gm_tmb01slovb6mb, f3) == 24 && offsetof(gm_tmb01slovb6mb, f4) == 36, "layout of `LocalDecl`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { uint64_t f0; gm_b16_8 f1; gm_t88rcucg1b7uk f2; uint8_t p3[4]; uint64_t f3; void * f4; uint8_t f5; uint8_t p6[7]; gm_th2lqbo77pvsc f6; gm_tf5srh4mp4b3i f7; void * f8; } gm_tq7qjpkmqmc5s;
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; } gm_ts686ckv8ehm2;
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { gm_t08olq97rscn3 f0; gm_tlivgedjs5ps3 f1; } gm_t70h2c775g4n7;
_Static_assert(sizeof(gm_t7bjbmukv26e7) == 64 && _Alignof(gm_t7bjbmukv26e7) == 8 && offsetof(gm_t7bjbmukv26e7, f0) == 0 && offsetof(gm_t7bjbmukv26e7, f1) == 8 && offsetof(gm_t7bjbmukv26e7, f2) == 24 && offsetof(gm_t7bjbmukv26e7, f3) == 48, "layout of `WhenItems`");
_Static_assert(sizeof(gm_t84dv0cg48dut) == 20 && _Alignof(gm_t84dv0cg48dut) == 4 && offsetof(gm_t84dv0cg48dut, f0) == 0 && offsetof(gm_t84dv0cg48dut, f1) == 16, "layout of `?(win64: bool, span: Span)`");
_Static_assert(sizeof(gm_t8cc1mtbrhlpt) == 40 && _Alignof(gm_t8cc1mtbrhlpt) == 8 && offsetof(gm_t8cc1mtbrhlpt, f0) == 0 && offsetof(gm_t8cc1mtbrhlpt, f1) == 32, "layout of `?SoaInfo`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tcfiotghd1s5k) == 88 && _Alignof(gm_tcfiotghd1s5k) == 8 && offsetof(gm_tcfiotghd1s5k, f0) == 0 && offsetof(gm_tcfiotghd1s5k, f1) == 24 && offsetof(gm_tcfiotghd1s5k, f2) == 40 && offsetof(gm_tcfiotghd1s5k, f3) == 80, "layout of `TestDecl`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tgsvmddj3e85e) == 64 && _Alignof(gm_tgsvmddj3e85e) == 8 && offsetof(gm_tgsvmddj3e85e, f0) == 0 && offsetof(gm_tgsvmddj3e85e, f1) == 8, "layout of `(usize, ParamInfo)`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tv2uf4leil5hq v0; gm_t7bjbmukv26e7 v1; void * v2; gm_tcfiotghd1s5k v3; void * v4; } f1; } gm_tkoope2qgegd9;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; uint64_t f2; gm_b16_8 f3; gm_t88rcucg1b7uk f4; uint8_t p5[4]; gm_tnpifv20irnph f5; gm_b16_8 f6; gm_tqu3m2l3n8mnc f7; uint8_t f8; uint8_t p9[3]; gm_t9805qtonbsag f9; uint8_t p10[4]; uint64_t f10; gm_b16_8 f11; gm_b16_8 f12; gm_b16_8 f13; } gm_tl3kk5hlfr2df;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tlivgedjs5ps3) == 72 && _Alignof(gm_tlivgedjs5ps3) == 8 && offsetof(gm_tlivgedjs5ps3, f0) == 0 && offsetof(gm_tlivgedjs5ps3, f1) == 16 && offsetof(gm_tlivgedjs5ps3, f2) == 24 && offsetof(gm_tlivgedjs5ps3, f3) == 32 && offsetof(gm_tlivgedjs5ps3, f4) == 56, "layout of `FnSig`");
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tq7qjpkmqmc5s) == 104 && _Alignof(gm_tq7qjpkmqmc5s) == 8 && offsetof(gm_tq7qjpkmqmc5s, f0) == 0 && offsetof(gm_tq7qjpkmqmc5s, f1) == 8 && offsetof(gm_tq7qjpkmqmc5s, f2) == 24 && offsetof(gm_tq7qjpkmqmc5s, f3) == 32 && offsetof(gm_tq7qjpkmqmc5s, f4) == 40 && offsetof(gm_tq7qjpkmqmc5s, f5) == 48 && offsetof(gm_tq7qjpkmqmc5s, f6) == 56 && offsetof(gm_tq7qjpkmqmc5s, f7) == 80 && offsetof(gm_tq7qjpkmqmc5s, f8) == 96, "layout of `GlobalInfo`");
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_ts686ckv8ehm2) == 40 && _Alignof(gm_ts686ckv8ehm2) == 8 && offsetof(gm_ts686ckv8ehm2, f0) == 0 && offsetof(gm_ts686ckv8ehm2, f1) == 32, "layout of `(name: Ident, ty: ^Expr)`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_t70h2c775g4n7) == 104 && _Alignof(gm_t70h2c775g4n7) == 8 && offsetof(gm_t70h2c775g4n7, f0) == 0 && offsetof(gm_t70h2c775g4n7, f1) == 32, "layout of `(name: Ident, sig: FnSig)`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
typedef struct { gm_tl3kk5hlfr2df f0; uint8_t f1; uint8_t pe[7]; } gm_te9r4j5mqom5p;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t70h2c775g4n7 v0; gm_ts686ckv8ehm2 v1; } f1; } gm_tg69e9d4krfe7;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tkoope2qgegd9) == 96 && _Alignof(gm_tkoope2qgegd9) == 8 && offsetof(gm_tkoope2qgegd9, f0) == 0 && offsetof(gm_tkoope2qgegd9, f1) == 8, "layout of `ItemKind`");
_Static_assert(sizeof(gm_tl3kk5hlfr2df) == 200 && _Alignof(gm_tl3kk5hlfr2df) == 8 && offsetof(gm_tl3kk5hlfr2df, f0) == 0 && offsetof(gm_tl3kk5hlfr2df, f1) == 16 && offsetof(gm_tl3kk5hlfr2df, f2) == 32 && offsetof(gm_tl3kk5hlfr2df, f3) == 40 && offsetof(gm_tl3kk5hlfr2df, f4) == 56 && offsetof(gm_tl3kk5hlfr2df, f5) == 64 && offsetof(gm_tl3kk5hlfr2df, f6) == 80 && offsetof(gm_tl3kk5hlfr2df, f7) == 96 && offsetof(gm_tl3kk5hlfr2df, f8) == 128 && offsetof(gm_tl3kk5hlfr2df, f9) == 132 && offsetof(gm_tl3kk5hlfr2df, f10) == 144 && offsetof(gm_tl3kk5hlfr2df, f11) == 152 && offsetof(gm_tl3kk5hlfr2df, f12) == 168 && offsetof(gm_tl3kk5hlfr2df, f13) == 184, "layout of `FnSig`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; gm_th2lqbo77pvsc f2; gm_b16_8 f3; gm_t9qkh0rsooc8d f4; uint8_t p5[7]; gm_tkoope2qgegd9 f5; } gm_tvpnktv5fo8nl;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { gm_b16_8 f0; gm_tg69e9d4krfe7 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t7rh4gj19r55v;
_Static_assert(sizeof(gm_te9r4j5mqom5p) == 208 && _Alignof(gm_te9r4j5mqom5p) == 8 && offsetof(gm_te9r4j5mqom5p, f0) == 0 && offsetof(gm_te9r4j5mqom5p, f1) == 200, "layout of `?FnSig`");
_Static_assert(sizeof(gm_tg69e9d4krfe7) == 112 && _Alignof(gm_tg69e9d4krfe7) == 8 && offsetof(gm_tg69e9d4krfe7, f0) == 0 && offsetof(gm_tg69e9d4krfe7, f1) == 8, "layout of `ForeignMemberKind`");
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; gm_t5sshbe29di0m v1; uint8_t v2; } f1; } gm_thpk8dcp27dtj;
_Static_assert(sizeof(gm_tvpnktv5fo8nl) == 160 && _Alignof(gm_tvpnktv5fo8nl) == 8 && offsetof(gm_tvpnktv5fo8nl, f0) == 0 && offsetof(gm_tvpnktv5fo8nl, f1) == 4 && offsetof(gm_tvpnktv5fo8nl, f2) == 16 && offsetof(gm_tvpnktv5fo8nl, f3) == 40 && offsetof(gm_tvpnktv5fo8nl, f4) == 56 && offsetof(gm_tvpnktv5fo8nl, f5) == 64, "layout of `Item`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; uint32_t v3; gm_tiilmfd16v3fc v4; gm_tnpifv20irnph v5; uint32_t v6; gm_tcc1rq4n1avb2 v7; gm_t88rcucg1b7uk v8; gm_thpk8dcp27dtj v9; uint64_t v10; gm_t88rcucg1b7uk v11; } f1; } gm_t6c63nqn0p47o;
_Static_assert(sizeof(gm_t7rh4gj19r55v) == 144 && _Alignof(gm_t7rh4gj19r55v) == 8 && offsetof(gm_t7rh4gj19r55v, f0) == 0 && offsetof(gm_t7rh4gj19r55v, f1) == 16 && offsetof(gm_t7rh4gj19r55v, f2) == 128, "layout of `ForeignMember`");
_Static_assert(sizeof(gm_thpk8dcp27dtj) == 104 && _Alignof(gm_thpk8dcp27dtj) == 8 && offsetof(gm_thpk8dcp27dtj, f0) == 0 && offsetof(gm_thpk8dcp27dtj, f1) == 8, "layout of `Untyped`");
_Static_assert(sizeof(gm_t6c63nqn0p47o) == 112 && _Alignof(gm_t6c63nqn0p47o) == 8 && offsetof(gm_t6c63nqn0p47o, f0) == 0 && offsetof(gm_t6c63nqn0p47o, f1) == 8, "layout of `DeclValue`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t6c63nqn0p47o v0; } f1; } gm_tpvb4j5d0u97f;
_Static_assert(sizeof(gm_tpvb4j5d0u97f) == 120 && _Alignof(gm_tpvb4j5d0u97f) == 8 && offsetof(gm_tpvb4j5d0u97f, f0) == 0 && offsetof(gm_tpvb4j5d0u97f, f1) == 8, "layout of `DeclState`");
struct gm_fr_add_fn_t4t83qh {
    gm_frame h;
    gm_tl3kk5hlfr2df l1; /* sig */
    gm_tdgfduqjheqdm l2; /* def */
    uint32_t ret;
};
struct gm_fr_apply_callconv_197l87p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_callconv_attr_dd08ovc {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_callconv_fn_ptr_l9kavc3 {
    gm_frame h;
    gm_tkacitepg5fk0 l8; /* a */
    gm_tddtjfggdat0d l10; /* sig */
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_declare_foreign_6s86jje {
    gm_frame h;
    gm_t7rh4gj19r55v l12; /* member */
    gm_tkacitepg5fk0 l18; /* a */
    gm_t6c63nqn0p47o l33; /* value */
    gm_tlivgedjs5ps3 l35; /* sig */
    gm_tvpnktv5fo8nl l41; /* item */
    gm_t6c63nqn0p47o ret;
};
struct gm_fr_declare_foreign_fn_u3dekca {
    gm_frame h;
    gm_te9r4j5mqom5p l4; /* resolved */
    gm_tl3kk5hlfr2df l5; /* r */
    gm_t5v0c8ia6a5mo l9; /* p */
    gm_trqfvmjtt4sij l11; /* params */
    gm_trqfvmjtt4sij l12; /* locals */
    gm_t5v0c8ia6a5mo l16; /* p */
    gm_t9805qtonbsag ret;
};
struct gm_fr_declare_global_729nttf {
    gm_frame h;
    gm_t6c63nqn0p47o ret;
};
struct gm_fr_empty_effects_r0iv3pv {
    gm_frame h;
    gm_tnpifv20irnph ret;
};
struct gm_fr_empty_slice_1fu8oa9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_3jt8vgk {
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
struct gm_fr_empty_slice_92arfe8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_93on7ms {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_atlcs4j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_cp9r5v5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fh7svmj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g6fvoq5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_nqsj3l3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ot5ttb7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_uphdt5g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_error_89glhjr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_ki8i3k6 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_escape_debug_lu2p5se {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_export_fn_8hcuasc {
    gm_frame h;
    gm_tl3kk5hlfr2df l4; /* sig */
    gm_t5v0c8ia6a5mo l11; /* p */
    gm_b0_1 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_hashed_teeh1mt {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_ovslcai {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_foreign_info_e0kd6uc {
    gm_frame h;
    gm_thognv9odov03 l4; /* x */
    gm_thognv9odov03 ret;
};
struct gm_fr_format_2ng6k0e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3mrt8ba {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_69lunt5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_a14ppi0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_du76tsh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e79cvtl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_fea89f6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_g6mj4ou {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_k3kbc4n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mh1raea {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mprr1lp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_oq9akg7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qds4t66 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rb3ud4d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_v2s58vm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_espvf96 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_is_alnum_n81ervr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_alpha_12215ga {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_c_compatible_2hi3vi8 {
    gm_frame h;
    gm_tddtjfggdat0d l5; /* sig */
    gm_tpautr4br7h3l l13; /* def */
    gm_t0mglksrkfa5e l17; /* f */
    gm_t0mglksrkfa5e l21; /* f */
    uint8_t ret;
};
struct gm_fr_is_digit_2hoggnj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_lower_4ebokoh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_unit_n83ttnb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_upper_iekrftp {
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
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_084fcd6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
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
struct gm_fr_lookup_59juqoo {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_1arl00s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_472i7vl {
    gm_frame h;
    gm_tl3kk5hlfr2df l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_4p3ivmb {
    gm_frame h;
    gm_tq7qjpkmqmc5s l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7jrb8if {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_am7bo0v {
    gm_frame h;
    gm_tmb01slovb6mb l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d1r4h19 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_krl2rii {
    gm_frame h;
    gm_thognv9odov03 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_roqi806 {
    gm_frame h;
    gm_tdgfduqjheqdm l1; /* x */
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
struct gm_fr_regrow_8r12kcb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_9a4nica {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_icepq2q {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_m244brh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ohmrmof {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_qa970u6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ta3kthk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_tk5tca7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_set_state_3j300fi {
    gm_frame h;
    gm_tpvb4j5d0u97f l2; /* v */
    gm_b0_1 ret;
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
struct gm_fr_slice_5dt9121 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_source_location_ty_slllard {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_string_ty_j74ff0o {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_sys_effect_97o96a1 {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_sys_set_pqe8mto {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* one */
    gm_tnpifv20irnph ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_trap_hook_fn_5c0a4ds {
    gm_frame h;
    gm_tl3kk5hlfr2df l3; /* sig */
    gm_b0_1 ret;
};
struct gm_fr_u8_ty_afkvj25 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unsupported_t7lgvp9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unsupported_value_sufn4da {
    gm_frame h;
    gm_t6c63nqn0p47o ret;
};
struct gm_fr_uses_native_inssqlq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_within_sys_otp5qp6 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_write_146u7aa {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqkricceou4u(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) uint32_t gm_f_add_fn_t4t83qh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
inline __attribute__((aligned(4))) uint32_t gm_f_add_fn_t4t83qh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) uint64_t gm_f_add_member_0jvs7ug(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, const void * a3);
__attribute__((aligned(4))) uint64_t gm_f_add_member_0jvs7ug_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, const void * a3);
__attribute__((aligned(4))) uint64_t gm_f_add_module_3cgsegf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint64_t gm_f_add_module_3cgsegf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_apply_callconv_197l87p(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_apply_callconv_197l87p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_callconv_attr_dd08ovc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_callconv_attr_dd08ovc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_callconv_fn_ptr_l9kavc3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_callconv_fn_ptr_l9kavc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_declare_foreign_6s86jje(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_declare_foreign_6s86jje_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_declare_foreign_fn_u3dekca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_declare_foreign_fn_u3dekca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_declare_global_729nttf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_declare_global_729nttf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_decode_rune_ugbib8e(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_effect_set_vtcpipr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_effect_set_vtcpipr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1fu8oa9(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6trg8r7(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_93on7ms(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atlcs4j(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_cp9r5v5(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fh7svmj(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g6fvoq5(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_nqsj3l3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ot5ttb7(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_uphdt5g(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_escape_debug_lu2p5se(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_escape_debug_lu2p5se_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_export_fn_8hcuasc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_export_fn_8hcuasc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_teeh1mt(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ovslcai(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_foreign_info_e0kd6uc(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_thognv9odov03 gm_f_foreign_info_e0kd6uc_c(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2ng6k0e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2ng6k0e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3mrt8ba(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3mrt8ba_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_69lunt5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_69lunt5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a14ppi0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a14ppi0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_du76tsh(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_du76tsh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fea89f6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fea89f6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g6mj4ou(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g6mj4ou_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k3kbc4n(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k3kbc4n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mh1raea(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mh1raea_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mprr1lp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mprr1lp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_oq9akg7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_oq9akg7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qds4t66(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qds4t66_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rb3ud4d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rb3ud4d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v2s58vm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v2s58vm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_get_nt3g9ko(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_alnum_n81ervr(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_alpha_12215ga(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_c_compatible_2hi3vi8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2);
__attribute__((aligned(4))) uint8_t gm_f_is_c_compatible_2hi3vi8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_is_digit_2hoggnj(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_lower_4ebokoh(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_runtime_symbol_rj1sp7s(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_upper_iekrftp(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_084fcd6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_084fcd6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_59juqoo(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1arl00s(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1arl00s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_472i7vl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_472i7vl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_4p3ivmb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_4p3ivmb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7jrb8if(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7jrb8if_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_am7bo0v(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_am7bo0v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_krl2rii(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_krl2rii_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_roqi806(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_roqi806_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8r12kcb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8r12kcb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_9a4nica(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_9a4nica_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_icepq2q(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_icepq2q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ohmrmof(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ohmrmof_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qa970u6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qa970u6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ta3kthk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ta3kthk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tk5tca7(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tk5tca7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_resolve_fn_sig_pamuhve(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint8_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_resolve_fn_sig_pamuhve_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint8_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_type_jjodbei(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_type_jjodbei_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_state_3j300fi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_state_3j300fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_source_location_ty_slllard(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_source_location_ty_slllard_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_state_a5bnsjb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_state_a5bnsjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_sys_effect_97o96a1(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_sys_effect_97o96a1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_sys_set_pqe8mto(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_sys_set_pqe8mto_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_trap_hook_fn_5c0a4ds(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_trap_hook_fn_5c0a4ds_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_unsupported_value_sufn4da(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_unsupported_value_sufn4da_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_uses_native_inssqlq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_uses_native_inssqlq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_utf8_valid_a8oc1t8(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_within_sys_otp5qp6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_within_sys_otp5qp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_146u7aa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_146u7aa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_e55tuqo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_e55tuqo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_b16_8 a3);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
extern const gm_c3t36dlh4g5_t gm_c3t36dlh4g5[1] __attribute__((aligned(8)));
extern const gm_c8nggig81m0_t gm_c8nggig81m0[1] __attribute__((aligned(8)));
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const gm_cgopk5hprtb_t gm_cgopk5hprtb[1] __attribute__((aligned(8)));
extern const gm_chb68ggkfpc_t gm_chb68ggkfpc[1] __attribute__((aligned(8)));
extern const uint8_t gm_cs7sucfm4lh[1] __attribute__((aligned(1)));
extern const gm_kilp8uf9em3_t gm_kilp8uf9em3[1] __attribute__((aligned(8)));
extern const uint8_t gm_s01kcog235p88[45];
extern const uint8_t gm_s0f7k3o2l717f[21];
extern const uint8_t gm_s1de3v91lp97g[106];
extern const uint8_t gm_s22g482qk7a40[3];
extern const uint8_t gm_s26gmgbksn2pm[61];
extern const uint8_t gm_s2gnpj7k4l22n[2];
extern const uint8_t gm_s2v5amvfkfoll[3];
extern const uint8_t gm_s310nl8k9dnl2[59];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s43ls0s4m665j[57];
extern const uint8_t gm_s4i1t9tcolakn[48];
extern const uint8_t gm_s4nl1jq95dg65[111];
extern const uint8_t gm_s523ivho5m3dq[13];
extern const uint8_t gm_s5974q1kmorlc[52];
extern const uint8_t gm_s5nig6ebl26qo[61];
extern const uint8_t gm_s6aprmc3mqp0t[2];
extern const uint8_t gm_s6gt8b7hsisgu[3];
extern const uint8_t gm_s6ket4hq2umi0[51];
extern const uint8_t gm_s7v0kgsq3q7vf[57];
extern const uint8_t gm_s80p0ld1j6rfg[10];
extern const uint8_t gm_s81csu1l86dmv[52];
extern const uint8_t gm_s8kfjp2od2jrl[51];
extern const uint8_t gm_s8ro53eq54s60[44];
extern const uint8_t gm_s9cb6j5ok7bdk[3];
extern const uint8_t gm_sa291memmphhk[15];
extern const uint8_t gm_sa902c1tbtg0i[4];
extern const uint8_t gm_sbaogg9p69n9f[38];
extern const uint8_t gm_scj8qp34gs3m8[58];
extern const uint8_t gm_scl6is0vlr1m0[62];
extern const uint8_t gm_sg0tsttb54h9c[85];
extern const uint8_t gm_sge2cgjaklnf2[5];
extern const uint8_t gm_shror0skne60i[45];
extern const uint8_t gm_shud0j6jb8ucc[37];
extern const uint8_t gm_si3qm04ntebij[6];
extern const uint8_t gm_sif4kr35r5dhh[81];
extern const uint8_t gm_sig8ahbvm8eb8[10];
extern const uint8_t gm_siqa65grpcsk9[99];
extern const uint8_t gm_sj2jft9n0jm50[3];
extern const uint8_t gm_sj2ngf6ro6oja[65];
extern const uint8_t gm_sje4rbc88csdu[7];
extern const uint8_t gm_sjmngec2on365[5];
extern const uint8_t gm_smee1janbl2t9[3];
extern const uint8_t gm_snja7imrvdfb7[11];
extern const uint8_t gm_sog4rksrmsqd2[5];
extern const uint8_t gm_soo4rtckloi4d[13];
extern const uint8_t gm_sottk452c14qm[56];
extern const uint8_t gm_sovqp4emsh0q8[5];
extern const uint8_t gm_spqalnn72r2cn[34];
extern const uint8_t gm_spvg0rt0dloah[9];
extern const uint8_t gm_sq74a8ckacjn2[41];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srccvj6up3gbolp[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srcmhupam4se3h5[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_sstqe1228ic6k[51];
extern const uint8_t gm_st4bliqvgaqre[127];
extern const uint8_t gm_stm1tprvbfoip[58];
extern const uint8_t gm_str26682vod5l[38];
extern const uint8_t gm_su274du674a98[38];
extern const uint8_t gm_su41v0g030vmk[95];
extern const gm_tmpl gm_tpl0ej2jrvho6u0;
extern const gm_tmpl gm_tpl0j5i33et5u62;
extern const gm_tmpl gm_tpl128vde47jcsu;
extern const gm_tmpl gm_tpl5rd4283boomi;
extern const gm_tmpl gm_tpl74mr52kbqst5;
extern const gm_tmpl gm_tpl7e5tr64a0u6e;
extern const gm_tmpl gm_tpl86cip41cbf58;
extern const gm_tmpl gm_tpl9d1siq0c9pir;
extern const gm_tmpl gm_tpl9kqhb5r0uube;
extern const gm_tmpl gm_tplbp75knfmjbql;
extern const gm_tmpl gm_tplduutdqd8m5r5;
extern const gm_tmpl gm_tplf0gekbh2mtku;
extern const gm_tmpl gm_tplf9434bnahqi1;
extern const gm_tmpl gm_tplijibrlknrr0j;
extern const gm_tmpl gm_tplkh4k0ikfsmp6;
extern const gm_tmpl gm_tpll8q455cp9mhi;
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
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint16_t, a) == GM_LD(uint16_t, b);
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline bool gm_eqkricceou4u(const uint8_t *a, const uint8_t *b) {
    if (a[4] != b[4]) return false;
    return !a[4] || gm_eq467d5cm1d5(a, b);
}
inline __attribute__((aligned(4))) uint32_t gm_f_add_fn_t4t83qh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_add_fn_t4t83qh F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 456);
        gm_b0_1 t4 = gm_f_push_472i7vl((void *)NULL, cx, NULL, t3, &(*(gm_tl3kk5hlfr2df *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 496);
        gm_b0_1 t7 = gm_f_push_roqi806((void *)NULL, cx, NULL, t6, &(*(gm_tdgfduqjheqdm *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 456) + 8));
    uint64_t x12 = t9;
    uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
    if (o11) gm_trap("integer overflow in `-`", gm_srcmhupam4se3h5, 573, 6);
    uint64_t t13 = r10;
    if (!((uint64_t)(t13) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcmhupam4se3h5, 573, 5);
    uint32_t t14 = (uint32_t)t13;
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
inline __attribute__((aligned(4))) uint32_t gm_f_add_fn_t4t83qh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_add_fn_t4t83qh F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 456);
        gm_b0_1 t4 = gm_f_push_472i7vl_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tl3kk5hlfr2df *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 496);
        gm_b0_1 t7 = gm_f_push_roqi806_sso7d0d((void *)NULL, cx, NULL, t6, &(*(gm_tdgfduqjheqdm *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 456) + 8));
    uint64_t x12 = t9;
    uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
    if (o11) gm_trap("integer overflow in `-`", gm_srcmhupam4se3h5, 573, 6);
    uint64_t t13 = r10;
    if (!((uint64_t)(t13) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcmhupam4se3h5, 573, 5);
    uint32_t t14 = (uint32_t)t13;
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
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_effects_r0iv3pv F;
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&t2));
    gm_tnpifv20irnph t4;
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 0), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1fu8oa9(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_1fu8oa9 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 64)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3jt8vgk F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_92arfe8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_93on7ms(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_93on7ms F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atlcs4j(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_atlcs4j F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 72)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_cp9r5v5(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_cp9r5v5 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_g3tddrb F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 96)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g6fvoq5(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_g6fvoq5 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_nqsj3l3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_nqsj3l3 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 104)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ot5ttb7(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ot5ttb7 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 200)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_uphdt5g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_uphdt5g F;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_error_ki8i3k6 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)27ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_error_ki8i3k6 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)27ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2ng6k0e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2ng6k0e F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8kfjp2od2jrl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl86cip41cbf58), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2ng6k0e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2ng6k0e F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8kfjp2od2jrl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl86cip41cbf58), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3mrt8ba(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3mrt8ba F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s26gmgbksn2pm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(60));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbp75knfmjbql), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3mrt8ba_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3mrt8ba F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s26gmgbksn2pm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(60));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbp75knfmjbql), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_69lunt5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_69lunt5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s01kcog235p88));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl74mr52kbqst5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_69lunt5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_69lunt5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s01kcog235p88));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl74mr52kbqst5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a14ppi0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_a14ppi0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stm1tprvbfoip));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(57));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9kqhb5r0uube), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a14ppi0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_a14ppi0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stm1tprvbfoip));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(57));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9kqhb5r0uube), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_du76tsh(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_du76tsh F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scl6is0vlr1m0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7e5tr64a0u6e), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_du76tsh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_du76tsh F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scl6is0vlr1m0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7e5tr64a0u6e), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fea89f6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fea89f6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sstqe1228ic6k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0ej2jrvho6u0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fea89f6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fea89f6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sstqe1228ic6k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0ej2jrvho6u0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g6mj4ou(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g6mj4ou F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sif4kr35r5dhh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(80));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5rd4283boomi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g6mj4ou_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g6mj4ou F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sif4kr35r5dhh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(80));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5rd4283boomi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k3kbc4n(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_k3kbc4n F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su41v0g030vmk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(94));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplduutdqd8m5r5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k3kbc4n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_k3kbc4n F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su41v0g030vmk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(94));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplduutdqd8m5r5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mh1raea(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mh1raea F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spqalnn72r2cn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(33));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf9434bnahqi1), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mh1raea_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mh1raea F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spqalnn72r2cn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(33));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf9434bnahqi1), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mprr1lp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mprr1lp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4i1t9tcolakn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplijibrlknrr0j), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mprr1lp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mprr1lp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4i1t9tcolakn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplijibrlknrr0j), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_oq9akg7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_oq9akg7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq74a8ckacjn2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf0gekbh2mtku), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_oq9akg7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_oq9akg7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq74a8ckacjn2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf0gekbh2mtku), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qds4t66(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qds4t66 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shror0skne60i));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplkh4k0ikfsmp6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qds4t66_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qds4t66 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shror0skne60i));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplkh4k0ikfsmp6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rb3ud4d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_rb3ud4d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg0tsttb54h9c));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(84));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl128vde47jcsu), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rb3ud4d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_rb3ud4d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg0tsttb54h9c));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(84));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl128vde47jcsu), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v2s58vm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_v2s58vm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5974q1kmorlc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0j5i33et5u62), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v2s58vm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_v2s58vm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5974q1kmorlc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0j5i33et5u62), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_error_8k27gd1 F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_tlehlk3mrhb8h t4;
    gm_f_kind_jcnt4hm((void *)&t4, t2, GM_CONV(gm_csguankko4lmhd, t3));
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)((t5 == ((uint8_t)27ULL)));
    gm_tlehlk3mrhb8h t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)27ULL));
    F.ret = t6;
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
inline __attribute__((aligned(4))) void gm_f_list_084fcd6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_084fcd6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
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
inline __attribute__((aligned(4))) void gm_f_list_084fcd6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_084fcd6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1arl00s(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1arl00s F;
    void * gm_l0; /* l */
    gm_tbgd14esf0jvi gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_93on7ms();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_qa970u6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1arl00s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1arl00s F;
    void * gm_l0; /* l */
    gm_tbgd14esf0jvi gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_93on7ms();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_qa970u6_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_472i7vl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_472i7vl F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ot5ttb7();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_icepq2q((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 200), ((uint8_t *)a1), 200);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 200)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_472i7vl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_472i7vl F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ot5ttb7();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_icepq2q_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 200), ((uint8_t *)a1), 200);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 200)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_4p3ivmb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_4p3ivmb F;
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
        gm_b16_8 t9 = gm_f_empty_slice_nqsj3l3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_tk5tca7((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 104), ((uint8_t *)a1), 104);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 104)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_4p3ivmb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_4p3ivmb F;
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
        gm_b16_8 t9 = gm_f_empty_slice_nqsj3l3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_tk5tca7_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 104), ((uint8_t *)a1), 104);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 104)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7jrb8if(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7jrb8if F;
    void * gm_l0; /* l */
    gm_t9710lf0s8d2q gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_g6fvoq5();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ohmrmof((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7jrb8if_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7jrb8if F;
    void * gm_l0; /* l */
    gm_t9710lf0s8d2q gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_g6fvoq5();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ohmrmof_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d1r4h19 F;
    void * gm_l0; /* l */
    gm_tiilmfd16v3fc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_92arfe8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_m244brh((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d1r4h19 F;
    void * gm_l0; /* l */
    gm_tiilmfd16v3fc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_92arfe8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_m244brh_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_krl2rii(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_krl2rii F;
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
        gm_b16_8 t9 = gm_f_empty_slice_cp9r5v5();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ta3kthk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_krl2rii_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_krl2rii F;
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
        gm_b16_8 t9 = gm_f_empty_slice_cp9r5v5();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ta3kthk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_roqi806(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_roqi806 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1fu8oa9();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_9a4nica((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)a1), 64);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_roqi806_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_roqi806 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1fu8oa9();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_9a4nica_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)a1), 64);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_9a4nica(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_9a4nica F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)64ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_9a4nica_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_9a4nica F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)64ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_icepq2q(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_icepq2q F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)200ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_icepq2q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_icepq2q F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)200ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_m244brh F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_m244brh F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ohmrmof(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ohmrmof F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ohmrmof_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ohmrmof F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qa970u6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_qa970u6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qa970u6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_qa970u6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ta3kthk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ta3kthk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ta3kthk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ta3kthk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tk5tca7(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_tk5tca7 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)104ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tk5tca7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_tk5tca7 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)104ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_state_3j300fi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2) {
    struct gm_fr_set_state_3j300fi F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* id */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        void * t2 = gm_l0;
        uint64_t t3 = gm_l1;
        gm_tpvb4j5d0u97f t4;
        gm_f_state_a5bnsjb((void *)&t4, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, (((uint8_t *)t5) + 416));
        uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 416) + 8));
        uint64_t t8 = gm_l1;
        if ((uintptr_t)t8 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t8, t7, gm_srclv0dcbbfhves, 855, 5);
        memmove((((uint8_t *)t6) + (uintptr_t)t8 * 120), ((uint8_t *)&F.l2), 120);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_state_3j300fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2) {
    struct gm_fr_set_state_3j300fi F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* id */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        void * t2 = gm_l0;
        uint64_t t3 = gm_l1;
        gm_tpvb4j5d0u97f t4;
        gm_f_state_a5bnsjb_sso7d0d((void *)&t4, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, (((uint8_t *)t5) + 416));
        uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 416) + 8));
        uint64_t t8 = gm_l1;
        if ((uintptr_t)t8 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t8, t7, gm_srclv0dcbbfhves, 855, 5);
        memmove((((uint8_t *)t6) + (uintptr_t)t8 * 120), ((uint8_t *)&F.l2), 120);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) void gm_f_unsupported_value_sufn4da(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_value_sufn4da F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_b0_1 t5 = gm_f_unsupported_t7lgvp9((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)12ULL));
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
inline __attribute__((aligned(4))) void gm_f_unsupported_value_sufn4da_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_value_sufn4da F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_b0_1 t5 = gm_f_unsupported_t7lgvp9_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)12ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_uses_native_inssqlq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_uses_native_inssqlq F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (!gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 488);
        gm_tl874t2atnlh3 t7 = gm_l1;
        gm_b16_8 t8 = gm_l2;
        gm_tbgd14esf0jvi t9;
        GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t9 + 0), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b0_1 t10 = gm_f_push_1arl00s((void *)NULL, cx, NULL, t6, &t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_uses_native_inssqlq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_uses_native_inssqlq F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (!gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 488);
        gm_tl874t2atnlh3 t7 = gm_l1;
        gm_b16_8 t8 = gm_l2;
        gm_tbgd14esf0jvi t9;
        GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t9 + 0), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b0_1 t10 = gm_f_push_1arl00s_sso7d0d((void *)NULL, cx, NULL, t6, &t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_146u7aa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_146u7aa F;
    void * gm_l0; /* l */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_snja7imrvdfb7));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_e55tuqo((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9d1siq0c9pir), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_146u7aa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_146u7aa F;
    void * gm_l0; /* l */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_snja7imrvdfb7));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_e55tuqo_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9d1siq0c9pir), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_apply_callconv_197l87p(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_apply_callconv_197l87p F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    uint8_t gm_l2; /* win64 */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_tnpifv20irnph gm_l4; /* effects */
    GM_STACK_CHECK(&F, 242u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t t2 = gm_l2;
    uint8_t t3 = (uint8_t)!t2;
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 456));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 456) + 8));
    uint32_t t7 = gm_l1;
    if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srccvj6up3gbolp, 248, 16);
    gm_tnpifv20irnph t8 = GM_LD(gm_tnpifv20irnph, ((((uint8_t *)t5) + (uintptr_t)t7 * 200) + 64));
    gm_l4 = t8;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 456));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 456) + 8));
    uint32_t t12 = gm_l1;
    if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srccvj6up3gbolp, 249, 8);
    uint64_t t13 = GM_LD(uint64_t, (((((uint8_t *)t10) + (uintptr_t)t12 * 200) + 80) + 8));
    uint8_t t14 = (t13 > ((uint64_t)0ULL));
    if (t14) {
        void * t15 = gm_l0;
        gm_tl874t2atnlh3 t16 = gm_l3;
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sj2ngf6ro6oja));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(64));
        gm_b0_1 t18 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t15, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t19 = gm_l0;
        void * t20 = (void *)((uint8_t *)&gm_l4);
        uint8_t t21 = gm_f_within_sys_otp5qp6((void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t22 = (uint8_t)!t21;
        if (t22) {
            void * t23 = gm_l0;
            gm_tl874t2atnlh3 t24 = gm_l3;
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_st4bliqvgaqre));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(126));
            gm_b0_1 t26 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t23, t24, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t27 = gm_l0;
            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 456));
            uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 456) + 8));
            uint32_t t30 = gm_l1;
            if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_srccvj6up3gbolp, 254, 9);
            GM_ST(uint8_t, ((((uint8_t *)t28) + (uintptr_t)t30 * 200) + 128), ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_apply_callconv_197l87p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_apply_callconv_197l87p F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    uint8_t gm_l2; /* win64 */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_tnpifv20irnph gm_l4; /* effects */
    GM_STACK_CHECK(&F, 242u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t t2 = gm_l2;
    uint8_t t3 = (uint8_t)!t2;
    if (t3) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 456));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 456) + 8));
    uint32_t t7 = gm_l1;
    if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srccvj6up3gbolp, 248, 16);
    gm_tnpifv20irnph t8 = GM_LD(gm_tnpifv20irnph, ((((uint8_t *)t5) + (uintptr_t)t7 * 200) + 64));
    gm_l4 = t8;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 456));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 456) + 8));
    uint32_t t12 = gm_l1;
    if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srccvj6up3gbolp, 249, 8);
    uint64_t t13 = GM_LD(uint64_t, (((((uint8_t *)t10) + (uintptr_t)t12 * 200) + 80) + 8));
    uint8_t t14 = (t13 > ((uint64_t)0ULL));
    if (t14) {
        void * t15 = gm_l0;
        gm_tl874t2atnlh3 t16 = gm_l3;
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sj2ngf6ro6oja));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(64));
        gm_b0_1 t18 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t15, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t19 = gm_l0;
        void * t20 = (void *)((uint8_t *)&gm_l4);
        uint8_t t21 = gm_f_within_sys_otp5qp6_sso7d0d((void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t22 = (uint8_t)!t21;
        if (t22) {
            void * t23 = gm_l0;
            gm_tl874t2atnlh3 t24 = gm_l3;
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_st4bliqvgaqre));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(126));
            gm_b0_1 t26 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t23, t24, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t27 = gm_l0;
            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 456));
            uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 456) + 8));
            uint32_t t30 = gm_l1;
            if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_srccvj6up3gbolp, 254, 9);
            GM_ST(uint8_t, ((((uint8_t *)t28) + (uintptr_t)t30 * 200) + 128), ((uint8_t)1));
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
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_callconv_attr_dd08ovc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_callconv_attr_dd08ovc F;
    void * gm_l0; /* s */
    void * gm_l1; /* a */
    gm_b16_8 gm_l2; /* args */
    gm_t08olq97rscn3 gm_l3; /* id */
    uint8_t gm_l4; /* x86_64 */
    gm_b16_8 gm_l5; /* other */
    GM_STACK_CHECK(&F, 622u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l6;
    uint8_t gm_l7;
    gm_tqs5p4n2tq19v gm_l8;
    gm_tqs5p4n2tq19v gm_l9;
    void * t14 = gm_l1;
    uint8_t t15 = (uint8_t)(((((uint8_t *)t14) + 32))[16] != 0);
    if (t15) {
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 32));
        gm_l2 = t16;
    } else {
        gm_b16_8 t17 = gm_f_empty_slice_g3tddrb();
        gm_l2 = t17;
    }
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t19 = (!(t18 == ((uint64_t)1ULL)));
    if (t19) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t20 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t21, gm_srccvj6up3gbolp, 220, 29);
        {
            {
                uint8_t t22 = GM_LD(uint8_t, (((((uint8_t *)t20) + (uintptr_t)((uint64_t)0ULL) * 96) + 8) + 0));
                uint8_t t23 = (uint8_t)(t22 == ((uint8_t)8ULL));
                if (!t23) {
                    goto gm_lb2;
                }
                gm_l7 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l7 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 220, 29);
        }
gm_lb1:;
        uint8_t t24 = gm_l7;
        gm_l6 = t24;
    }
    uint8_t t25 = gm_l6;
    if (t25) {
        void * t26 = gm_l0;
        void * t27 = gm_l1;
        gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t27) + 56));
        gm_b16_8 t29;
        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_s7v0kgsq3q7vf));
        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(56));
        gm_b0_1 t30 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t26, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tqs5p4n2tq19v t31;
        memset(&t31, 0, sizeof t31);
        F.ret = t31;
        goto gm_fret;
    }
    {
        {
            void * t32 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t33, gm_srccvj6up3gbolp, 224, 21);
            uint8_t t34 = GM_LD(uint8_t, (((((uint8_t *)t32) + (uintptr_t)((uint64_t)0ULL) * 96) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)8ULL));
            if (!t35) {
                goto gm_lb5;
            }
            memmove(((uint8_t *)&gm_l3), (((((uint8_t *)t32) + (uintptr_t)((uint64_t)0ULL) * 96) + 8) + 8), 32);
            void * t36 = gm_l0;
            void * t37 = GM_LD(void *, ((uint8_t *)t36));
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((((uint8_t *)t37) + 88) + 40));
            gm_b16_8 t39;
            GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sje4rbc88csdu));
            GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(6));
            uint8_t t40 = (gm_eq0iqiubfm7e(((uint8_t *)&t38), ((uint8_t *)&t39)));
            gm_l4 = t40;
            {
                {
                    gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_b16_8 t42;
                    GM_ST(void *, (uint8_t *)&t42, (void *)(gm_s6aprmc3mqp0t));
                    GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(1));
                    uint8_t t43 = (gm_eq0iqiubfm7e(((uint8_t *)&t41), ((uint8_t *)&t42)));
                    if (!t43) {
                        goto gm_lb7;
                    }
                    gm_tqs5p4n2tq19v t44;
                    GM_ST(uint8_t, ((uint8_t *)&t44), ((uint8_t)0));
                    ((uint8_t *)&t44)[1] = 1;
                    gm_l9 = t44;
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    {
                        {
                            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                            gm_b16_8 t46;
                            GM_ST(void *, (uint8_t *)&t46, (void *)(gm_sjmngec2on365));
                            GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(4));
                            uint8_t t47 = (gm_eq0iqiubfm7e(((uint8_t *)&t45), ((uint8_t *)&t46)));
                            if (!t47) {
                                goto gm_lb10;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                            gm_b16_8 t49;
                            GM_ST(void *, (uint8_t *)&t49, (void *)(gm_si3qm04ntebij));
                            GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(5));
                            uint8_t t50 = (gm_eq0iqiubfm7e(((uint8_t *)&t48), ((uint8_t *)&t49)));
                            if (!t50) {
                                goto gm_lb11;
                            }
                            goto gm_lb9;
                        }
gm_lb11:;
                        goto gm_lb8;
                    }
gm_lb9:;
                    uint8_t t51 = gm_l4;
                    uint8_t t52 = (uint8_t)!t51;
                    if (t52) {
                        void * t53 = gm_l0;
                        void * t54 = gm_l1;
                        gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 56));
                        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                        gm_tnpifv20irnph t57;
                        GM_ST(gm_b16_8, ((uint8_t *)&t57 + 0), t56);
                        gm_b16_8 t58 = gm_f_format_v2s58vm((void *)NULL, cx, NULL, t57);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
                        gm_b0_1 t60 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t53, t55, t59);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tqs5p4n2tq19v t61;
                        memset(&t61, 0, sizeof t61);
                        F.ret = t61;
                        goto gm_fret;
                    }
                    gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_b16_8 t63;
                    GM_ST(void *, (uint8_t *)&t63, (void *)(gm_si3qm04ntebij));
                    GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(5));
                    uint8_t t64 = (gm_eq0iqiubfm7e(((uint8_t *)&t62), ((uint8_t *)&t63)));
                    gm_tqs5p4n2tq19v t65;
                    GM_ST(uint8_t, ((uint8_t *)&t65), t64);
                    ((uint8_t *)&t65)[1] = 1;
                    gm_l9 = t65;
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_l5 = t66;
                    void * t67 = gm_l0;
                    void * t68 = gm_l1;
                    gm_tl874t2atnlh3 t69 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t68) + 56));
                    gm_b16_8 t70 = gm_l5;
                    gm_tnpifv20irnph t71;
                    GM_ST(gm_b16_8, ((uint8_t *)&t71 + 0), t70);
                    gm_b16_8 t72 = gm_f_format_g6mj4ou((void *)NULL, cx, NULL, t71);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                    gm_b0_1 t74 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t67, t69, t73);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tqs5p4n2tq19v t75;
                    memset(&t75, 0, sizeof t75);
                    gm_l9 = t75;
                    goto gm_lb6;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 226, 5);
            }
gm_lb6:;
            gm_tqs5p4n2tq19v t76 = gm_l9;
            gm_l8 = t76;
            goto gm_lb4;
        }
gm_lb5:;
        gm_tqs5p4n2tq19v t77;
        memset(&t77, 0, sizeof t77);
        F.ret = t77;
        goto gm_fret;
        gm_l8 = GM_ZERO(gm_tqs5p4n2tq19v);
    }
gm_lb4:;
    gm_tqs5p4n2tq19v t78 = gm_l8;
    F.ret = t78;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_callconv_attr_dd08ovc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_callconv_attr_dd08ovc F;
    void * gm_l0; /* s */
    void * gm_l1; /* a */
    gm_b16_8 gm_l2; /* args */
    gm_t08olq97rscn3 gm_l3; /* id */
    uint8_t gm_l4; /* x86_64 */
    gm_b16_8 gm_l5; /* other */
    GM_STACK_CHECK(&F, 622u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l6;
    uint8_t gm_l7;
    gm_tqs5p4n2tq19v gm_l8;
    gm_tqs5p4n2tq19v gm_l9;
    void * t14 = gm_l1;
    uint8_t t15 = (uint8_t)(((((uint8_t *)t14) + 32))[16] != 0);
    if (t15) {
        gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 32));
        gm_l2 = t16;
    } else {
        gm_b16_8 t17 = gm_f_empty_slice_g3tddrb();
        gm_l2 = t17;
    }
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t19 = (!(t18 == ((uint64_t)1ULL)));
    if (t19) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t20 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t21, gm_srccvj6up3gbolp, 220, 29);
        {
            {
                uint8_t t22 = GM_LD(uint8_t, (((((uint8_t *)t20) + (uintptr_t)((uint64_t)0ULL) * 96) + 8) + 0));
                uint8_t t23 = (uint8_t)(t22 == ((uint8_t)8ULL));
                if (!t23) {
                    goto gm_lb2;
                }
                gm_l7 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l7 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 220, 29);
        }
gm_lb1:;
        uint8_t t24 = gm_l7;
        gm_l6 = t24;
    }
    uint8_t t25 = gm_l6;
    if (t25) {
        void * t26 = gm_l0;
        void * t27 = gm_l1;
        gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t27) + 56));
        gm_b16_8 t29;
        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_s7v0kgsq3q7vf));
        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(56));
        gm_b0_1 t30 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t26, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tqs5p4n2tq19v t31;
        memset(&t31, 0, sizeof t31);
        F.ret = t31;
        goto gm_fret;
    }
    {
        {
            void * t32 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t33, gm_srccvj6up3gbolp, 224, 21);
            uint8_t t34 = GM_LD(uint8_t, (((((uint8_t *)t32) + (uintptr_t)((uint64_t)0ULL) * 96) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)8ULL));
            if (!t35) {
                goto gm_lb5;
            }
            memmove(((uint8_t *)&gm_l3), (((((uint8_t *)t32) + (uintptr_t)((uint64_t)0ULL) * 96) + 8) + 8), 32);
            void * t36 = gm_l0;
            void * t37 = GM_LD(void *, ((uint8_t *)t36));
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((((uint8_t *)t37) + 88) + 40));
            gm_b16_8 t39;
            GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sje4rbc88csdu));
            GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(6));
            uint8_t t40 = (gm_eq0iqiubfm7e(((uint8_t *)&t38), ((uint8_t *)&t39)));
            gm_l4 = t40;
            {
                {
                    gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_b16_8 t42;
                    GM_ST(void *, (uint8_t *)&t42, (void *)(gm_s6aprmc3mqp0t));
                    GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(1));
                    uint8_t t43 = (gm_eq0iqiubfm7e(((uint8_t *)&t41), ((uint8_t *)&t42)));
                    if (!t43) {
                        goto gm_lb7;
                    }
                    gm_tqs5p4n2tq19v t44;
                    GM_ST(uint8_t, ((uint8_t *)&t44), ((uint8_t)0));
                    ((uint8_t *)&t44)[1] = 1;
                    gm_l9 = t44;
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    {
                        {
                            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                            gm_b16_8 t46;
                            GM_ST(void *, (uint8_t *)&t46, (void *)(gm_sjmngec2on365));
                            GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(4));
                            uint8_t t47 = (gm_eq0iqiubfm7e(((uint8_t *)&t45), ((uint8_t *)&t46)));
                            if (!t47) {
                                goto gm_lb10;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                            gm_b16_8 t49;
                            GM_ST(void *, (uint8_t *)&t49, (void *)(gm_si3qm04ntebij));
                            GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(5));
                            uint8_t t50 = (gm_eq0iqiubfm7e(((uint8_t *)&t48), ((uint8_t *)&t49)));
                            if (!t50) {
                                goto gm_lb11;
                            }
                            goto gm_lb9;
                        }
gm_lb11:;
                        goto gm_lb8;
                    }
gm_lb9:;
                    uint8_t t51 = gm_l4;
                    uint8_t t52 = (uint8_t)!t51;
                    if (t52) {
                        void * t53 = gm_l0;
                        void * t54 = gm_l1;
                        gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 56));
                        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                        gm_tnpifv20irnph t57;
                        GM_ST(gm_b16_8, ((uint8_t *)&t57 + 0), t56);
                        gm_b16_8 t58 = gm_f_format_v2s58vm_sso7d0d((void *)NULL, cx, NULL, t57);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
                        gm_b0_1 t60 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t53, t55, t59);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tqs5p4n2tq19v t61;
                        memset(&t61, 0, sizeof t61);
                        F.ret = t61;
                        goto gm_fret;
                    }
                    gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_b16_8 t63;
                    GM_ST(void *, (uint8_t *)&t63, (void *)(gm_si3qm04ntebij));
                    GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(5));
                    uint8_t t64 = (gm_eq0iqiubfm7e(((uint8_t *)&t62), ((uint8_t *)&t63)));
                    gm_tqs5p4n2tq19v t65;
                    GM_ST(uint8_t, ((uint8_t *)&t65), t64);
                    ((uint8_t *)&t65)[1] = 1;
                    gm_l9 = t65;
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_l5 = t66;
                    void * t67 = gm_l0;
                    void * t68 = gm_l1;
                    gm_tl874t2atnlh3 t69 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t68) + 56));
                    gm_b16_8 t70 = gm_l5;
                    gm_tnpifv20irnph t71;
                    GM_ST(gm_b16_8, ((uint8_t *)&t71 + 0), t70);
                    gm_b16_8 t72 = gm_f_format_g6mj4ou_sso7d0d((void *)NULL, cx, NULL, t71);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                    gm_b0_1 t74 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t67, t69, t73);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tqs5p4n2tq19v t75;
                    memset(&t75, 0, sizeof t75);
                    gm_l9 = t75;
                    goto gm_lb6;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 226, 5);
            }
gm_lb6:;
            gm_tqs5p4n2tq19v t76 = gm_l9;
            gm_l8 = t76;
            goto gm_lb4;
        }
gm_lb5:;
        gm_tqs5p4n2tq19v t77;
        memset(&t77, 0, sizeof t77);
        F.ret = t77;
        goto gm_fret;
        gm_l8 = GM_ZERO(gm_tqs5p4n2tq19v);
    }
gm_lb4:;
    gm_tqs5p4n2tq19v t78 = gm_l8;
    F.ret = t78;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_callconv_fn_ptr_l9kavc3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_callconv_fn_ptr_l9kavc3 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* attrs */
    void * gm_l3; /* inner */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_tqs5p4n2tq19v gm_l5; /* win64 */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t88rcucg1b7uk gm_l9; /* ty */
    uint8_t gm_l11; /* w */
    GM_STACK_CHECK(&F, 704u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l12;
    gm_t88rcucg1b7uk gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    gm_tqs5p4n2tq19v t12;
    memset(&t12, 0, sizeof t12);
    gm_l5 = t12;
    gm_b16_8 t13 = gm_l2;
    gm_l6 = t13;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l7;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t19 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t17) + (uintptr_t)t19 * 72), 72);
                        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                        gm_b16_8 t21;
                        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_spvg0rt0dloah));
                        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(8));
                        uint8_t t22 = (!gm_eq0iqiubfm7e(((uint8_t *)&t20), ((uint8_t *)&t21)));
                        if (t22) {
                            void * t23 = gm_l0;
                            gm_tl874t2atnlh3 t24 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l8) + 56));
                            gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_tnpifv20irnph t26;
                            GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t25);
                            gm_b16_8 t27 = gm_f_format_a14ppi0((void *)NULL, cx, NULL, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
                            gm_b0_1 t29 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t23, t24, t28);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            {
                                {
                                    uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l5))[1] != 0);
                                    if (t30) {
                                        goto gm_lb7;
                                    }
                                    gm_l12 = ((uint8_t)0);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_l12 = ((uint8_t)1);
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 265, 19);
                            }
gm_lb6:;
                            uint8_t t31 = gm_l12;
                            if (t31) {
                                void * t32 = gm_l0;
                                gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l8) + 56));
                                gm_b16_8 t34;
                                GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s6ket4hq2umi0));
                                GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(50));
                                gm_b0_1 t35 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t32, t33, t34);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t36 = gm_l0;
                                void * t37 = (void *)((uint8_t *)&F.l8);
                                gm_tqs5p4n2tq19v t38 = gm_f_callconv_attr_dd08ovc((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l5 = t38;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 262, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l7;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t40;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    uint64_t t42 = gm_l1;
    void * t43 = gm_l3;
    gm_t88rcucg1b7uk t44 = gm_f_resolve_type_jjodbei((void *)NULL, cx, NULL, t41, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t44;
    {
        {
            {
                void * t45 = gm_l0;
                void * t46 = (void *)(((uint8_t *)t45) + 8);
                gm_t88rcucg1b7uk t47 = gm_l9;
                gm_f_kind_jcnt4hm((void *)&gm_l14, t46, GM_CONV(gm_csguankko4lmhd, t47));
            }
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)16ULL));
            if (!t49) {
                goto gm_lb10;
            }
            {
                memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l14) + 8), 48);
            }
            uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l5))[1] != 0);
            if (t50) {
                uint8_t t51 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
                gm_l11 = t51;
            } else {
                gm_t88rcucg1b7uk t52 = gm_l9;
                F.ret = t52;
                goto gm_fret;
            }
            uint8_t t53 = gm_l11;
            uint8_t t54 = (uint8_t)!t53;
            if (t54) {
                gm_t88rcucg1b7uk t55 = gm_l9;
                F.ret = t55;
                goto gm_fret;
            }
            void * t56 = gm_l0;
            void * t57 = (void *)(((uint8_t *)&F.l10) + 24);
            uint8_t t58 = gm_f_within_sys_otp5qp6((void *)NULL, cx, NULL, t56, t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t59 = (uint8_t)!t58;
            if (t59) {
                void * t60 = gm_l0;
                gm_tl874t2atnlh3 t61 = gm_l4;
                gm_b16_8 t62;
                GM_ST(void *, (uint8_t *)&t62, (void *)(gm_s1de3v91lp97g));
                GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(105));
                gm_b0_1 t63 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t60, t61, t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t64 = gm_l0;
                void * t65 = (void *)(((uint8_t *)t64) + 8);
                gm_t88rcucg1b7uk t66 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t66;
                goto gm_fret;
            }
            {
                void * t67 = gm_l0;
                void * t68 = (void *)(((uint8_t *)t67) + 8);
                gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                gm_t88rcucg1b7uk t70 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                gm_tnpifv20irnph t71 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&F.l10) + 24));
                gm_tddtjfggdat0d t72;
                GM_ST(uint32_t, (uint8_t *)&t72 + 20, 0);
                GM_ST(uint8_t, (uint8_t *)&t72 + 41, 0);
                GM_ST(uint16_t, (uint8_t *)&t72 + 42, 0);
                GM_ST(uint32_t, (uint8_t *)&t72 + 44, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t69);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t72 + 16), t70);
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t72 + 24), t71);
                GM_ST(uint8_t, ((uint8_t *)&t72 + 40), ((uint8_t)1));
                gm_tlehlk3mrhb8h t73;
                GM_ST(uint8_t, (uint8_t *)&t73 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t73 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t73 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)16ULL));
                GM_ST(gm_tddtjfggdat0d, ((uint8_t *)&t73 + 8), t72);
                gm_t88rcucg1b7uk t74 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t68, &t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t74;
            }
            goto gm_lb9;
        }
gm_lb10:;
        gm_t88rcucg1b7uk t75 = gm_l9;
        F.ret = t75;
        goto gm_fret;
        gm_l13 = GM_ZERO(gm_t88rcucg1b7uk);
    }
gm_lb9:;
    gm_t88rcucg1b7uk t76 = gm_l13;
    F.ret = t76;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_callconv_fn_ptr_l9kavc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_callconv_fn_ptr_l9kavc3 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* attrs */
    void * gm_l3; /* inner */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_tqs5p4n2tq19v gm_l5; /* win64 */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t88rcucg1b7uk gm_l9; /* ty */
    uint8_t gm_l11; /* w */
    GM_STACK_CHECK(&F, 704u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l12;
    gm_t88rcucg1b7uk gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    gm_tqs5p4n2tq19v t12;
    memset(&t12, 0, sizeof t12);
    gm_l5 = t12;
    gm_b16_8 t13 = gm_l2;
    gm_l6 = t13;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l7;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t19 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t17) + (uintptr_t)t19 * 72), 72);
                        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                        gm_b16_8 t21;
                        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_spvg0rt0dloah));
                        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(8));
                        uint8_t t22 = (!gm_eq0iqiubfm7e(((uint8_t *)&t20), ((uint8_t *)&t21)));
                        if (t22) {
                            void * t23 = gm_l0;
                            gm_tl874t2atnlh3 t24 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l8) + 56));
                            gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_tnpifv20irnph t26;
                            GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t25);
                            gm_b16_8 t27 = gm_f_format_a14ppi0_sso7d0d((void *)NULL, cx, NULL, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
                            gm_b0_1 t29 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t23, t24, t28);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            {
                                {
                                    uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l5))[1] != 0);
                                    if (t30) {
                                        goto gm_lb7;
                                    }
                                    gm_l12 = ((uint8_t)0);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_l12 = ((uint8_t)1);
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 265, 19);
                            }
gm_lb6:;
                            uint8_t t31 = gm_l12;
                            if (t31) {
                                void * t32 = gm_l0;
                                gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l8) + 56));
                                gm_b16_8 t34;
                                GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s6ket4hq2umi0));
                                GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(50));
                                gm_b0_1 t35 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t32, t33, t34);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t36 = gm_l0;
                                void * t37 = (void *)((uint8_t *)&F.l8);
                                gm_tqs5p4n2tq19v t38 = gm_f_callconv_attr_dd08ovc_sso7d0d((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l5 = t38;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 262, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l7;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t40;
        }
    }
gm_lb1:;
    void * t41 = gm_l0;
    uint64_t t42 = gm_l1;
    void * t43 = gm_l3;
    gm_t88rcucg1b7uk t44 = gm_f_resolve_type_jjodbei_sso7d0d((void *)NULL, cx, NULL, t41, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t44;
    {
        {
            {
                void * t45 = gm_l0;
                void * t46 = (void *)(((uint8_t *)t45) + 8);
                gm_t88rcucg1b7uk t47 = gm_l9;
                gm_f_kind_jcnt4hm((void *)&gm_l14, t46, GM_CONV(gm_csguankko4lmhd, t47));
            }
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)16ULL));
            if (!t49) {
                goto gm_lb10;
            }
            {
                memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l14) + 8), 48);
            }
            uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l5))[1] != 0);
            if (t50) {
                uint8_t t51 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
                gm_l11 = t51;
            } else {
                gm_t88rcucg1b7uk t52 = gm_l9;
                F.ret = t52;
                goto gm_fret;
            }
            uint8_t t53 = gm_l11;
            uint8_t t54 = (uint8_t)!t53;
            if (t54) {
                gm_t88rcucg1b7uk t55 = gm_l9;
                F.ret = t55;
                goto gm_fret;
            }
            void * t56 = gm_l0;
            void * t57 = (void *)(((uint8_t *)&F.l10) + 24);
            uint8_t t58 = gm_f_within_sys_otp5qp6_sso7d0d((void *)NULL, cx, NULL, t56, t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t59 = (uint8_t)!t58;
            if (t59) {
                void * t60 = gm_l0;
                gm_tl874t2atnlh3 t61 = gm_l4;
                gm_b16_8 t62;
                GM_ST(void *, (uint8_t *)&t62, (void *)(gm_s1de3v91lp97g));
                GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(105));
                gm_b0_1 t63 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t60, t61, t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t64 = gm_l0;
                void * t65 = (void *)(((uint8_t *)t64) + 8);
                gm_t88rcucg1b7uk t66 = gm_f_error_ki8i3k6_sso7d0d((void *)NULL, cx, NULL, t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t66;
                goto gm_fret;
            }
            {
                void * t67 = gm_l0;
                void * t68 = (void *)(((uint8_t *)t67) + 8);
                gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                gm_t88rcucg1b7uk t70 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                gm_tnpifv20irnph t71 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&F.l10) + 24));
                gm_tddtjfggdat0d t72;
                GM_ST(uint32_t, (uint8_t *)&t72 + 20, 0);
                GM_ST(uint8_t, (uint8_t *)&t72 + 41, 0);
                GM_ST(uint16_t, (uint8_t *)&t72 + 42, 0);
                GM_ST(uint32_t, (uint8_t *)&t72 + 44, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t69);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t72 + 16), t70);
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t72 + 24), t71);
                GM_ST(uint8_t, ((uint8_t *)&t72 + 40), ((uint8_t)1));
                gm_tlehlk3mrhb8h t73;
                GM_ST(uint8_t, (uint8_t *)&t73 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t73 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t73 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)16ULL));
                GM_ST(gm_tddtjfggdat0d, ((uint8_t *)&t73 + 8), t72);
                gm_t88rcucg1b7uk t74 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t68, &t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t74;
            }
            goto gm_lb9;
        }
gm_lb10:;
        gm_t88rcucg1b7uk t75 = gm_l9;
        F.ret = t75;
        goto gm_fret;
        gm_l13 = GM_ZERO(gm_t88rcucg1b7uk);
    }
gm_lb9:;
    gm_t88rcucg1b7uk t76 = gm_l13;
    F.ret = t76;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_declare_foreign_6s86jje(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3) {
    struct gm_fr_declare_foreign_6s86jje F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_t08olq97rscn3 gm_l2; /* name */
    void * gm_l3; /* block */
    gm_b16_8 gm_l4; /* lib */
    uint8_t gm_l5; /* lib_ok */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint8_t gm_l8; /* c */
    uint64_t gm_l9; /* m */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_th2lqbo77pvsc gm_l13; /* link_name */
    gm_t84dv0cg48dut gm_l14; /* callconv */
    uint8_t gm_l15; /* thread_local */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint8_t gm_l19; /* ok */
    gm_b16_8 gm_l20; /* args */
    gm_tibupt4dmcqai gm_l21; /* lit */
    gm_b16_8 gm_l22; /* sym */
    uint8_t gm_l23; /* good */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint8_t gm_l26; /* c */
    uint8_t gm_l27; /* w */
    gm_b16_8 gm_l28; /* other */
    gm_t08olq97rscn3 gm_l29; /* n */
    gm_t08olq97rscn3 gm_l30; /* n */
    gm_t08olq97rscn3 gm_l31; /* own_name */
    gm_b16_8 gm_l32; /* sym */
    gm_t08olq97rscn3 gm_l34; /* n */
    uint32_t gm_l36; /* f */
    gm_tbvif938ns15l gm_l37; /* c */
    gm_t08olq97rscn3 gm_l38; /* n */
    void * gm_l39; /* ty_expr */
    gm_t88rcucg1b7uk gm_l40; /* t */
    uint64_t gm_l42; /* d */
    gm_t88rcucg1b7uk gm_l43; /* t */
    GM_STACK_CHECK(&F, 3669u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    uint8_t gm_l44;
    uint8_t gm_l45;
    uint8_t gm_l46;
    uint8_t gm_l47;
    uint8_t gm_l48;
    gm_tqs5p4n2tq19v gm_l49;
    uint8_t gm_l50;
    gm_t9805qtonbsag gm_l51;
    uint8_t gm_l52;
    gm_tf5srh4mp4b3i gm_l53;
    {
        void * t57 = gm_l3;
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)t57));
        gm_l4 = t58;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t60 = (t59 > ((uint64_t)0ULL));
        if (t60) {
            void * t61 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)t61) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint8_t t64 = (!(t63 == ((uint8_t)45ULL)));
            gm_l44 = t64;
        } else {
            gm_l44 = ((uint8_t)0);
        }
        uint8_t t65 = gm_l44;
        gm_l5 = t65;
        gm_b16_8 t66 = gm_l4;
        gm_l6 = t66;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t67 = gm_l7;
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t69 = (t67 < t68);
                if (!t69) {
                    goto gm_lb1;
                }
                {
                    void * t70 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t72 = gm_l7;
                    {
                        {
                            uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)t70) + (uintptr_t)t72 * 1));
                            gm_l8 = t73;
                            uint8_t t74 = gm_l8;
                            uint8_t t75 = gm_f_is_alnum_n81ervr(t74);
                            if (t75) {
                                gm_l45 = ((uint8_t)1);
                            } else {
                                uint8_t t76 = gm_l8;
                                gm_b16_8 t77;
                                GM_ST(void *, (uint8_t *)&t77, (void *)(gm_sovqp4emsh0q8));
                                GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(4));
                                uint8_t t78 = 0;
                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t77) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t77))) + i * 1, ((uint8_t *)&t76))) { t78 = 1; break; }
                                uint8_t t79 = (uint8_t)(t78);
                                gm_l45 = t79;
                            }
                            uint8_t t80 = gm_l45;
                            uint8_t t81 = (uint8_t)!t80;
                            if (t81) {
                                gm_l5 = ((uint8_t)0);
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 50, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t82 = gm_l7;
                uint64_t t83 = (uint64_t)((uint64_t)t82 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t83;
            }
        }
gm_lb1:;
        uint8_t t84 = gm_l5;
        uint8_t t85 = (uint8_t)!t84;
        if (t85) {
            gm_b16_8 t86 = gm_l4;
            gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&t86));
            uint8_t t88 = gm_f_utf8_valid_a8oc1t8(t87);
            uint8_t t89 = (uint8_t)!t88;
            if (t89) {
                void * t90 = gm_l0;
                gm_tl874t2atnlh3 t91 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
                gm_b16_8 t92;
                GM_ST(void *, (uint8_t *)&t92, (void *)(gm_su274du674a98));
                GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(37));
                gm_f_unsupported_value_sufn4da((void *)&(*(gm_t6c63nqn0p47o *)gm_out), (void *)NULL, cx, NULL, t90, t91, t92);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
            void * t93 = gm_l0;
            gm_tl874t2atnlh3 t94 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
            gm_b16_8 t95 = gm_l4;
            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
            gm_b16_8 t97 = gm_f_escape_debug_lu2p5se((void *)NULL, cx, NULL, t96);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t98;
            GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t97);
            gm_b16_8 t99 = gm_f_format_du76tsh((void *)NULL, cx, NULL, t98);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
            gm_b0_1 t101 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t93, t94, t100);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        void * t102 = gm_l0;
        void * t103 = GM_LD(void *, ((uint8_t *)t102));
        void * t104 = gm_l3;
        gm_tl874t2atnlh3 t105 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t104) + 40));
        gm_b16_8 t106;
        GM_ST(void *, (uint8_t *)&t106, (void *)(gm_s0f7k3o2l717f));
        GM_ST(uintptr_t, (uint8_t *)&t106 + 8, (uintptr_t)(20));
        gm_b0_1 t107 = gm_f_uses_native_inssqlq((void *)NULL, cx, NULL, t103, t105, t106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t108 = gm_l0;
        void * t109 = GM_LD(void *, ((uint8_t *)t108));
        gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_b16_8 t111 = gm_f_empty_slice_uphdt5g();
        gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&t111));
        uint64_t t113 = gm_f_add_module_3cgsegf((void *)NULL, cx, NULL, t109, t110, t112);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t113;
        void * t114 = gm_l0;
        void * t115 = GM_LD(void *, ((uint8_t *)t114));
        void * t116 = GM_LD(void *, (((uint8_t *)t115) + 200));
        uint64_t t117 = GM_LD(uint64_t, ((((uint8_t *)t115) + 200) + 8));
        uint64_t t118 = gm_l9;
        if ((uintptr_t)t118 >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)t118, t117, gm_srccvj6up3gbolp, 59, 5);
        void * t119 = gm_l0;
        void * t120 = GM_LD(void *, ((uint8_t *)t119));
        void * t121 = GM_LD(void *, (((uint8_t *)t120) + 200));
        uint64_t t122 = GM_LD(uint64_t, ((((uint8_t *)t120) + 200) + 8));
        uint64_t t123 = gm_l1;
        if ((uintptr_t)t123 >= (uintptr_t)(t122)) gm_trap_index((uintptr_t)t123, t122, gm_srccvj6up3gbolp, 59, 26);
        gm_b16_8 t124 = GM_LD(gm_b16_8, ((((uint8_t *)t121) + (uintptr_t)t123 * 192) + 128));
        GM_ST(gm_b16_8, ((((uint8_t *)t116) + (uintptr_t)t118 * 192) + 128), t124);
        void * t125 = gm_l0;
        void * t126 = GM_LD(void *, ((uint8_t *)t125));
        void * t127 = GM_LD(void *, (((uint8_t *)t126) + 200));
        uint64_t t128 = GM_LD(uint64_t, ((((uint8_t *)t126) + 200) + 8));
        uint64_t t129 = gm_l9;
        if ((uintptr_t)t129 >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)t129, t128, gm_srccvj6up3gbolp, 60, 5);
        void * t130 = gm_l0;
        void * t131 = GM_LD(void *, ((uint8_t *)t130));
        void * t132 = GM_LD(void *, (((uint8_t *)t131) + 200));
        uint64_t t133 = GM_LD(uint64_t, ((((uint8_t *)t131) + 200) + 8));
        uint64_t t134 = gm_l1;
        if ((uintptr_t)t134 >= (uintptr_t)(t133)) gm_trap_index((uintptr_t)t134, t133, gm_srccvj6up3gbolp, 60, 30);
        uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)t132) + (uintptr_t)t134 * 192) + 144));
        GM_ST(uint64_t, ((((uint8_t *)t127) + (uintptr_t)t129 * 192) + 144), t135);
        void * t136 = gm_l3;
        gm_b16_8 t137 = GM_LD(gm_b16_8, (((uint8_t *)t136) + 24));
        gm_l10 = t137;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t138 = gm_l11;
                    uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t140 = (t138 < t139);
                    if (!t140) {
                        goto gm_lb6;
                    }
                    {
                        {
                            void * t141 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t143 = gm_l11;
                            {
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l12), (((uint8_t *)t141) + (uintptr_t)t143 * 144), 144);
                                            memset(&gm_l13, 0, sizeof gm_l13);
                                            memset(&gm_l14, 0, sizeof gm_l14);
                                            gm_l15 = ((uint8_t)0);
                                            gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                            gm_l16 = t144;
                                            gm_l17 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t145 = gm_l17;
                                                    uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                    uint8_t t147 = (t145 < t146);
                                                    if (!t147) {
                                                        goto gm_lb11;
                                                    }
                                                    {
                                                        void * t148 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                        uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                        uint64_t t150 = gm_l17;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&F.l18), (((uint8_t *)t148) + (uintptr_t)t150 * 72), 72);
                                                                {
                                                                    {
                                                                        gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                                                        gm_b16_8 t152;
                                                                        GM_ST(void *, (uint8_t *)&t152, (void *)(gm_s80p0ld1j6rfg));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(9));
                                                                        uint8_t t153 = (gm_eq0iqiubfm7e(((uint8_t *)&t151), ((uint8_t *)&t152)));
                                                                        if (!t153) {
                                                                            goto gm_lb17;
                                                                        }
                                                                        gm_l19 = ((uint8_t)0);
                                                                        {
                                                                            {
                                                                                uint8_t t154 = (uint8_t)(((((uint8_t *)&F.l18) + 32))[16] != 0);
                                                                                if (!t154) {
                                                                                    goto gm_lb19;
                                                                                }
                                                                                gm_b16_8 t155 = GM_LD(gm_b16_8, (((uint8_t *)&F.l18) + 32));
                                                                                gm_l20 = t155;
                                                                                uint64_t t156 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                                uint8_t t157 = ((t156 == ((uint64_t)1ULL)));
                                                                                if (!t157) {
                                                                                    goto gm_lb19;
                                                                                }
                                                                                void * t158 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                                                uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t159, gm_srccvj6up3gbolp, 69, 73);
                                                                                uint8_t t160 = GM_LD(uint8_t, (((((uint8_t *)t158) + (uintptr_t)((uint64_t)0ULL) * 96) + 8) + 0));
                                                                                uint8_t t161 = (uint8_t)(t160 == ((uint8_t)2ULL));
                                                                                if (!t161) {
                                                                                    goto gm_lb19;
                                                                                }
                                                                                memmove(((uint8_t *)&gm_l21), (((((uint8_t *)t158) + (uintptr_t)((uint64_t)0ULL) * 96) + 8) + 8), 24);
                                                                                gm_l19 = ((uint8_t)1);
                                                                                gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                                                                gm_l22 = t162;
                                                                                uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                                uint8_t t164 = (t163 > ((uint64_t)0ULL));
                                                                                gm_l23 = t164;
                                                                                gm_b16_8 t165 = gm_l22;
                                                                                gm_l24 = t165;
                                                                                gm_l25 = ((uint64_t)0ULL);
                                                                                {
                                                                                    for (;;) {
                                                                                        uint64_t t166 = gm_l25;
                                                                                        uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                                                        uint8_t t168 = (t166 < t167);
                                                                                        if (!t168) {
                                                                                            goto gm_lb20;
                                                                                        }
                                                                                        {
                                                                                            void * t169 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                                                                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                                                            uint64_t t171 = gm_l25;
                                                                                            {
                                                                                                {
                                                                                                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)t169) + (uintptr_t)t171 * 1));
                                                                                                    gm_l26 = t172;
                                                                                                    uint8_t t173 = gm_l26;
                                                                                                    uint8_t t174 = gm_f_is_alnum_n81ervr(t173);
                                                                                                    if (t174) {
                                                                                                        gm_l46 = ((uint8_t)1);
                                                                                                    } else {
                                                                                                        uint8_t t175 = gm_l26;
                                                                                                        gm_b16_8 t176;
                                                                                                        GM_ST(void *, (uint8_t *)&t176, (void *)(gm_sge2cgjaklnf2));
                                                                                                        GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(4));
                                                                                                        uint8_t t177 = 0;
                                                                                                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t176) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t176))) + i * 1, ((uint8_t *)&t175))) { t177 = 1; break; }
                                                                                                        uint8_t t178 = (uint8_t)(t177);
                                                                                                        gm_l46 = t178;
                                                                                                    }
                                                                                                    uint8_t t179 = gm_l46;
                                                                                                    uint8_t t180 = (uint8_t)!t179;
                                                                                                    if (t180) {
                                                                                                        gm_l23 = ((uint8_t)0);
                                                                                                    }
                                                                                                    goto gm_lb23;
                                                                                                }
gm_lb24:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 73, 25);
                                                                                            }
gm_lb23:;
                                                                                        }
gm_lb22:;
                                                                                        uint64_t t181 = gm_l25;
                                                                                        uint64_t t182 = (uint64_t)((uint64_t)t181 + (uint64_t)((uint64_t)1ULL));
                                                                                        gm_l25 = t182;
                                                                                    }
                                                                                }
gm_lb20:;
                                                                                uint8_t t183 = gm_l23;
                                                                                if (t183) {
                                                                                    gm_b16_8 t184 = gm_l22;
                                                                                    gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&t184));
                                                                                    GM_ST(uint8_t, (uint8_t *)&gm_l13 + 17, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&gm_l13 + 18, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&gm_l13 + 20, 0);
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l13), t185);
                                                                                    ((uint8_t *)&gm_l13)[16] = 1;
                                                                                } else {
                                                                                    gm_b16_8 t186 = gm_l22;
                                                                                    gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&t186));
                                                                                    uint8_t t188 = gm_f_utf8_valid_a8oc1t8(t187);
                                                                                    uint8_t t189 = (uint8_t)!t188;
                                                                                    if (t189) {
                                                                                        void * t190 = gm_l0;
                                                                                        void * t191 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                                                        uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t192)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t192, gm_srccvj6up3gbolp, 79, 82);
                                                                                        gm_tl874t2atnlh3 t193 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t191) + (uintptr_t)((uint64_t)0ULL) * 96) + 80));
                                                                                        gm_b16_8 t194;
                                                                                        GM_ST(void *, (uint8_t *)&t194, (void *)(gm_shud0j6jb8ucc));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t194 + 8, (uintptr_t)(36));
                                                                                        gm_f_unsupported_value_sufn4da((void *)&(*(gm_t6c63nqn0p47o *)gm_out), (void *)NULL, cx, NULL, t190, t193, t194);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        goto gm_fdone;
                                                                                    }
                                                                                    void * t195 = gm_l0;
                                                                                    void * t196 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                                                    uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t197, gm_srccvj6up3gbolp, 80, 37);
                                                                                    gm_tl874t2atnlh3 t198 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t196) + (uintptr_t)((uint64_t)0ULL) * 96) + 80));
                                                                                    gm_b16_8 t199 = gm_l22;
                                                                                    gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&t199));
                                                                                    gm_b16_8 t201 = gm_f_escape_debug_lu2p5se((void *)NULL, cx, NULL, t200);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_tnpifv20irnph t202;
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t202 + 0), t201);
                                                                                    gm_b16_8 t203 = gm_f_format_3mrt8ba((void *)NULL, cx, NULL, t202);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&t203));
                                                                                    gm_b0_1 t205 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t195, t198, t204);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                }
                                                                                goto gm_lb18;
                                                                            }
gm_lb19:;
                                                                        }
gm_lb18:;
                                                                        uint8_t t206 = gm_l19;
                                                                        uint8_t t207 = (uint8_t)!t206;
                                                                        if (t207) {
                                                                            void * t208 = gm_l0;
                                                                            gm_tl874t2atnlh3 t209 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 56));
                                                                            gm_b16_8 t210;
                                                                            GM_ST(void *, (uint8_t *)&t210, (void *)(gm_sottk452c14qm));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(55));
                                                                            gm_b0_1 t211 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t208, t209, t210);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        goto gm_lb16;
                                                                    }
gm_lb17:;
                                                                    {
                                                                        gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                                                        gm_b16_8 t213;
                                                                        GM_ST(void *, (uint8_t *)&t213, (void *)(gm_spvg0rt0dloah));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(8));
                                                                        uint8_t t214 = (gm_eq0iqiubfm7e(((uint8_t *)&t212), ((uint8_t *)&t213)));
                                                                        if (!t214) {
                                                                            goto gm_lb25;
                                                                        }
                                                                        {
                                                                            {
                                                                                uint8_t t215 = GM_LD(uint8_t, ((((uint8_t *)&F.l12) + 16) + 0));
                                                                                uint8_t t216 = (uint8_t)(t215 == ((uint8_t)0ULL));
                                                                                if (!t216) {
                                                                                    goto gm_lb27;
                                                                                }
                                                                                gm_l47 = ((uint8_t)1);
                                                                                goto gm_lb26;
                                                                            }
gm_lb27:;
                                                                            {
                                                                                gm_l47 = ((uint8_t)0);
                                                                                goto gm_lb26;
                                                                            }
gm_lb28:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 86, 24);
                                                                        }
gm_lb26:;
                                                                        uint8_t t217 = gm_l47;
                                                                        if (t217) {
                                                                            {
                                                                                {
                                                                                    uint8_t t218 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                                                                                    if (t218) {
                                                                                        goto gm_lb30;
                                                                                    }
                                                                                    gm_l48 = ((uint8_t)0);
                                                                                    goto gm_lb29;
                                                                                }
gm_lb30:;
                                                                                {
                                                                                    gm_l48 = ((uint8_t)1);
                                                                                    goto gm_lb29;
                                                                                }
gm_lb31:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 87, 28);
                                                                            }
gm_lb29:;
                                                                            uint8_t t219 = gm_l48;
                                                                            if (t219) {
                                                                                void * t220 = gm_l0;
                                                                                gm_tl874t2atnlh3 t221 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 56));
                                                                                gm_b16_8 t222;
                                                                                GM_ST(void *, (uint8_t *)&t222, (void *)(gm_str26682vod5l));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t222 + 8, (uintptr_t)(37));
                                                                                gm_b0_1 t223 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t220, t221, t222);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                            }
                                                                            memset(&gm_l14, 0, sizeof gm_l14);
                                                                            {
                                                                                {
                                                                                    void * t224 = gm_l0;
                                                                                    void * t225 = (void *)((uint8_t *)&F.l18);
                                                                                    gm_tqs5p4n2tq19v t226 = gm_f_callconv_attr_dd08ovc((void *)NULL, cx, NULL, t224, t225);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_l49 = t226;
                                                                                    uint8_t t227 = (uint8_t)((((uint8_t *)&gm_l49))[1] != 0);
                                                                                    if (!t227) {
                                                                                        goto gm_lb33;
                                                                                    }
                                                                                    uint8_t t228 = GM_LD(uint8_t, ((uint8_t *)&gm_l49));
                                                                                    gm_l27 = t228;
                                                                                    uint8_t t229 = gm_l27;
                                                                                    gm_tl874t2atnlh3 t230 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 56));
                                                                                    gm_tbvif938ns15l t231;
                                                                                    GM_ST(uint8_t, (uint8_t *)&t231 + 1, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&t231 + 2, 0);
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t231 + 0), t229);
                                                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t231 + 4), t230);
                                                                                    GM_ST(uint8_t, (uint8_t *)&gm_l14 + 17, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&gm_l14 + 18, 0);
                                                                                    GM_ST(gm_tbvif938ns15l, ((uint8_t *)&gm_l14), t231);
                                                                                    ((uint8_t *)&gm_l14)[16] = 1;
                                                                                    goto gm_lb32;
                                                                                }
gm_lb33:;
                                                                            }
gm_lb32:;
                                                                        } else {
                                                                            void * t232 = gm_l0;
                                                                            gm_tl874t2atnlh3 t233 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 56));
                                                                            gm_b16_8 t234;
                                                                            GM_ST(void *, (uint8_t *)&t234, (void *)(gm_s43ls0s4m665j));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(56));
                                                                            gm_b0_1 t235 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t232, t233, t234);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        goto gm_lb16;
                                                                    }
gm_lb25:;
                                                                    {
                                                                        gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                                                        gm_b16_8 t237;
                                                                        GM_ST(void *, (uint8_t *)&t237, (void *)(gm_s523ivho5m3dq));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(12));
                                                                        uint8_t t238 = (gm_eq0iqiubfm7e(((uint8_t *)&t236), ((uint8_t *)&t237)));
                                                                        if (!t238) {
                                                                            goto gm_lb34;
                                                                        }
                                                                        {
                                                                            {
                                                                                uint8_t t239 = GM_LD(uint8_t, ((((uint8_t *)&F.l12) + 16) + 0));
                                                                                uint8_t t240 = (uint8_t)(t239 == ((uint8_t)1ULL));
                                                                                if (!t240) {
                                                                                    goto gm_lb36;
                                                                                }
                                                                                gm_l50 = ((uint8_t)1);
                                                                                goto gm_lb35;
                                                                            }
gm_lb36:;
                                                                            {
                                                                                gm_l50 = ((uint8_t)0);
                                                                                goto gm_lb35;
                                                                            }
gm_lb37:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 96, 24);
                                                                        }
gm_lb35:;
                                                                        uint8_t t241 = gm_l50;
                                                                        if (t241) {
                                                                            gm_l15 = ((uint8_t)1);
                                                                        } else {
                                                                            void * t242 = gm_l0;
                                                                            gm_tl874t2atnlh3 t243 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 56));
                                                                            gm_b16_8 t244;
                                                                            GM_ST(void *, (uint8_t *)&t244, (void *)(gm_s8ro53eq54s60));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t244 + 8, (uintptr_t)(43));
                                                                            gm_b0_1 t245 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t242, t243, t244);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        goto gm_lb16;
                                                                    }
gm_lb34:;
                                                                    {
                                                                        gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                                                        gm_l28 = t246;
                                                                        void * t247 = gm_l0;
                                                                        gm_tl874t2atnlh3 t248 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 56));
                                                                        gm_b16_8 t249 = gm_l28;
                                                                        gm_tnpifv20irnph t250;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t250 + 0), t249);
                                                                        gm_b16_8 t251 = gm_f_format_2ng6k0e((void *)NULL, cx, NULL, t250);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&t251));
                                                                        gm_b0_1 t253 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t247, t248, t252);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        goto gm_lb16;
                                                                    }
gm_lb38:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 66, 13);
                                                                }
gm_lb16:;
                                                                goto gm_lb14;
                                                            }
gm_lb15:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 65, 9);
                                                        }
gm_lb14:;
                                                    }
gm_lb13:;
                                                    uint64_t t254 = gm_l17;
                                                    uint64_t t255 = (uint64_t)((uint64_t)t254 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l17 = t255;
                                                }
                                            }
gm_lb11:;
                                        }
                                        {
                                            {
                                                {
                                                    uint8_t t256 = GM_LD(uint8_t, ((((uint8_t *)&F.l12) + 16) + 0));
                                                    uint8_t t257 = (uint8_t)(t256 == ((uint8_t)0ULL));
                                                    if (!t257) {
                                                        goto gm_lb40;
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l29), ((((uint8_t *)&F.l12) + 16) + 8), 32);
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l31), ((uint8_t *)&gm_l29), 32);
                                                    }
                                                    goto gm_lb39;
                                                }
gm_lb40:;
                                                {
                                                    uint8_t t258 = GM_LD(uint8_t, ((((uint8_t *)&F.l12) + 16) + 0));
                                                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)1ULL));
                                                    if (!t259) {
                                                        goto gm_lb41;
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l30), ((((uint8_t *)&F.l12) + 16) + 8), 32);
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l31), ((uint8_t *)&gm_l30), 32);
                                                    }
                                                    goto gm_lb39;
                                                }
gm_lb41:;
                                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 105, 21);
                                            }
gm_lb39:;
                                            uint8_t t260 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                            if (t260) {
                                                gm_b16_8 t261 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                gm_l32 = t261;
                                            } else {
                                                gm_b16_8 t262 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                                gm_l32 = t262;
                                            }
                                            gm_b16_8 t263 = gm_l32;
                                            uint8_t t264 = gm_f_is_runtime_symbol_rj1sp7s(t263);
                                            if (t264) {
                                                void * t265 = gm_l0;
                                                gm_tl874t2atnlh3 t266 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l31) + 16));
                                                gm_b16_8 t267 = gm_l32;
                                                gm_tnpifv20irnph t268;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t268 + 0), t267);
                                                gm_b16_8 t269 = gm_f_format_k3kbc4n((void *)NULL, cx, NULL, t268);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&t269));
                                                gm_b0_1 t271 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t265, t266, t270);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            memset(&F.l33, 0, sizeof F.l33);
                                            GM_ST(uint8_t, ((uint8_t *)&F.l33 + 0), ((uint8_t)12ULL));
                                            {
                                                {
                                                    uint8_t t272 = GM_LD(uint8_t, ((((uint8_t *)&F.l12) + 16) + 0));
                                                    uint8_t t273 = (uint8_t)(t272 == ((uint8_t)0ULL));
                                                    if (!t273) {
                                                        goto gm_lb43;
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l34), ((((uint8_t *)&F.l12) + 16) + 8), 32);
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&F.l35), (((((uint8_t *)&F.l12) + 16) + 8) + 32), 72);
                                                    }
                                                    {
                                                        {
                                                            {
                                                                void * t274 = gm_l0;
                                                                uint64_t t275 = gm_l1;
                                                                void * t276 = (void *)((uint8_t *)&F.l35);
                                                                gm_t9805qtonbsag t277 = gm_f_declare_foreign_fn_u3dekca((void *)NULL, cx, NULL, t274, t275, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l34)), t276);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_l51 = t277;
                                                            }
                                                            uint8_t t278 = (uint8_t)((((uint8_t *)&gm_l51))[4] != 0);
                                                            if (!t278) {
                                                                goto gm_lb45;
                                                            }
                                                            uint32_t t279 = GM_LD(uint32_t, ((uint8_t *)&gm_l51));
                                                            gm_l36 = t279;
                                                            {
                                                                {
                                                                    uint8_t t280 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                                                                    if (!t280) {
                                                                        goto gm_lb47;
                                                                    }
                                                                    gm_tbvif938ns15l t281 = GM_LD(gm_tbvif938ns15l, ((uint8_t *)&gm_l14));
                                                                    gm_l37 = t281;
                                                                    void * t282 = gm_l0;
                                                                    uint32_t t283 = gm_l36;
                                                                    uint8_t t284 = GM_LD(uint8_t, ((uint8_t *)&gm_l37));
                                                                    gm_tl874t2atnlh3 t285 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l37) + 4));
                                                                    gm_b0_1 t286 = gm_f_apply_callconv_197l87p((void *)NULL, cx, NULL, t282, t283, t284, t285);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    goto gm_lb46;
                                                                }
gm_lb47:;
                                                            }
gm_lb46:;
                                                            {
                                                                void * t287 = gm_l0;
                                                                void * t288 = (void *)(((uint8_t *)t287) + 1712);
                                                                uint32_t t289 = gm_l36;
                                                                gm_b16_8 t290 = gm_l4;
                                                                gm_b16_8 t291 = GM_LD(gm_b16_8, ((uint8_t *)&t290));
                                                                gm_b16_8 t292 = gm_l32;
                                                                gm_thognv9odov03 t293;
                                                                GM_ST(uint32_t, (uint8_t *)&t293 + 4, 0);
                                                                GM_ST(uint32_t, ((uint8_t *)&t293 + 0), t289);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t293 + 8), t291);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t293 + 24), t292);
                                                                gm_b0_1 t294 = gm_f_push_krl2rii((void *)NULL, cx, NULL, t288, &t293);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            {
                                                                uint32_t t295 = gm_l36;
                                                                memset(&F.l33, 0, sizeof F.l33);
                                                                GM_ST(uint8_t, ((uint8_t *)&F.l33 + 0), ((uint8_t)6ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&F.l33 + 8), t295);
                                                            }
                                                            goto gm_lb44;
                                                        }
gm_lb45:;
                                                    }
gm_lb44:;
                                                    goto gm_lb42;
                                                }
gm_lb43:;
                                                {
                                                    uint8_t t296 = GM_LD(uint8_t, ((((uint8_t *)&F.l12) + 16) + 0));
                                                    uint8_t t297 = (uint8_t)(t296 == ((uint8_t)1ULL));
                                                    if (!t297) {
                                                        goto gm_lb48;
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l38), ((((uint8_t *)&F.l12) + 16) + 8), 32);
                                                    }
                                                    void * t298 = GM_LD(void *, (((((uint8_t *)&F.l12) + 16) + 8) + 32));
                                                    gm_l39 = t298;
                                                    void * t299 = gm_l0;
                                                    uint64_t t300 = gm_l1;
                                                    void * t301 = gm_l39;
                                                    gm_t88rcucg1b7uk t302 = gm_f_resolve_type_jjodbei((void *)NULL, cx, NULL, t299, t300, t301);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l40 = t302;
                                                    {
                                                        {
                                                            void * t303 = gm_l0;
                                                            void * t304 = (void *)(((uint8_t *)t303) + 8);
                                                            gm_t88rcucg1b7uk t305 = gm_l40;
                                                            uint8_t t306 = gm_f_is_error_8k27gd1(t304, GM_CONV(gm_csguankko4lmhd, t305));
                                                            uint8_t t307 = (uint8_t)!t306;
                                                            if (!t307) {
                                                                goto gm_lb50;
                                                            }
                                                            void * t308 = gm_l0;
                                                            gm_t88rcucg1b7uk t309 = gm_l40;
                                                            uint8_t t310 = gm_f_is_c_compatible_2hi3vi8((void *)NULL, cx, NULL, t308, t309, ((uint8_t)0));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            uint8_t t311 = (uint8_t)!t310;
                                                            if (!t311) {
                                                                goto gm_lb50;
                                                            }
                                                            void * t312 = gm_l0;
                                                            void * t313 = gm_l39;
                                                            gm_tl874t2atnlh3 t314 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t313) + 80));
                                                            void * t315 = gm_l0;
                                                            gm_t88rcucg1b7uk t316 = gm_l40;
                                                            gm_b16_8 t317 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t315, t316);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_tnpifv20irnph t318;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t318 + 0), t317);
                                                            gm_b16_8 t319 = gm_f_format_oq9akg7((void *)NULL, cx, NULL, t318);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t320 = GM_LD(gm_b16_8, ((uint8_t *)&t319));
                                                            gm_b0_1 t321 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t312, t314, t320);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb49;
                                                        }
gm_lb50:;
                                                    }
gm_lb49:;
                                                    {
                                                        gm_t88rcucg1b7uk t322 = gm_l40;
                                                        memset(&F.l33, 0, sizeof F.l33);
                                                        GM_ST(uint8_t, ((uint8_t *)&F.l33 + 0), ((uint8_t)11ULL));
                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l33 + 8), t322);
                                                    }
                                                    goto gm_lb42;
                                                }
gm_lb48:;
                                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 115, 9);
                                            }
gm_lb42:;
                                        }
                                        {
                                            void * t323 = gm_l0;
                                            void * t324 = GM_LD(void *, ((uint8_t *)t323));
                                            uint64_t t325 = gm_l9;
                                            gm_b16_8 t326 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                            gm_tf5srh4mp4b3i t327 = gm_f_lookup_59juqoo(t324, t325, t326);
                                            gm_l53 = t327;
                                            {
                                                {
                                                    uint8_t t328 = (uint8_t)((((uint8_t *)&gm_l53))[8] != 0);
                                                    if (t328) {
                                                        goto gm_lb52;
                                                    }
                                                    gm_l52 = ((uint8_t)0);
                                                    goto gm_lb51;
                                                }
gm_lb52:;
                                                {
                                                    gm_l52 = ((uint8_t)1);
                                                    goto gm_lb51;
                                                }
gm_lb53:;
                                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 129, 12);
                                            }
gm_lb51:;
                                            uint8_t t329 = gm_l52;
                                            if (t329) {
                                                void * t330 = gm_l0;
                                                gm_tl874t2atnlh3 t331 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l31) + 16));
                                                gm_b16_8 t332 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                                gm_tnpifv20irnph t333;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t333 + 0), t332);
                                                gm_b16_8 t334 = gm_f_format_qds4t66((void *)NULL, cx, NULL, t333);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
                                                gm_b0_1 t336 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t330, t331, t335);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb8;
                                            }
                                            gm_tl874t2atnlh3 t337 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 128));
                                            gm_th2lqbo77pvsc t338;
                                            memset(&t338, 0, sizeof t338);
                                            gm_b16_8 t339 = gm_f_empty_slice_atlcs4j();
                                            gm_tl874t2atnlh3 t340 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 128));
                                            gm_tgred596vnmpr t341;
                                            memset(&t341, 0, sizeof t341);
                                            GM_ST(uint8_t, ((uint8_t *)&t341 + 0), ((uint8_t)7ULL));
                                            gm_t5si4verbkncp t342;
                                            GM_ST(uint32_t, (uint8_t *)&t342 + 4, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t342 + 92, 0);
                                            GM_ST(uint32_t, ((uint8_t *)&t342 + 0), ((uint32_t)4294967295ULL));
                                            GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t342 + 8), t341);
                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t342 + 80), t340);
                                            gm_t9qkh0rsooc8d t343;
                                            GM_ST(uint8_t, ((uint8_t *)&t343 + 0), ((uint8_t)2ULL));
                                            void * t344 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &t342, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kilp8uf9em3)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tkoope2qgegd9 t345;
                                            memset(&t345, 0, sizeof t345);
                                            GM_ST(uint8_t, ((uint8_t *)&t345 + 0), ((uint8_t)4ULL));
                                            GM_ST(void *, ((uint8_t *)&t345 + 8), t344);
                                            GM_ST(uint8_t, (uint8_t *)&F.l41 + 57, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l41 + 58, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l41 + 60, 0);
                                            GM_ST(uint32_t, ((uint8_t *)&F.l41 + 0), ((uint32_t)4294967295ULL));
                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&F.l41 + 4), t337);
                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l41 + 16), t338);
                                            GM_ST(gm_b16_8, ((uint8_t *)&F.l41 + 40), t339);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l41 + 56), t343);
                                            GM_ST(gm_tkoope2qgegd9, ((uint8_t *)&F.l41 + 64), t345);
                                            void * t346 = gm_l0;
                                            void * t347 = GM_LD(void *, ((uint8_t *)t346));
                                            uint64_t t348 = gm_l9;
                                            uint64_t t349 = gm_f_add_member_0jvs7ug((void *)NULL, cx, NULL, t347, t348, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l31)), &(*(gm_tvpnktv5fo8nl *)((uint8_t *)&F.l41)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l42 = t349;
                                            void * t350 = gm_l0;
                                            uint64_t t351 = gm_l42;
                                            gm_t6c63nqn0p47o t352 = GM_LD(gm_t6c63nqn0p47o, ((uint8_t *)&F.l33));
                                            gm_tpvb4j5d0u97f t353;
                                            GM_ST(uint8_t, (uint8_t *)&t353 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t353 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t353 + 4, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t353 + 0), ((uint8_t)2ULL));
                                            GM_ST(gm_t6c63nqn0p47o, ((uint8_t *)&t353 + 8), t352);
                                            gm_b0_1 t354 = gm_f_set_state_3j300fi((void *)NULL, cx, NULL, t350, t351, &t353);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            {
                                                {
                                                    uint8_t t355 = GM_LD(uint8_t, (((uint8_t *)&F.l33) + 0));
                                                    uint8_t t356 = (uint8_t)(t355 == ((uint8_t)11ULL));
                                                    if (!t356) {
                                                        goto gm_lb55;
                                                    }
                                                    gm_t88rcucg1b7uk t357 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l33) + 8));
                                                    gm_l43 = t357;
                                                    {
                                                        void * t358 = gm_l0;
                                                        void * t359 = (void *)(((uint8_t *)t358) + 1752);
                                                        uint64_t t360 = gm_l42;
                                                        gm_b16_8 t361 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                                        gm_t88rcucg1b7uk t362 = gm_l43;
                                                        uint64_t t363 = gm_l1;
                                                        uint8_t t364 = gm_l15;
                                                        gm_b16_8 t365 = gm_l32;
                                                        gm_th2lqbo77pvsc t366;
                                                        GM_ST(uint8_t, (uint8_t *)&t366 + 17, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t366 + 18, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t366 + 20, 0);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t366), t365);
                                                        ((uint8_t *)&t366)[16] = 1;
                                                        gm_tf5srh4mp4b3i t367;
                                                        memset(&t367, 0, sizeof t367);
                                                        gm_tq7qjpkmqmc5s t368;
                                                        GM_ST(uint32_t, (uint8_t *)&t368 + 28, 0);
                                                        GM_ST(uint8_t, (uint8_t *)&t368 + 49, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t368 + 50, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t368 + 52, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t368 + 0), t360);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t368 + 8), t361);
                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t368 + 24), t362);
                                                        GM_ST(uint64_t, ((uint8_t *)&t368 + 32), t363);
                                                        GM_ST(void *, ((uint8_t *)&t368 + 40), ((void *)0));
                                                        GM_ST(uint8_t, ((uint8_t *)&t368 + 48), t364);
                                                        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t368 + 56), t366);
                                                        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t368 + 80), t367);
                                                        GM_ST(void *, ((uint8_t *)&t368 + 96), ((void *)0));
                                                        gm_b0_1 t369 = gm_f_push_4p3ivmb((void *)NULL, cx, NULL, t359, &t368);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb54;
                                                }
gm_lb55:;
                                            }
gm_lb54:;
                                        }
                                        {
                                            goto gm_lb9;
                                        }
                                    }
gm_lb10:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 61, 5);
                                }
                            }
gm_lb9:;
                        }
                    }
gm_lb8:;
                }
                {
                    uint64_t t370 = gm_l11;
                    uint64_t t371 = (uint64_t)((uint64_t)t370 + (uint64_t)((uint64_t)1ULL));
                    gm_l11 = t371;
                }
            }
        }
gm_lb6:;
    }
    {
        uint64_t t372 = gm_l9;
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)10ULL));
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 8), t372);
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
__attribute__((aligned(4))) void gm_f_declare_foreign_6s86jje_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3) {
    struct gm_fr_declare_foreign_6s86jje F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_t08olq97rscn3 gm_l2; /* name */
    void * gm_l3; /* block */
    gm_b16_8 gm_l4; /* lib */
    uint8_t gm_l5; /* lib_ok */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint8_t gm_l8; /* c */
    uint64_t gm_l9; /* m */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_th2lqbo77pvsc gm_l13; /* link_name */
    gm_t84dv0cg48dut gm_l14; /* callconv */
    uint8_t gm_l15; /* thread_local */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint8_t gm_l19; /* ok */
    gm_b16_8 gm_l20; /* args */
    gm_tibupt4dmcqai gm_l21; /* lit */
    gm_b16_8 gm_l22; /* sym */
    uint8_t gm_l23; /* good */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint8_t gm_l26; /* c */
    uint8_t gm_l27; /* w */
    gm_b16_8 gm_l28; /* other */
    gm_t08olq97rscn3 gm_l29; /* n */
    gm_t08olq97rscn3 gm_l30; /* n */
    gm_t08olq97rscn3 gm_l31; /* own_name */
    gm_b16_8 gm_l32; /* sym */
    gm_t08olq97rscn3 gm_l34; /* n */
    uint32_t gm_l36; /* f */
    gm_tbvif938ns15l gm_l37; /* c */
    gm_t08olq97rscn3 gm_l38; /* n */
    void * gm_l39; /* ty_expr */
    gm_t88rcucg1b7uk gm_l40; /* t */
    uint64_t gm_l42; /* d */
    gm_t88rcucg1b7uk gm_l43; /* t */
    GM_STACK_CHECK(&F, 3669u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    uint8_t gm_l44;
    uint8_t gm_l45;
    uint8_t gm_l46;
    uint8_t gm_l47;
    uint8_t gm_l48;
    gm_tqs5p4n2tq19v gm_l49;
    uint8_t gm_l50;
    gm_t9805qtonbsag gm_l51;
    uint8_t gm_l52;
    gm_tf5srh4mp4b3i gm_l53;
    {
        void * t57 = gm_l3;
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)t57));
        gm_l4 = t58;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t60 = (t59 > ((uint64_t)0ULL));
        if (t60) {
            void * t61 = GM_LD(void *, ((uint8_t *)&gm_l4));
            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)t61) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint8_t t64 = (!(t63 == ((uint8_t)45ULL)));
            gm_l44 = t64;
        } else {
            gm_l44 = ((uint8_t)0);
        }
        uint8_t t65 = gm_l44;
        gm_l5 = t65;
        gm_b16_8 t66 = gm_l4;
        gm_l6 = t66;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t67 = gm_l7;
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t69 = (t67 < t68);
                if (!t69) {
                    goto gm_lb1;
                }
                {
                    void * t70 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t72 = gm_l7;
                    {
                        {
                            uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)t70) + (uintptr_t)t72 * 1));
                            gm_l8 = t73;
                            uint8_t t74 = gm_l8;
                            uint8_t t75 = gm_f_is_alnum_n81ervr(t74);
                            if (t75) {
                                gm_l45 = ((uint8_t)1);
                            } else {
                                uint8_t t76 = gm_l8;
                                gm_b16_8 t77;
                                GM_ST(void *, (uint8_t *)&t77, (void *)(gm_sovqp4emsh0q8));
                                GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(4));
                                uint8_t t78 = 0;
                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t77) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t77))) + i * 1, ((uint8_t *)&t76))) { t78 = 1; break; }
                                uint8_t t79 = (uint8_t)(t78);
                                gm_l45 = t79;
                            }
                            uint8_t t80 = gm_l45;
                            uint8_t t81 = (uint8_t)!t80;
                            if (t81) {
                                gm_l5 = ((uint8_t)0);
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 50, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t82 = gm_l7;
                uint64_t t83 = (uint64_t)((uint64_t)t82 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t83;
            }
        }
gm_lb1:;
        uint8_t t84 = gm_l5;
        uint8_t t85 = (uint8_t)!t84;
        if (t85) {
            gm_b16_8 t86 = gm_l4;
            gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&t86));
            uint8_t t88 = gm_f_utf8_valid_a8oc1t8(t87);
            uint8_t t89 = (uint8_t)!t88;
            if (t89) {
                void * t90 = gm_l0;
                gm_tl874t2atnlh3 t91 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
                gm_b16_8 t92;
                GM_ST(void *, (uint8_t *)&t92, (void *)(gm_su274du674a98));
                GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(37));
                gm_f_unsupported_value_sufn4da_sso7d0d((void *)&(*(gm_t6c63nqn0p47o *)gm_out), (void *)NULL, cx, NULL, t90, t91, t92);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
            void * t93 = gm_l0;
            gm_tl874t2atnlh3 t94 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
            gm_b16_8 t95 = gm_l4;
            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
            gm_b16_8 t97 = gm_f_escape_debug_lu2p5se_sso7d0d((void *)NULL, cx, NULL, t96);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t98;
            GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t97);
            gm_b16_8 t99 = gm_f_format_du76tsh_sso7d0d((void *)NULL, cx, NULL, t98);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
            gm_b0_1 t101 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t93, t94, t100);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        void * t102 = gm_l0;
        void * t103 = GM_LD(void *, ((uint8_t *)t102));
        void * t104 = gm_l3;
        gm_tl874t2atnlh3 t105 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t104) + 40));
        gm_b16_8 t106;
        GM_ST(void *, (uint8_t *)&t106, (void *)(gm_s0f7k3o2l717f));
        GM_ST(uintptr_t, (uint8_t *)&t106 + 8, (uintptr_t)(20));
        gm_b0_1 t107 = gm_f_uses_native_inssqlq_sso7d0d((void *)NULL, cx, NULL, t103, t105, t106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t108 = gm_l0;
        void * t109 = GM_LD(void *, ((uint8_t *)t108));
        gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_b16_8 t111 = gm_f_empty_slice_uphdt5g();
        gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&t111));
        uint64_t t113 = gm_f_add_module_3cgsegf_sso7d0d((void *)NULL, cx, NULL, t109, t110, t112);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t113;
        void * t114 = gm_l0;
        void * t115 = GM_LD(void *, ((uint8_t *)t114));
        void * t116 = GM_LD(void *, (((uint8_t *)t115) + 200));
        uint64_t t117 = GM_LD(uint64_t, ((((uint8_t *)t115) + 200) + 8));
        uint64_t t118 = gm_l9;
        if ((uintptr_t)t118 >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)t118, t117, gm_srccvj6up3gbolp, 59, 5);
        void * t119 = gm_l0;
        void * t120 = GM_LD(void *, ((uint8_t *)t119));
        void * t121 = GM_LD(void *, (((uint8_t *)t120) + 200));
        uint64_t t122 = GM_LD(uint64_t, ((((uint8_t *)t120) + 200) + 8));
        uint64_t t123 = gm_l1;
        if ((uintptr_t)t123 >= (uintptr_t)(t122)) gm_trap_index((uintptr_t)t123, t122, gm_srccvj6up3gbolp, 59, 26);
        gm_b16_8 t124 = GM_LD(gm_b16_8, ((((uint8_t *)t121) + (uintptr_t)t123 * 192) + 128));
        GM_ST(gm_b16_8, ((((uint8_t *)t116) + (uintptr_t)t118 * 192) + 128), t124);
        void * t125 = gm_l0;
        void * t126 = GM_LD(void *, ((uint8_t *)t125));
        void * t127 = GM_LD(void *, (((uint8_t *)t126) + 200));
        uint64_t t128 = GM_LD(uint64_t, ((((uint8_t *)t126) + 200) + 8));
        uint64_t t129 = gm_l9;
        if ((uintptr_t)t129 >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)t129, t128, gm_srccvj6up3gbolp, 60, 5);
        void * t130 = gm_l0;
        void * t131 = GM_LD(void *, ((uint8_t *)t130));
        void * t132 = GM_LD(void *, (((uint8_t *)t131) + 200));
        uint64_t t133 = GM_LD(uint64_t, ((((uint8_t *)t131) + 200) + 8));
        uint64_t t134 = gm_l1;
        if ((uintptr_t)t134 >= (uintptr_t)(t133)) gm_trap_index((uintptr_t)t134, t133, gm_srccvj6up3gbolp, 60, 30);
        uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)t132) + (uintptr_t)t134 * 192) + 144));
        GM_ST(uint64_t, ((((uint8_t *)t127) + (uintptr_t)t129 * 192) + 144), t135);
        void * t136 = gm_l3;
        gm_b16_8 t137 = GM_LD(gm_b16_8, (((uint8_t *)t136) + 24));
        gm_l10 = t137;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t138 = gm_l11;
                    uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t140 = (t138 < t139);
                    if (!t140) {
                        goto gm_lb6;
                    }
                    {
                        {
                            void * t141 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t143 = gm_l11;
                            {
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l12), (((uint8_t *)t141) + (uintptr_t)t143 * 144), 144);
                                            memset(&gm_l13, 0, sizeof gm_l13);
                                            memset(&gm_l14, 0, sizeof gm_l14);
                                            gm_l15 = ((uint8_t)0);
                                            gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                            gm_l16 = t144;
                                            gm_l17 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t145 = gm_l17;
                                                    uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                    uint8_t t147 = (t145 < t146);
                                                    if (!t147) {
                                                        goto gm_lb11;
                                                    }
                                                    {
                                                        void * t148 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                        uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                        uint64_t t150 = gm_l17;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&F.l18), (((uint8_t *)t148) + (uintptr_t)t150 * 72), 72);
                                                                {
                                                                    {
                                                                        gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                                                        gm_b16_8 t152;
                                                                        GM_ST(void *, (uint8_t *)&t152, (void *)(gm_s80p0ld1j6rfg));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(9));
                                                                        uint8_t t153 = (gm_eq0iqiubfm7e(((uint8_t *)&t151), ((uint8_t *)&t152)));
                                                                        if (!t153) {
                                                                            goto gm_lb17;
                                                                        }
                                                                        gm_l19 = ((uint8_t)0);
                                                                        {
                                                                            {
                                                                                uint8_t t154 = (uint8_t)(((((uint8_t *)&F.l18) + 32))[16] != 0);
                                                                                if (!t154) {
                                                                                    goto gm_lb19;
                                                                                }
                                                                                gm_b16_8 t155 = GM_LD(gm_b16_8, (((uint8_t *)&F.l18) + 32));
                                                                                gm_l20 = t155;
                                                                                uint64_t t156 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                                uint8_t t157 = ((t156 == ((uint64_t)1ULL)));
                                                                                if (!t157) {
                                                                                    goto gm_lb19;
                                                                                }
                                                                                void * t158 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                                                uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t159, gm_srccvj6up3gbolp, 69, 73);
                                                                                uint8_t t160 = GM_LD(uint8_t, (((((uint8_t *)t158) + (uintptr_t)((uint64_t)0ULL) * 96) + 8) + 0));
                                                                                uint8_t t161 = (uint8_t)(t160 == ((uint8_t)2ULL));
                                                                                if (!t161) {
                                                                                    goto gm_lb19;
                                                                                }
                                                                                memmove(((uint8_t *)&gm_l21), (((((uint8_t *)t158) + (uintptr_t)((uint64_t)0ULL) * 96) + 8) + 8), 24);
                                                                                gm_l19 = ((uint8_t)1);
                                                                                gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                                                                gm_l22 = t162;
                                                                                uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                                uint8_t t164 = (t163 > ((uint64_t)0ULL));
                                                                                gm_l23 = t164;
                                                                                gm_b16_8 t165 = gm_l22;
                                                                                gm_l24 = t165;
                                                                                gm_l25 = ((uint64_t)0ULL);
                                                                                {
                                                                                    for (;;) {
                                                                                        uint64_t t166 = gm_l25;
                                                                                        uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                                                        uint8_t t168 = (t166 < t167);
                                                                                        if (!t168) {
                                                                                            goto gm_lb20;
                                                                                        }
                                                                                        {
                                                                                            void * t169 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                                                                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                                                            uint64_t t171 = gm_l25;
                                                                                            {
                                                                                                {
                                                                                                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)t169) + (uintptr_t)t171 * 1));
                                                                                                    gm_l26 = t172;
                                                                                                    uint8_t t173 = gm_l26;
                                                                                                    uint8_t t174 = gm_f_is_alnum_n81ervr(t173);
                                                                                                    if (t174) {
                                                                                                        gm_l46 = ((uint8_t)1);
                                                                                                    } else {
                                                                                                        uint8_t t175 = gm_l26;
                                                                                                        gm_b16_8 t176;
                                                                                                        GM_ST(void *, (uint8_t *)&t176, (void *)(gm_sge2cgjaklnf2));
                                                                                                        GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(4));
                                                                                                        uint8_t t177 = 0;
                                                                                                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t176) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t176))) + i * 1, ((uint8_t *)&t175))) { t177 = 1; break; }
                                                                                                        uint8_t t178 = (uint8_t)(t177);
                                                                                                        gm_l46 = t178;
                                                                                                    }
                                                                                                    uint8_t t179 = gm_l46;
                                                                                                    uint8_t t180 = (uint8_t)!t179;
                                                                                                    if (t180) {
                                                                                                        gm_l23 = ((uint8_t)0);
                                                                                                    }
                                                                                                    goto gm_lb23;
                                                                                                }
gm_lb24:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 73, 25);
                                                                                            }
gm_lb23:;
                                                                                        }
gm_lb22:;
                                                                                        uint64_t t181 = gm_l25;
                                                                                        uint64_t t182 = (uint64_t)((uint64_t)t181 + (uint64_t)((uint64_t)1ULL));
                                                                                        gm_l25 = t182;
                                                                                    }
                                                                                }
gm_lb20:;
                                                                                uint8_t t183 = gm_l23;
                                                                                if (t183) {
                                                                                    gm_b16_8 t184 = gm_l22;
                                                                                    gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&t184));
                                                                                    GM_ST(uint8_t, (uint8_t *)&gm_l13 + 17, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&gm_l13 + 18, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&gm_l13 + 20, 0);
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l13), t185);
                                                                                    ((uint8_t *)&gm_l13)[16] = 1;
                                                                                } else {
                                                                                    gm_b16_8 t186 = gm_l22;
                                                                                    gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&t186));
                                                                                    uint8_t t188 = gm_f_utf8_valid_a8oc1t8(t187);
                                                                                    uint8_t t189 = (uint8_t)!t188;
                                                                                    if (t189) {
                                                                                        void * t190 = gm_l0;
                                                                                        void * t191 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                                                        uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t192)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t192, gm_srccvj6up3gbolp, 79, 82);
                                                                                        gm_tl874t2atnlh3 t193 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t191) + (uintptr_t)((uint64_t)0ULL) * 96) + 80));
                                                                                        gm_b16_8 t194;
                                                                                        GM_ST(void *, (uint8_t *)&t194, (void *)(gm_shud0j6jb8ucc));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t194 + 8, (uintptr_t)(36));
                                                                                        gm_f_unsupported_value_sufn4da_sso7d0d((void *)&(*(gm_t6c63nqn0p47o *)gm_out), (void *)NULL, cx, NULL, t190, t193, t194);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        goto gm_fdone;
                                                                                    }
                                                                                    void * t195 = gm_l0;
                                                                                    void * t196 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                                                    uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t197, gm_srccvj6up3gbolp, 80, 37);
                                                                                    gm_tl874t2atnlh3 t198 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t196) + (uintptr_t)((uint64_t)0ULL) * 96) + 80));
                                                                                    gm_b16_8 t199 = gm_l22;
                                                                                    gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&t199));
                                                                                    gm_b16_8 t201 = gm_f_escape_debug_lu2p5se_sso7d0d((void *)NULL, cx, NULL, t200);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_tnpifv20irnph t202;
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t202 + 0), t201);
                                                                                    gm_b16_8 t203 = gm_f_format_3mrt8ba_sso7d0d((void *)NULL, cx, NULL, t202);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&t203));
                                                                                    gm_b0_1 t205 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t195, t198, t204);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                }
                                                                                goto gm_lb18;
                                                                            }
gm_lb19:;
                                                                        }
gm_lb18:;
                                                                        uint8_t t206 = gm_l19;
                                                                        uint8_t t207 = (uint8_t)!t206;
                                                                        if (t207) {
                                                                            void * t208 = gm_l0;
                                                                            gm_tl874t2atnlh3 t209 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 56));
                                                                            gm_b16_8 t210;
                                                                            GM_ST(void *, (uint8_t *)&t210, (void *)(gm_sottk452c14qm));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(55));
                                                                            gm_b0_1 t211 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t208, t209, t210);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        goto gm_lb16;
                                                                    }
gm_lb17:;
                                                                    {
                                                                        gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                                                        gm_b16_8 t213;
                                                                        GM_ST(void *, (uint8_t *)&t213, (void *)(gm_spvg0rt0dloah));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(8));
                                                                        uint8_t t214 = (gm_eq0iqiubfm7e(((uint8_t *)&t212), ((uint8_t *)&t213)));
                                                                        if (!t214) {
                                                                            goto gm_lb25;
                                                                        }
                                                                        {
                                                                            {
                                                                                uint8_t t215 = GM_LD(uint8_t, ((((uint8_t *)&F.l12) + 16) + 0));
                                                                                uint8_t t216 = (uint8_t)(t215 == ((uint8_t)0ULL));
                                                                                if (!t216) {
                                                                                    goto gm_lb27;
                                                                                }
                                                                                gm_l47 = ((uint8_t)1);
                                                                                goto gm_lb26;
                                                                            }
gm_lb27:;
                                                                            {
                                                                                gm_l47 = ((uint8_t)0);
                                                                                goto gm_lb26;
                                                                            }
gm_lb28:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 86, 24);
                                                                        }
gm_lb26:;
                                                                        uint8_t t217 = gm_l47;
                                                                        if (t217) {
                                                                            {
                                                                                {
                                                                                    uint8_t t218 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                                                                                    if (t218) {
                                                                                        goto gm_lb30;
                                                                                    }
                                                                                    gm_l48 = ((uint8_t)0);
                                                                                    goto gm_lb29;
                                                                                }
gm_lb30:;
                                                                                {
                                                                                    gm_l48 = ((uint8_t)1);
                                                                                    goto gm_lb29;
                                                                                }
gm_lb31:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 87, 28);
                                                                            }
gm_lb29:;
                                                                            uint8_t t219 = gm_l48;
                                                                            if (t219) {
                                                                                void * t220 = gm_l0;
                                                                                gm_tl874t2atnlh3 t221 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 56));
                                                                                gm_b16_8 t222;
                                                                                GM_ST(void *, (uint8_t *)&t222, (void *)(gm_str26682vod5l));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t222 + 8, (uintptr_t)(37));
                                                                                gm_b0_1 t223 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t220, t221, t222);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                            }
                                                                            memset(&gm_l14, 0, sizeof gm_l14);
                                                                            {
                                                                                {
                                                                                    void * t224 = gm_l0;
                                                                                    void * t225 = (void *)((uint8_t *)&F.l18);
                                                                                    gm_tqs5p4n2tq19v t226 = gm_f_callconv_attr_dd08ovc_sso7d0d((void *)NULL, cx, NULL, t224, t225);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_l49 = t226;
                                                                                    uint8_t t227 = (uint8_t)((((uint8_t *)&gm_l49))[1] != 0);
                                                                                    if (!t227) {
                                                                                        goto gm_lb33;
                                                                                    }
                                                                                    uint8_t t228 = GM_LD(uint8_t, ((uint8_t *)&gm_l49));
                                                                                    gm_l27 = t228;
                                                                                    uint8_t t229 = gm_l27;
                                                                                    gm_tl874t2atnlh3 t230 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 56));
                                                                                    gm_tbvif938ns15l t231;
                                                                                    GM_ST(uint8_t, (uint8_t *)&t231 + 1, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&t231 + 2, 0);
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t231 + 0), t229);
                                                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t231 + 4), t230);
                                                                                    GM_ST(uint8_t, (uint8_t *)&gm_l14 + 17, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&gm_l14 + 18, 0);
                                                                                    GM_ST(gm_tbvif938ns15l, ((uint8_t *)&gm_l14), t231);
                                                                                    ((uint8_t *)&gm_l14)[16] = 1;
                                                                                    goto gm_lb32;
                                                                                }
gm_lb33:;
                                                                            }
gm_lb32:;
                                                                        } else {
                                                                            void * t232 = gm_l0;
                                                                            gm_tl874t2atnlh3 t233 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 56));
                                                                            gm_b16_8 t234;
                                                                            GM_ST(void *, (uint8_t *)&t234, (void *)(gm_s43ls0s4m665j));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(56));
                                                                            gm_b0_1 t235 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t232, t233, t234);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        goto gm_lb16;
                                                                    }
gm_lb25:;
                                                                    {
                                                                        gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                                                        gm_b16_8 t237;
                                                                        GM_ST(void *, (uint8_t *)&t237, (void *)(gm_s523ivho5m3dq));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(12));
                                                                        uint8_t t238 = (gm_eq0iqiubfm7e(((uint8_t *)&t236), ((uint8_t *)&t237)));
                                                                        if (!t238) {
                                                                            goto gm_lb34;
                                                                        }
                                                                        {
                                                                            {
                                                                                uint8_t t239 = GM_LD(uint8_t, ((((uint8_t *)&F.l12) + 16) + 0));
                                                                                uint8_t t240 = (uint8_t)(t239 == ((uint8_t)1ULL));
                                                                                if (!t240) {
                                                                                    goto gm_lb36;
                                                                                }
                                                                                gm_l50 = ((uint8_t)1);
                                                                                goto gm_lb35;
                                                                            }
gm_lb36:;
                                                                            {
                                                                                gm_l50 = ((uint8_t)0);
                                                                                goto gm_lb35;
                                                                            }
gm_lb37:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 96, 24);
                                                                        }
gm_lb35:;
                                                                        uint8_t t241 = gm_l50;
                                                                        if (t241) {
                                                                            gm_l15 = ((uint8_t)1);
                                                                        } else {
                                                                            void * t242 = gm_l0;
                                                                            gm_tl874t2atnlh3 t243 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 56));
                                                                            gm_b16_8 t244;
                                                                            GM_ST(void *, (uint8_t *)&t244, (void *)(gm_s8ro53eq54s60));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t244 + 8, (uintptr_t)(43));
                                                                            gm_b0_1 t245 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t242, t243, t244);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        goto gm_lb16;
                                                                    }
gm_lb34:;
                                                                    {
                                                                        gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                                                        gm_l28 = t246;
                                                                        void * t247 = gm_l0;
                                                                        gm_tl874t2atnlh3 t248 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 56));
                                                                        gm_b16_8 t249 = gm_l28;
                                                                        gm_tnpifv20irnph t250;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t250 + 0), t249);
                                                                        gm_b16_8 t251 = gm_f_format_2ng6k0e_sso7d0d((void *)NULL, cx, NULL, t250);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&t251));
                                                                        gm_b0_1 t253 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t247, t248, t252);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        goto gm_lb16;
                                                                    }
gm_lb38:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 66, 13);
                                                                }
gm_lb16:;
                                                                goto gm_lb14;
                                                            }
gm_lb15:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 65, 9);
                                                        }
gm_lb14:;
                                                    }
gm_lb13:;
                                                    uint64_t t254 = gm_l17;
                                                    uint64_t t255 = (uint64_t)((uint64_t)t254 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l17 = t255;
                                                }
                                            }
gm_lb11:;
                                        }
                                        {
                                            {
                                                {
                                                    uint8_t t256 = GM_LD(uint8_t, ((((uint8_t *)&F.l12) + 16) + 0));
                                                    uint8_t t257 = (uint8_t)(t256 == ((uint8_t)0ULL));
                                                    if (!t257) {
                                                        goto gm_lb40;
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l29), ((((uint8_t *)&F.l12) + 16) + 8), 32);
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l31), ((uint8_t *)&gm_l29), 32);
                                                    }
                                                    goto gm_lb39;
                                                }
gm_lb40:;
                                                {
                                                    uint8_t t258 = GM_LD(uint8_t, ((((uint8_t *)&F.l12) + 16) + 0));
                                                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)1ULL));
                                                    if (!t259) {
                                                        goto gm_lb41;
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l30), ((((uint8_t *)&F.l12) + 16) + 8), 32);
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l31), ((uint8_t *)&gm_l30), 32);
                                                    }
                                                    goto gm_lb39;
                                                }
gm_lb41:;
                                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 105, 21);
                                            }
gm_lb39:;
                                            uint8_t t260 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                            if (t260) {
                                                gm_b16_8 t261 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                gm_l32 = t261;
                                            } else {
                                                gm_b16_8 t262 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                                gm_l32 = t262;
                                            }
                                            gm_b16_8 t263 = gm_l32;
                                            uint8_t t264 = gm_f_is_runtime_symbol_rj1sp7s(t263);
                                            if (t264) {
                                                void * t265 = gm_l0;
                                                gm_tl874t2atnlh3 t266 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l31) + 16));
                                                gm_b16_8 t267 = gm_l32;
                                                gm_tnpifv20irnph t268;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t268 + 0), t267);
                                                gm_b16_8 t269 = gm_f_format_k3kbc4n_sso7d0d((void *)NULL, cx, NULL, t268);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&t269));
                                                gm_b0_1 t271 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t265, t266, t270);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            memset(&F.l33, 0, sizeof F.l33);
                                            GM_ST(uint8_t, ((uint8_t *)&F.l33 + 0), ((uint8_t)12ULL));
                                            {
                                                {
                                                    uint8_t t272 = GM_LD(uint8_t, ((((uint8_t *)&F.l12) + 16) + 0));
                                                    uint8_t t273 = (uint8_t)(t272 == ((uint8_t)0ULL));
                                                    if (!t273) {
                                                        goto gm_lb43;
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l34), ((((uint8_t *)&F.l12) + 16) + 8), 32);
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&F.l35), (((((uint8_t *)&F.l12) + 16) + 8) + 32), 72);
                                                    }
                                                    {
                                                        {
                                                            {
                                                                void * t274 = gm_l0;
                                                                uint64_t t275 = gm_l1;
                                                                void * t276 = (void *)((uint8_t *)&F.l35);
                                                                gm_t9805qtonbsag t277 = gm_f_declare_foreign_fn_u3dekca_sso7d0d((void *)NULL, cx, NULL, t274, t275, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l34)), t276);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_l51 = t277;
                                                            }
                                                            uint8_t t278 = (uint8_t)((((uint8_t *)&gm_l51))[4] != 0);
                                                            if (!t278) {
                                                                goto gm_lb45;
                                                            }
                                                            uint32_t t279 = GM_LD(uint32_t, ((uint8_t *)&gm_l51));
                                                            gm_l36 = t279;
                                                            {
                                                                {
                                                                    uint8_t t280 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                                                                    if (!t280) {
                                                                        goto gm_lb47;
                                                                    }
                                                                    gm_tbvif938ns15l t281 = GM_LD(gm_tbvif938ns15l, ((uint8_t *)&gm_l14));
                                                                    gm_l37 = t281;
                                                                    void * t282 = gm_l0;
                                                                    uint32_t t283 = gm_l36;
                                                                    uint8_t t284 = GM_LD(uint8_t, ((uint8_t *)&gm_l37));
                                                                    gm_tl874t2atnlh3 t285 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l37) + 4));
                                                                    gm_b0_1 t286 = gm_f_apply_callconv_197l87p_sso7d0d((void *)NULL, cx, NULL, t282, t283, t284, t285);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    goto gm_lb46;
                                                                }
gm_lb47:;
                                                            }
gm_lb46:;
                                                            {
                                                                void * t287 = gm_l0;
                                                                void * t288 = (void *)(((uint8_t *)t287) + 1712);
                                                                uint32_t t289 = gm_l36;
                                                                gm_b16_8 t290 = gm_l4;
                                                                gm_b16_8 t291 = GM_LD(gm_b16_8, ((uint8_t *)&t290));
                                                                gm_b16_8 t292 = gm_l32;
                                                                gm_thognv9odov03 t293;
                                                                GM_ST(uint32_t, (uint8_t *)&t293 + 4, 0);
                                                                GM_ST(uint32_t, ((uint8_t *)&t293 + 0), t289);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t293 + 8), t291);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t293 + 24), t292);
                                                                gm_b0_1 t294 = gm_f_push_krl2rii_sso7d0d((void *)NULL, cx, NULL, t288, &t293);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            {
                                                                uint32_t t295 = gm_l36;
                                                                memset(&F.l33, 0, sizeof F.l33);
                                                                GM_ST(uint8_t, ((uint8_t *)&F.l33 + 0), ((uint8_t)6ULL));
                                                                GM_ST(uint32_t, ((uint8_t *)&F.l33 + 8), t295);
                                                            }
                                                            goto gm_lb44;
                                                        }
gm_lb45:;
                                                    }
gm_lb44:;
                                                    goto gm_lb42;
                                                }
gm_lb43:;
                                                {
                                                    uint8_t t296 = GM_LD(uint8_t, ((((uint8_t *)&F.l12) + 16) + 0));
                                                    uint8_t t297 = (uint8_t)(t296 == ((uint8_t)1ULL));
                                                    if (!t297) {
                                                        goto gm_lb48;
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l38), ((((uint8_t *)&F.l12) + 16) + 8), 32);
                                                    }
                                                    void * t298 = GM_LD(void *, (((((uint8_t *)&F.l12) + 16) + 8) + 32));
                                                    gm_l39 = t298;
                                                    void * t299 = gm_l0;
                                                    uint64_t t300 = gm_l1;
                                                    void * t301 = gm_l39;
                                                    gm_t88rcucg1b7uk t302 = gm_f_resolve_type_jjodbei_sso7d0d((void *)NULL, cx, NULL, t299, t300, t301);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l40 = t302;
                                                    {
                                                        {
                                                            void * t303 = gm_l0;
                                                            void * t304 = (void *)(((uint8_t *)t303) + 8);
                                                            gm_t88rcucg1b7uk t305 = gm_l40;
                                                            uint8_t t306 = gm_f_is_error_8k27gd1(t304, GM_CONV(gm_csguankko4lmhd, t305));
                                                            uint8_t t307 = (uint8_t)!t306;
                                                            if (!t307) {
                                                                goto gm_lb50;
                                                            }
                                                            void * t308 = gm_l0;
                                                            gm_t88rcucg1b7uk t309 = gm_l40;
                                                            uint8_t t310 = gm_f_is_c_compatible_2hi3vi8_sso7d0d((void *)NULL, cx, NULL, t308, t309, ((uint8_t)0));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            uint8_t t311 = (uint8_t)!t310;
                                                            if (!t311) {
                                                                goto gm_lb50;
                                                            }
                                                            void * t312 = gm_l0;
                                                            void * t313 = gm_l39;
                                                            gm_tl874t2atnlh3 t314 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t313) + 80));
                                                            void * t315 = gm_l0;
                                                            gm_t88rcucg1b7uk t316 = gm_l40;
                                                            gm_b16_8 t317 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t315, t316);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_tnpifv20irnph t318;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t318 + 0), t317);
                                                            gm_b16_8 t319 = gm_f_format_oq9akg7_sso7d0d((void *)NULL, cx, NULL, t318);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t320 = GM_LD(gm_b16_8, ((uint8_t *)&t319));
                                                            gm_b0_1 t321 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t312, t314, t320);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb49;
                                                        }
gm_lb50:;
                                                    }
gm_lb49:;
                                                    {
                                                        gm_t88rcucg1b7uk t322 = gm_l40;
                                                        memset(&F.l33, 0, sizeof F.l33);
                                                        GM_ST(uint8_t, ((uint8_t *)&F.l33 + 0), ((uint8_t)11ULL));
                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l33 + 8), t322);
                                                    }
                                                    goto gm_lb42;
                                                }
gm_lb48:;
                                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 115, 9);
                                            }
gm_lb42:;
                                        }
                                        {
                                            void * t323 = gm_l0;
                                            void * t324 = GM_LD(void *, ((uint8_t *)t323));
                                            uint64_t t325 = gm_l9;
                                            gm_b16_8 t326 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                            gm_tf5srh4mp4b3i t327 = gm_f_lookup_59juqoo(t324, t325, t326);
                                            gm_l53 = t327;
                                            {
                                                {
                                                    uint8_t t328 = (uint8_t)((((uint8_t *)&gm_l53))[8] != 0);
                                                    if (t328) {
                                                        goto gm_lb52;
                                                    }
                                                    gm_l52 = ((uint8_t)0);
                                                    goto gm_lb51;
                                                }
gm_lb52:;
                                                {
                                                    gm_l52 = ((uint8_t)1);
                                                    goto gm_lb51;
                                                }
gm_lb53:;
                                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 129, 12);
                                            }
gm_lb51:;
                                            uint8_t t329 = gm_l52;
                                            if (t329) {
                                                void * t330 = gm_l0;
                                                gm_tl874t2atnlh3 t331 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l31) + 16));
                                                gm_b16_8 t332 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                                gm_tnpifv20irnph t333;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t333 + 0), t332);
                                                gm_b16_8 t334 = gm_f_format_qds4t66_sso7d0d((void *)NULL, cx, NULL, t333);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
                                                gm_b0_1 t336 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t330, t331, t335);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb8;
                                            }
                                            gm_tl874t2atnlh3 t337 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 128));
                                            gm_th2lqbo77pvsc t338;
                                            memset(&t338, 0, sizeof t338);
                                            gm_b16_8 t339 = gm_f_empty_slice_atlcs4j();
                                            gm_tl874t2atnlh3 t340 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 128));
                                            gm_tgred596vnmpr t341;
                                            memset(&t341, 0, sizeof t341);
                                            GM_ST(uint8_t, ((uint8_t *)&t341 + 0), ((uint8_t)7ULL));
                                            gm_t5si4verbkncp t342;
                                            GM_ST(uint32_t, (uint8_t *)&t342 + 4, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t342 + 92, 0);
                                            GM_ST(uint32_t, ((uint8_t *)&t342 + 0), ((uint32_t)4294967295ULL));
                                            GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t342 + 8), t341);
                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t342 + 80), t340);
                                            gm_t9qkh0rsooc8d t343;
                                            GM_ST(uint8_t, ((uint8_t *)&t343 + 0), ((uint8_t)2ULL));
                                            void * t344 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &t342, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kilp8uf9em3)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tkoope2qgegd9 t345;
                                            memset(&t345, 0, sizeof t345);
                                            GM_ST(uint8_t, ((uint8_t *)&t345 + 0), ((uint8_t)4ULL));
                                            GM_ST(void *, ((uint8_t *)&t345 + 8), t344);
                                            GM_ST(uint8_t, (uint8_t *)&F.l41 + 57, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l41 + 58, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l41 + 60, 0);
                                            GM_ST(uint32_t, ((uint8_t *)&F.l41 + 0), ((uint32_t)4294967295ULL));
                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&F.l41 + 4), t337);
                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l41 + 16), t338);
                                            GM_ST(gm_b16_8, ((uint8_t *)&F.l41 + 40), t339);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l41 + 56), t343);
                                            GM_ST(gm_tkoope2qgegd9, ((uint8_t *)&F.l41 + 64), t345);
                                            void * t346 = gm_l0;
                                            void * t347 = GM_LD(void *, ((uint8_t *)t346));
                                            uint64_t t348 = gm_l9;
                                            uint64_t t349 = gm_f_add_member_0jvs7ug_sso7d0d((void *)NULL, cx, NULL, t347, t348, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l31)), &(*(gm_tvpnktv5fo8nl *)((uint8_t *)&F.l41)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l42 = t349;
                                            void * t350 = gm_l0;
                                            uint64_t t351 = gm_l42;
                                            gm_t6c63nqn0p47o t352 = GM_LD(gm_t6c63nqn0p47o, ((uint8_t *)&F.l33));
                                            gm_tpvb4j5d0u97f t353;
                                            GM_ST(uint8_t, (uint8_t *)&t353 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t353 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t353 + 4, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t353 + 0), ((uint8_t)2ULL));
                                            GM_ST(gm_t6c63nqn0p47o, ((uint8_t *)&t353 + 8), t352);
                                            gm_b0_1 t354 = gm_f_set_state_3j300fi_sso7d0d((void *)NULL, cx, NULL, t350, t351, &t353);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            {
                                                {
                                                    uint8_t t355 = GM_LD(uint8_t, (((uint8_t *)&F.l33) + 0));
                                                    uint8_t t356 = (uint8_t)(t355 == ((uint8_t)11ULL));
                                                    if (!t356) {
                                                        goto gm_lb55;
                                                    }
                                                    gm_t88rcucg1b7uk t357 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l33) + 8));
                                                    gm_l43 = t357;
                                                    {
                                                        void * t358 = gm_l0;
                                                        void * t359 = (void *)(((uint8_t *)t358) + 1752);
                                                        uint64_t t360 = gm_l42;
                                                        gm_b16_8 t361 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                                        gm_t88rcucg1b7uk t362 = gm_l43;
                                                        uint64_t t363 = gm_l1;
                                                        uint8_t t364 = gm_l15;
                                                        gm_b16_8 t365 = gm_l32;
                                                        gm_th2lqbo77pvsc t366;
                                                        GM_ST(uint8_t, (uint8_t *)&t366 + 17, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t366 + 18, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t366 + 20, 0);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t366), t365);
                                                        ((uint8_t *)&t366)[16] = 1;
                                                        gm_tf5srh4mp4b3i t367;
                                                        memset(&t367, 0, sizeof t367);
                                                        gm_tq7qjpkmqmc5s t368;
                                                        GM_ST(uint32_t, (uint8_t *)&t368 + 28, 0);
                                                        GM_ST(uint8_t, (uint8_t *)&t368 + 49, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t368 + 50, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t368 + 52, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t368 + 0), t360);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t368 + 8), t361);
                                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t368 + 24), t362);
                                                        GM_ST(uint64_t, ((uint8_t *)&t368 + 32), t363);
                                                        GM_ST(void *, ((uint8_t *)&t368 + 40), ((void *)0));
                                                        GM_ST(uint8_t, ((uint8_t *)&t368 + 48), t364);
                                                        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t368 + 56), t366);
                                                        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t368 + 80), t367);
                                                        GM_ST(void *, ((uint8_t *)&t368 + 96), ((void *)0));
                                                        gm_b0_1 t369 = gm_f_push_4p3ivmb_sso7d0d((void *)NULL, cx, NULL, t359, &t368);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb54;
                                                }
gm_lb55:;
                                            }
gm_lb54:;
                                        }
                                        {
                                            goto gm_lb9;
                                        }
                                    }
gm_lb10:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 61, 5);
                                }
                            }
gm_lb9:;
                        }
                    }
gm_lb8:;
                }
                {
                    uint64_t t370 = gm_l11;
                    uint64_t t371 = (uint64_t)((uint64_t)t370 + (uint64_t)((uint64_t)1ULL));
                    gm_l11 = t371;
                }
            }
        }
gm_lb6:;
    }
    {
        uint64_t t372 = gm_l9;
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)10ULL));
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 8), t372);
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
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_declare_foreign_fn_u3dekca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3) {
    struct gm_fr_declare_foreign_fn_u3dekca F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_t08olq97rscn3 gm_l2; /* name */
    void * gm_l3; /* sig */
    gm_tnpifv20irnph gm_l6; /* effects */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_t88rcucg1b7uk gm_l10; /* ret */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* i */
    uint32_t gm_l17; /* f */
    GM_STACK_CHECK(&F, 1665u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    uint8_t gm_l18;
    gm_tgsvmddj3e85e gm_l19;
    void * t19 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t19) + 1664), ((uint8_t)1));
    {
        void * t20 = gm_l0;
        uint64_t t21 = gm_l1;
        void * t22 = gm_l3;
        gm_b16_8 t23 = gm_f_empty_slice_3jt8vgk();
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        gm_f_resolve_fn_sig_pamuhve((void *)&F.l4, (void *)NULL, cx, NULL, t20, t21, t22, ((uint8_t)0), t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t25 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t25) + 1664), ((uint8_t)0));
    uint8_t t26 = (uint8_t)((((uint8_t *)&F.l4))[200] != 0);
    if (t26) {
        memmove(((uint8_t *)&F.l5), ((uint8_t *)&F.l4), 200);
    } else {
        gm_t9805qtonbsag t27;
        memset(&t27, 0, sizeof t27);
        F.ret = t27;
        goto gm_fret;
    }
    gm_tnpifv20irnph t28 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&F.l5) + 64));
    gm_l6 = t28;
    void * t29 = gm_l3;
    {
        {
            uint8_t t30 = (uint8_t)(((((uint8_t *)t29) + 32))[16] != 0);
            if (t30) {
                goto gm_lb2;
            }
            gm_l18 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l18 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 192, 8);
    }
gm_lb1:;
    uint8_t t31 = gm_l18;
    if (t31) {
        void * t32 = gm_l0;
        gm_tnpifv20irnph t33 = gm_f_sys_set_pqe8mto((void *)NULL, cx, NULL, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t33;
    }
    gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
    gm_l7 = t34;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t35 = gm_l8;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb4;
            }
            {
                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t40 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)t38) + (uintptr_t)t40 * 56), 56);
                        {
                            {
                                void * t41 = gm_l0;
                                void * t42 = (void *)(((uint8_t *)t41) + 8);
                                gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                uint8_t t44 = gm_f_is_error_8k27gd1(t42, GM_CONV(gm_csguankko4lmhd, t43));
                                uint8_t t45 = (uint8_t)!t44;
                                if (!t45) {
                                    goto gm_lb10;
                                }
                                void * t46 = gm_l0;
                                gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                uint8_t t48 = gm_f_is_c_compatible_2hi3vi8((void *)NULL, cx, NULL, t46, t47, ((uint8_t)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t49 = (uint8_t)!t48;
                                if (!t49) {
                                    goto gm_lb10;
                                }
                                void * t50 = gm_l0;
                                gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 20));
                                void * t52 = gm_l0;
                                gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                gm_b16_8 t54 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t52, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t55;
                                GM_ST(gm_b16_8, ((uint8_t *)&t55 + 0), t54);
                                gm_b16_8 t56 = gm_f_format_fea89f6((void *)NULL, cx, NULL, t55);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&t56));
                                gm_b0_1 t58 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t50, t51, t57);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                        }
gm_lb9:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 193, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t59 = gm_l8;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t60;
        }
    }
gm_lb4:;
    gm_t88rcucg1b7uk t61 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 56));
    gm_l10 = t61;
    {
        {
            void * t62 = gm_l0;
            void * t63 = (void *)(((uint8_t *)t62) + 8);
            gm_t88rcucg1b7uk t64 = gm_l10;
            uint8_t t65 = gm_f_is_error_8k27gd1(t63, GM_CONV(gm_csguankko4lmhd, t64));
            uint8_t t66 = (uint8_t)!t65;
            if (!t66) {
                goto gm_lb12;
            }
            void * t67 = gm_l0;
            void * t68 = (void *)(((uint8_t *)t67) + 8);
            gm_t88rcucg1b7uk t69 = gm_l10;
            uint8_t t70 = gm_f_is_unit_n83ttnb(t68, GM_CONV(gm_csguankko4lmhd, t69));
            uint8_t t71 = (uint8_t)!t70;
            if (!t71) {
                goto gm_lb12;
            }
            {
                void * t72 = gm_l0;
                void * t73 = (void *)(((uint8_t *)t72) + 8);
                gm_t88rcucg1b7uk t74 = gm_l10;
                gm_tlehlk3mrhb8h t75;
                gm_f_kind_jcnt4hm((void *)&t75, t73, GM_CONV(gm_csguankko4lmhd, t74));
                uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&t75) + 0));
                uint8_t t77 = (uint8_t)(!(t76 == ((uint8_t)5ULL)));
                if (!t77) {
                    goto gm_lb12;
                }
            }
            void * t78 = gm_l0;
            gm_t88rcucg1b7uk t79 = gm_l10;
            uint8_t t80 = gm_f_is_c_compatible_2hi3vi8((void *)NULL, cx, NULL, t78, t79, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t81 = (uint8_t)!t80;
            if (!t81) {
                goto gm_lb12;
            }
            void * t82 = gm_l0;
            gm_tl874t2atnlh3 t83 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
            void * t84 = gm_l0;
            gm_t88rcucg1b7uk t85 = gm_l10;
            gm_b16_8 t86 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t87;
            GM_ST(gm_b16_8, ((uint8_t *)&t87 + 0), t86);
            gm_b16_8 t88 = gm_f_format_mprr1lp((void *)NULL, cx, NULL, t87);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
            gm_b0_1 t90 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t82, t83, t89);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb11;
        }
gm_lb12:;
    }
gm_lb11:;
    {
        gm_trqfvmjtt4sij t91;
        gm_f_list_go2qg0b((void *)&t91, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t91;
    }
    {
        gm_trqfvmjtt4sij t92;
        gm_f_list_p9s2t99((void *)&t92, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t92;
    }
    gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
    gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
    gm_l13 = t94;
    gm_l14 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t95 = gm_l14;
            uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
            uint8_t t97 = (t95 < t96);
            if (!t97) {
                goto gm_lb13;
            }
            {
                {
                    uint64_t t98 = gm_l14;
                    void * t99 = GM_LD(void *, ((uint8_t *)&gm_l13));
                    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    uint64_t t101 = gm_l14;
                    gm_t5v0c8ia6a5mo t102 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t99) + (uintptr_t)t101 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l19 + 0), t98);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l19 + 8), t102);
                }
                {
                    {
                        uint64_t t103 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                        gm_l15 = t103;
                        {
                            memmove(((uint8_t *)&F.l16), (((uint8_t *)&gm_l19) + 8), 56);
                        }
                        {
                            void * t104 = (void *)((uint8_t *)&F.l12);
                            gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                            gm_t88rcucg1b7uk t106 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l16) + 16));
                            gm_tl874t2atnlh3 t107 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l16) + 20));
                            gm_t9qkh0rsooc8d t108 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cs7sucfm4lh));
                            gm_tmb01slovb6mb t109;
                            GM_ST(uint8_t, (uint8_t *)&t109 + 21, 0);
                            GM_ST(uint16_t, (uint8_t *)&t109 + 22, 0);
                            GM_ST(uint8_t, (uint8_t *)&t109 + 37, 0);
                            GM_ST(uint16_t, (uint8_t *)&t109 + 38, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t109 + 0), t105);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t109 + 16), t106);
                            GM_ST(uint8_t, ((uint8_t *)&t109 + 20), ((uint8_t)0));
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t109 + 24), t107);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t109 + 36), t108);
                            gm_b0_1 t110 = gm_f_push_am7bo0v((void *)NULL, cx, NULL, t104, &t109);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t111 = (void *)((uint8_t *)&F.l11);
                        uint64_t t112 = gm_l15;
                        if (!((uint64_t)(t112) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccvj6up3gbolp, 205, 21);
                        uint32_t t113 = (uint32_t)t112;
                        gm_b0_1 t114 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t111, t113);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb16;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 203, 5);
                }
gm_lb16:;
            }
gm_lb15:;
            uint64_t t115 = gm_l14;
            uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
            gm_l14 = t116;
        }
    }
gm_lb13:;
    {
        void * t117 = gm_l0;
        gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_tl874t2atnlh3 t119 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
        uint64_t t120 = gm_l1;
        gm_b16_8 t121 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
        gm_t88rcucg1b7uk t122 = gm_l10;
        gm_tnpifv20irnph t123 = gm_l6;
        gm_b16_8 t124 = gm_f_empty_slice_d914i5u();
        gm_tqu3m2l3n8mnc t125;
        memset(&t125, 0, sizeof t125);
        gm_t9805qtonbsag t126;
        memset(&t126, 0, sizeof t126);
        gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgopk5hprtb));
        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)gm_chb68ggkfpc));
        gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)gm_c8nggig81m0));
        gm_tl3kk5hlfr2df t130;
        GM_ST(uint32_t, (uint8_t *)&t130 + 28, 0);
        GM_ST(uint32_t, (uint8_t *)&t130 + 60, 0);
        GM_ST(uint8_t, (uint8_t *)&t130 + 129, 0);
        GM_ST(uint16_t, (uint8_t *)&t130 + 130, 0);
        GM_ST(uint32_t, (uint8_t *)&t130 + 140, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 0), t118);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t130 + 16), t119);
        GM_ST(uint64_t, ((uint8_t *)&t130 + 32), t120);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 40), t121);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t130 + 56), t122);
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t130 + 64), t123);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 80), t124);
        GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&t130 + 96), t125);
        GM_ST(uint8_t, ((uint8_t *)&t130 + 128), ((uint8_t)0));
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t130 + 132), t126);
        GM_ST(uint64_t, ((uint8_t *)&t130 + 144), ((uint64_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 152), t127);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 168), t128);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 184), t129);
        gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        gm_t9805qtonbsag t133;
        memset(&t133, 0, sizeof t133);
        gm_t9qkh0rsooc8d t134;
        GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)3ULL));
        gm_tdgfduqjheqdm t135;
        GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t135 + 57, 0);
        GM_ST(uint16_t, (uint8_t *)&t135 + 58, 0);
        GM_ST(uint32_t, (uint8_t *)&t135 + 60, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 0), t134);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 8), t131);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 24), t132);
        GM_ST(void *, ((uint8_t *)&t135 + 40), ((void *)0));
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t135 + 48), t133);
        GM_ST(uint8_t, ((uint8_t *)&t135 + 56), ((uint8_t)0));
        uint32_t t136 = gm_f_add_fn_t4t83qh((void *)NULL, cx, NULL, t117, &t130, &t135);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t136;
    }
    void * t137 = gm_l3;
    uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)t137) + 16));
    if (t138) {
        void * t139 = gm_l0;
        void * t140 = (void *)(((uint8_t *)t139) + 1672);
        uint32_t t141 = gm_l17;
        gm_b0_1 t142 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t140, t141);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t143 = gm_l17;
    gm_t9805qtonbsag t144;
    GM_ST(uint8_t, (uint8_t *)&t144 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t144 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t144), t143);
    ((uint8_t *)&t144)[4] = 1;
    F.ret = t144;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_declare_foreign_fn_u3dekca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3) {
    struct gm_fr_declare_foreign_fn_u3dekca F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_t08olq97rscn3 gm_l2; /* name */
    void * gm_l3; /* sig */
    gm_tnpifv20irnph gm_l6; /* effects */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_t88rcucg1b7uk gm_l10; /* ret */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* i */
    uint32_t gm_l17; /* f */
    GM_STACK_CHECK(&F, 1665u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    uint8_t gm_l18;
    gm_tgsvmddj3e85e gm_l19;
    void * t19 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t19) + 1664), ((uint8_t)1));
    {
        void * t20 = gm_l0;
        uint64_t t21 = gm_l1;
        void * t22 = gm_l3;
        gm_b16_8 t23 = gm_f_empty_slice_3jt8vgk();
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        gm_f_resolve_fn_sig_pamuhve_sso7d0d((void *)&F.l4, (void *)NULL, cx, NULL, t20, t21, t22, ((uint8_t)0), t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t25 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t25) + 1664), ((uint8_t)0));
    uint8_t t26 = (uint8_t)((((uint8_t *)&F.l4))[200] != 0);
    if (t26) {
        memmove(((uint8_t *)&F.l5), ((uint8_t *)&F.l4), 200);
    } else {
        gm_t9805qtonbsag t27;
        memset(&t27, 0, sizeof t27);
        F.ret = t27;
        goto gm_fret;
    }
    gm_tnpifv20irnph t28 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&F.l5) + 64));
    gm_l6 = t28;
    void * t29 = gm_l3;
    {
        {
            uint8_t t30 = (uint8_t)(((((uint8_t *)t29) + 32))[16] != 0);
            if (t30) {
                goto gm_lb2;
            }
            gm_l18 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l18 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 192, 8);
    }
gm_lb1:;
    uint8_t t31 = gm_l18;
    if (t31) {
        void * t32 = gm_l0;
        gm_tnpifv20irnph t33 = gm_f_sys_set_pqe8mto_sso7d0d((void *)NULL, cx, NULL, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t33;
    }
    gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
    gm_l7 = t34;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t35 = gm_l8;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb4;
            }
            {
                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t40 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)t38) + (uintptr_t)t40 * 56), 56);
                        {
                            {
                                void * t41 = gm_l0;
                                void * t42 = (void *)(((uint8_t *)t41) + 8);
                                gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                uint8_t t44 = gm_f_is_error_8k27gd1(t42, GM_CONV(gm_csguankko4lmhd, t43));
                                uint8_t t45 = (uint8_t)!t44;
                                if (!t45) {
                                    goto gm_lb10;
                                }
                                void * t46 = gm_l0;
                                gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                uint8_t t48 = gm_f_is_c_compatible_2hi3vi8_sso7d0d((void *)NULL, cx, NULL, t46, t47, ((uint8_t)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t49 = (uint8_t)!t48;
                                if (!t49) {
                                    goto gm_lb10;
                                }
                                void * t50 = gm_l0;
                                gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 20));
                                void * t52 = gm_l0;
                                gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l9) + 16));
                                gm_b16_8 t54 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t52, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t55;
                                GM_ST(gm_b16_8, ((uint8_t *)&t55 + 0), t54);
                                gm_b16_8 t56 = gm_f_format_fea89f6_sso7d0d((void *)NULL, cx, NULL, t55);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&t56));
                                gm_b0_1 t58 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t50, t51, t57);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                        }
gm_lb9:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 193, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t59 = gm_l8;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t60;
        }
    }
gm_lb4:;
    gm_t88rcucg1b7uk t61 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 56));
    gm_l10 = t61;
    {
        {
            void * t62 = gm_l0;
            void * t63 = (void *)(((uint8_t *)t62) + 8);
            gm_t88rcucg1b7uk t64 = gm_l10;
            uint8_t t65 = gm_f_is_error_8k27gd1(t63, GM_CONV(gm_csguankko4lmhd, t64));
            uint8_t t66 = (uint8_t)!t65;
            if (!t66) {
                goto gm_lb12;
            }
            void * t67 = gm_l0;
            void * t68 = (void *)(((uint8_t *)t67) + 8);
            gm_t88rcucg1b7uk t69 = gm_l10;
            uint8_t t70 = gm_f_is_unit_n83ttnb(t68, GM_CONV(gm_csguankko4lmhd, t69));
            uint8_t t71 = (uint8_t)!t70;
            if (!t71) {
                goto gm_lb12;
            }
            {
                void * t72 = gm_l0;
                void * t73 = (void *)(((uint8_t *)t72) + 8);
                gm_t88rcucg1b7uk t74 = gm_l10;
                gm_tlehlk3mrhb8h t75;
                gm_f_kind_jcnt4hm((void *)&t75, t73, GM_CONV(gm_csguankko4lmhd, t74));
                uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&t75) + 0));
                uint8_t t77 = (uint8_t)(!(t76 == ((uint8_t)5ULL)));
                if (!t77) {
                    goto gm_lb12;
                }
            }
            void * t78 = gm_l0;
            gm_t88rcucg1b7uk t79 = gm_l10;
            uint8_t t80 = gm_f_is_c_compatible_2hi3vi8_sso7d0d((void *)NULL, cx, NULL, t78, t79, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t81 = (uint8_t)!t80;
            if (!t81) {
                goto gm_lb12;
            }
            void * t82 = gm_l0;
            gm_tl874t2atnlh3 t83 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
            void * t84 = gm_l0;
            gm_t88rcucg1b7uk t85 = gm_l10;
            gm_b16_8 t86 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t87;
            GM_ST(gm_b16_8, ((uint8_t *)&t87 + 0), t86);
            gm_b16_8 t88 = gm_f_format_mprr1lp_sso7d0d((void *)NULL, cx, NULL, t87);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
            gm_b0_1 t90 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t82, t83, t89);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb11;
        }
gm_lb12:;
    }
gm_lb11:;
    {
        gm_trqfvmjtt4sij t91;
        gm_f_list_go2qg0b_sso7d0d((void *)&t91, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t91;
    }
    {
        gm_trqfvmjtt4sij t92;
        gm_f_list_p9s2t99_sso7d0d((void *)&t92, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t92;
    }
    gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
    gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
    gm_l13 = t94;
    gm_l14 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t95 = gm_l14;
            uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
            uint8_t t97 = (t95 < t96);
            if (!t97) {
                goto gm_lb13;
            }
            {
                {
                    uint64_t t98 = gm_l14;
                    void * t99 = GM_LD(void *, ((uint8_t *)&gm_l13));
                    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    uint64_t t101 = gm_l14;
                    gm_t5v0c8ia6a5mo t102 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t99) + (uintptr_t)t101 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l19 + 0), t98);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l19 + 8), t102);
                }
                {
                    {
                        uint64_t t103 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                        gm_l15 = t103;
                        {
                            memmove(((uint8_t *)&F.l16), (((uint8_t *)&gm_l19) + 8), 56);
                        }
                        {
                            void * t104 = (void *)((uint8_t *)&F.l12);
                            gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                            gm_t88rcucg1b7uk t106 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l16) + 16));
                            gm_tl874t2atnlh3 t107 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l16) + 20));
                            gm_t9qkh0rsooc8d t108 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cs7sucfm4lh));
                            gm_tmb01slovb6mb t109;
                            GM_ST(uint8_t, (uint8_t *)&t109 + 21, 0);
                            GM_ST(uint16_t, (uint8_t *)&t109 + 22, 0);
                            GM_ST(uint8_t, (uint8_t *)&t109 + 37, 0);
                            GM_ST(uint16_t, (uint8_t *)&t109 + 38, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t109 + 0), t105);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t109 + 16), t106);
                            GM_ST(uint8_t, ((uint8_t *)&t109 + 20), ((uint8_t)0));
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t109 + 24), t107);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t109 + 36), t108);
                            gm_b0_1 t110 = gm_f_push_am7bo0v_sso7d0d((void *)NULL, cx, NULL, t104, &t109);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t111 = (void *)((uint8_t *)&F.l11);
                        uint64_t t112 = gm_l15;
                        if (!((uint64_t)(t112) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccvj6up3gbolp, 205, 21);
                        uint32_t t113 = (uint32_t)t112;
                        gm_b0_1 t114 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t111, t113);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb16;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 203, 5);
                }
gm_lb16:;
            }
gm_lb15:;
            uint64_t t115 = gm_l14;
            uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
            gm_l14 = t116;
        }
    }
gm_lb13:;
    {
        void * t117 = gm_l0;
        gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_tl874t2atnlh3 t119 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
        uint64_t t120 = gm_l1;
        gm_b16_8 t121 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
        gm_t88rcucg1b7uk t122 = gm_l10;
        gm_tnpifv20irnph t123 = gm_l6;
        gm_b16_8 t124 = gm_f_empty_slice_d914i5u();
        gm_tqu3m2l3n8mnc t125;
        memset(&t125, 0, sizeof t125);
        gm_t9805qtonbsag t126;
        memset(&t126, 0, sizeof t126);
        gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgopk5hprtb));
        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)gm_chb68ggkfpc));
        gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)gm_c8nggig81m0));
        gm_tl3kk5hlfr2df t130;
        GM_ST(uint32_t, (uint8_t *)&t130 + 28, 0);
        GM_ST(uint32_t, (uint8_t *)&t130 + 60, 0);
        GM_ST(uint8_t, (uint8_t *)&t130 + 129, 0);
        GM_ST(uint16_t, (uint8_t *)&t130 + 130, 0);
        GM_ST(uint32_t, (uint8_t *)&t130 + 140, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 0), t118);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t130 + 16), t119);
        GM_ST(uint64_t, ((uint8_t *)&t130 + 32), t120);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 40), t121);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t130 + 56), t122);
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t130 + 64), t123);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 80), t124);
        GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&t130 + 96), t125);
        GM_ST(uint8_t, ((uint8_t *)&t130 + 128), ((uint8_t)0));
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t130 + 132), t126);
        GM_ST(uint64_t, ((uint8_t *)&t130 + 144), ((uint64_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 152), t127);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 168), t128);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 184), t129);
        gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        gm_t9805qtonbsag t133;
        memset(&t133, 0, sizeof t133);
        gm_t9qkh0rsooc8d t134;
        GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)3ULL));
        gm_tdgfduqjheqdm t135;
        GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t135 + 57, 0);
        GM_ST(uint16_t, (uint8_t *)&t135 + 58, 0);
        GM_ST(uint32_t, (uint8_t *)&t135 + 60, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 0), t134);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 8), t131);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 24), t132);
        GM_ST(void *, ((uint8_t *)&t135 + 40), ((void *)0));
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t135 + 48), t133);
        GM_ST(uint8_t, ((uint8_t *)&t135 + 56), ((uint8_t)0));
        uint32_t t136 = gm_f_add_fn_t4t83qh_sso7d0d((void *)NULL, cx, NULL, t117, &t130, &t135);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t136;
    }
    void * t137 = gm_l3;
    uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)t137) + 16));
    if (t138) {
        void * t139 = gm_l0;
        void * t140 = (void *)(((uint8_t *)t139) + 1672);
        uint32_t t141 = gm_l17;
        gm_b0_1 t142 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t140, t141);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t143 = gm_l17;
    gm_t9805qtonbsag t144;
    GM_ST(uint8_t, (uint8_t *)&t144 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t144 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t144), t143);
    ((uint8_t *)&t144)[4] = 1;
    F.ret = t144;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_declare_global_729nttf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3) {
    struct gm_fr_declare_global_729nttf F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_t08olq97rscn3 gm_l2; /* name */
    void * gm_l3; /* b */
    void * gm_l4; /* ty_expr */
    gm_t88rcucg1b7uk gm_l5; /* ty */
    GM_STACK_CHECK(&F, 258u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    void * t2 = gm_l3;
    uint8_t t3 = (uint8_t)(GM_LD(void *, (((uint8_t *)t2) + 24)) != 0);
    if (t3) {
        void * t4 = GM_LD(void *, (((uint8_t *)t2) + 24));
        gm_l4 = t4;
    } else {
        void * t5 = gm_l0;
        gm_tl874t2atnlh3 t6 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s81csu1l86dmv));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(51));
        gm_b0_1 t8 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t5, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)12ULL));
        goto gm_fdone;
    }
    void * t9 = gm_l0;
    uint64_t t10 = gm_l1;
    void * t11 = gm_l4;
    gm_t88rcucg1b7uk t12 = gm_f_resolve_type_jjodbei((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t12;
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 8);
    gm_t88rcucg1b7uk t15 = gm_l5;
    uint8_t t16 = gm_f_is_error_8k27gd1(t14, GM_CONV(gm_csguankko4lmhd, t15));
    if (t16) {
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)12ULL));
        goto gm_fdone;
    }
    {
        void * t17 = gm_l0;
        void * t18 = (void *)(((uint8_t *)t17) + 576);
        uint64_t t19 = gm_l1;
        void * t20 = gm_l3;
        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 40));
        gm_t88rcucg1b7uk t22 = gm_l5;
        gm_t9805qtonbsag t23;
        memset(&t23, 0, sizeof t23);
        gm_t9710lf0s8d2q t24;
        GM_ST(uint32_t, (uint8_t *)&t24 + 28, 0);
        GM_ST(uint64_t, ((uint8_t *)&t24 + 0), t19);
        GM_ST(void *, ((uint8_t *)&t24 + 8), t21);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t24 + 16), t22);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t24 + 20), t23);
        gm_b0_1 t25 = gm_f_push_7jrb8if((void *)NULL, cx, NULL, t18, &t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t88rcucg1b7uk t26 = gm_l5;
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)11ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 8), t26);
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
inline __attribute__((aligned(4))) void gm_f_declare_global_729nttf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, void * a3) {
    struct gm_fr_declare_global_729nttf F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_t08olq97rscn3 gm_l2; /* name */
    void * gm_l3; /* b */
    void * gm_l4; /* ty_expr */
    gm_t88rcucg1b7uk gm_l5; /* ty */
    GM_STACK_CHECK(&F, 258u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    void * t2 = gm_l3;
    uint8_t t3 = (uint8_t)(GM_LD(void *, (((uint8_t *)t2) + 24)) != 0);
    if (t3) {
        void * t4 = GM_LD(void *, (((uint8_t *)t2) + 24));
        gm_l4 = t4;
    } else {
        void * t5 = gm_l0;
        gm_tl874t2atnlh3 t6 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s81csu1l86dmv));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(51));
        gm_b0_1 t8 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t5, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)12ULL));
        goto gm_fdone;
    }
    void * t9 = gm_l0;
    uint64_t t10 = gm_l1;
    void * t11 = gm_l4;
    gm_t88rcucg1b7uk t12 = gm_f_resolve_type_jjodbei_sso7d0d((void *)NULL, cx, NULL, t9, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t12;
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 8);
    gm_t88rcucg1b7uk t15 = gm_l5;
    uint8_t t16 = gm_f_is_error_8k27gd1(t14, GM_CONV(gm_csguankko4lmhd, t15));
    if (t16) {
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)12ULL));
        goto gm_fdone;
    }
    {
        void * t17 = gm_l0;
        void * t18 = (void *)(((uint8_t *)t17) + 576);
        uint64_t t19 = gm_l1;
        void * t20 = gm_l3;
        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 40));
        gm_t88rcucg1b7uk t22 = gm_l5;
        gm_t9805qtonbsag t23;
        memset(&t23, 0, sizeof t23);
        gm_t9710lf0s8d2q t24;
        GM_ST(uint32_t, (uint8_t *)&t24 + 28, 0);
        GM_ST(uint64_t, ((uint8_t *)&t24 + 0), t19);
        GM_ST(void *, ((uint8_t *)&t24 + 8), t21);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t24 + 16), t22);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t24 + 20), t23);
        gm_b0_1 t25 = gm_f_push_7jrb8if_sso7d0d((void *)NULL, cx, NULL, t18, &t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t88rcucg1b7uk t26 = gm_l5;
        memset(&(*(gm_t6c63nqn0p47o *)gm_out), 0, sizeof (*(gm_t6c63nqn0p47o *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 0), ((uint8_t)11ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&(*(gm_t6c63nqn0p47o *)gm_out) + 8), t26);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_escape_debug_lu2p5se(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_escape_debug_lu2p5se F;
    gm_b16_8 gm_l0; /* name */
    gm_b16_8 gm_l2; /* rest */
    gm_tb31k5l794t7p gm_l3; /* r */
    uint32_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 616u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tgmjda3f8g6hg gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    gm_trqfvmjtt4sij t14;
    gm_f_list_uvfu1k1((void *)&t14, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t14;
    gm_b16_8 t15 = gm_l0;
    gm_l2 = t15;
    {
        for (;;) {
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t17 = (t16 > ((uint64_t)0ULL));
            if (!t17) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t18 = gm_l2;
                gm_f_decode_rune_ugbib8e((void *)&gm_l5, t18);
                uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
                if (t19) {
                    gm_tb31k5l794t7p t20 = GM_LD(gm_tb31k5l794t7p, ((uint8_t *)&gm_l5));
                    gm_l3 = t20;
                } else {
                    goto gm_lb1;
                }
                {
                    {
                        uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t22 = ((t21 == ((uint32_t)34ULL)));
                        if (!t22) {
                            goto gm_lb5;
                        }
                        void * t23 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t24;
                        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_smee1janbl2t9));
                        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(2));
                        gm_b0_1 t25 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t23, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t27 = ((t26 == ((uint32_t)39ULL)));
                        if (!t27) {
                            goto gm_lb6;
                        }
                        void * t28 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t29;
                        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sj2jft9n0jm50));
                        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(2));
                        gm_b0_1 t30 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t28, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb6:;
                    {
                        uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t32 = ((t31 == ((uint32_t)92ULL)));
                        if (!t32) {
                            goto gm_lb7;
                        }
                        void * t33 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t34;
                        GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s3p8gug7bvl1p));
                        GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(2));
                        gm_b0_1 t35 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t33, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb7:;
                    {
                        uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t37 = ((t36 == ((uint32_t)10ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        void * t38 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t39;
                        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_s6gt8b7hsisgu));
                        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(2));
                        gm_b0_1 t40 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t38, t39);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb8:;
                    {
                        uint32_t t41 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t42 = ((t41 == ((uint32_t)13ULL)));
                        if (!t42) {
                            goto gm_lb9;
                        }
                        void * t43 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t44;
                        GM_ST(void *, (uint8_t *)&t44, (void *)(gm_s9cb6j5ok7bdk));
                        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(2));
                        gm_b0_1 t45 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t43, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb9:;
                    {
                        uint32_t t46 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t47 = ((t46 == ((uint32_t)9ULL)));
                        if (!t47) {
                            goto gm_lb10;
                        }
                        void * t48 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t49;
                        GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s22g482qk7a40));
                        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(2));
                        gm_b0_1 t50 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t48, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb10:;
                    {
                        uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t52 = ((t51 == ((uint32_t)0ULL)));
                        if (!t52) {
                            goto gm_lb11;
                        }
                        void * t53 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t54;
                        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_s2v5amvfkfoll));
                        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(2));
                        gm_b0_1 t55 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t53, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb11:;
                    {
                        uint32_t t56 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        gm_l4 = t56;
                        uint32_t t57 = gm_l4;
                        uint8_t t58 = (t57 < ((uint32_t)32ULL));
                        if (t58) {
                            gm_l6 = ((uint8_t)1);
                        } else {
                            uint32_t t59 = gm_l4;
                            uint8_t t60 = (t59 >= ((uint32_t)127ULL));
                            if (t60) {
                                uint32_t t61 = gm_l4;
                                uint8_t t62 = (t61 <= ((uint32_t)159ULL));
                                gm_l7 = t62;
                            } else {
                                gm_l7 = ((uint8_t)0);
                            }
                            uint8_t t63 = gm_l7;
                            gm_l6 = t63;
                        }
                        uint8_t t64 = gm_l6;
                        if (t64) {
                            void * t65 = (void *)((uint8_t *)&F.l1);
                            uint32_t t66 = gm_l4;
                            gm_t88rcucg1b7uk t67;
                            GM_ST(uint32_t, ((uint8_t *)&t67 + 0), t66);
                            gm_b0_1 t68 = gm_f_write_146u7aa((void *)NULL, cx, NULL, t65, t67);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t69 = (void *)((uint8_t *)&F.l1);
                            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t73 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t74 = (uintptr_t)t72;
                            if (t73 > t74 || t74 > (uintptr_t)t71) gm_trap_slice(t73, t74, t71, gm_srccvj6up3gbolp, 162, 32);
                            uint64_t t75 = ((uintptr_t)t72) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t76;
                            GM_ST(void *, (uint8_t *)&t76, (void *)(((uint8_t *)t70 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(t75));
                            gm_b0_1 t77 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t69, t76);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 150, 9);
                }
gm_lb4:;
                void * t78 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t81 = (uintptr_t)t80;
                uint64_t t82 = (uintptr_t)t79;
                if (t81 > t82 || t82 > (uintptr_t)t79) gm_trap_slice(t81, t82, t79, gm_srccvj6up3gbolp, 166, 16);
                uint64_t t83 = ((uintptr_t)t79) - (uintptr_t)t80;
                gm_b16_8 t84;
                GM_ST(void *, (uint8_t *)&t84, (void *)(((uint8_t *)t78 + (uintptr_t)t80 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(t83));
                gm_l2 = t84;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
    F.ret = t86;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_escape_debug_lu2p5se_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_escape_debug_lu2p5se F;
    gm_b16_8 gm_l0; /* name */
    gm_b16_8 gm_l2; /* rest */
    gm_tb31k5l794t7p gm_l3; /* r */
    uint32_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 616u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tgmjda3f8g6hg gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    gm_trqfvmjtt4sij t14;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t14;
    gm_b16_8 t15 = gm_l0;
    gm_l2 = t15;
    {
        for (;;) {
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t17 = (t16 > ((uint64_t)0ULL));
            if (!t17) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t18 = gm_l2;
                gm_f_decode_rune_ugbib8e((void *)&gm_l5, t18);
                uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
                if (t19) {
                    gm_tb31k5l794t7p t20 = GM_LD(gm_tb31k5l794t7p, ((uint8_t *)&gm_l5));
                    gm_l3 = t20;
                } else {
                    goto gm_lb1;
                }
                {
                    {
                        uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t22 = ((t21 == ((uint32_t)34ULL)));
                        if (!t22) {
                            goto gm_lb5;
                        }
                        void * t23 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t24;
                        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_smee1janbl2t9));
                        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(2));
                        gm_b0_1 t25 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t23, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t27 = ((t26 == ((uint32_t)39ULL)));
                        if (!t27) {
                            goto gm_lb6;
                        }
                        void * t28 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t29;
                        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sj2jft9n0jm50));
                        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(2));
                        gm_b0_1 t30 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t28, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb6:;
                    {
                        uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t32 = ((t31 == ((uint32_t)92ULL)));
                        if (!t32) {
                            goto gm_lb7;
                        }
                        void * t33 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t34;
                        GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s3p8gug7bvl1p));
                        GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(2));
                        gm_b0_1 t35 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t33, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb7:;
                    {
                        uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t37 = ((t36 == ((uint32_t)10ULL)));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        void * t38 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t39;
                        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_s6gt8b7hsisgu));
                        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(2));
                        gm_b0_1 t40 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t38, t39);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb8:;
                    {
                        uint32_t t41 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t42 = ((t41 == ((uint32_t)13ULL)));
                        if (!t42) {
                            goto gm_lb9;
                        }
                        void * t43 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t44;
                        GM_ST(void *, (uint8_t *)&t44, (void *)(gm_s9cb6j5ok7bdk));
                        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(2));
                        gm_b0_1 t45 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t43, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb9:;
                    {
                        uint32_t t46 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t47 = ((t46 == ((uint32_t)9ULL)));
                        if (!t47) {
                            goto gm_lb10;
                        }
                        void * t48 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t49;
                        GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s22g482qk7a40));
                        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(2));
                        gm_b0_1 t50 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t48, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb10:;
                    {
                        uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        uint8_t t52 = ((t51 == ((uint32_t)0ULL)));
                        if (!t52) {
                            goto gm_lb11;
                        }
                        void * t53 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t54;
                        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_s2v5amvfkfoll));
                        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(2));
                        gm_b0_1 t55 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t53, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb11:;
                    {
                        uint32_t t56 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                        gm_l4 = t56;
                        uint32_t t57 = gm_l4;
                        uint8_t t58 = (t57 < ((uint32_t)32ULL));
                        if (t58) {
                            gm_l6 = ((uint8_t)1);
                        } else {
                            uint32_t t59 = gm_l4;
                            uint8_t t60 = (t59 >= ((uint32_t)127ULL));
                            if (t60) {
                                uint32_t t61 = gm_l4;
                                uint8_t t62 = (t61 <= ((uint32_t)159ULL));
                                gm_l7 = t62;
                            } else {
                                gm_l7 = ((uint8_t)0);
                            }
                            uint8_t t63 = gm_l7;
                            gm_l6 = t63;
                        }
                        uint8_t t64 = gm_l6;
                        if (t64) {
                            void * t65 = (void *)((uint8_t *)&F.l1);
                            uint32_t t66 = gm_l4;
                            gm_t88rcucg1b7uk t67;
                            GM_ST(uint32_t, ((uint8_t *)&t67 + 0), t66);
                            gm_b0_1 t68 = gm_f_write_146u7aa_sso7d0d((void *)NULL, cx, NULL, t65, t67);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t69 = (void *)((uint8_t *)&F.l1);
                            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t73 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t74 = (uintptr_t)t72;
                            if (t73 > t74 || t74 > (uintptr_t)t71) gm_trap_slice(t73, t74, t71, gm_srccvj6up3gbolp, 162, 32);
                            uint64_t t75 = ((uintptr_t)t72) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t76;
                            GM_ST(void *, (uint8_t *)&t76, (void *)(((uint8_t *)t70 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(t75));
                            gm_b0_1 t77 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t69, t76);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 150, 9);
                }
gm_lb4:;
                void * t78 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t81 = (uintptr_t)t80;
                uint64_t t82 = (uintptr_t)t79;
                if (t81 > t82 || t82 > (uintptr_t)t79) gm_trap_slice(t81, t82, t79, gm_srccvj6up3gbolp, 166, 16);
                uint64_t t83 = ((uintptr_t)t79) - (uintptr_t)t80;
                gm_b16_8 t84;
                GM_ST(void *, (uint8_t *)&t84, (void *)(((uint8_t *)t78 + (uintptr_t)t80 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(t83));
                gm_l2 = t84;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
    F.ret = t86;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_export_fn_8hcuasc(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_export_fn_8hcuasc F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* sym */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint8_t gm_l5; /* ident */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint8_t gm_l8; /* c */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    GM_STACK_CHECK(&F, 1096u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 456));
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 456) + 8));
    uint32_t t17 = gm_l1;
    if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srccvj6up3gbolp, 285, 12);
    memmove(((uint8_t *)&F.l4), (((uint8_t *)t15) + (uintptr_t)t17 * 200), 200);
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t19 = (t18 > ((uint64_t)0ULL));
    if (t19) {
        void * t20 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t23 = gm_f_is_alpha_12215ga(t22);
        if (t23) {
            gm_l13 = ((uint8_t)1);
        } else {
            void * t24 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t24) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint8_t t27 = ((t26 == ((uint8_t)95ULL)));
            gm_l13 = t27;
        }
        uint8_t t28 = gm_l13;
        gm_l12 = t28;
    } else {
        gm_l12 = ((uint8_t)0);
    }
    uint8_t t29 = gm_l12;
    gm_l5 = t29;
    gm_b16_8 t30 = gm_l2;
    gm_l6 = t30;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t31 = gm_l7;
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t33 = (t31 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            {
                void * t34 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t36 = gm_l7;
                {
                    {
                        uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t36 * 1));
                        gm_l8 = t37;
                        uint8_t t38 = gm_l8;
                        uint8_t t39 = gm_f_is_alnum_n81ervr(t38);
                        if (t39) {
                            gm_l14 = ((uint8_t)1);
                        } else {
                            uint8_t t40 = gm_l8;
                            uint8_t t41 = ((t40 == ((uint8_t)95ULL)));
                            gm_l14 = t41;
                        }
                        uint8_t t42 = gm_l14;
                        uint8_t t43 = (uint8_t)!t42;
                        if (t43) {
                            gm_l5 = ((uint8_t)0);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 289, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t44 = gm_l7;
            uint64_t t45 = (uint64_t)((uint64_t)t44 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t45;
        }
    }
gm_lb1:;
    uint8_t t46 = gm_l5;
    uint8_t t47 = (uint8_t)!t46;
    if (t47) {
        void * t48 = gm_l0;
        gm_tl874t2atnlh3 t49 = gm_l3;
        gm_b16_8 t50 = gm_l2;
        gm_tnpifv20irnph t51;
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t50);
        gm_b16_8 t52 = gm_f_format_mh1raea((void *)NULL, cx, NULL, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
        gm_b0_1 t54 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t48, t49, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t55 = gm_l2;
    gm_b16_8 t56;
    GM_ST(void *, (uint8_t *)&t56, (void *)(gm_sog4rksrmsqd2));
    GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(4));
    uint8_t t57 = (gm_eq0iqiubfm7e(((uint8_t *)&t55), ((uint8_t *)&t56)));
    if (t57) {
        void * t58 = gm_l0;
        gm_tl874t2atnlh3 t59 = gm_l3;
        gm_b16_8 t60;
        GM_ST(void *, (uint8_t *)&t60, (void *)(gm_s310nl8k9dnl2));
        GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(58));
        gm_b0_1 t61 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t58, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t62 = gm_l2;
    uint8_t t63 = gm_f_is_runtime_symbol_rj1sp7s(t62);
    if (t63) {
        void * t64 = gm_l0;
        gm_tl874t2atnlh3 t65 = gm_l3;
        gm_b16_8 t66 = gm_l2;
        gm_tnpifv20irnph t67;
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t66);
        gm_b16_8 t68 = gm_f_format_rb3ud4d((void *)NULL, cx, NULL, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
        gm_b0_1 t70 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t64, t65, t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t71 = gm_l2;
    void * t72 = gm_l0;
    gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)t72) + 992));
    uint8_t t74 = 0;
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t73) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t73))) + i * 16, ((uint8_t *)&t71))) { t74 = 1; break; }
    uint8_t t75 = (uint8_t)(t74);
    if (t75) {
        void * t76 = gm_l0;
        gm_tl874t2atnlh3 t77 = gm_l3;
        gm_b16_8 t78 = gm_l2;
        gm_tnpifv20irnph t79;
        GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t78);
        gm_b16_8 t80 = gm_f_format_69lunt5((void *)NULL, cx, NULL, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&t80));
        gm_b0_1 t82 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t76, t77, t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)&F.l4) + 80) + 8));
    uint8_t t84 = (t83 > ((uint64_t)0ULL));
    if (t84) {
        void * t85 = gm_l0;
        gm_tl874t2atnlh3 t86 = gm_l3;
        gm_b16_8 t87;
        GM_ST(void *, (uint8_t *)&t87, (void *)(gm_sbaogg9p69n9f));
        GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(37));
        gm_b0_1 t88 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t85, t86, t87);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t89 = gm_l0;
    void * t90 = (void *)(((uint8_t *)&F.l4) + 64);
    uint8_t t91 = gm_f_within_sys_otp5qp6((void *)NULL, cx, NULL, t89, t90);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t92 = (uint8_t)!t91;
    if (t92) {
        void * t93 = gm_l0;
        gm_tl874t2atnlh3 t94 = gm_l3;
        gm_b16_8 t95;
        GM_ST(void *, (uint8_t *)&t95, (void *)(gm_siqa65grpcsk9));
        GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(98));
        gm_b0_1 t96 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t93, t94, t95);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 40));
    gm_l9 = t97;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t98 = gm_l10;
            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t100 = (t98 < t99);
            if (!t100) {
                goto gm_lb6;
            }
            {
                void * t101 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t103 = gm_l10;
                {
                    {
                        memmove(((uint8_t *)&F.l11), (((uint8_t *)t101) + (uintptr_t)t103 * 56), 56);
                        void * t104 = gm_l0;
                        gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 16));
                        uint8_t t106 = gm_f_is_c_compatible_2hi3vi8((void *)NULL, cx, NULL, t104, t105, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t107 = (uint8_t)!t106;
                        if (t107) {
                            void * t108 = gm_l0;
                            gm_tl874t2atnlh3 t109 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l11) + 20));
                            void * t110 = gm_l0;
                            gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 16));
                            gm_b16_8 t112 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t110, t111);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t113;
                            GM_ST(gm_b16_8, ((uint8_t *)&t113 + 0), t112);
                            gm_b16_8 t114 = gm_f_format_fea89f6((void *)NULL, cx, NULL, t113);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                            gm_b0_1 t116 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t108, t109, t115);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 315, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t117 = gm_l10;
            uint64_t t118 = (uint64_t)((uint64_t)t117 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t118;
        }
    }
gm_lb6:;
    {
        {
            void * t119 = gm_l0;
            void * t120 = (void *)(((uint8_t *)t119) + 8);
            gm_t88rcucg1b7uk t121 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
            uint8_t t122 = gm_f_is_unit_n83ttnb(t120, GM_CONV(gm_csguankko4lmhd, t121));
            uint8_t t123 = (uint8_t)!t122;
            if (!t123) {
                goto gm_lb12;
            }
            void * t124 = gm_l0;
            gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
            uint8_t t126 = gm_f_is_c_compatible_2hi3vi8((void *)NULL, cx, NULL, t124, t125, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t127 = (uint8_t)!t126;
            if (!t127) {
                goto gm_lb12;
            }
            void * t128 = gm_l0;
            gm_tl874t2atnlh3 t129 = gm_l3;
            void * t130 = gm_l0;
            gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
            gm_b16_8 t132 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t130, t131);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t133;
            GM_ST(gm_b16_8, ((uint8_t *)&t133 + 0), t132);
            gm_b16_8 t134 = gm_f_format_mprr1lp((void *)NULL, cx, NULL, t133);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t135 = GM_LD(gm_b16_8, ((uint8_t *)&t134));
            gm_b0_1 t136 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t128, t129, t135);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb11;
        }
gm_lb12:;
    }
gm_lb11:;
    void * t137 = gm_l0;
    void * t138 = (void *)(((uint8_t *)t137) + 992);
    gm_b16_8 t139 = gm_l2;
    gm_b0_1 t140 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t138, t139);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t141 = gm_l0;
    void * t142 = (void *)(((uint8_t *)t141) + 1032);
    uint32_t t143 = gm_l1;
    gm_b0_1 t144 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t142, t143);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_export_fn_8hcuasc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_export_fn_8hcuasc F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* sym */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint8_t gm_l5; /* ident */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint8_t gm_l8; /* c */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    GM_STACK_CHECK(&F, 1096u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 456));
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 456) + 8));
    uint32_t t17 = gm_l1;
    if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srccvj6up3gbolp, 285, 12);
    memmove(((uint8_t *)&F.l4), (((uint8_t *)t15) + (uintptr_t)t17 * 200), 200);
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t19 = (t18 > ((uint64_t)0ULL));
    if (t19) {
        void * t20 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t23 = gm_f_is_alpha_12215ga(t22);
        if (t23) {
            gm_l13 = ((uint8_t)1);
        } else {
            void * t24 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t24) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint8_t t27 = ((t26 == ((uint8_t)95ULL)));
            gm_l13 = t27;
        }
        uint8_t t28 = gm_l13;
        gm_l12 = t28;
    } else {
        gm_l12 = ((uint8_t)0);
    }
    uint8_t t29 = gm_l12;
    gm_l5 = t29;
    gm_b16_8 t30 = gm_l2;
    gm_l6 = t30;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t31 = gm_l7;
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t33 = (t31 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            {
                void * t34 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t36 = gm_l7;
                {
                    {
                        uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t36 * 1));
                        gm_l8 = t37;
                        uint8_t t38 = gm_l8;
                        uint8_t t39 = gm_f_is_alnum_n81ervr(t38);
                        if (t39) {
                            gm_l14 = ((uint8_t)1);
                        } else {
                            uint8_t t40 = gm_l8;
                            uint8_t t41 = ((t40 == ((uint8_t)95ULL)));
                            gm_l14 = t41;
                        }
                        uint8_t t42 = gm_l14;
                        uint8_t t43 = (uint8_t)!t42;
                        if (t43) {
                            gm_l5 = ((uint8_t)0);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 289, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t44 = gm_l7;
            uint64_t t45 = (uint64_t)((uint64_t)t44 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t45;
        }
    }
gm_lb1:;
    uint8_t t46 = gm_l5;
    uint8_t t47 = (uint8_t)!t46;
    if (t47) {
        void * t48 = gm_l0;
        gm_tl874t2atnlh3 t49 = gm_l3;
        gm_b16_8 t50 = gm_l2;
        gm_tnpifv20irnph t51;
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t50);
        gm_b16_8 t52 = gm_f_format_mh1raea_sso7d0d((void *)NULL, cx, NULL, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
        gm_b0_1 t54 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t48, t49, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t55 = gm_l2;
    gm_b16_8 t56;
    GM_ST(void *, (uint8_t *)&t56, (void *)(gm_sog4rksrmsqd2));
    GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(4));
    uint8_t t57 = (gm_eq0iqiubfm7e(((uint8_t *)&t55), ((uint8_t *)&t56)));
    if (t57) {
        void * t58 = gm_l0;
        gm_tl874t2atnlh3 t59 = gm_l3;
        gm_b16_8 t60;
        GM_ST(void *, (uint8_t *)&t60, (void *)(gm_s310nl8k9dnl2));
        GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(58));
        gm_b0_1 t61 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t58, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t62 = gm_l2;
    uint8_t t63 = gm_f_is_runtime_symbol_rj1sp7s(t62);
    if (t63) {
        void * t64 = gm_l0;
        gm_tl874t2atnlh3 t65 = gm_l3;
        gm_b16_8 t66 = gm_l2;
        gm_tnpifv20irnph t67;
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t66);
        gm_b16_8 t68 = gm_f_format_rb3ud4d_sso7d0d((void *)NULL, cx, NULL, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
        gm_b0_1 t70 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t64, t65, t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t71 = gm_l2;
    void * t72 = gm_l0;
    gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)t72) + 992));
    uint8_t t74 = 0;
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t73) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t73))) + i * 16, ((uint8_t *)&t71))) { t74 = 1; break; }
    uint8_t t75 = (uint8_t)(t74);
    if (t75) {
        void * t76 = gm_l0;
        gm_tl874t2atnlh3 t77 = gm_l3;
        gm_b16_8 t78 = gm_l2;
        gm_tnpifv20irnph t79;
        GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t78);
        gm_b16_8 t80 = gm_f_format_69lunt5_sso7d0d((void *)NULL, cx, NULL, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&t80));
        gm_b0_1 t82 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t76, t77, t81);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)&F.l4) + 80) + 8));
    uint8_t t84 = (t83 > ((uint64_t)0ULL));
    if (t84) {
        void * t85 = gm_l0;
        gm_tl874t2atnlh3 t86 = gm_l3;
        gm_b16_8 t87;
        GM_ST(void *, (uint8_t *)&t87, (void *)(gm_sbaogg9p69n9f));
        GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(37));
        gm_b0_1 t88 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t85, t86, t87);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t89 = gm_l0;
    void * t90 = (void *)(((uint8_t *)&F.l4) + 64);
    uint8_t t91 = gm_f_within_sys_otp5qp6_sso7d0d((void *)NULL, cx, NULL, t89, t90);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t92 = (uint8_t)!t91;
    if (t92) {
        void * t93 = gm_l0;
        gm_tl874t2atnlh3 t94 = gm_l3;
        gm_b16_8 t95;
        GM_ST(void *, (uint8_t *)&t95, (void *)(gm_siqa65grpcsk9));
        GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(98));
        gm_b0_1 t96 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t93, t94, t95);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 40));
    gm_l9 = t97;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t98 = gm_l10;
            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t100 = (t98 < t99);
            if (!t100) {
                goto gm_lb6;
            }
            {
                void * t101 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t103 = gm_l10;
                {
                    {
                        memmove(((uint8_t *)&F.l11), (((uint8_t *)t101) + (uintptr_t)t103 * 56), 56);
                        void * t104 = gm_l0;
                        gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 16));
                        uint8_t t106 = gm_f_is_c_compatible_2hi3vi8_sso7d0d((void *)NULL, cx, NULL, t104, t105, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t107 = (uint8_t)!t106;
                        if (t107) {
                            void * t108 = gm_l0;
                            gm_tl874t2atnlh3 t109 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l11) + 20));
                            void * t110 = gm_l0;
                            gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 16));
                            gm_b16_8 t112 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t110, t111);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t113;
                            GM_ST(gm_b16_8, ((uint8_t *)&t113 + 0), t112);
                            gm_b16_8 t114 = gm_f_format_fea89f6_sso7d0d((void *)NULL, cx, NULL, t113);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                            gm_b0_1 t116 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t108, t109, t115);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 315, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t117 = gm_l10;
            uint64_t t118 = (uint64_t)((uint64_t)t117 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t118;
        }
    }
gm_lb6:;
    {
        {
            void * t119 = gm_l0;
            void * t120 = (void *)(((uint8_t *)t119) + 8);
            gm_t88rcucg1b7uk t121 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
            uint8_t t122 = gm_f_is_unit_n83ttnb(t120, GM_CONV(gm_csguankko4lmhd, t121));
            uint8_t t123 = (uint8_t)!t122;
            if (!t123) {
                goto gm_lb12;
            }
            void * t124 = gm_l0;
            gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
            uint8_t t126 = gm_f_is_c_compatible_2hi3vi8_sso7d0d((void *)NULL, cx, NULL, t124, t125, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t127 = (uint8_t)!t126;
            if (!t127) {
                goto gm_lb12;
            }
            void * t128 = gm_l0;
            gm_tl874t2atnlh3 t129 = gm_l3;
            void * t130 = gm_l0;
            gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
            gm_b16_8 t132 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t130, t131);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t133;
            GM_ST(gm_b16_8, ((uint8_t *)&t133 + 0), t132);
            gm_b16_8 t134 = gm_f_format_mprr1lp_sso7d0d((void *)NULL, cx, NULL, t133);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t135 = GM_LD(gm_b16_8, ((uint8_t *)&t134));
            gm_b0_1 t136 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t128, t129, t135);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb11;
        }
gm_lb12:;
    }
gm_lb11:;
    void * t137 = gm_l0;
    void * t138 = (void *)(((uint8_t *)t137) + 992);
    gm_b16_8 t139 = gm_l2;
    gm_b0_1 t140 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t138, t139);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t141 = gm_l0;
    void * t142 = (void *)(((uint8_t *)t141) + 1032);
    uint32_t t143 = gm_l1;
    gm_b0_1 t144 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t142, t143);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_foreign_info_e0kd6uc(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_foreign_info_e0kd6uc F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 190u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 1712));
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
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t12) + (uintptr_t)t14 * 40), 40);
                        uint32_t t15 = GM_LD(uint32_t, ((uint8_t *)&F.l4));
                        uint32_t t16 = gm_l1;
                        uint8_t t17 = ((t15 == t16));
                        if (t17) {
                            memmove(gm_out, ((uint8_t *)&F.l4), 40);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 173, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t18 = gm_l3;
            uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t19;
        }
    }
gm_lb1:;
    uint32_t t20 = gm_l1;
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(gm_s2gnpj7k4l22n));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(1));
    void * t22 = gm_l0;
    void * t23 = GM_LD(void *, (((uint8_t *)t22) + 456));
    uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 456) + 8));
    uint32_t t25 = gm_l1;
    if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srccvj6up3gbolp, 176, 46);
    gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)t23) + (uintptr_t)t25 * 200));
    GM_ST(uint32_t, (uint8_t *)&(*(gm_thognv9odov03 *)gm_out) + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_thognv9odov03 *)gm_out) + 0), t20);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_thognv9odov03 *)gm_out) + 8), t21);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_thognv9odov03 *)gm_out) + 24), t26);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_thognv9odov03 gm_f_foreign_info_e0kd6uc_c(void * a0, uint32_t a1) { gm_thognv9odov03 gm_r; gm_f_foreign_info_e0kd6uc(&gm_r, a0, a1); return gm_r; }
__attribute__((aligned(4))) uint8_t gm_f_is_c_compatible_2hi3vi8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2) {
    struct gm_fr_is_c_compatible_2hi3vi8 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* in_struct */
    uint16_t gm_l3; /* bits */
    gm_t88rcucg1b7uk gm_l4; /* inner */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t88rcucg1b7uk gm_l8; /* p */
    gm_t88rcucg1b7uk gm_l9; /* elem */
    gm_tnnjeerolos0a gm_l10; /* kind */
    uint32_t gm_l11; /* id */
    gm_tjpqvfd72o62u gm_l12; /* info */
    gm_b16_8 gm_l14; /* fs */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l18; /* fields */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    GM_STACK_CHECK(&F, 870u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l22;
    gm_tlehlk3mrhb8h gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    gm_t8cc1mtbrhlpt gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    gm_th2lqbo77pvsc gm_l32;
    {
        void * t46 = gm_l0;
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_t88rcucg1b7uk t48 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l23, t47, GM_CONV(gm_csguankko4lmhd, t48));
        {
            {
                {
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)0ULL));
                    if (!t50) {
                        goto gm_lb2;
                    }
                    uint16_t t51 = GM_LD(uint16_t, ((((uint8_t *)&gm_l23) + 8) + 2));
                    gm_l3 = t51;
                    uint16_t t52 = gm_l3;
                    gm_tdbjst0cng0lo t53;
                    GM_ST(uint16_t, ((uint8_t *)&t53 + 0), ((uint16_t)8ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t53 + 2), ((uint16_t)16ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t53 + 4), ((uint16_t)32ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t53 + 6), ((uint16_t)64ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t53 + 8), ((uint16_t)128ULL));
                    uint8_t t54 = 0;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t53) + 0, ((uint8_t *)&t52))) t54 = 1;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t53) + 2, ((uint8_t *)&t52))) t54 = 1;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t53) + 4, ((uint8_t *)&t52))) t54 = 1;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t53) + 6, ((uint8_t *)&t52))) t54 = 1;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t53) + 8, ((uint8_t *)&t52))) t54 = 1;
                    uint8_t t55 = (uint8_t)(t54);
                    gm_l22 = t55;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    {
                        {
                            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)1ULL));
                            if (!t57) {
                                goto gm_lb5;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)2ULL));
                            if (!t59) {
                                goto gm_lb6;
                            }
                            goto gm_lb4;
                        }
gm_lb6:;
                        {
                            uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)3ULL));
                            if (!t61) {
                                goto gm_lb7;
                            }
                            goto gm_lb4;
                        }
gm_lb7:;
                        {
                            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)4ULL));
                            if (!t63) {
                                goto gm_lb8;
                            }
                            goto gm_lb4;
                        }
gm_lb8:;
                        {
                            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)7ULL));
                            if (!t65) {
                                goto gm_lb9;
                            }
                            goto gm_lb4;
                        }
gm_lb9:;
                        {
                            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t67 = (uint8_t)(t66 == ((uint8_t)8ULL));
                            if (!t67) {
                                goto gm_lb10;
                            }
                            goto gm_lb4;
                        }
gm_lb10:;
                        {
                            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t69 = (uint8_t)(t68 == ((uint8_t)9ULL));
                            if (!t69) {
                                goto gm_lb11;
                            }
                            goto gm_lb4;
                        }
gm_lb11:;
                        {
                            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)27ULL));
                            if (!t71) {
                                goto gm_lb12;
                            }
                            goto gm_lb4;
                        }
gm_lb12:;
                        goto gm_lb3;
                    }
gm_lb4:;
                    gm_l22 = ((uint8_t)1);
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)13ULL));
                    if (!t73) {
                        goto gm_lb13;
                    }
                    gm_t88rcucg1b7uk t74 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l23) + 8));
                    gm_l4 = t74;
                    void * t75 = gm_l0;
                    gm_t88rcucg1b7uk t76 = gm_l4;
                    uint8_t t77 = gm_f_is_nullable_pointer_nkie06s(t75, GM_CONV(gm_csguankko4lmhd, t76));
                    if (t77) {
                        void * t78 = gm_l0;
                        gm_t88rcucg1b7uk t79 = gm_l4;
                        uint8_t t80 = gm_f_is_c_compatible_2hi3vi8((void *)NULL, cx, NULL, t78, t79, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l24 = t80;
                    } else {
                        gm_l24 = ((uint8_t)0);
                    }
                    uint8_t t81 = gm_l24;
                    gm_l22 = t81;
                    goto gm_lb1;
                }
gm_lb13:;
            }
            {
                {
                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)16ULL));
                    if (!t83) {
                        goto gm_lb14;
                    }
                    memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l23) + 8), 48);
                    void * t84 = gm_l0;
                    void * t85 = (void *)(((uint8_t *)&F.l5) + 24);
                    uint8_t t86 = gm_f_within_sys_otp5qp6((void *)NULL, cx, NULL, t84, t85);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t87 = (uint8_t)!t86;
                    if (t87) {
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
                    gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                    gm_l6 = t88;
                    gm_l7 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t89 = gm_l7;
                            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t91 = (t89 < t90);
                            if (!t91) {
                                goto gm_lb15;
                            }
                            {
                                void * t92 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint64_t t94 = gm_l7;
                                {
                                    {
                                        gm_t88rcucg1b7uk t95 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t92) + (uintptr_t)t94 * 4));
                                        gm_l8 = t95;
                                        void * t96 = gm_l0;
                                        gm_t88rcucg1b7uk t97 = gm_l8;
                                        uint8_t t98 = gm_f_is_c_compatible_2hi3vi8((void *)NULL, cx, NULL, t96, t97, ((uint8_t)0));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t99 = (uint8_t)!t98;
                                        if (t99) {
                                            F.ret = ((uint8_t)0);
                                            goto gm_fret;
                                        }
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 367, 9);
                                }
gm_lb18:;
                            }
gm_lb17:;
                            uint64_t t100 = gm_l7;
                            uint64_t t101 = (uint64_t)((uint64_t)t100 + (uint64_t)((uint64_t)1ULL));
                            gm_l7 = t101;
                        }
                    }
gm_lb15:;
                    void * t102 = gm_l0;
                    void * t103 = (void *)(((uint8_t *)t102) + 8);
                    gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 16));
                    uint8_t t105 = gm_f_is_unit_n83ttnb(t103, GM_CONV(gm_csguankko4lmhd, t104));
                    if (t105) {
                        gm_l25 = ((uint8_t)1);
                    } else {
                        void * t106 = gm_l0;
                        gm_t88rcucg1b7uk t107 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 16));
                        uint8_t t108 = gm_f_is_c_compatible_2hi3vi8((void *)NULL, cx, NULL, t106, t107, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l25 = t108;
                    }
                    uint8_t t109 = gm_l25;
                    gm_l22 = t109;
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)11ULL));
                    if (!t111) {
                        goto gm_lb20;
                    }
                    gm_t88rcucg1b7uk t112 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l23) + 8) + 8));
                    gm_l9 = t112;
                    gm_tnnjeerolos0a t113 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l23) + 8) + 12));
                    gm_l10 = t113;
                    uint8_t t114 = gm_l2;
                    if (t114) {
                        gm_tnnjeerolos0a t115 = gm_l10;
                        uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&t115) + 0));
                        uint8_t t117 = (uint8_t)(!(t116 == ((uint8_t)2ULL)));
                        gm_tnnjeerolos0a t118;
                        GM_ST(uint8_t, (uint8_t *)&t118 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t118 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t118 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)2ULL));
                        gm_l27 = t117;
                    } else {
                        gm_l27 = ((uint8_t)0);
                    }
                    uint8_t t119 = gm_l27;
                    if (t119) {
                        void * t120 = gm_l0;
                        gm_t88rcucg1b7uk t121 = gm_l9;
                        uint8_t t122 = gm_f_is_c_compatible_2hi3vi8((void *)NULL, cx, NULL, t120, t121, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l26 = t122;
                    } else {
                        gm_l26 = ((uint8_t)0);
                    }
                    uint8_t t123 = gm_l26;
                    gm_l22 = t123;
                    goto gm_lb1;
                }
gm_lb20:;
            }
            {
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)17ULL));
                    if (!t125) {
                        goto gm_lb21;
                    }
                    uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)&gm_l23) + 8));
                    gm_l11 = t126;
                    {
                        {
                            {
                                void * t127 = gm_l0;
                                void * t128 = (void *)(((uint8_t *)t127) + 3104);
                                uint32_t t129 = gm_l11;
                                gm_f_get_nt3g9ko((void *)&gm_l28, t128, t129);
                            }
                            uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l28))[32] != 0);
                            if (!t130) {
                                goto gm_lb23;
                            }
                            {
                                memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l28), 32);
                            }
                            {
                                {
                                    uint8_t t131 = (uint8_t)(((((uint8_t *)&gm_l12) + 8))[8] != 0);
                                    if (t131) {
                                        goto gm_lb25;
                                    }
                                    gm_l29 = ((uint8_t)1);
                                    goto gm_lb24;
                                }
gm_lb25:;
                                {
                                    gm_l29 = ((uint8_t)0);
                                    goto gm_lb24;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 376, 16);
                            }
gm_lb24:;
                            uint8_t t132 = gm_l29;
                            if (t132) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                    }
gm_lb22:;
                    void * t133 = gm_l0;
                    void * t134 = GM_LD(void *, (((uint8_t *)t133) + 1200));
                    uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)t133) + 1200) + 8));
                    uint32_t t136 = gm_l11;
                    if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srccvj6up3gbolp, 378, 15);
                    {
                        {
                            uint8_t t137 = GM_LD(uint8_t, (((((uint8_t *)t134) + (uintptr_t)t136 * 208) + 24) + 0));
                            uint8_t t138 = (uint8_t)(t137 == ((uint8_t)0ULL));
                            if (!t138) {
                                goto gm_lb28;
                            }
                            {
                                memmove(((uint8_t *)&F.l13), (((((uint8_t *)t134) + (uintptr_t)t136 * 208) + 24) + 8), 48);
                            }
                            {
                                {
                                    uint8_t t139 = (uint8_t)(((((uint8_t *)&F.l13) + 40))[4] != 0);
                                    if (t139) {
                                        goto gm_lb30;
                                    }
                                    gm_l31 = ((uint8_t)0);
                                    goto gm_lb29;
                                }
gm_lb30:;
                                {
                                    gm_l31 = ((uint8_t)1);
                                    goto gm_lb29;
                                }
gm_lb31:;
                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 380, 20);
                            }
gm_lb29:;
                            uint8_t t140 = gm_l31;
                            if (t140) {
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
                            {
                                void * t141 = gm_l0;
                                gm_t88rcucg1b7uk t142 = gm_l1;
                                gm_f_struct_fields_chqu3it((void *)&gm_l32, t141, GM_CONV(gm_csguankko4lmhd, t142));
                            }
                            uint8_t t143 = (uint8_t)((((uint8_t *)&gm_l32))[16] != 0);
                            if (t143) {
                                gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l32));
                                gm_l14 = t144;
                            } else {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            gm_b16_8 t145 = gm_l14;
                            gm_l15 = t145;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t146 = gm_l16;
                                    uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t148 = (t146 < t147);
                                    if (!t148) {
                                        goto gm_lb32;
                                    }
                                    {
                                        void * t149 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                        uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint64_t t151 = gm_l16;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l17), (((uint8_t *)t149) + (uintptr_t)t151 * 40), 40);
                                                void * t152 = gm_l0;
                                                gm_t88rcucg1b7uk t153 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l17) + 16));
                                                uint8_t t154 = gm_f_is_c_compatible_2hi3vi8((void *)NULL, cx, NULL, t152, t153, ((uint8_t)1));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t155 = (uint8_t)!t154;
                                                if (t155) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb35;
                                            }
gm_lb36:;
                                            gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 382, 17);
                                        }
gm_lb35:;
                                    }
gm_lb34:;
                                    uint64_t t156 = gm_l16;
                                    uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                                    gm_l16 = t157;
                                }
                            }
gm_lb32:;
                            gm_l30 = ((uint8_t)1);
                            goto gm_lb27;
                        }
gm_lb28:;
                        {
                            uint8_t t158 = GM_LD(uint8_t, (((((uint8_t *)t134) + (uintptr_t)t136 * 208) + 24) + 0));
                            uint8_t t159 = (uint8_t)(t158 == ((uint8_t)2ULL));
                            if (!t159) {
                                goto gm_lb37;
                            }
                            gm_b16_8 t160 = GM_LD(gm_b16_8, (((((uint8_t *)t134) + (uintptr_t)t136 * 208) + 24) + 8));
                            gm_l18 = t160;
                            gm_b16_8 t161 = gm_l18;
                            gm_l19 = t161;
                            gm_l20 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t162 = gm_l20;
                                    uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                    uint8_t t164 = (t162 < t163);
                                    if (!t164) {
                                        goto gm_lb38;
                                    }
                                    {
                                        void * t165 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                        uint64_t t167 = gm_l20;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l21), (((uint8_t *)t165) + (uintptr_t)t167 * 40), 40);
                                                void * t168 = gm_l0;
                                                gm_t88rcucg1b7uk t169 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l21) + 16));
                                                uint8_t t170 = gm_f_is_c_compatible_2hi3vi8((void *)NULL, cx, NULL, t168, t169, ((uint8_t)1));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t171 = (uint8_t)!t170;
                                                if (t171) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb41;
                                            }
gm_lb42:;
                                            gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 388, 17);
                                        }
gm_lb41:;
                                    }
gm_lb40:;
                                    uint64_t t172 = gm_l20;
                                    uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                                    gm_l20 = t173;
                                }
                            }
gm_lb38:;
                            gm_l30 = ((uint8_t)1);
                            goto gm_lb27;
                        }
gm_lb37:;
                        {
                            gm_l30 = ((uint8_t)0);
                            goto gm_lb27;
                        }
gm_lb43:;
                        gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 378, 9);
                    }
gm_lb27:;
                    uint8_t t174 = gm_l30;
                    gm_l22 = t174;
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    gm_l22 = ((uint8_t)0);
                    goto gm_lb1;
                }
gm_lb44:;
                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 361, 79);
            }
        }
gm_lb1:;
    }
    {
        uint8_t t175 = gm_l22;
        F.ret = t175;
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
__attribute__((aligned(4))) uint8_t gm_f_is_c_compatible_2hi3vi8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2) {
    struct gm_fr_is_c_compatible_2hi3vi8 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* in_struct */
    uint16_t gm_l3; /* bits */
    gm_t88rcucg1b7uk gm_l4; /* inner */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t88rcucg1b7uk gm_l8; /* p */
    gm_t88rcucg1b7uk gm_l9; /* elem */
    gm_tnnjeerolos0a gm_l10; /* kind */
    uint32_t gm_l11; /* id */
    gm_tjpqvfd72o62u gm_l12; /* info */
    gm_b16_8 gm_l14; /* fs */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l18; /* fields */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    GM_STACK_CHECK(&F, 870u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l22;
    gm_tlehlk3mrhb8h gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    gm_t8cc1mtbrhlpt gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    gm_th2lqbo77pvsc gm_l32;
    {
        void * t46 = gm_l0;
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_t88rcucg1b7uk t48 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l23, t47, GM_CONV(gm_csguankko4lmhd, t48));
        {
            {
                {
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)0ULL));
                    if (!t50) {
                        goto gm_lb2;
                    }
                    uint16_t t51 = GM_LD(uint16_t, ((((uint8_t *)&gm_l23) + 8) + 2));
                    gm_l3 = t51;
                    uint16_t t52 = gm_l3;
                    gm_tdbjst0cng0lo t53;
                    GM_ST(uint16_t, ((uint8_t *)&t53 + 0), ((uint16_t)8ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t53 + 2), ((uint16_t)16ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t53 + 4), ((uint16_t)32ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t53 + 6), ((uint16_t)64ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t53 + 8), ((uint16_t)128ULL));
                    uint8_t t54 = 0;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t53) + 0, ((uint8_t *)&t52))) t54 = 1;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t53) + 2, ((uint8_t *)&t52))) t54 = 1;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t53) + 4, ((uint8_t *)&t52))) t54 = 1;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t53) + 6, ((uint8_t *)&t52))) t54 = 1;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t53) + 8, ((uint8_t *)&t52))) t54 = 1;
                    uint8_t t55 = (uint8_t)(t54);
                    gm_l22 = t55;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    {
                        {
                            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)1ULL));
                            if (!t57) {
                                goto gm_lb5;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)2ULL));
                            if (!t59) {
                                goto gm_lb6;
                            }
                            goto gm_lb4;
                        }
gm_lb6:;
                        {
                            uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)3ULL));
                            if (!t61) {
                                goto gm_lb7;
                            }
                            goto gm_lb4;
                        }
gm_lb7:;
                        {
                            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)4ULL));
                            if (!t63) {
                                goto gm_lb8;
                            }
                            goto gm_lb4;
                        }
gm_lb8:;
                        {
                            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)7ULL));
                            if (!t65) {
                                goto gm_lb9;
                            }
                            goto gm_lb4;
                        }
gm_lb9:;
                        {
                            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t67 = (uint8_t)(t66 == ((uint8_t)8ULL));
                            if (!t67) {
                                goto gm_lb10;
                            }
                            goto gm_lb4;
                        }
gm_lb10:;
                        {
                            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t69 = (uint8_t)(t68 == ((uint8_t)9ULL));
                            if (!t69) {
                                goto gm_lb11;
                            }
                            goto gm_lb4;
                        }
gm_lb11:;
                        {
                            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)27ULL));
                            if (!t71) {
                                goto gm_lb12;
                            }
                            goto gm_lb4;
                        }
gm_lb12:;
                        goto gm_lb3;
                    }
gm_lb4:;
                    gm_l22 = ((uint8_t)1);
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)13ULL));
                    if (!t73) {
                        goto gm_lb13;
                    }
                    gm_t88rcucg1b7uk t74 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l23) + 8));
                    gm_l4 = t74;
                    void * t75 = gm_l0;
                    gm_t88rcucg1b7uk t76 = gm_l4;
                    uint8_t t77 = gm_f_is_nullable_pointer_nkie06s(t75, GM_CONV(gm_csguankko4lmhd, t76));
                    if (t77) {
                        void * t78 = gm_l0;
                        gm_t88rcucg1b7uk t79 = gm_l4;
                        uint8_t t80 = gm_f_is_c_compatible_2hi3vi8_sso7d0d((void *)NULL, cx, NULL, t78, t79, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l24 = t80;
                    } else {
                        gm_l24 = ((uint8_t)0);
                    }
                    uint8_t t81 = gm_l24;
                    gm_l22 = t81;
                    goto gm_lb1;
                }
gm_lb13:;
            }
            {
                {
                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)16ULL));
                    if (!t83) {
                        goto gm_lb14;
                    }
                    memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l23) + 8), 48);
                    void * t84 = gm_l0;
                    void * t85 = (void *)(((uint8_t *)&F.l5) + 24);
                    uint8_t t86 = gm_f_within_sys_otp5qp6_sso7d0d((void *)NULL, cx, NULL, t84, t85);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t87 = (uint8_t)!t86;
                    if (t87) {
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
                    gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                    gm_l6 = t88;
                    gm_l7 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t89 = gm_l7;
                            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t91 = (t89 < t90);
                            if (!t91) {
                                goto gm_lb15;
                            }
                            {
                                void * t92 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint64_t t94 = gm_l7;
                                {
                                    {
                                        gm_t88rcucg1b7uk t95 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t92) + (uintptr_t)t94 * 4));
                                        gm_l8 = t95;
                                        void * t96 = gm_l0;
                                        gm_t88rcucg1b7uk t97 = gm_l8;
                                        uint8_t t98 = gm_f_is_c_compatible_2hi3vi8_sso7d0d((void *)NULL, cx, NULL, t96, t97, ((uint8_t)0));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t99 = (uint8_t)!t98;
                                        if (t99) {
                                            F.ret = ((uint8_t)0);
                                            goto gm_fret;
                                        }
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 367, 9);
                                }
gm_lb18:;
                            }
gm_lb17:;
                            uint64_t t100 = gm_l7;
                            uint64_t t101 = (uint64_t)((uint64_t)t100 + (uint64_t)((uint64_t)1ULL));
                            gm_l7 = t101;
                        }
                    }
gm_lb15:;
                    void * t102 = gm_l0;
                    void * t103 = (void *)(((uint8_t *)t102) + 8);
                    gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 16));
                    uint8_t t105 = gm_f_is_unit_n83ttnb(t103, GM_CONV(gm_csguankko4lmhd, t104));
                    if (t105) {
                        gm_l25 = ((uint8_t)1);
                    } else {
                        void * t106 = gm_l0;
                        gm_t88rcucg1b7uk t107 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 16));
                        uint8_t t108 = gm_f_is_c_compatible_2hi3vi8_sso7d0d((void *)NULL, cx, NULL, t106, t107, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l25 = t108;
                    }
                    uint8_t t109 = gm_l25;
                    gm_l22 = t109;
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)11ULL));
                    if (!t111) {
                        goto gm_lb20;
                    }
                    gm_t88rcucg1b7uk t112 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l23) + 8) + 8));
                    gm_l9 = t112;
                    gm_tnnjeerolos0a t113 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l23) + 8) + 12));
                    gm_l10 = t113;
                    uint8_t t114 = gm_l2;
                    if (t114) {
                        gm_tnnjeerolos0a t115 = gm_l10;
                        uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&t115) + 0));
                        uint8_t t117 = (uint8_t)(!(t116 == ((uint8_t)2ULL)));
                        gm_tnnjeerolos0a t118;
                        GM_ST(uint8_t, (uint8_t *)&t118 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t118 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t118 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)2ULL));
                        gm_l27 = t117;
                    } else {
                        gm_l27 = ((uint8_t)0);
                    }
                    uint8_t t119 = gm_l27;
                    if (t119) {
                        void * t120 = gm_l0;
                        gm_t88rcucg1b7uk t121 = gm_l9;
                        uint8_t t122 = gm_f_is_c_compatible_2hi3vi8_sso7d0d((void *)NULL, cx, NULL, t120, t121, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l26 = t122;
                    } else {
                        gm_l26 = ((uint8_t)0);
                    }
                    uint8_t t123 = gm_l26;
                    gm_l22 = t123;
                    goto gm_lb1;
                }
gm_lb20:;
            }
            {
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)17ULL));
                    if (!t125) {
                        goto gm_lb21;
                    }
                    uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)&gm_l23) + 8));
                    gm_l11 = t126;
                    {
                        {
                            {
                                void * t127 = gm_l0;
                                void * t128 = (void *)(((uint8_t *)t127) + 3104);
                                uint32_t t129 = gm_l11;
                                gm_f_get_nt3g9ko((void *)&gm_l28, t128, t129);
                            }
                            uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l28))[32] != 0);
                            if (!t130) {
                                goto gm_lb23;
                            }
                            {
                                memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l28), 32);
                            }
                            {
                                {
                                    uint8_t t131 = (uint8_t)(((((uint8_t *)&gm_l12) + 8))[8] != 0);
                                    if (t131) {
                                        goto gm_lb25;
                                    }
                                    gm_l29 = ((uint8_t)1);
                                    goto gm_lb24;
                                }
gm_lb25:;
                                {
                                    gm_l29 = ((uint8_t)0);
                                    goto gm_lb24;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 376, 16);
                            }
gm_lb24:;
                            uint8_t t132 = gm_l29;
                            if (t132) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                    }
gm_lb22:;
                    void * t133 = gm_l0;
                    void * t134 = GM_LD(void *, (((uint8_t *)t133) + 1200));
                    uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)t133) + 1200) + 8));
                    uint32_t t136 = gm_l11;
                    if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srccvj6up3gbolp, 378, 15);
                    {
                        {
                            uint8_t t137 = GM_LD(uint8_t, (((((uint8_t *)t134) + (uintptr_t)t136 * 208) + 24) + 0));
                            uint8_t t138 = (uint8_t)(t137 == ((uint8_t)0ULL));
                            if (!t138) {
                                goto gm_lb28;
                            }
                            {
                                memmove(((uint8_t *)&F.l13), (((((uint8_t *)t134) + (uintptr_t)t136 * 208) + 24) + 8), 48);
                            }
                            {
                                {
                                    uint8_t t139 = (uint8_t)(((((uint8_t *)&F.l13) + 40))[4] != 0);
                                    if (t139) {
                                        goto gm_lb30;
                                    }
                                    gm_l31 = ((uint8_t)0);
                                    goto gm_lb29;
                                }
gm_lb30:;
                                {
                                    gm_l31 = ((uint8_t)1);
                                    goto gm_lb29;
                                }
gm_lb31:;
                                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 380, 20);
                            }
gm_lb29:;
                            uint8_t t140 = gm_l31;
                            if (t140) {
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
                            {
                                void * t141 = gm_l0;
                                gm_t88rcucg1b7uk t142 = gm_l1;
                                gm_f_struct_fields_chqu3it((void *)&gm_l32, t141, GM_CONV(gm_csguankko4lmhd, t142));
                            }
                            uint8_t t143 = (uint8_t)((((uint8_t *)&gm_l32))[16] != 0);
                            if (t143) {
                                gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l32));
                                gm_l14 = t144;
                            } else {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            gm_b16_8 t145 = gm_l14;
                            gm_l15 = t145;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t146 = gm_l16;
                                    uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t148 = (t146 < t147);
                                    if (!t148) {
                                        goto gm_lb32;
                                    }
                                    {
                                        void * t149 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                        uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint64_t t151 = gm_l16;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l17), (((uint8_t *)t149) + (uintptr_t)t151 * 40), 40);
                                                void * t152 = gm_l0;
                                                gm_t88rcucg1b7uk t153 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l17) + 16));
                                                uint8_t t154 = gm_f_is_c_compatible_2hi3vi8_sso7d0d((void *)NULL, cx, NULL, t152, t153, ((uint8_t)1));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t155 = (uint8_t)!t154;
                                                if (t155) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb35;
                                            }
gm_lb36:;
                                            gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 382, 17);
                                        }
gm_lb35:;
                                    }
gm_lb34:;
                                    uint64_t t156 = gm_l16;
                                    uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                                    gm_l16 = t157;
                                }
                            }
gm_lb32:;
                            gm_l30 = ((uint8_t)1);
                            goto gm_lb27;
                        }
gm_lb28:;
                        {
                            uint8_t t158 = GM_LD(uint8_t, (((((uint8_t *)t134) + (uintptr_t)t136 * 208) + 24) + 0));
                            uint8_t t159 = (uint8_t)(t158 == ((uint8_t)2ULL));
                            if (!t159) {
                                goto gm_lb37;
                            }
                            gm_b16_8 t160 = GM_LD(gm_b16_8, (((((uint8_t *)t134) + (uintptr_t)t136 * 208) + 24) + 8));
                            gm_l18 = t160;
                            gm_b16_8 t161 = gm_l18;
                            gm_l19 = t161;
                            gm_l20 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t162 = gm_l20;
                                    uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                    uint8_t t164 = (t162 < t163);
                                    if (!t164) {
                                        goto gm_lb38;
                                    }
                                    {
                                        void * t165 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                        uint64_t t167 = gm_l20;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l21), (((uint8_t *)t165) + (uintptr_t)t167 * 40), 40);
                                                void * t168 = gm_l0;
                                                gm_t88rcucg1b7uk t169 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l21) + 16));
                                                uint8_t t170 = gm_f_is_c_compatible_2hi3vi8_sso7d0d((void *)NULL, cx, NULL, t168, t169, ((uint8_t)1));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t171 = (uint8_t)!t170;
                                                if (t171) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb41;
                                            }
gm_lb42:;
                                            gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 388, 17);
                                        }
gm_lb41:;
                                    }
gm_lb40:;
                                    uint64_t t172 = gm_l20;
                                    uint64_t t173 = (uint64_t)((uint64_t)t172 + (uint64_t)((uint64_t)1ULL));
                                    gm_l20 = t173;
                                }
                            }
gm_lb38:;
                            gm_l30 = ((uint8_t)1);
                            goto gm_lb27;
                        }
gm_lb37:;
                        {
                            gm_l30 = ((uint8_t)0);
                            goto gm_lb27;
                        }
gm_lb43:;
                        gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 378, 9);
                    }
gm_lb27:;
                    uint8_t t174 = gm_l30;
                    gm_l22 = t174;
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    gm_l22 = ((uint8_t)0);
                    goto gm_lb1;
                }
gm_lb44:;
                gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 361, 79);
            }
        }
gm_lb1:;
    }
    {
        uint8_t t175 = gm_l22;
        F.ret = t175;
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
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_source_location_ty_slllard(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_source_location_ty_slllard F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* prelude */
    uint64_t gm_l2; /* d */
    gm_t88rcucg1b7uk gm_l3; /* t */
    GM_STACK_CHECK(&F, 336u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l4;
    gm_tkn42u7na3t81 gm_l5;
    gm_t6c63nqn0p47o gm_l6;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint8_t t6 = (uint8_t)(((((uint8_t *)t5) + 320))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t5) + 320));
        gm_l1 = t7;
    } else {
        gm_tkn42u7na3t81 t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    uint64_t t11 = gm_l1;
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sa291memmphhk));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(14));
    gm_tf5srh4mp4b3i t13 = gm_f_lookup_59juqoo(t10, t11, t12);
    gm_l4 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
        gm_l2 = t15;
    } else {
        gm_tkn42u7na3t81 t16;
        memset(&t16, 0, sizeof t16);
        F.ret = t16;
        goto gm_fret;
    }
    {
        {
            void * t17 = gm_l0;
            uint64_t t18 = gm_l2;
            gm_f_resolve_decl_pus042v((void *)&gm_l6, (void *)NULL, cx, NULL, t17, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t21 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
            gm_l3 = t21;
            gm_t88rcucg1b7uk t22 = gm_l3;
            gm_tkn42u7na3t81 t23;
            GM_ST(uint8_t, (uint8_t *)&t23 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t23 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t23), t22);
            ((uint8_t *)&t23)[4] = 1;
            gm_l5 = t23;
            goto gm_lb1;
        }
gm_lb2:;
        gm_tkn42u7na3t81 t24;
        memset(&t24, 0, sizeof t24);
        F.ret = t24;
        goto gm_fret;
        gm_l5 = GM_ZERO(gm_tkn42u7na3t81);
    }
gm_lb1:;
    gm_tkn42u7na3t81 t25 = gm_l5;
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_source_location_ty_slllard_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_source_location_ty_slllard F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* prelude */
    uint64_t gm_l2; /* d */
    gm_t88rcucg1b7uk gm_l3; /* t */
    GM_STACK_CHECK(&F, 336u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l4;
    gm_tkn42u7na3t81 gm_l5;
    gm_t6c63nqn0p47o gm_l6;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint8_t t6 = (uint8_t)(((((uint8_t *)t5) + 320))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t5) + 320));
        gm_l1 = t7;
    } else {
        gm_tkn42u7na3t81 t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    uint64_t t11 = gm_l1;
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sa291memmphhk));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(14));
    gm_tf5srh4mp4b3i t13 = gm_f_lookup_59juqoo(t10, t11, t12);
    gm_l4 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
        gm_l2 = t15;
    } else {
        gm_tkn42u7na3t81 t16;
        memset(&t16, 0, sizeof t16);
        F.ret = t16;
        goto gm_fret;
    }
    {
        {
            void * t17 = gm_l0;
            uint64_t t18 = gm_l2;
            gm_f_resolve_decl_pus042v_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t17, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t21 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
            gm_l3 = t21;
            gm_t88rcucg1b7uk t22 = gm_l3;
            gm_tkn42u7na3t81 t23;
            GM_ST(uint8_t, (uint8_t *)&t23 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t23 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t23), t22);
            ((uint8_t *)&t23)[4] = 1;
            gm_l5 = t23;
            goto gm_lb1;
        }
gm_lb2:;
        gm_tkn42u7na3t81 t24;
        memset(&t24, 0, sizeof t24);
        F.ret = t24;
        goto gm_fret;
        gm_l5 = GM_ZERO(gm_tkn42u7na3t81);
    }
gm_lb1:;
    gm_tkn42u7na3t81 t25 = gm_l5;
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_sys_effect_97o96a1(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_sys_effect_97o96a1 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* prelude */
    uint64_t gm_l2; /* d */
    uint32_t gm_l3; /* e */
    GM_STACK_CHECK(&F, 336u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l4;
    gm_t9805qtonbsag gm_l5;
    gm_t6c63nqn0p47o gm_l6;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint8_t t6 = (uint8_t)(((((uint8_t *)t5) + 320))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t5) + 320));
        gm_l1 = t7;
    } else {
        gm_t9805qtonbsag t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    uint64_t t11 = gm_l1;
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sa902c1tbtg0i));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(3));
    gm_tf5srh4mp4b3i t13 = gm_f_lookup_59juqoo(t10, t11, t12);
    gm_l4 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
        gm_l2 = t15;
    } else {
        gm_t9805qtonbsag t16;
        memset(&t16, 0, sizeof t16);
        F.ret = t16;
        goto gm_fret;
    }
    {
        {
            void * t17 = gm_l0;
            uint64_t t18 = gm_l2;
            gm_f_resolve_decl_pus042v((void *)&gm_l6, (void *)NULL, cx, NULL, t17, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)3ULL));
            if (!t20) {
                goto gm_lb2;
            }
            uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
            gm_l3 = t21;
            uint32_t t22 = gm_l3;
            gm_t9805qtonbsag t23;
            GM_ST(uint8_t, (uint8_t *)&t23 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t23 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t23), t22);
            ((uint8_t *)&t23)[4] = 1;
            gm_l5 = t23;
            goto gm_lb1;
        }
gm_lb2:;
        gm_t9805qtonbsag t24;
        memset(&t24, 0, sizeof t24);
        F.ret = t24;
        goto gm_fret;
        gm_l5 = GM_ZERO(gm_t9805qtonbsag);
    }
gm_lb1:;
    gm_t9805qtonbsag t25 = gm_l5;
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_sys_effect_97o96a1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_sys_effect_97o96a1 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* prelude */
    uint64_t gm_l2; /* d */
    uint32_t gm_l3; /* e */
    GM_STACK_CHECK(&F, 336u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l4;
    gm_t9805qtonbsag gm_l5;
    gm_t6c63nqn0p47o gm_l6;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint8_t t6 = (uint8_t)(((((uint8_t *)t5) + 320))[8] != 0);
    if (t6) {
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t5) + 320));
        gm_l1 = t7;
    } else {
        gm_t9805qtonbsag t8;
        memset(&t8, 0, sizeof t8);
        F.ret = t8;
        goto gm_fret;
    }
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    uint64_t t11 = gm_l1;
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sa902c1tbtg0i));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(3));
    gm_tf5srh4mp4b3i t13 = gm_f_lookup_59juqoo(t10, t11, t12);
    gm_l4 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
        gm_l2 = t15;
    } else {
        gm_t9805qtonbsag t16;
        memset(&t16, 0, sizeof t16);
        F.ret = t16;
        goto gm_fret;
    }
    {
        {
            void * t17 = gm_l0;
            uint64_t t18 = gm_l2;
            gm_f_resolve_decl_pus042v_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t17, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)3ULL));
            if (!t20) {
                goto gm_lb2;
            }
            uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
            gm_l3 = t21;
            uint32_t t22 = gm_l3;
            gm_t9805qtonbsag t23;
            GM_ST(uint8_t, (uint8_t *)&t23 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t23 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t23), t22);
            ((uint8_t *)&t23)[4] = 1;
            gm_l5 = t23;
            goto gm_lb1;
        }
gm_lb2:;
        gm_t9805qtonbsag t24;
        memset(&t24, 0, sizeof t24);
        F.ret = t24;
        goto gm_fret;
        gm_l5 = GM_ZERO(gm_t9805qtonbsag);
    }
gm_lb1:;
    gm_t9805qtonbsag t25 = gm_l5;
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_sys_set_pqe8mto(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_sys_set_pqe8mto F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* sys */
    GM_STACK_CHECK(&F, 245u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9805qtonbsag gm_l3;
    void * t2 = gm_l0;
    gm_t9805qtonbsag t3 = gm_f_sys_effect_97o96a1((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t3;
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
    if (t4) {
        uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
        gm_l1 = t5;
    } else {
        gm_tnpifv20irnph t6 = gm_f_empty_effects_r0iv3pv();
        F.ret = t6;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_084fcd6((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    {
        void * t8 = (void *)((uint8_t *)&F.l2);
        uint32_t t9 = gm_l1;
        gm_b16_8 t10 = gm_f_empty_slice_fh7svmj();
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_tiilmfd16v3fc t12;
        GM_ST(uint32_t, (uint8_t *)&t12 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t12 + 0), t9);
        GM_ST(gm_b16_8, ((uint8_t *)&t12 + 8), t11);
        gm_b0_1 t13 = gm_f_push_d1r4h19((void *)NULL, cx, NULL, t8, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
    gm_tnpifv20irnph t16 = gm_f_effect_set_vtcpipr((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_sys_set_pqe8mto_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_sys_set_pqe8mto F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* sys */
    GM_STACK_CHECK(&F, 245u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9805qtonbsag gm_l3;
    void * t2 = gm_l0;
    gm_t9805qtonbsag t3 = gm_f_sys_effect_97o96a1_sso7d0d((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t3;
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
    if (t4) {
        uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
        gm_l1 = t5;
    } else {
        gm_tnpifv20irnph t6 = gm_f_empty_effects_r0iv3pv();
        F.ret = t6;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_084fcd6_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    {
        void * t8 = (void *)((uint8_t *)&F.l2);
        uint32_t t9 = gm_l1;
        gm_b16_8 t10 = gm_f_empty_slice_fh7svmj();
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_tiilmfd16v3fc t12;
        GM_ST(uint32_t, (uint8_t *)&t12 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t12 + 0), t9);
        GM_ST(gm_b16_8, ((uint8_t *)&t12 + 8), t11);
        gm_b0_1 t13 = gm_f_push_d1r4h19_sso7d0d((void *)NULL, cx, NULL, t8, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
    gm_tnpifv20irnph t16 = gm_f_effect_set_vtcpipr_sso7d0d((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_trap_hook_fn_5c0a4ds(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_trap_hook_fn_5c0a4ds F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_tkn42u7na3t81 gm_l4; /* loc */
    uint8_t gm_l5; /* params_ok */
    gm_t88rcucg1b7uk gm_l6; /* l */
    uint32_t gm_l7; /* h */
    GM_STACK_CHECK(&F, 536u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((((uint8_t *)t7) + 88) + 24));
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(gm_soo4rtckloi4d));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(12));
    uint8_t t10 = (!gm_eq0iqiubfm7e(((uint8_t *)&t8), ((uint8_t *)&t9)));
    if (t10) {
        void * t11 = gm_l0;
        gm_tl874t2atnlh3 t12 = gm_l2;
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s5nig6ebl26qo));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(60));
        gm_b0_1 t14 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t11, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 456));
    uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 456) + 8));
    uint32_t t18 = gm_l1;
    if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srccvj6up3gbolp, 332, 12);
    memmove(((uint8_t *)&F.l3), (((uint8_t *)t16) + (uintptr_t)t18 * 200), 200);
    void * t19 = gm_l0;
    gm_tkn42u7na3t81 t20 = gm_f_source_location_ty_slllard((void *)NULL, cx, NULL, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t20;
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 40) + 8));
    uint8_t t22 = ((t21 == ((uint64_t)2ULL)));
    if (t22) {
        void * t23 = GM_LD(void *, (((uint8_t *)&F.l3) + 40));
        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 40) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t24, gm_srccvj6up3gbolp, 334, 42);
        gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t23) + (uintptr_t)((uint64_t)0ULL) * 56) + 16));
        void * t26 = gm_l0;
        void * t27 = (void *)(((uint8_t *)t26) + 8);
        gm_t88rcucg1b7uk t28 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t29 = (gm_eq9m6mvtmgde(((uint8_t *)&t25), ((uint8_t *)&t28)));
        gm_l9 = t29;
    } else {
        gm_l9 = ((uint8_t)0);
    }
    uint8_t t30 = gm_l9;
    if (t30) {
        uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 80) + 8));
        uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
        gm_l8 = t32;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t33 = gm_l8;
    gm_l5 = t33;
    uint8_t t34 = gm_l5;
    if (t34) {
        gm_l5 = ((uint8_t)0);
        {
            {
                uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
                if (!t35) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l4));
                gm_l6 = t36;
                void * t37 = GM_LD(void *, (((uint8_t *)&F.l3) + 40));
                uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 40) + 8));
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t38, gm_srccvj6up3gbolp, 337, 35);
                gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t37) + (uintptr_t)((uint64_t)1ULL) * 56) + 16));
                gm_t88rcucg1b7uk t40 = gm_l6;
                uint8_t t41 = (gm_eq9m6mvtmgde(((uint8_t *)&t39), ((uint8_t *)&t40)));
                gm_l5 = t41;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    uint8_t t42 = gm_l5;
    uint8_t t43 = (uint8_t)!t42;
    if (t43) {
        gm_l11 = ((uint8_t)1);
    } else {
        void * t44 = gm_l0;
        void * t45 = (void *)(((uint8_t *)t44) + 8);
        gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l3) + 56));
        gm_tlehlk3mrhb8h t47;
        gm_f_kind_jcnt4hm((void *)&t47, t45, GM_CONV(gm_csguankko4lmhd, t46));
        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&t47) + 0));
        uint8_t t49 = (uint8_t)(!(t48 == ((uint8_t)5ULL)));
        gm_tlehlk3mrhb8h t50;
        memset(&t50, 0, sizeof t50);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)5ULL));
        gm_l11 = t49;
    }
    uint8_t t51 = gm_l11;
    if (t51) {
        gm_l10 = ((uint8_t)1);
    } else {
        void * t52 = gm_l0;
        void * t53 = (void *)(((uint8_t *)&F.l3) + 64);
        uint8_t t54 = gm_f_within_sys_otp5qp6((void *)NULL, cx, NULL, t52, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t55 = (uint8_t)!t54;
        gm_l10 = t55;
    }
    uint8_t t56 = gm_l10;
    if (t56) {
        void * t57 = gm_l0;
        gm_tl874t2atnlh3 t58 = gm_l2;
        gm_b16_8 t59;
        GM_ST(void *, (uint8_t *)&t59, (void *)(gm_s4nl1jq95dg65));
        GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(110));
        gm_b0_1 t60 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t57, t58, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            void * t61 = gm_l0;
            uint8_t t62 = (uint8_t)(((((uint8_t *)t61) + 1072))[4] != 0);
            if (!t62) {
                goto gm_lb4;
            }
            uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)t61) + 1072));
            gm_l7 = t63;
            uint32_t t64 = gm_l7;
            uint32_t t65 = gm_l1;
            uint8_t t66 = (!(t64 == t65));
            if (t66) {
                void * t67 = gm_l0;
                gm_tl874t2atnlh3 t68 = gm_l2;
                gm_b16_8 t69;
                GM_ST(void *, (uint8_t *)&t69, (void *)(gm_scj8qp34gs3m8));
                GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(57));
                gm_b0_1 t70 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t67, t68, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t71 = gm_l0;
    uint32_t t72 = gm_l1;
    gm_t9805qtonbsag t73;
    GM_ST(uint8_t, (uint8_t *)&t73 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t73 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t73), t72);
    ((uint8_t *)&t73)[4] = 1;
    GM_ST(gm_t9805qtonbsag, (((uint8_t *)t71) + 1072), t73);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_trap_hook_fn_5c0a4ds_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_trap_hook_fn_5c0a4ds F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_tkn42u7na3t81 gm_l4; /* loc */
    uint8_t gm_l5; /* params_ok */
    gm_t88rcucg1b7uk gm_l6; /* l */
    uint32_t gm_l7; /* h */
    GM_STACK_CHECK(&F, 536u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((((uint8_t *)t7) + 88) + 24));
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(gm_soo4rtckloi4d));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(12));
    uint8_t t10 = (!gm_eq0iqiubfm7e(((uint8_t *)&t8), ((uint8_t *)&t9)));
    if (t10) {
        void * t11 = gm_l0;
        gm_tl874t2atnlh3 t12 = gm_l2;
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s5nig6ebl26qo));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(60));
        gm_b0_1 t14 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t11, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 456));
    uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 456) + 8));
    uint32_t t18 = gm_l1;
    if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srccvj6up3gbolp, 332, 12);
    memmove(((uint8_t *)&F.l3), (((uint8_t *)t16) + (uintptr_t)t18 * 200), 200);
    void * t19 = gm_l0;
    gm_tkn42u7na3t81 t20 = gm_f_source_location_ty_slllard_sso7d0d((void *)NULL, cx, NULL, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t20;
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 40) + 8));
    uint8_t t22 = ((t21 == ((uint64_t)2ULL)));
    if (t22) {
        void * t23 = GM_LD(void *, (((uint8_t *)&F.l3) + 40));
        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 40) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t24, gm_srccvj6up3gbolp, 334, 42);
        gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t23) + (uintptr_t)((uint64_t)0ULL) * 56) + 16));
        void * t26 = gm_l0;
        void * t27 = (void *)(((uint8_t *)t26) + 8);
        gm_t88rcucg1b7uk t28 = gm_f_string_ty_j74ff0o_sso7d0d((void *)NULL, cx, NULL, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t29 = (gm_eq9m6mvtmgde(((uint8_t *)&t25), ((uint8_t *)&t28)));
        gm_l9 = t29;
    } else {
        gm_l9 = ((uint8_t)0);
    }
    uint8_t t30 = gm_l9;
    if (t30) {
        uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 80) + 8));
        uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
        gm_l8 = t32;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t33 = gm_l8;
    gm_l5 = t33;
    uint8_t t34 = gm_l5;
    if (t34) {
        gm_l5 = ((uint8_t)0);
        {
            {
                uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
                if (!t35) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l4));
                gm_l6 = t36;
                void * t37 = GM_LD(void *, (((uint8_t *)&F.l3) + 40));
                uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)&F.l3) + 40) + 8));
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t38, gm_srccvj6up3gbolp, 337, 35);
                gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t37) + (uintptr_t)((uint64_t)1ULL) * 56) + 16));
                gm_t88rcucg1b7uk t40 = gm_l6;
                uint8_t t41 = (gm_eq9m6mvtmgde(((uint8_t *)&t39), ((uint8_t *)&t40)));
                gm_l5 = t41;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    uint8_t t42 = gm_l5;
    uint8_t t43 = (uint8_t)!t42;
    if (t43) {
        gm_l11 = ((uint8_t)1);
    } else {
        void * t44 = gm_l0;
        void * t45 = (void *)(((uint8_t *)t44) + 8);
        gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l3) + 56));
        gm_tlehlk3mrhb8h t47;
        gm_f_kind_jcnt4hm((void *)&t47, t45, GM_CONV(gm_csguankko4lmhd, t46));
        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&t47) + 0));
        uint8_t t49 = (uint8_t)(!(t48 == ((uint8_t)5ULL)));
        gm_tlehlk3mrhb8h t50;
        memset(&t50, 0, sizeof t50);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)5ULL));
        gm_l11 = t49;
    }
    uint8_t t51 = gm_l11;
    if (t51) {
        gm_l10 = ((uint8_t)1);
    } else {
        void * t52 = gm_l0;
        void * t53 = (void *)(((uint8_t *)&F.l3) + 64);
        uint8_t t54 = gm_f_within_sys_otp5qp6_sso7d0d((void *)NULL, cx, NULL, t52, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t55 = (uint8_t)!t54;
        gm_l10 = t55;
    }
    uint8_t t56 = gm_l10;
    if (t56) {
        void * t57 = gm_l0;
        gm_tl874t2atnlh3 t58 = gm_l2;
        gm_b16_8 t59;
        GM_ST(void *, (uint8_t *)&t59, (void *)(gm_s4nl1jq95dg65));
        GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(110));
        gm_b0_1 t60 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t57, t58, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            void * t61 = gm_l0;
            uint8_t t62 = (uint8_t)(((((uint8_t *)t61) + 1072))[4] != 0);
            if (!t62) {
                goto gm_lb4;
            }
            uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)t61) + 1072));
            gm_l7 = t63;
            uint32_t t64 = gm_l7;
            uint32_t t65 = gm_l1;
            uint8_t t66 = (!(t64 == t65));
            if (t66) {
                void * t67 = gm_l0;
                gm_tl874t2atnlh3 t68 = gm_l2;
                gm_b16_8 t69;
                GM_ST(void *, (uint8_t *)&t69, (void *)(gm_scj8qp34gs3m8));
                GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(57));
                gm_b0_1 t70 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t67, t68, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t71 = gm_l0;
    uint32_t t72 = gm_l1;
    gm_t9805qtonbsag t73;
    GM_ST(uint8_t, (uint8_t *)&t73 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t73 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t73), t72);
    ((uint8_t *)&t73)[4] = 1;
    GM_ST(gm_t9805qtonbsag, (((uint8_t *)t71) + 1072), t73);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_unsupported_value_sufn4da(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) void gm_f_unsupported_value_sufn4da_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint8_t gm_f_within_sys_otp5qp6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_within_sys_otp5qp6 F;
    void * gm_l0; /* s */
    void * gm_l1; /* set */
    gm_t9805qtonbsag gm_l2; /* sys */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_tiilmfd16v3fc gm_l5; /* e */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    gm_t9805qtonbsag t8 = gm_f_sys_effect_97o96a1((void *)NULL, cx, NULL, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t8;
    void * t9 = gm_l1;
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)t9));
    gm_l3 = t10;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l4;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t16 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t14) + (uintptr_t)t16 * 24), 24);
                        gm_t9805qtonbsag t17 = gm_l2;
                        uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
                        gm_t9805qtonbsag t19;
                        GM_ST(uint8_t, (uint8_t *)&t19 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t19 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t19), t18);
                        ((uint8_t *)&t19)[4] = 1;
                        uint8_t t20 = (!gm_eqkricceou4u(((uint8_t *)&t17), ((uint8_t *)&t19)));
                        if (t20) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 26, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l4;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t22;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_within_sys_otp5qp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_within_sys_otp5qp6 F;
    void * gm_l0; /* s */
    void * gm_l1; /* set */
    gm_t9805qtonbsag gm_l2; /* sys */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_tiilmfd16v3fc gm_l5; /* e */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    gm_t9805qtonbsag t8 = gm_f_sys_effect_97o96a1_sso7d0d((void *)NULL, cx, NULL, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t8;
    void * t9 = gm_l1;
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)t9));
    gm_l3 = t10;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l4;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t16 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t14) + (uintptr_t)t16 * 24), 24);
                        gm_t9805qtonbsag t17 = gm_l2;
                        uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
                        gm_t9805qtonbsag t19;
                        GM_ST(uint8_t, (uint8_t *)&t19 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t19 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t19), t18);
                        ((uint8_t *)&t19)[4] = 1;
                        uint8_t t20 = (!gm_eqkricceou4u(((uint8_t *)&t17), ((uint8_t *)&t19)));
                        if (t20) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccvj6up3gbolp, 26, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l4;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t22;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
