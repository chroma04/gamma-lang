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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[16]; const void *f4; uint8_t f5[16]; const void *f6; uint8_t f7[16]; const void *f8; uint8_t f9[16]; const void *f10; uint8_t f11[16]; const void *f12; uint8_t f13[16]; } gm_cq0v3rhocjc_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kc4vavs6ohl_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ki1rrjbgsve_t;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; } gm_t2abnvcnt53ot;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[3]; int64_t f2; uint8_t f3; uint8_t pe[7]; } gm_t53eh4c3urqgi;
typedef struct { uint8_t a[2]; } gm_t5liq177ejcou;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint8_t p1[4]; int64_t f1; } gm_tgbk6guhht10s;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t a[4]; } gm_tpvg3mjn3dp06;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_t2abnvcnt53ot) == 4 && _Alignof(gm_t2abnvcnt53ot) == 1 && offsetof(gm_t2abnvcnt53ot, f0) == 0 && offsetof(gm_t2abnvcnt53ot, f1) == 1 && offsetof(gm_t2abnvcnt53ot, f2) == 2 && offsetof(gm_t2abnvcnt53ot, f3) == 3, "layout of `(u8, u8, u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t53eh4c3urqgi) == 24 && _Alignof(gm_t53eh4c3urqgi) == 8 && offsetof(gm_t53eh4c3urqgi, f0) == 0 && offsetof(gm_t53eh4c3urqgi, f1) == 4 && offsetof(gm_t53eh4c3urqgi, f2) == 8 && offsetof(gm_t53eh4c3urqgi, f3) == 16, "layout of `Unwind`");
_Static_assert(sizeof(gm_t5liq177ejcou) == 2 && _Alignof(gm_t5liq177ejcou) == 1 && offsetof(gm_t5liq177ejcou, a) == 0, "layout of `[2]bool`");
typedef struct { gm_tb31k5l794t7p f0; gm_tb31k5l794t7p f1; gm_tb31k5l794t7p f2; } gm_t6e9lhh676jlg;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_b16_8 f0; gm_tmn7n0n9raou5 f1; uint8_t f2; uint8_t f3; uint8_t p4[6]; gm_b16_8 f4; uint8_t f5; uint8_t pe[7]; } gm_t72botj6mlufl;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tb31k5l794t7p f0; gm_tb31k5l794t7p f1; } gm_tcadgap65a9es;
typedef struct { gm_tgbk6guhht10s f0; uint8_t f1; uint8_t pe[7]; } gm_tcqqnfnaj40fd;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tgbk6guhht10s) == 16 && _Alignof(gm_tgbk6guhht10s) == 8 && offsetof(gm_tgbk6guhht10s, f0) == 0 && offsetof(gm_tgbk6guhht10s, f1) == 8, "layout of `(u32, i64)`");
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { gm_tb31k5l794t7p a[3]; } gm_tiifb1o8v4jph;
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_tgbk6guhht10s f1; } gm_tmglumfadgmh6;
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[3]; uint32_t f2; uint8_t f3; uint8_t p4[7]; int64_t f4; } gm_tmmfvjso9i1fl;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t pe[4]; } gm_tommf4j9upomc;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
_Static_assert(sizeof(gm_tpvg3mjn3dp06) == 4 && _Alignof(gm_tpvg3mjn3dp06) == 1 && offsetof(gm_tpvg3mjn3dp06, a) == 0, "layout of `[4]u8`");
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_tb31k5l794t7p a[2]; } gm_trgq65g58as20;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t6e9lhh676jlg) == 48 && _Alignof(gm_t6e9lhh676jlg) == 8 && offsetof(gm_t6e9lhh676jlg, f0) == 0 && offsetof(gm_t6e9lhh676jlg, f1) == 16 && offsetof(gm_t6e9lhh676jlg, f2) == 32, "layout of `((u32, u64), (u32, u64), (u32, u64))`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t72botj6mlufl) == 56 && _Alignof(gm_t72botj6mlufl) == 8 && offsetof(gm_t72botj6mlufl, f0) == 0 && offsetof(gm_t72botj6mlufl, f1) == 16 && offsetof(gm_t72botj6mlufl, f2) == 24 && offsetof(gm_t72botj6mlufl, f3) == 25 && offsetof(gm_t72botj6mlufl, f4) == 32 && offsetof(gm_t72botj6mlufl, f5) == 48, "layout of `Sym`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tcadgap65a9es) == 32 && _Alignof(gm_tcadgap65a9es) == 8 && offsetof(gm_tcadgap65a9es, f0) == 0 && offsetof(gm_tcadgap65a9es, f1) == 16, "layout of `((u32, u64), (u32, u64))`");
_Static_assert(sizeof(gm_tcqqnfnaj40fd) == 24 && _Alignof(gm_tcqqnfnaj40fd) == 8 && offsetof(gm_tcqqnfnaj40fd, f0) == 0 && offsetof(gm_tcqqnfnaj40fd, f1) == 16, "layout of `?(u32, i64)`");
typedef struct { uint64_t f0; gm_t72botj6mlufl f1; } gm_thleed0bd45mn;
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tiifb1o8v4jph) == 48 && _Alignof(gm_tiifb1o8v4jph) == 8 && offsetof(gm_tiifb1o8v4jph, a) == 0, "layout of `[3](u32, u64)`");
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; uint64_t f2; uint64_t f3; gm_trqfvmjtt4sij f4; } gm_tiut22mttpf1c;
_Static_assert(sizeof(gm_tmglumfadgmh6) == 24 && _Alignof(gm_tmglumfadgmh6) == 8 && offsetof(gm_tmglumfadgmh6, f0) == 0 && offsetof(gm_tmglumfadgmh6, f1) == 8, "layout of `(usize, (u32, i64))`");
_Static_assert(sizeof(gm_tmmfvjso9i1fl) == 32 && _Alignof(gm_tmmfvjso9i1fl) == 8 && offsetof(gm_tmmfvjso9i1fl, f0) == 0 && offsetof(gm_tmmfvjso9i1fl, f1) == 8 && offsetof(gm_tmmfvjso9i1fl, f2) == 12 && offsetof(gm_tmmfvjso9i1fl, f3) == 16 && offsetof(gm_tmmfvjso9i1fl, f4) == 24, "layout of `ObjReloc`");
_Static_assert(sizeof(gm_tommf4j9upomc) == 24 && _Alignof(gm_tommf4j9upomc) == 8 && offsetof(gm_tommf4j9upomc, f0) == 0 && offsetof(gm_tommf4j9upomc, f1) == 16, "layout of `(string, u32)`");
_Static_assert(sizeof(gm_trgq65g58as20) == 32 && _Alignof(gm_trgq65g58as20) == 8 && offsetof(gm_trgq65g58as20, a) == 0, "layout of `[2](u32, u64)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint64_t f0; gm_tiut22mttpf1c f1; } gm_td04ogqgmu5tk;
_Static_assert(sizeof(gm_thleed0bd45mn) == 64 && _Alignof(gm_thleed0bd45mn) == 8 && offsetof(gm_thleed0bd45mn, f0) == 0 && offsetof(gm_thleed0bd45mn, f1) == 8, "layout of `(usize, Sym)`");
_Static_assert(sizeof(gm_tiut22mttpf1c) == 112 && _Alignof(gm_tiut22mttpf1c) == 8 && offsetof(gm_tiut22mttpf1c, f0) == 0 && offsetof(gm_tiut22mttpf1c, f1) == 16 && offsetof(gm_tiut22mttpf1c, f2) == 56 && offsetof(gm_tiut22mttpf1c, f3) == 64 && offsetof(gm_tiut22mttpf1c, f4) == 72, "layout of `Section`");
_Static_assert(sizeof(gm_td04ogqgmu5tk) == 120 && _Alignof(gm_td04ogqgmu5tk) == 8 && offsetof(gm_td04ogqgmu5tk, f0) == 0 && offsetof(gm_td04ogqgmu5tk, f1) == 8, "layout of `(usize, Section)`");
struct gm_fr_coff_place_pc18ro6 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_coff_reloc_5e1pgnh {
    gm_frame h;
    gm_tb31k5l794t7p ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_j1bi7v8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_oeijkk6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_tu5iuke {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_ag7hi7v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_entry_i90itdd {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_3aj6vmk {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_7ei314p {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_b1hf3tu_24 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_get_gsmiekl {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_0jjcrpv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_map_f21u7fu {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_idle_reknk1l {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_insist_vokri9m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_is_xmm_00vtghg {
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
struct gm_fr_list_4h2orep {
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
struct gm_fr_new_section_avq76k1 {
    gm_frame h;
    gm_tiut22mttpf1c ret;
};
struct gm_fr_num_3pt3v6g {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_pad_to_jsqssjv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_1u676uc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_gcfo68g {
    gm_frame h;
    gm_tiut22mttpf1c l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_8v8k9ec {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_name_u9qmkqu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_pd37a47 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_1t686uq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_6bac8qf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_symbol_p0fcjdv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_two_i2spdi3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unwind_code_0kpk6o5 {
    gm_frame h;
    void * l1; /* out */
    gm_b0_1 ret;
};
struct gm_fr_unwind_codes_fd7s2ql {
    gm_frame h;
    gm_b16_8 l0; /* us */
    gm_b0_1 ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_write_7egegdg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_coff_77euam4 {
    gm_frame h;
    gm_tiut22mttpf1c l5; /* s */
    gm_trqfvmjtt4sij l9; /* symtab */
    gm_trqfvmjtt4sij l10; /* strings */
    gm_closure l11; /* put_name */
    gm_tiut22mttpf1c l16; /* s */
    gm_t72botj6mlufl l27; /* x */
    gm_trqfvmjtt4sij l30; /* out */
    gm_tiut22mttpf1c l36; /* s */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_write_unwind_a64_bmallpo {
    gm_frame h;
    gm_tiut22mttpf1c l1; /* pdata */
    gm_tiut22mttpf1c l2; /* xdata */
    uint32_t l3; /* xsec */
    uint64_t l7; /* base */
    gm_trqfvmjtt4sij l16; /* codes */
    gm_trqfvmjtt4sij l22; /* codes */
    gm_b0_1 ret;
};
struct gm_fr_write_unwind_ko9mdeg {
    gm_frame h;
    gm_tiut22mttpf1c l1; /* pdata */
    gm_tiut22mttpf1c l2; /* xdata */
    gm_ti1pf1a08scv7 l3; /* known */
    gm_trqfvmjtt4sij l8; /* codes */
    gm_t53eh4c3urqgi l10; /* u */
    gm_trqfvmjtt4sij l12; /* info */
    gm_t6e9lhh676jlg l21; /* <tmp> */
    gm_tiifb1o8v4jph l22; /* <tmp> */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint64_t gm_f_coff_place_pc18ro6(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_tb31k5l794t7p gm_f_coff_reloc_5e1pgnh(gm_t9qkh0rsooc8d a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j1bi7v8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_oeijkk6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tu5iuke(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_entry_ag7hi7v(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint32_t a1, void * a2, gm_b16_8 a3, uint64_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_i90itdd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_i90itdd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_3aj6vmk(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_7ei314p(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_24(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_gsmiekl(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_0jjcrpv(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_0jjcrpv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) void gm_f_hash_map_f21u7fu(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_f21u7fu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_idle_reknk1l(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_insist_vokri9m(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_xmm_00vtghg(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_4h2orep(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_4h2orep_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_new_section_avq76k1(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_new_section_avq76k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint32_t gm_f_num_3pt3v6g(uint8_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_pad_to_jsqssjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1u676uc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1u676uc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gcfo68g(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gcfo68g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_8v8k9ec(void *env, gm_node *cx, gm_node *inst, uint8_t a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_int_lcm5fgf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_int_lcm5fgf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_name_u9qmkqu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_pd37a47(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_pd37a47_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1t686uq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1t686uq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6bac8qf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6bac8qf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_symbol_p0fcjdv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, uint32_t a2, uint8_t a3, uint8_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_two_i2spdi3(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_unwind_code_0kpk6o5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_unwind_code_0kpk6o5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_unwind_codes_fd7s2ql(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_unwind_codes_fd7s2ql_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_7egegdg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) void gm_f_write_coff_77euam4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_write_coff_77euam4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hqo1u7h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_unwind_a64_bmallpo(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_unwind_a64_bmallpo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_unwind_ko9mdeg(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_unwind_ko9mdeg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
extern const gm_cq0v3rhocjc_t gm_cq0v3rhocjc[1] __attribute__((aligned(8)));
extern const gm_kc4vavs6ohl_t gm_kc4vavs6ohl[1] __attribute__((aligned(8)));
extern const gm_ki1rrjbgsve_t gm_ki1rrjbgsve[1] __attribute__((aligned(8)));
extern const uint8_t gm_scse5dtccd9vf[51];
extern const uint8_t gm_sfp4ra128ubb3[7];
extern const uint8_t gm_shptrfbv5pcir[7];
extern const uint8_t gm_sl2duuimsvf7p[4];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srckkag3ue0m9in[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcppn2t3g9eo6g[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_sslmdkmlcp6gf[3];
extern const uint8_t gm_sv9r24hv88dfr[33];
extern const gm_tmpl gm_tpll0miub09aaq7;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j1bi7v8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_j1bi7v8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_oeijkk6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_oeijkk6 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 112)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tu5iuke(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_tu5iuke F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_i90itdd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_entry_i90itdd F;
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_7ei314p(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_0jjcrpv((void *)NULL, cx, NULL, t28);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_i90itdd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_entry_i90itdd F;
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
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_7ei314p(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_0jjcrpv_sso7d0d((void *)NULL, cx, NULL, t28);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_3aj6vmk(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_3aj6vmk F;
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
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_7ei314p(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_7ei314p(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_7ei314p F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_24(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_24 F;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_gsmiekl(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_gsmiekl F;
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
    gm_tf5srh4mp4b3i t4 = gm_f_find_3aj6vmk(t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_0jjcrpv(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_0jjcrpv F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_24));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_0jjcrpv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_0jjcrpv F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_24));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_hash_map_f21u7fu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_f21u7fu F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_j1bi7v8();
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
inline __attribute__((aligned(4))) void gm_f_insist_vokri9m(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_insist_vokri9m F;
    uint8_t gm_l0; /* ok */
    GM_STACK_CHECK_SHALLOW(&F, 19u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (uint8_t)!t2;
    if (t3) {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_scse5dtccd9vf));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(50));
        gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t4)), GM_LD(uintptr_t, ((uint8_t *)&t4) + 8), gm_srco6vk2t1k7lkg, 22, 17);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_xmm_00vtghg(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_xmm_00vtghg F;
    uint8_t gm_l0; /* r */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint8_t)32ULL));
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (!(t4 == ((uint8_t)255ULL)));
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
inline __attribute__((aligned(4))) void gm_f_list_4h2orep(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_4h2orep F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_tu5iuke();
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
inline __attribute__((aligned(4))) void gm_f_list_4h2orep_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_4h2orep F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_tu5iuke();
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
inline __attribute__((aligned(4))) void gm_f_new_section_avq76k1(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_new_section_avq76k1 F;
    gm_b16_8 gm_l0; /* name */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_trqfvmjtt4sij t3;
    gm_f_list_uvfu1k1((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_4h2orep((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tiut22mttpf1c *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tiut22mttpf1c *)gm_out) + 16), t3);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tiut22mttpf1c *)gm_out) + 56), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tiut22mttpf1c *)gm_out) + 64), ((uint64_t)16ULL));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tiut22mttpf1c *)gm_out) + 72), t4);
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
inline __attribute__((aligned(4))) void gm_f_new_section_avq76k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_new_section_avq76k1 F;
    gm_b16_8 gm_l0; /* name */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_trqfvmjtt4sij t3;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_4h2orep_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tiut22mttpf1c *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tiut22mttpf1c *)gm_out) + 16), t3);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tiut22mttpf1c *)gm_out) + 56), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tiut22mttpf1c *)gm_out) + 64), ((uint64_t)16ULL));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tiut22mttpf1c *)gm_out) + 72), t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_num_3pt3v6g(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_num_3pt3v6g F;
    uint8_t gm_l0; /* r */
    GM_STACK_CHECK_SHALLOW(&F, 15u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (uint8_t)(t2 & ((uint8_t)31ULL));
    uint32_t t4 = (uint32_t)t3;
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1u676uc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1u676uc F;
    void * gm_l0; /* l */
    gm_tmmfvjso9i1fl gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_tu5iuke();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_6bac8qf((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1u676uc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1u676uc F;
    void * gm_l0; /* l */
    gm_tmmfvjso9i1fl gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_tu5iuke();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_6bac8qf_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gcfo68g(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_gcfo68g F;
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
        gm_b16_8 t9 = gm_f_empty_slice_oeijkk6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1t686uq((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 112), ((uint8_t *)&F.l1), 112);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 112)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gcfo68g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_gcfo68g F;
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
        gm_b16_8 t9 = gm_f_empty_slice_oeijkk6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1t686uq_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 112), ((uint8_t *)&F.l1), 112);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 112)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_pd37a47(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_put_pd37a47 F;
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
    gm_f_entry_i90itdd((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_pd37a47_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_put_pd37a47 F;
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
    gm_f_entry_i90itdd_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1t686uq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1t686uq F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)112ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1t686uq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1t686uq F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)112ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6bac8qf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_6bac8qf F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6bac8qf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_6bac8qf F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_two_i2spdi3(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_two_i2spdi3 F;
    uint32_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 38u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_unwind_code_0kpk6o5 *)((&F.h)->up))->l1));
    uint32_t t3 = gm_l0;
    unsigned __int128 n4 = (unsigned __int128)((uint64_t)8ULL);
    if (n4 >= 32) gm_trap_shift((uint64_t)n4, "u32", gm_srckkag3ue0m9in, 298, 19);
    uint32_t t5 = (uint32_t)(t3 >> (int)n4);
    if (!((uint64_t)(t5) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 298, 18);
    uint8_t t6 = (uint8_t)t5;
    gm_b0_1 t7 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t2, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_unwind_code_0kpk6o5 *)((&F.h)->up))->l1));
    uint32_t t9 = gm_l0;
    uint32_t t10 = (uint32_t)(t9 & ((uint32_t)255ULL));
    if (!((uint64_t)(t10) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 299, 18);
    uint8_t t11 = (uint8_t)t10;
    gm_b0_1 t12 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t8, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_7egegdg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_7egegdg F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sl2duuimsvf7p));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpll0miub09aaq7), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
__attribute__((aligned(4))) uint64_t gm_f_coff_place_pc18ro6(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_coff_place_pc18ro6 F;
    void * gm_l0; /* r */
    uint32_t gm_l1; /* old */
    uint64_t gm_l2; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 323u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l3;
    uint8_t gm_l4;
    void * t15 = gm_l0;
    int64_t t16 = GM_LD(int64_t, (((uint8_t *)t15) + 24));
    uint64_t t17;
    memset(&t17, 0, sizeof t17); memcpy(&t17, ((uint8_t *)&t16), sizeof t17 < 8 ? sizeof t17 : 8);
    gm_l2 = t17;
    void * t18 = gm_l0;
    {
        {
            {
                {
                    uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
                    if (!t20) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)1ULL));
                    if (!t22) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t23 = gm_l0;
            int64_t t24 = GM_LD(int64_t, (((uint8_t *)t23) + 24));
            int64_t r25; bool o26 = __builtin_add_overflow(t24, ((int64_t)4LL), &r25);
            if (o26) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 38, 28);
            int64_t t27 = r25;
            uint64_t t28;
            memset(&t28, 0, sizeof t28); memcpy(&t28, ((uint8_t *)&t27), sizeof t28 < 8 ? sizeof t28 : 8);
            gm_l3 = t28;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)4ULL));
            if (!t30) {
                goto gm_lb6;
            }
            void * t31 = gm_l0;
            int64_t t32 = GM_LD(int64_t, (((uint8_t *)t31) + 24));
            uint8_t t33 = (t32 >= ((int64_t)-1048576LL));
            if (t33) {
                void * t34 = gm_l0;
                int64_t t35 = GM_LD(int64_t, (((uint8_t *)t34) + 24));
                uint8_t t36 = (t35 < ((int64_t)1048576LL));
                gm_l4 = t36;
            } else {
                gm_l4 = ((uint8_t)0);
            }
            uint8_t t37 = gm_l4;
            gm_f_insist_vokri9m(t37);
            uint32_t t38 = gm_l1;
            uint64_t t39 = (uint64_t)t38;
            uint64_t t40 = gm_l2;
            uint64_t t41 = (uint64_t)(t40 & ((uint64_t)3ULL));
            unsigned __int128 n42 = (unsigned __int128)((uint64_t)29ULL);
            if (n42 >= 64) gm_trap_shift((uint64_t)n42, "u64", gm_srckkag3ue0m9in, 41, 24);
            uint64_t r43 = (uint64_t)((uint64_t)t41 << (int)n42);
            bool o44 = (uint64_t)(r43 >> (int)n42) != t41;
            if (o44) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 41, 24);
            uint64_t t45 = r43;
            uint64_t t46 = (uint64_t)(t39 | t45);
            uint64_t t47 = gm_l2;
            unsigned __int128 n48 = (unsigned __int128)((uint64_t)2ULL);
            if (n48 >= 64) gm_trap_shift((uint64_t)n48, "u64", gm_srckkag3ue0m9in, 41, 41);
            uint64_t t49 = (uint64_t)(t47 >> (int)n48);
            uint64_t t50 = (uint64_t)(t49 & ((uint64_t)524287ULL));
            unsigned __int128 n51 = (unsigned __int128)((uint64_t)5ULL);
            if (n51 >= 64) gm_trap_shift((uint64_t)n51, "u64", gm_srckkag3ue0m9in, 41, 40);
            uint64_t r52 = (uint64_t)((uint64_t)t50 << (int)n51);
            bool o53 = (uint64_t)(r52 >> (int)n51) != t50;
            if (o53) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 41, 40);
            uint64_t t54 = r52;
            uint64_t t55 = (uint64_t)(t46 | t54);
            gm_l3 = t55;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)5ULL));
            if (!t57) {
                goto gm_lb7;
            }
            uint32_t t58 = gm_l1;
            uint64_t t59 = (uint64_t)t58;
            uint64_t t60 = gm_l2;
            uint64_t t61 = (uint64_t)(t60 & ((uint64_t)4095ULL));
            unsigned __int128 n62 = (unsigned __int128)((uint64_t)10ULL);
            if (n62 >= 64) gm_trap_shift((uint64_t)n62, "u64", gm_srckkag3ue0m9in, 43, 32);
            uint64_t r63 = (uint64_t)((uint64_t)t61 << (int)n62);
            bool o64 = (uint64_t)(r63 >> (int)n62) != t61;
            if (o64) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 43, 32);
            uint64_t t65 = r63;
            uint64_t t66 = (uint64_t)(t59 | t65);
            gm_l3 = t66;
            goto gm_lb1;
        }
gm_lb7:;
        {
            {
                {
                    uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
                    uint8_t t68 = (uint8_t)(t67 == ((uint8_t)10ULL));
                    if (!t68) {
                        goto gm_lb10;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
                    uint8_t t70 = (uint8_t)(t69 == ((uint8_t)9ULL));
                    if (!t70) {
                        goto gm_lb11;
                    }
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    uint8_t t71 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
                    uint8_t t72 = (uint8_t)(t71 == ((uint8_t)8ULL));
                    if (!t72) {
                        goto gm_lb12;
                    }
                    goto gm_lb9;
                }
gm_lb12:;
                goto gm_lb8;
            }
gm_lb9:;
            uint64_t t73 = gm_l2;
            uint8_t t74 = ((t73 == ((uint64_t)0ULL)));
            gm_f_insist_vokri9m(t74);
            uint32_t t75 = gm_l1;
            uint64_t t76 = (uint64_t)t75;
            gm_l3 = t76;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint64_t t77 = gm_l2;
            gm_l3 = t77;
            goto gm_lb1;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 37, 5);
    }
gm_lb1:;
    uint64_t t78 = gm_l3;
    F.ret = t78;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tb31k5l794t7p gm_f_coff_reloc_5e1pgnh(gm_t9qkh0rsooc8d a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_coff_reloc_5e1pgnh F;
    gm_t9qkh0rsooc8d gm_l0; /* k */
    gm_t9qkh0rsooc8d gm_l1; /* arch */
    GM_STACK_CHECK_SHALLOW(&F, 386u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tb31k5l794t7p gm_l2;
    gm_tb31k5l794t7p gm_l3;
    gm_tb31k5l794t7p gm_l4;
    gm_t9qkh0rsooc8d t24 = gm_l1;
    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&t24) + 0));
    uint8_t t26 = (uint8_t)((t25 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t27;
    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)0ULL));
    if (t26) {
        {
            {
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                uint8_t t29 = (uint8_t)(t28 == ((uint8_t)20ULL));
                if (!t29) {
                    goto gm_lb2;
                }
                gm_tb31k5l794t7p t30;
                GM_ST(uint32_t, (uint8_t *)&t30 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t30 + 0), ((uint32_t)1ULL));
                GM_ST(uint64_t, ((uint8_t *)&t30 + 8), ((uint64_t)8ULL));
                gm_l3 = t30;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                uint8_t t32 = (uint8_t)(t31 == ((uint8_t)22ULL));
                if (!t32) {
                    goto gm_lb3;
                }
                gm_tb31k5l794t7p t33;
                GM_ST(uint32_t, (uint8_t *)&t33 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t33 + 0), ((uint32_t)3ULL));
                GM_ST(uint64_t, ((uint8_t *)&t33 + 8), ((uint64_t)4ULL));
                gm_l3 = t33;
                goto gm_lb1;
            }
gm_lb3:;
            {
                {
                    {
                        uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                        uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                        if (!t35) {
                            goto gm_lb6;
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                        uint8_t t37 = (uint8_t)(t36 == ((uint8_t)1ULL));
                        if (!t37) {
                            goto gm_lb7;
                        }
                        goto gm_lb5;
                    }
gm_lb7:;
                    goto gm_lb4;
                }
gm_lb5:;
                gm_tb31k5l794t7p t38;
                GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t38 + 0), ((uint32_t)4ULL));
                GM_ST(uint64_t, ((uint8_t *)&t38 + 8), ((uint64_t)4ULL));
                gm_l3 = t38;
                goto gm_lb1;
            }
gm_lb4:;
            {
                {
                    {
                        uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                        uint8_t t40 = (uint8_t)(t39 == ((uint8_t)14ULL));
                        if (!t40) {
                            goto gm_lb10;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                        uint8_t t42 = (uint8_t)(t41 == ((uint8_t)21ULL));
                        if (!t42) {
                            goto gm_lb11;
                        }
                        goto gm_lb9;
                    }
gm_lb11:;
                    goto gm_lb8;
                }
gm_lb9:;
                gm_tb31k5l794t7p t43;
                GM_ST(uint32_t, (uint8_t *)&t43 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t43 + 0), ((uint32_t)11ULL));
                GM_ST(uint64_t, ((uint8_t *)&t43 + 8), ((uint64_t)4ULL));
                gm_l3 = t43;
                goto gm_lb1;
            }
gm_lb8:;
            {
                gm_b16_8 t44;
                GM_ST(void *, (uint8_t *)&t44, (void *)(gm_sv9r24hv88dfr));
                GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(32));
                gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t44)), GM_LD(uintptr_t, ((uint8_t *)&t44) + 8), gm_srckkag3ue0m9in, 21, 10);
            }
gm_lb12:;
            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 16, 80);
        }
gm_lb1:;
        gm_tb31k5l794t7p t45 = gm_l3;
        gm_l2 = t45;
    } else {
        {
            {
                uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                uint8_t t47 = (uint8_t)(t46 == ((uint8_t)20ULL));
                if (!t47) {
                    goto gm_lb14;
                }
                gm_tb31k5l794t7p t48;
                GM_ST(uint32_t, (uint8_t *)&t48 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t48 + 0), ((uint32_t)14ULL));
                GM_ST(uint64_t, ((uint8_t *)&t48 + 8), ((uint64_t)8ULL));
                gm_l4 = t48;
                goto gm_lb13;
            }
gm_lb14:;
            {
                uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                uint8_t t50 = (uint8_t)(t49 == ((uint8_t)22ULL));
                if (!t50) {
                    goto gm_lb15;
                }
                gm_tb31k5l794t7p t51;
                GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t51 + 0), ((uint32_t)2ULL));
                GM_ST(uint64_t, ((uint8_t *)&t51 + 8), ((uint64_t)4ULL));
                gm_l4 = t51;
                goto gm_lb13;
            }
gm_lb15:;
            {
                uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                uint8_t t53 = (uint8_t)(t52 == ((uint8_t)10ULL));
                if (!t53) {
                    goto gm_lb16;
                }
                gm_tb31k5l794t7p t54;
                GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t54 + 0), ((uint32_t)3ULL));
                GM_ST(uint64_t, ((uint8_t *)&t54 + 8), ((uint64_t)4ULL));
                gm_l4 = t54;
                goto gm_lb13;
            }
gm_lb16:;
            {
                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)4ULL));
                if (!t56) {
                    goto gm_lb17;
                }
                gm_tb31k5l794t7p t57;
                GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t57 + 0), ((uint32_t)4ULL));
                GM_ST(uint64_t, ((uint8_t *)&t57 + 8), ((uint64_t)4ULL));
                gm_l4 = t57;
                goto gm_lb13;
            }
gm_lb17:;
            {
                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                uint8_t t59 = (uint8_t)(t58 == ((uint8_t)5ULL));
                if (!t59) {
                    goto gm_lb18;
                }
                gm_tb31k5l794t7p t60;
                GM_ST(uint32_t, (uint8_t *)&t60 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t60 + 0), ((uint32_t)6ULL));
                GM_ST(uint64_t, ((uint8_t *)&t60 + 8), ((uint64_t)4ULL));
                gm_l4 = t60;
                goto gm_lb13;
            }
gm_lb18:;
            {
                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                uint8_t t62 = (uint8_t)(t61 == ((uint8_t)21ULL));
                if (!t62) {
                    goto gm_lb19;
                }
                gm_tb31k5l794t7p t63;
                GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t63 + 0), ((uint32_t)8ULL));
                GM_ST(uint64_t, ((uint8_t *)&t63 + 8), ((uint64_t)4ULL));
                gm_l4 = t63;
                goto gm_lb13;
            }
gm_lb19:;
            {
                uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                uint8_t t65 = (uint8_t)(t64 == ((uint8_t)9ULL));
                if (!t65) {
                    goto gm_lb20;
                }
                gm_tb31k5l794t7p t66;
                GM_ST(uint32_t, (uint8_t *)&t66 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t66 + 0), ((uint32_t)9ULL));
                GM_ST(uint64_t, ((uint8_t *)&t66 + 8), ((uint64_t)4ULL));
                gm_l4 = t66;
                goto gm_lb13;
            }
gm_lb20:;
            {
                uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)8ULL));
                if (!t68) {
                    goto gm_lb21;
                }
                gm_tb31k5l794t7p t69;
                GM_ST(uint32_t, (uint8_t *)&t69 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t69 + 0), ((uint32_t)10ULL));
                GM_ST(uint64_t, ((uint8_t *)&t69 + 8), ((uint64_t)4ULL));
                gm_l4 = t69;
                goto gm_lb13;
            }
gm_lb21:;
            {
                gm_b16_8 t70;
                GM_ST(void *, (uint8_t *)&t70, (void *)(gm_sv9r24hv88dfr));
                GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(32));
                gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t70)), GM_LD(uintptr_t, ((uint8_t *)&t70) + 8), gm_srckkag3ue0m9in, 31, 10);
            }
gm_lb22:;
            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 22, 8);
        }
gm_lb13:;
        gm_tb31k5l794t7p t71 = gm_l4;
        gm_l2 = t71;
    }
    gm_tb31k5l794t7p t72 = gm_l2;
    F.ret = t72;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_entry_ag7hi7v(void *env, gm_node *cx, gm_node *inst, uint32_t a0, uint32_t a1, void * a2, gm_b16_8 a3, uint64_t a4) {
    struct gm_fr_entry_ag7hi7v F;
    uint32_t gm_l0; /* from */
    uint32_t gm_l1; /* to */
    void * gm_l2; /* codes */
    gm_b16_8 gm_l3; /* exits */
    uint64_t gm_l4; /* exit_code */
    gm_tcadgap65a9es gm_l5; /* <tmp> */
    gm_trgq65g58as20 gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* sec */
    uint64_t gm_l10; /* x */
    uint64_t gm_l11; /* words */
    uint8_t gm_l12; /* short */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint32_t gm_l15; /* x */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    GM_STACK_CHECK(&F, 1028u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint64_t gm_l20;
    {
        uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_write_unwind_a64_bmallpo *)((&F.h)->up))->l7));
        uint32_t t18 = gm_l0;
        uint64_t t19 = (uint64_t)t18;
        uint64_t r20; bool o21 = __builtin_add_overflow(t17, t19, &r20);
        if (o21) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 224, 37);
        uint64_t t22 = r20;
        gm_tb31k5l794t7p t23;
        GM_ST(uint32_t, (uint8_t *)&t23 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t23 + 0), ((uint32_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t23 + 8), t22);
        uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_write_unwind_a64_bmallpo *)((&F.h)->up))->l3));
        uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)&((struct gm_fr_write_unwind_a64_bmallpo *)((&F.h)->up))->l2) + 16) + 8));
        uint64_t t26 = (uint64_t)t25;
        gm_tb31k5l794t7p t27;
        GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t24);
        GM_ST(uint64_t, ((uint8_t *)&t27 + 8), t26);
        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&gm_l5 + 0), t23);
        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&gm_l5 + 16), t27);
    }
    {
        gm_tb31k5l794t7p t28 = GM_LD(gm_tb31k5l794t7p, ((uint8_t *)&gm_l5));
        gm_tb31k5l794t7p t29 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)&gm_l5) + 16));
        gm_trgq65g58as20 t30;
        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t30 + 0), t28);
        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t30 + 16), t29);
        gm_l6 = t30;
    }
    void * t31 = (void *)((uint8_t *)&gm_l6);
    uint64_t t32 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t33;
    GM_ST(void *, (uint8_t *)&t33, (void *)(((uint8_t *)t31 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(t32));
    gm_l7 = t33;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t34 = gm_l8;
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t36 = (t34 < t35);
            if (!t36) {
                goto gm_lb1;
            }
            {
                void * t37 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t39 = gm_l8;
                {
                    {
                        uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)t37) + (uintptr_t)t39 * 16));
                        gm_l9 = t40;
                        uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t37) + (uintptr_t)t39 * 16) + 8));
                        gm_l10 = t41;
                        void * t42 = (void *)(((uint8_t *)&((struct gm_fr_write_unwind_a64_bmallpo *)((&F.h)->up))->l1) + 72);
                        uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)&((struct gm_fr_write_unwind_a64_bmallpo *)((&F.h)->up))->l1) + 16) + 8));
                        uint64_t t44 = (uint64_t)t43;
                        uint32_t t45 = gm_l9;
                        uint64_t t46 = gm_l10;
                        gm_t9qkh0rsooc8d t47;
                        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)22ULL));
                        if (!((uint64_t)(t46) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 225, 115);
                        int64_t t48 = (int64_t)t46;
                        gm_tmmfvjso9i1fl t49;
                        GM_ST(uint8_t, (uint8_t *)&t49 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t49 + 10, 0);
                        GM_ST(uint8_t, (uint8_t *)&t49 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t49 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t49 + 20, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t49 + 0), t44);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 8), t47);
                        GM_ST(uint32_t, ((uint8_t *)&t49 + 12), t45);
                        GM_ST(uint8_t, ((uint8_t *)&t49 + 16), ((uint8_t)1));
                        GM_ST(int64_t, ((uint8_t *)&t49 + 24), t48);
                        gm_b0_1 t50 = gm_f_push_1u676uc((void *)NULL, cx, NULL, t42, &t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t51 = (void *)(((uint8_t *)&((struct gm_fr_write_unwind_a64_bmallpo *)((&F.h)->up))->l1) + 16);
                        gm_b0_1 t52 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t51, ((uint64_t)0ULL), ((uint64_t)4ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 224, 13);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t53 = gm_l8;
            uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t54;
        }
    }
gm_lb1:;
    void * t55 = gm_l2;
    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 8));
    uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)3ULL), &r57);
    if (o58) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 228, 23);
    uint64_t t59 = r57;
    if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 228, 22);
    uint64_t t60 = (uint64_t)(t59 / ((uint64_t)4ULL));
    gm_l11 = t60;
    uint64_t t61 = gm_l11;
    uint8_t t62 = (t61 < ((uint64_t)256ULL));
    if (t62) {
        uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t64 = (t63 < ((uint64_t)65536ULL));
        gm_l18 = t64;
    } else {
        gm_l18 = ((uint8_t)0);
    }
    uint8_t t65 = gm_l18;
    gm_f_insist_vokri9m(t65);
    uint64_t t66 = gm_l11;
    uint8_t t67 = (t66 < ((uint64_t)32ULL));
    if (t67) {
        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t69 = (t68 < ((uint64_t)32ULL));
        gm_l19 = t69;
    } else {
        gm_l19 = ((uint8_t)0);
    }
    uint8_t t70 = gm_l19;
    gm_l12 = t70;
    void * t71 = (void *)(((uint8_t *)&((struct gm_fr_write_unwind_a64_bmallpo *)((&F.h)->up))->l2) + 16);
    uint32_t t72 = gm_l1;
    uint32_t t73 = gm_l0;
    uint32_t x76 = t72;
    uint32_t r74 = (uint32_t)(x76 - t73); bool o75 = r74 > x76;
    if (o75) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 231, 40);
    uint32_t t77 = r74;
    if (((uint32_t)4ULL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 231, 39);
    uint32_t t78 = (uint32_t)(t77 / ((uint32_t)4ULL));
    uint64_t t79 = (uint64_t)t78;
    uint8_t t80 = gm_l12;
    if (t80) {
        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t82 = (uint64_t)t81;
        unsigned __int128 n83 = (unsigned __int128)((uint64_t)22ULL);
        if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srckkag3ue0m9in, 231, 71);
        uint64_t r84 = (uint64_t)((uint64_t)t82 << (int)n83);
        bool o85 = (uint64_t)(r84 >> (int)n83) != t82;
        if (o85) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 231, 71);
        uint64_t t86 = r84;
        uint64_t t87 = gm_l11;
        uint64_t t88 = (uint64_t)t87;
        unsigned __int128 n89 = (unsigned __int128)((uint64_t)27ULL);
        if (n89 >= 64) gm_trap_shift((uint64_t)n89, "u64", gm_srckkag3ue0m9in, 231, 94);
        uint64_t r90 = (uint64_t)((uint64_t)t88 << (int)n89);
        bool o91 = (uint64_t)(r90 >> (int)n89) != t88;
        if (o91) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 231, 94);
        uint64_t t92 = r90;
        uint64_t t93 = (uint64_t)(t86 | t92);
        gm_l20 = t93;
    } else {
        gm_l20 = ((uint64_t)0ULL);
    }
    uint64_t t94 = gm_l20;
    uint64_t t95 = (uint64_t)(t79 | t94);
    gm_b0_1 t96 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t71, t95, ((uint64_t)4ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t97 = gm_l12;
    uint8_t t98 = (uint8_t)!t97;
    if (t98) {
        void * t99 = (void *)(((uint8_t *)&((struct gm_fr_write_unwind_a64_bmallpo *)((&F.h)->up))->l2) + 16);
        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t101 = (uint64_t)t100;
        uint64_t t102 = gm_l11;
        uint64_t t103 = (uint64_t)t102;
        unsigned __int128 n104 = (unsigned __int128)((uint64_t)16ULL);
        if (n104 >= 64) gm_trap_shift((uint64_t)n104, "u64", gm_srckkag3ue0m9in, 232, 67);
        uint64_t r105 = (uint64_t)((uint64_t)t103 << (int)n104);
        bool o106 = (uint64_t)(r105 >> (int)n104) != t103;
        if (o106) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 232, 67);
        uint64_t t107 = r105;
        uint64_t t108 = (uint64_t)(t101 | t107);
        gm_b0_1 t109 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t99, t108, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t110 = gm_l3;
    gm_l13 = t110;
    gm_l14 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t111 = gm_l14;
            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
            uint8_t t113 = (t111 < t112);
            if (!t113) {
                goto gm_lb6;
            }
            {
                void * t114 = GM_LD(void *, ((uint8_t *)&gm_l13));
                uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                uint64_t t116 = gm_l14;
                {
                    {
                        uint32_t t117 = GM_LD(uint32_t, (((uint8_t *)t114) + (uintptr_t)t116 * 4));
                        gm_l15 = t117;
                        void * t118 = (void *)(((uint8_t *)&((struct gm_fr_write_unwind_a64_bmallpo *)((&F.h)->up))->l2) + 16);
                        uint32_t t119 = gm_l15;
                        uint32_t t120 = gm_l0;
                        uint32_t x123 = t119;
                        uint32_t r121 = (uint32_t)(x123 - t120); bool o122 = r121 > x123;
                        if (o122) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 233, 57);
                        uint32_t t124 = r121;
                        if (((uint32_t)4ULL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 233, 56);
                        uint32_t t125 = (uint32_t)(t124 / ((uint32_t)4ULL));
                        uint64_t t126 = (uint64_t)t125;
                        uint64_t t127 = gm_l4;
                        uint64_t t128 = (uint64_t)t127;
                        unsigned __int128 n129 = (unsigned __int128)((uint64_t)22ULL);
                        if (n129 >= 64) gm_trap_shift((uint64_t)n129, "u64", gm_srckkag3ue0m9in, 233, 74);
                        uint64_t r130 = (uint64_t)((uint64_t)t128 << (int)n129);
                        bool o131 = (uint64_t)(r130 >> (int)n129) != t128;
                        if (o131) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 233, 74);
                        uint64_t t132 = r130;
                        uint64_t t133 = (uint64_t)(t126 | t132);
                        gm_b0_1 t134 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t118, t133, ((uint64_t)4ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 233, 13);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t135 = gm_l14;
            uint64_t t136 = (uint64_t)((uint64_t)t135 + (uint64_t)((uint64_t)1ULL));
            gm_l14 = t136;
        }
    }
gm_lb6:;
    void * t137 = (void *)(((uint8_t *)&((struct gm_fr_write_unwind_a64_bmallpo *)((&F.h)->up))->l2) + 16);
    void * t138 = gm_l2;
    gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)t138));
    gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
    gm_b0_1 t141 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t137, t140);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t142 = gm_l2;
    uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)t142) + 8));
    gm_l17 = t143;
    uint64_t t144 = gm_l11;
    uint64_t r145; bool o146 = __builtin_mul_overflow(t144, ((uint64_t)4ULL), &r145);
    if (o146) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 236, 33);
    uint64_t t147 = r145;
    gm_l16 = t147;
    {
        for (;;) {
            uint64_t t148 = gm_l17;
            uint64_t t149 = gm_l16;
            uint8_t t150 = (t148 < t149);
            if (!t150) {
                goto gm_lb11;
            }
            {
                {
                    {
                        void * t151 = (void *)(((uint8_t *)&((struct gm_fr_write_unwind_a64_bmallpo *)((&F.h)->up))->l2) + 16);
                        gm_b0_1 t152 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t151, ((uint8_t)227ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 236, 13);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t153 = gm_l17;
            uint64_t t154 = (uint64_t)((uint64_t)t153 + (uint64_t)((uint64_t)1ULL));
            gm_l17 = t154;
        }
    }
gm_lb11:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_idle_reknk1l(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_idle_reknk1l F;
    uint64_t gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t gm_l1;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_unwind_codes_fd7s2ql *)((&F.h)->up))->l0));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_unwind_codes_fd7s2ql *)((&F.h)->up))->l0) + 8));
    uint64_t t4 = gm_l0;
    if ((uintptr_t)t4 >= (uintptr_t)(t3)) gm_trap_index((uintptr_t)t4, t3, gm_srckkag3ue0m9in, 285, 37);
    uint32_t t5 = GM_LD(uint32_t, (((uint8_t *)t2) + (uintptr_t)t4 * 24));
    uint64_t t6 = gm_l0;
    uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
    if (t7) {
        gm_l1 = ((uint32_t)0ULL);
    } else {
        void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_unwind_codes_fd7s2ql *)((&F.h)->up))->l0));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_unwind_codes_fd7s2ql *)((&F.h)->up))->l0) + 8));
        uint64_t t10 = gm_l0;
        uint64_t x13 = t10;
        uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
        if (o12) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 285, 72);
        uint64_t t14 = r11;
        if ((uintptr_t)t14 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t14, t9, gm_srckkag3ue0m9in, 285, 69);
        uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t8) + (uintptr_t)t14 * 24));
        gm_l1 = t15;
    }
    uint32_t t16 = gm_l1;
    uint32_t x19 = t5;
    uint32_t r17 = (uint32_t)(x19 - t16); bool o18 = r17 > x19;
    if (o18) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 285, 37);
    uint32_t t20 = r17;
    if (((uint32_t)4ULL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 285, 36);
    uint32_t t21 = (uint32_t)(t20 / ((uint32_t)4ULL));
    uint32_t x24 = t21;
    uint32_t r22 = (uint32_t)(x24 - ((uint32_t)1ULL)); bool o23 = r22 > x24;
    if (o23) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 285, 36);
    uint32_t t25 = r22;
    F.ret = t25;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_8v8k9ec(void *env, gm_node *cx, gm_node *inst, uint8_t a0, uint8_t a1) {
    struct gm_fr_put_8v8k9ec F;
    uint8_t gm_l0; /* op */
    uint8_t gm_l1; /* info */
    GM_STACK_CHECK(&F, 27u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_write_unwind_ko9mdeg *)((&F.h)->up))->l8);
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_write_unwind_ko9mdeg *)((&F.h)->up))->l10));
    if (!((uint64_t)(t3) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 172, 28);
    uint8_t t4 = (uint8_t)t3;
    gm_b0_1 t5 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&((struct gm_fr_write_unwind_ko9mdeg *)((&F.h)->up))->l8);
    uint8_t t7 = gm_l0;
    uint8_t t8 = gm_l1;
    unsigned __int128 n9 = (unsigned __int128)((uint64_t)4ULL);
    if (n9 >= 8) gm_trap_shift((uint64_t)n9, "u8", gm_srckkag3ue0m9in, 173, 33);
    uint8_t r10 = (uint8_t)((uint8_t)t8 << (int)n9);
    bool o11 = (uint8_t)(r10 >> (int)n9) != t8;
    if (o11) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 173, 33);
    uint8_t t12 = r10;
    uint8_t t13 = (uint8_t)(t7 | t12);
    gm_b0_1 t14 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t6, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_name_u9qmkqu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_put_name_u9qmkqu F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* name */
    uint8_t gm_l2; /* section */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* at */
    uint64_t gm_l6; /* n */
    GM_STACK_CHECK(&F, 301u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t11 = (t10 <= ((uint64_t)8ULL));
    if (t11) {
        void * t12 = gm_l0;
        gm_b16_8 t13 = gm_l1;
        gm_b0_1 t14 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l4 = t15;
        gm_l3 = ((uint64_t)8ULL);
        {
            for (;;) {
                uint64_t t16 = gm_l4;
                uint64_t t17 = gm_l3;
                uint8_t t18 = (t16 < t17);
                if (!t18) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            void * t19 = gm_l0;
                            gm_b0_1 t20 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t19, ((uint8_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 64, 13);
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
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_write_coff_77euam4 *)((&F.h)->up))->l10) + 8));
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)4ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 67, 19);
    uint64_t t26 = r24;
    uint64_t t27 = (uint64_t)t26;
    gm_l5 = t27;
    void * t28 = (void *)((uint8_t *)&((struct gm_fr_write_coff_77euam4 *)((&F.h)->up))->l10);
    gm_b16_8 t29 = gm_l1;
    gm_b0_1 t30 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t28, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t31 = (void *)((uint8_t *)&((struct gm_fr_write_coff_77euam4 *)((&F.h)->up))->l10);
    gm_b0_1 t32 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t31, ((uint8_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t33 = gm_l2;
    if (t33) {
        void * t34 = gm_l0;
        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t34) + 8));
        gm_l6 = t35;
        void * t36 = gm_l0;
        uint64_t t37 = gm_l5;
        gm_t4ce0jd3tdro4 t38;
        GM_ST(uint64_t, ((uint8_t *)&t38 + 0), t37);
        gm_b0_1 t39 = gm_f_write_7egegdg((void *)NULL, cx, NULL, t36, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            for (;;) {
                void * t40 = gm_l0;
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)t40) + 8));
                uint64_t t42 = gm_l6;
                uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)8ULL), &r43);
                if (o44) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 73, 29);
                uint64_t t45 = r43;
                uint8_t t46 = (t41 < t45);
                if (!t46) {
                    goto gm_lb6;
                }
                {
                    void * t47 = gm_l0;
                    gm_b0_1 t48 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t47, ((uint8_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb8:;
            }
        }
gm_lb6:;
    } else {
        void * t49 = gm_l0;
        gm_b0_1 t50 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t49, ((uint64_t)0ULL), ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t51 = gm_l0;
        uint64_t t52 = gm_l5;
        gm_b0_1 t53 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t51, t52, ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_symbol_p0fcjdv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, uint32_t a2, uint8_t a3, uint8_t a4) {
    struct gm_fr_symbol_p0fcjdv F;
    gm_b16_8 gm_l0; /* name */
    uint64_t gm_l1; /* value */
    uint32_t gm_l2; /* section */
    uint8_t gm_l3; /* code */
    uint8_t gm_l4; /* class */
    GM_STACK_CHECK(&F, 213u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint64_t gm_l5;
    uint64_t gm_l6;
    gm_closure t2 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_write_coff_77euam4 *)((&F.h)->up))->l11));
    void * t3 = (void *)((uint8_t *)&((struct gm_fr_write_coff_77euam4 *)((&F.h)->up))->l9);
    gm_b16_8 t4 = gm_l0;
    gm_closure t5 = t2;
    gm_node *ccx6 = t5.cx;
    gm_node cn7; { gm_node *f = gm_find(cx, 587034433); if (f) { cn7 = *f; cn7.next = ccx6; ccx6 = &cn7; } }
    void * t8 = t5.code;
    gm_b0_1 t9;
    if (GM_PTR_TAGGED(t8)) {
        ((void (*)(void *, gm_b16_8, uint8_t))GM_PTR_UNTAG(t8))(t3, t4, ((uint8_t)0));
    } else {
        t9 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *, gm_b16_8, uint8_t))t8)(t5.env, ccx6, NULL, t3, t4, ((uint8_t)0));
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = (void *)((uint8_t *)&((struct gm_fr_write_coff_77euam4 *)((&F.h)->up))->l9);
    uint64_t t11 = gm_l1;
    gm_b0_1 t12 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t10, t11, ((uint64_t)4ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t13 = (void *)((uint8_t *)&((struct gm_fr_write_coff_77euam4 *)((&F.h)->up))->l9);
    uint32_t t14 = gm_l2;
    uint8_t t15 = ((t14 == ((uint32_t)4294967295ULL)));
    if (t15) {
        gm_l5 = ((uint64_t)0ULL);
    } else {
        uint32_t t16 = gm_l2;
        uint32_t r17; bool o18 = __builtin_add_overflow(t16, ((uint32_t)1ULL), &r17);
        if (o18) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 82, 59);
        uint32_t t19 = r17;
        uint64_t t20 = (uint64_t)t19;
        gm_l5 = t20;
    }
    uint64_t t21 = gm_l5;
    gm_b0_1 t22 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t13, t21, ((uint64_t)2ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t23 = (void *)((uint8_t *)&((struct gm_fr_write_coff_77euam4 *)((&F.h)->up))->l9);
    uint8_t t24 = gm_l3;
    if (t24) {
        gm_l6 = ((uint64_t)32ULL);
    } else {
        gm_l6 = ((uint64_t)0ULL);
    }
    uint64_t t25 = gm_l6;
    gm_b0_1 t26 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t23, t25, ((uint64_t)2ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t27 = (void *)((uint8_t *)&((struct gm_fr_write_coff_77euam4 *)((&F.h)->up))->l9);
    uint8_t t28 = gm_l4;
    gm_b0_1 t29 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t27, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t30 = (void *)((uint8_t *)&((struct gm_fr_write_coff_77euam4 *)((&F.h)->up))->l9);
    gm_b0_1 t31 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t30, ((uint8_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_two_i2spdi3(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_unwind_code_0kpk6o5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_unwind_code_0kpk6o5 F;
    void * gm_l0; /* u */
    gm_closure gm_l2; /* two */
    uint32_t gm_l3; /* n */
    uint32_t gm_l4; /* at */
    GM_STACK_CHECK(&F, 601u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint32_t gm_l7;
    uint32_t gm_l8;
    gm_closure t2 = ((gm_closure){(void *)gm_f_two_i2spdi3, (void *)&F.h, cx});
    gm_l2 = t2;
    void * t3 = gm_l0;
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)t3) + 4));
    uint8_t t5 = ((t4 == ((uint8_t)255ULL)));
    if (t5) {
        void * t6 = gm_l0;
        int64_t t7 = GM_LD(int64_t, (((uint8_t *)t6) + 8));
        if (((int64_t)16LL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 302, 15);
        if (t7 == ((int64_t)(-9223372036854775807LL - 1)) && ((int64_t)16LL) == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srckkag3ue0m9in, 302, 15);
        int64_t t8 = (int64_t)(t7 / ((int64_t)16LL));
        if (!((int64_t)(t8) >= 0 && (int64_t)(t8) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 302, 14);
        uint32_t t9 = (uint32_t)t8;
        gm_l3 = t9;
        void * t10 = gm_l0;
        int64_t t11 = GM_LD(int64_t, (((uint8_t *)t10) + 8));
        if (((int64_t)16LL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 303, 16);
        if (t11 == ((int64_t)(-9223372036854775807LL - 1)) && ((int64_t)16LL) == (int64_t)-1) gm_trap("integer overflow in `%`", gm_srckkag3ue0m9in, 303, 16);
        int64_t t12 = (int64_t)(t11 % ((int64_t)16LL));
        uint8_t t13 = ((t12 == ((int64_t)0LL)));
        if (t13) {
            uint32_t t14 = gm_l3;
            uint8_t t15 = (t14 < ((uint32_t)16777216ULL));
            gm_l5 = t15;
        } else {
            gm_l5 = ((uint8_t)0);
        }
        uint8_t t16 = gm_l5;
        gm_f_insist_vokri9m(t16);
        uint32_t t17 = gm_l3;
        uint8_t t18 = (t17 < ((uint32_t)32ULL));
        if (t18) {
            void * t19 = F.l1;
            uint32_t t20 = gm_l3;
            if (!((uint64_t)(t20) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 304, 39);
            uint8_t t21 = (uint8_t)t20;
            gm_b0_1 t22 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t19, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint32_t t23 = gm_l3;
        uint8_t t24 = (t23 < ((uint32_t)2048ULL));
        if (t24) {
            gm_closure t25 = gm_l2;
            uint32_t t26 = gm_l3;
            uint32_t t27 = (uint32_t)(((uint32_t)49152ULL) | t26);
            gm_closure t28 = t25;
            gm_node *ccx29 = t28.cx;
            gm_node cn30; { gm_node *f = gm_find(cx, 587034433); if (f) { cn30 = *f; cn30.next = ccx29; ccx29 = &cn30; } }
            void * t31 = t28.code;
            gm_b0_1 t32;
            if (GM_PTR_TAGGED(t31)) {
                ((void (*)(uint32_t))GM_PTR_UNTAG(t31))(t27);
            } else {
                t32 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t31)(t28.env, ccx29, NULL, t27);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t33 = F.l1;
        gm_b0_1 t34 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t33, ((uint8_t)224ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t35 = F.l1;
        uint32_t t36 = gm_l3;
        unsigned __int128 n37 = (unsigned __int128)((uint64_t)16ULL);
        if (n37 >= 32) gm_trap_shift((uint64_t)n37, "u32", gm_srckkag3ue0m9in, 307, 19);
        uint32_t t38 = (uint32_t)(t36 >> (int)n37);
        if (!((uint64_t)(t38) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 307, 18);
        uint8_t t39 = (uint8_t)t38;
        gm_b0_1 t40 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t35, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t41 = gm_l2;
        uint32_t t42 = gm_l3;
        uint32_t t43 = (uint32_t)(t42 & ((uint32_t)65535ULL));
        gm_closure t44 = t41;
        gm_node *ccx45 = t44.cx;
        gm_node cn46; { gm_node *f = gm_find(cx, 587034433); if (f) { cn46 = *f; cn46.next = ccx45; ccx45 = &cn46; } }
        void * t47 = t44.code;
        gm_b0_1 t48;
        if (GM_PTR_TAGGED(t47)) {
            ((void (*)(uint32_t))GM_PTR_UNTAG(t47))(t43);
        } else {
            t48 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t47)(t44.env, ccx45, NULL, t43);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t49 = gm_l0;
    int64_t t50 = GM_LD(int64_t, (((uint8_t *)t49) + 8));
    if (((int64_t)8LL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 310, 12);
    if (t50 == ((int64_t)(-9223372036854775807LL - 1)) && ((int64_t)8LL) == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srckkag3ue0m9in, 310, 12);
    int64_t t51 = (int64_t)(t50 / ((int64_t)8LL));
    if (!((int64_t)(t51) >= 0 && (int64_t)(t51) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 310, 11);
    uint32_t t52 = (uint32_t)t51;
    gm_l4 = t52;
    void * t53 = gm_l0;
    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t53) + 4));
    uint8_t t55 = ((t54 == ((uint8_t)29ULL)));
    if (t55) {
        void * t56 = F.l1;
        void * t57 = gm_l0;
        uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)t57) + 16));
        if (t58) {
            uint32_t t59 = gm_l4;
            uint32_t x62 = t59;
            uint32_t r60 = (uint32_t)(x62 - ((uint32_t)1ULL)); bool o61 = r60 > x62;
            if (o61) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 311, 58);
            uint32_t t63 = r60;
            if (!((uint64_t)(t63) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 311, 57);
            uint8_t t64 = (uint8_t)t63;
            uint8_t t65 = (uint8_t)(((uint8_t)128ULL) | t64);
            gm_l6 = t65;
        } else {
            gm_l6 = ((uint8_t)225ULL);
        }
        uint8_t t66 = gm_l6;
        gm_b0_1 t67 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t56, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint32_t t68 = gm_l4;
    uint8_t t69 = (t68 < ((uint32_t)64ULL));
    gm_f_insist_vokri9m(t69);
    void * t70 = gm_l0;
    uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)t70) + 4));
    uint8_t t72 = gm_f_is_xmm_00vtghg(t71);
    if (t72) {
        gm_closure t73 = gm_l2;
        void * t74 = gm_l0;
        uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)t74) + 16));
        if (t75) {
            gm_l7 = ((uint32_t)55296ULL);
        } else {
            gm_l7 = ((uint32_t)56320ULL);
        }
        uint32_t t76 = gm_l7;
        void * t77 = gm_l0;
        uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)t77) + 4));
        uint32_t t79 = gm_f_num_3pt3v6g(t78);
        uint32_t x82 = t79;
        uint32_t r80 = (uint32_t)(x82 - ((uint32_t)8ULL)); bool o81 = r80 > x82;
        if (o81) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 313, 68);
        uint32_t t83 = r80;
        unsigned __int128 n84 = (unsigned __int128)((uint64_t)6ULL);
        if (n84 >= 32) gm_trap_shift((uint64_t)n84, "u32", gm_srckkag3ue0m9in, 313, 64);
        uint32_t r85 = (uint32_t)((uint32_t)t83 << (int)n84);
        bool o86 = (uint32_t)(r85 >> (int)n84) != t83;
        if (o86) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 313, 64);
        uint32_t t87 = r85;
        uint32_t t88 = (uint32_t)(t76 | t87);
        uint32_t t89 = gm_l4;
        uint32_t t90 = (uint32_t)(t88 | t89);
        gm_closure t91 = t73;
        gm_node *ccx92 = t91.cx;
        gm_node cn93; { gm_node *f = gm_find(cx, 587034433); if (f) { cn93 = *f; cn93.next = ccx92; ccx92 = &cn93; } }
        void * t94 = t91.code;
        gm_b0_1 t95;
        if (GM_PTR_TAGGED(t94)) {
            ((void (*)(uint32_t))GM_PTR_UNTAG(t94))(t90);
        } else {
            t95 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t94)(t91.env, ccx92, NULL, t90);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        gm_closure t96 = gm_l2;
        void * t97 = gm_l0;
        uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t97) + 16));
        if (t98) {
            gm_l8 = ((uint32_t)51200ULL);
        } else {
            gm_l8 = ((uint32_t)53248ULL);
        }
        uint32_t t99 = gm_l8;
        void * t100 = gm_l0;
        uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)t100) + 4));
        uint8_t x104 = t101;
        uint8_t r102 = (uint8_t)(x104 - ((uint8_t)19ULL)); bool o103 = r102 > x104;
        if (o103) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 313, 143);
        uint8_t t105 = r102;
        uint32_t t106 = (uint32_t)t105;
        unsigned __int128 n107 = (unsigned __int128)((uint64_t)6ULL);
        if (n107 >= 32) gm_trap_shift((uint64_t)n107, "u32", gm_srckkag3ue0m9in, 313, 139);
        uint32_t r108 = (uint32_t)((uint32_t)t106 << (int)n107);
        bool o109 = (uint32_t)(r108 >> (int)n107) != t106;
        if (o109) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 313, 139);
        uint32_t t110 = r108;
        uint32_t t111 = (uint32_t)(t99 | t110);
        uint32_t t112 = gm_l4;
        uint32_t t113 = (uint32_t)(t111 | t112);
        gm_closure t114 = t96;
        gm_node *ccx115 = t114.cx;
        gm_node cn116; { gm_node *f = gm_find(cx, 587034433); if (f) { cn116 = *f; cn116.next = ccx115; ccx115 = &cn116; } }
        void * t117 = t114.code;
        gm_b0_1 t118;
        if (GM_PTR_TAGGED(t117)) {
            ((void (*)(uint32_t))GM_PTR_UNTAG(t117))(t113);
        } else {
            t118 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t117)(t114.env, ccx115, NULL, t113);
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_unwind_code_0kpk6o5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_unwind_code_0kpk6o5 F;
    void * gm_l0; /* u */
    gm_closure gm_l2; /* two */
    uint32_t gm_l3; /* n */
    uint32_t gm_l4; /* at */
    GM_STACK_CHECK(&F, 601u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint32_t gm_l7;
    uint32_t gm_l8;
    gm_closure t2 = ((gm_closure){(void *)gm_f_two_i2spdi3, (void *)&F.h, cx});
    gm_l2 = t2;
    void * t3 = gm_l0;
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)t3) + 4));
    uint8_t t5 = ((t4 == ((uint8_t)255ULL)));
    if (t5) {
        void * t6 = gm_l0;
        int64_t t7 = GM_LD(int64_t, (((uint8_t *)t6) + 8));
        if (((int64_t)16LL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 302, 15);
        if (t7 == ((int64_t)(-9223372036854775807LL - 1)) && ((int64_t)16LL) == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srckkag3ue0m9in, 302, 15);
        int64_t t8 = (int64_t)(t7 / ((int64_t)16LL));
        if (!((int64_t)(t8) >= 0 && (int64_t)(t8) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 302, 14);
        uint32_t t9 = (uint32_t)t8;
        gm_l3 = t9;
        void * t10 = gm_l0;
        int64_t t11 = GM_LD(int64_t, (((uint8_t *)t10) + 8));
        if (((int64_t)16LL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 303, 16);
        if (t11 == ((int64_t)(-9223372036854775807LL - 1)) && ((int64_t)16LL) == (int64_t)-1) gm_trap("integer overflow in `%`", gm_srckkag3ue0m9in, 303, 16);
        int64_t t12 = (int64_t)(t11 % ((int64_t)16LL));
        uint8_t t13 = ((t12 == ((int64_t)0LL)));
        if (t13) {
            uint32_t t14 = gm_l3;
            uint8_t t15 = (t14 < ((uint32_t)16777216ULL));
            gm_l5 = t15;
        } else {
            gm_l5 = ((uint8_t)0);
        }
        uint8_t t16 = gm_l5;
        gm_f_insist_vokri9m(t16);
        uint32_t t17 = gm_l3;
        uint8_t t18 = (t17 < ((uint32_t)32ULL));
        if (t18) {
            void * t19 = F.l1;
            uint32_t t20 = gm_l3;
            if (!((uint64_t)(t20) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 304, 39);
            uint8_t t21 = (uint8_t)t20;
            gm_b0_1 t22 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t19, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint32_t t23 = gm_l3;
        uint8_t t24 = (t23 < ((uint32_t)2048ULL));
        if (t24) {
            gm_closure t25 = gm_l2;
            uint32_t t26 = gm_l3;
            uint32_t t27 = (uint32_t)(((uint32_t)49152ULL) | t26);
            gm_closure t28 = t25;
            gm_node *ccx29 = t28.cx;
            gm_node cn30; { gm_node *f = gm_find(cx, 587034433); if (f) { cn30 = *f; cn30.next = ccx29; ccx29 = &cn30; } }
            void * t31 = t28.code;
            gm_b0_1 t32;
            if (GM_PTR_TAGGED(t31)) {
                ((void (*)(uint32_t))GM_PTR_UNTAG(t31))(t27);
            } else {
                t32 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t31)(t28.env, ccx29, NULL, t27);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t33 = F.l1;
        gm_b0_1 t34 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t33, ((uint8_t)224ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t35 = F.l1;
        uint32_t t36 = gm_l3;
        unsigned __int128 n37 = (unsigned __int128)((uint64_t)16ULL);
        if (n37 >= 32) gm_trap_shift((uint64_t)n37, "u32", gm_srckkag3ue0m9in, 307, 19);
        uint32_t t38 = (uint32_t)(t36 >> (int)n37);
        if (!((uint64_t)(t38) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 307, 18);
        uint8_t t39 = (uint8_t)t38;
        gm_b0_1 t40 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t35, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t41 = gm_l2;
        uint32_t t42 = gm_l3;
        uint32_t t43 = (uint32_t)(t42 & ((uint32_t)65535ULL));
        gm_closure t44 = t41;
        gm_node *ccx45 = t44.cx;
        gm_node cn46; { gm_node *f = gm_find(cx, 587034433); if (f) { cn46 = *f; cn46.next = ccx45; ccx45 = &cn46; } }
        void * t47 = t44.code;
        gm_b0_1 t48;
        if (GM_PTR_TAGGED(t47)) {
            ((void (*)(uint32_t))GM_PTR_UNTAG(t47))(t43);
        } else {
            t48 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t47)(t44.env, ccx45, NULL, t43);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t49 = gm_l0;
    int64_t t50 = GM_LD(int64_t, (((uint8_t *)t49) + 8));
    if (((int64_t)8LL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 310, 12);
    if (t50 == ((int64_t)(-9223372036854775807LL - 1)) && ((int64_t)8LL) == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srckkag3ue0m9in, 310, 12);
    int64_t t51 = (int64_t)(t50 / ((int64_t)8LL));
    if (!((int64_t)(t51) >= 0 && (int64_t)(t51) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 310, 11);
    uint32_t t52 = (uint32_t)t51;
    gm_l4 = t52;
    void * t53 = gm_l0;
    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t53) + 4));
    uint8_t t55 = ((t54 == ((uint8_t)29ULL)));
    if (t55) {
        void * t56 = F.l1;
        void * t57 = gm_l0;
        uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)t57) + 16));
        if (t58) {
            uint32_t t59 = gm_l4;
            uint32_t x62 = t59;
            uint32_t r60 = (uint32_t)(x62 - ((uint32_t)1ULL)); bool o61 = r60 > x62;
            if (o61) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 311, 58);
            uint32_t t63 = r60;
            if (!((uint64_t)(t63) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 311, 57);
            uint8_t t64 = (uint8_t)t63;
            uint8_t t65 = (uint8_t)(((uint8_t)128ULL) | t64);
            gm_l6 = t65;
        } else {
            gm_l6 = ((uint8_t)225ULL);
        }
        uint8_t t66 = gm_l6;
        gm_b0_1 t67 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t56, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint32_t t68 = gm_l4;
    uint8_t t69 = (t68 < ((uint32_t)64ULL));
    gm_f_insist_vokri9m(t69);
    void * t70 = gm_l0;
    uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)t70) + 4));
    uint8_t t72 = gm_f_is_xmm_00vtghg(t71);
    if (t72) {
        gm_closure t73 = gm_l2;
        void * t74 = gm_l0;
        uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)t74) + 16));
        if (t75) {
            gm_l7 = ((uint32_t)55296ULL);
        } else {
            gm_l7 = ((uint32_t)56320ULL);
        }
        uint32_t t76 = gm_l7;
        void * t77 = gm_l0;
        uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)t77) + 4));
        uint32_t t79 = gm_f_num_3pt3v6g(t78);
        uint32_t x82 = t79;
        uint32_t r80 = (uint32_t)(x82 - ((uint32_t)8ULL)); bool o81 = r80 > x82;
        if (o81) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 313, 68);
        uint32_t t83 = r80;
        unsigned __int128 n84 = (unsigned __int128)((uint64_t)6ULL);
        if (n84 >= 32) gm_trap_shift((uint64_t)n84, "u32", gm_srckkag3ue0m9in, 313, 64);
        uint32_t r85 = (uint32_t)((uint32_t)t83 << (int)n84);
        bool o86 = (uint32_t)(r85 >> (int)n84) != t83;
        if (o86) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 313, 64);
        uint32_t t87 = r85;
        uint32_t t88 = (uint32_t)(t76 | t87);
        uint32_t t89 = gm_l4;
        uint32_t t90 = (uint32_t)(t88 | t89);
        gm_closure t91 = t73;
        gm_node *ccx92 = t91.cx;
        gm_node cn93; { gm_node *f = gm_find(cx, 587034433); if (f) { cn93 = *f; cn93.next = ccx92; ccx92 = &cn93; } }
        void * t94 = t91.code;
        gm_b0_1 t95;
        if (GM_PTR_TAGGED(t94)) {
            ((void (*)(uint32_t))GM_PTR_UNTAG(t94))(t90);
        } else {
            t95 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t94)(t91.env, ccx92, NULL, t90);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        gm_closure t96 = gm_l2;
        void * t97 = gm_l0;
        uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t97) + 16));
        if (t98) {
            gm_l8 = ((uint32_t)51200ULL);
        } else {
            gm_l8 = ((uint32_t)53248ULL);
        }
        uint32_t t99 = gm_l8;
        void * t100 = gm_l0;
        uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)t100) + 4));
        uint8_t x104 = t101;
        uint8_t r102 = (uint8_t)(x104 - ((uint8_t)19ULL)); bool o103 = r102 > x104;
        if (o103) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 313, 143);
        uint8_t t105 = r102;
        uint32_t t106 = (uint32_t)t105;
        unsigned __int128 n107 = (unsigned __int128)((uint64_t)6ULL);
        if (n107 >= 32) gm_trap_shift((uint64_t)n107, "u32", gm_srckkag3ue0m9in, 313, 139);
        uint32_t r108 = (uint32_t)((uint32_t)t106 << (int)n107);
        bool o109 = (uint32_t)(r108 >> (int)n107) != t106;
        if (o109) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 313, 139);
        uint32_t t110 = r108;
        uint32_t t111 = (uint32_t)(t99 | t110);
        uint32_t t112 = gm_l4;
        uint32_t t113 = (uint32_t)(t111 | t112);
        gm_closure t114 = t96;
        gm_node *ccx115 = t114.cx;
        gm_node cn116; { gm_node *f = gm_find(cx, 587034433); if (f) { cn116 = *f; cn116.next = ccx115; ccx115 = &cn116; } }
        void * t117 = t114.code;
        gm_b0_1 t118;
        if (GM_PTR_TAGGED(t117)) {
            ((void (*)(uint32_t))GM_PTR_UNTAG(t117))(t113);
        } else {
            t118 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t117)(t114.env, ccx115, NULL, t113);
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_unwind_codes_fd7s2ql(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2) {
    struct gm_fr_unwind_codes_fd7s2ql F;
    uint8_t gm_l1; /* back */
    void * gm_l2; /* out */
    gm_closure gm_l3; /* idle */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* j */
    uint64_t gm_l7; /* k */
    uint32_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* <tmp> */
    GM_STACK_CHECK(&F, 371u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_closure t12 = ((gm_closure){(void *)gm_f_idle_reknk1l, (void *)&F.h, cx});
    gm_l3 = t12;
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
    gm_l4 = t13;
    {
        for (;;) {
            uint64_t t15 = gm_l5;
            uint64_t t16 = gm_l4;
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t18 = gm_l5;
                        gm_l6 = t18;
                        uint8_t t19 = gm_l1;
                        if (t19) {
                            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                            uint64_t x23 = t20;
                            uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
                            if (o22) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 287, 25);
                            uint64_t t24 = r21;
                            uint64_t t25 = gm_l6;
                            uint64_t x28 = t24;
                            uint64_t r26 = (uint64_t)(x28 - t25); bool o27 = r26 > x28;
                            if (o27) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 287, 25);
                            uint64_t t29 = r26;
                            gm_l7 = t29;
                        } else {
                            uint64_t t30 = gm_l6;
                            gm_l7 = t30;
                        }
                        uint8_t t31 = gm_l1;
                        if (t31) {
                            void * t32 = GM_LD(void *, ((uint8_t *)&F.l0));
                            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                            uint64_t t34 = gm_l7;
                            if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_srckkag3ue0m9in, 288, 32);
                            void * t35 = (void *)(((uint8_t *)t32) + (uintptr_t)t34 * 24);
                            void * t36 = gm_l2;
                            gm_b0_1 t37 = gm_f_unwind_code_0kpk6o5((void *)NULL, cx, NULL, t35, t36);
                            if (gm_unw.kind) {
                                goto gm_ll14;
                            }
                        }
                        gm_l9 = ((uint32_t)0ULL);
                        gm_closure t38 = gm_l3;
                        uint64_t t39 = gm_l7;
                        gm_closure t40 = t38;
                        gm_node *ccx41 = t40.cx;
                        void * t42 = t40.code;
                        uint32_t t43;
                        if (GM_PTR_TAGGED(t42)) {
                            t43 = ((uint32_t (*)(uint64_t))GM_PTR_UNTAG(t42))(t39);
                        } else {
                            t43 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint64_t))t42)(t40.env, ccx41, NULL, t39);
                        }
                        if (gm_unw.kind) {
                            goto gm_ll14;
                        }
                        gm_l8 = t43;
                        {
                            for (;;) {
                                uint32_t t45 = gm_l9;
                                uint32_t t46 = gm_l8;
                                uint8_t t47 = (t45 < t46);
                                if (!t47) {
                                    goto gm_lb6;
                                }
                                {
                                    {
                                        {
                                            void * t48 = gm_l2;
                                            gm_b0_1 t49 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t48, ((uint8_t)227ULL));
                                            if (gm_unw.kind) {
                                                goto gm_ll44;
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 289, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint32_t t50 = gm_l9;
                                uint32_t t51 = (uint32_t)((uint32_t)t50 + (uint32_t)((uint32_t)1ULL));
                                gm_l9 = t51;
                            }
                        }
                        goto gm_ls52;
gm_ll44:;
                        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) {
                        gm_unw.kind = GM_NONE; goto gm_lb6; }
                        if (gm_unw.kind == GM_CONTINUE) {
                        gm_unw.kind = GM_NONE; goto gm_lb8; }
                        }
                        goto gm_ll14;
gm_ls52:;
gm_lb6:;
                        uint8_t t53 = gm_l1;
                        uint8_t t54 = (uint8_t)!t53;
                        if (t54) {
                            void * t55 = GM_LD(void *, ((uint8_t *)&F.l0));
                            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                            uint64_t t57 = gm_l7;
                            if ((uintptr_t)t57 >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)t57, t56, gm_srckkag3ue0m9in, 290, 36);
                            void * t58 = (void *)(((uint8_t *)t55) + (uintptr_t)t57 * 24);
                            void * t59 = gm_l2;
                            gm_b0_1 t60 = gm_f_unwind_code_0kpk6o5((void *)NULL, cx, NULL, t58, t59);
                            if (gm_unw.kind) {
                                goto gm_ll14;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 286, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t61 = gm_l5;
            uint64_t t62 = (uint64_t)((uint64_t)t61 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t62;
        }
    }
    goto gm_ls63;
gm_ll14:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls63:;
gm_lb1:;
    void * t64 = gm_l2;
    gm_b0_1 t65 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t64, ((uint8_t)228ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_unwind_codes_fd7s2ql_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2) {
    struct gm_fr_unwind_codes_fd7s2ql F;
    uint8_t gm_l1; /* back */
    void * gm_l2; /* out */
    gm_closure gm_l3; /* idle */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* j */
    uint64_t gm_l7; /* k */
    uint32_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* <tmp> */
    GM_STACK_CHECK(&F, 371u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_closure t12 = ((gm_closure){(void *)gm_f_idle_reknk1l, (void *)&F.h, cx});
    gm_l3 = t12;
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
    gm_l4 = t13;
    {
        for (;;) {
            uint64_t t15 = gm_l5;
            uint64_t t16 = gm_l4;
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t18 = gm_l5;
                        gm_l6 = t18;
                        uint8_t t19 = gm_l1;
                        if (t19) {
                            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                            uint64_t x23 = t20;
                            uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
                            if (o22) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 287, 25);
                            uint64_t t24 = r21;
                            uint64_t t25 = gm_l6;
                            uint64_t x28 = t24;
                            uint64_t r26 = (uint64_t)(x28 - t25); bool o27 = r26 > x28;
                            if (o27) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 287, 25);
                            uint64_t t29 = r26;
                            gm_l7 = t29;
                        } else {
                            uint64_t t30 = gm_l6;
                            gm_l7 = t30;
                        }
                        uint8_t t31 = gm_l1;
                        if (t31) {
                            void * t32 = GM_LD(void *, ((uint8_t *)&F.l0));
                            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                            uint64_t t34 = gm_l7;
                            if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_srckkag3ue0m9in, 288, 32);
                            void * t35 = (void *)(((uint8_t *)t32) + (uintptr_t)t34 * 24);
                            void * t36 = gm_l2;
                            gm_b0_1 t37 = gm_f_unwind_code_0kpk6o5_sso7d0d((void *)NULL, cx, NULL, t35, t36);
                            if (gm_unw.kind) {
                                goto gm_ll14;
                            }
                        }
                        gm_l9 = ((uint32_t)0ULL);
                        gm_closure t38 = gm_l3;
                        uint64_t t39 = gm_l7;
                        gm_closure t40 = t38;
                        gm_node *ccx41 = t40.cx;
                        void * t42 = t40.code;
                        uint32_t t43;
                        if (GM_PTR_TAGGED(t42)) {
                            t43 = ((uint32_t (*)(uint64_t))GM_PTR_UNTAG(t42))(t39);
                        } else {
                            t43 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint64_t))t42)(t40.env, ccx41, NULL, t39);
                        }
                        if (gm_unw.kind) {
                            goto gm_ll14;
                        }
                        gm_l8 = t43;
                        {
                            for (;;) {
                                uint32_t t45 = gm_l9;
                                uint32_t t46 = gm_l8;
                                uint8_t t47 = (t45 < t46);
                                if (!t47) {
                                    goto gm_lb6;
                                }
                                {
                                    {
                                        {
                                            void * t48 = gm_l2;
                                            gm_b0_1 t49 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t48, ((uint8_t)227ULL));
                                            if (gm_unw.kind) {
                                                goto gm_ll44;
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 289, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint32_t t50 = gm_l9;
                                uint32_t t51 = (uint32_t)((uint32_t)t50 + (uint32_t)((uint32_t)1ULL));
                                gm_l9 = t51;
                            }
                        }
                        goto gm_ls52;
gm_ll44:;
                        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) {
                        gm_unw.kind = GM_NONE; goto gm_lb6; }
                        if (gm_unw.kind == GM_CONTINUE) {
                        gm_unw.kind = GM_NONE; goto gm_lb8; }
                        }
                        goto gm_ll14;
gm_ls52:;
gm_lb6:;
                        uint8_t t53 = gm_l1;
                        uint8_t t54 = (uint8_t)!t53;
                        if (t54) {
                            void * t55 = GM_LD(void *, ((uint8_t *)&F.l0));
                            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&F.l0) + 8));
                            uint64_t t57 = gm_l7;
                            if ((uintptr_t)t57 >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)t57, t56, gm_srckkag3ue0m9in, 290, 36);
                            void * t58 = (void *)(((uint8_t *)t55) + (uintptr_t)t57 * 24);
                            void * t59 = gm_l2;
                            gm_b0_1 t60 = gm_f_unwind_code_0kpk6o5_sso7d0d((void *)NULL, cx, NULL, t58, t59);
                            if (gm_unw.kind) {
                                goto gm_ll14;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 286, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t61 = gm_l5;
            uint64_t t62 = (uint64_t)((uint64_t)t61 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t62;
        }
    }
    goto gm_ls63;
gm_ll14:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls63:;
gm_lb1:;
    void * t64 = gm_l2;
    gm_b0_1 t65 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t64, ((uint8_t)228ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_write_coff_77euam4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_write_coff_77euam4 F;
    void * gm_l0; /* o */
    uint8_t gm_l1; /* arm */
    gm_b16_8 gm_l2; /* used */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tmmfvjso9i1fl gm_l8; /* r */
    gm_closure gm_l12; /* symbol */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* k */
    uint32_t gm_l17; /* count */
    gm_b16_8 gm_l18; /* index */
    gm_tqs5p4n2tq19v gm_l19; /* <tmp> */
    gm_t5liq177ejcou gm_l20; /* <tmp> */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint8_t gm_l23; /* global */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* s */
    gm_tb31k5l794t7p gm_l28; /* p */
    uint8_t gm_l29; /* plain */
    uint64_t gm_l31; /* symtab_at */
    uint64_t gm_l32; /* at */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* k */
    gm_b16_8 gm_l37; /* name */
    uint32_t gm_l38; /* flags */
    uint64_t gm_l39; /* n */
    uint8_t gm_l40; /* many */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* k */
    void * gm_l44; /* s */
    gm_b16_8 gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    gm_tmmfvjso9i1fl gm_l47; /* r */
    uint64_t gm_l48; /* at_ */
    uint32_t gm_l49; /* old */
    uint64_t gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    uint64_t gm_l52; /* j */
    uint64_t gm_l53; /* v */
    uint64_t gm_l54; /* <tmp> */
    uint64_t gm_l55; /* <tmp> */
    uint64_t gm_l56; /* j */
    gm_b16_8 gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    gm_tmmfvjso9i1fl gm_l59; /* r */
    uint64_t gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    uint64_t gm_l62; /* k */
    GM_STACK_CHECK(&F, 4342u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_td04ogqgmu5tk gm_l63;
    gm_b16_8 gm_l64;
    gm_thleed0bd45mn gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    gm_b16_8 gm_l68;
    uint64_t gm_l69;
    uint8_t gm_l70;
    uint64_t gm_l71;
    gm_td04ogqgmu5tk gm_l72;
    gm_tommf4j9upomc gm_l73;
    uint32_t gm_l74;
    gm_tommf4j9upomc gm_l75;
    uint64_t gm_l76;
    uint64_t gm_l77;
    uint64_t gm_l78;
    uint32_t gm_l79;
    uint64_t gm_l80;
    gm_tb31k5l794t7p gm_l81;
    uint32_t gm_l82;
    gm_tb31k5l794t7p gm_l83;
    {
        void * t64 = gm_l0;
        gm_t9qkh0rsooc8d t65 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t64));
        uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&t65) + 0));
        uint8_t t67 = (uint8_t)((t66 == ((uint8_t)1ULL)));
        gm_t9qkh0rsooc8d t68;
        GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)1ULL));
        gm_l1 = t67;
        uint8_t t69 = gm_l1;
        if (t69) {
            void * t70 = gm_l0;
            gm_b0_1 t71 = gm_f_write_unwind_a64_bmallpo((void *)NULL, cx, NULL, t70);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t72 = gm_l0;
            gm_b0_1 t73 = gm_f_write_unwind_ko9mdeg((void *)NULL, cx, NULL, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t74 = gm_l0;
        uint64_t t75 = GM_LD(uint64_t, ((((uint8_t *)t74) + 48) + 8));
        gm_b16_8 t76 = gm_f_make_fill_6j075c3((void *)NULL, cx, NULL, t75, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kc4vavs6ohl)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t76;
        void * t77 = gm_l0;
        gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)t77) + 8));
        gm_l3 = t78;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t80 = gm_l4;
                uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t82 = (t80 < t81);
                if (!t82) {
                    goto gm_lb1;
                }
                {
                    void * t83 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t85 = gm_l4;
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t83) + (uintptr_t)t85 * 112), 112);
                            gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 72));
                            gm_l6 = t86;
                            gm_l7 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t88 = gm_l7;
                                    uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                    uint8_t t90 = (t88 < t89);
                                    if (!t90) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t91 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t93 = gm_l7;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l8), (((uint8_t *)t91) + (uintptr_t)t93 * 32), 32);
                                                uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 16));
                                                uint8_t t95 = (uint8_t)!t94;
                                                if (t95) {
                                                    void * t96 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                    uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                    uint32_t t98 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
                                                    if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_srckkag3ue0m9in, 57, 62);
                                                    GM_ST(uint8_t, (((uint8_t *)t96) + (uintptr_t)t98 * 1), ((uint8_t)1));
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 57, 23);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t99 = gm_l7;
                                    uint64_t t100 = (uint64_t)((uint64_t)t99 + (uint64_t)((uint64_t)1ULL));
                                    gm_l7 = t100;
                                }
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 57, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t101 = gm_l4;
                uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t102;
            }
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t103;
        gm_f_list_uvfu1k1((void *)&t103, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t103;
        gm_trqfvmjtt4sij t104;
        gm_f_list_uvfu1k1((void *)&t104, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t104;
        gm_closure t105 = ((gm_closure){(void *)gm_f_put_name_u9qmkqu, (void *)&F.h, cx});
        F.l11 = t105;
        gm_closure t106 = ((gm_closure){(void *)gm_f_symbol_p0fcjdv, (void *)&F.h, cx});
        gm_l12 = t106;
        void * t107 = gm_l0;
        gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)t107) + 8));
        gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
        gm_l13 = t109;
        gm_l14 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t111 = gm_l14;
                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                uint8_t t113 = (t111 < t112);
                if (!t113) {
                    goto gm_lb11;
                }
                {
                    {
                        uint64_t t114 = gm_l14;
                        void * t115 = GM_LD(void *, ((uint8_t *)&gm_l13));
                        uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                        uint64_t t117 = gm_l14;
                        gm_tiut22mttpf1c t118 = GM_LD(gm_tiut22mttpf1c, (((uint8_t *)t115) + (uintptr_t)t117 * 112));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l63 + 0), t114);
                        GM_ST(gm_tiut22mttpf1c, ((uint8_t *)&gm_l63 + 8), t118);
                    }
                    {
                        {
                            uint64_t t119 = GM_LD(uint64_t, ((uint8_t *)&gm_l63));
                            gm_l15 = t119;
                            memmove(((uint8_t *)&F.l16), (((uint8_t *)&gm_l63) + 8), 112);
                            gm_closure t120 = gm_l12;
                            uint64_t t121 = gm_l15;
                            uint8_t t122 = (t121 < ((uint64_t)7ULL));
                            if (t122) {
                                uint64_t t123 = gm_l15;
                                gm_b16_8 t124 = GM_LD(gm_b16_8, (((uint8_t *)gm_cq0v3rhocjc) + (uintptr_t)t123 * 24));
                                gm_l64 = t124;
                            } else {
                                gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                gm_l64 = t125;
                            }
                            gm_b16_8 t126 = gm_l64;
                            uint64_t t127 = gm_l15;
                            if (!((uint64_t)(t127) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 87, 107);
                            uint32_t t128 = (uint32_t)t127;
                            gm_closure t129 = t120;
                            gm_node *ccx130 = t129.cx;
                            gm_node cn131; { gm_node *f = gm_find(cx, 587034433); if (f) { cn131 = *f; cn131.next = ccx130; ccx130 = &cn131; } }
                            void * t132 = t129.code;
                            gm_b0_1 t133;
                            if (GM_PTR_TAGGED(t132)) {
                                ((void (*)(gm_b16_8, uint64_t, uint32_t, uint8_t, uint8_t))GM_PTR_UNTAG(t132))(t126, ((uint64_t)0ULL), t128, ((uint8_t)0), ((uint8_t)3ULL));
                            } else {
                                t133 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t, uint32_t, uint8_t, uint8_t))t132)(t129.env, ccx130, NULL, t126, ((uint64_t)0ULL), t128, ((uint8_t)0), ((uint8_t)3ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll110;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 87, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t134 = gm_l14;
                uint64_t t135 = (uint64_t)((uint64_t)t134 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t135;
            }
        }
        goto gm_ls136;
gm_ll110:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb11; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb13; }
        }
        goto gm_lad;
gm_ls136:;
gm_lb11:;
        void * t137 = gm_l0;
        uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)t137) + 8) + 8));
        if (!((uint64_t)(t138) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 88, 14);
        uint32_t t139 = (uint32_t)t138;
        gm_l17 = t139;
        void * t140 = gm_l0;
        uint64_t t141 = GM_LD(uint64_t, ((((uint8_t *)t140) + 48) + 8));
        gm_b16_8 t142 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t141, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ki1rrjbgsve)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t142;
        gm_tqs5p4n2tq19v t143;
        GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t143 + 1), ((uint8_t)1));
        gm_l19 = t143;
    }
    {
        uint8_t t144 = GM_LD(uint8_t, ((uint8_t *)&gm_l19));
        uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 1));
        gm_t5liq177ejcou t146;
        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), t144);
        GM_ST(uint8_t, ((uint8_t *)&t146 + 1), t145);
        gm_l20 = t146;
        void * t147 = (void *)((uint8_t *)&gm_l20);
        uint64_t t148 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t149;
        GM_ST(void *, (uint8_t *)&t149, (void *)(((uint8_t *)t147 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(t148));
        gm_l21 = t149;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t151 = gm_l22;
                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t153 = (t151 < t152);
                if (!t153) {
                    goto gm_lb16;
                }
                {
                    void * t154 = GM_LD(void *, ((uint8_t *)&gm_l21));
                    uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                    uint64_t t156 = gm_l22;
                    {
                        {
                            uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)t154) + (uintptr_t)t156 * 1));
                            gm_l23 = t157;
                            void * t158 = gm_l0;
                            gm_b16_8 t159 = GM_LD(gm_b16_8, (((uint8_t *)t158) + 48));
                            gm_l24 = t159;
                            gm_l25 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t161 = gm_l25;
                                    uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                    uint8_t t163 = (t161 < t162);
                                    if (!t163) {
                                        goto gm_lb21;
                                    }
                                    {
                                        {
                                            uint64_t t164 = gm_l25;
                                            void * t165 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                            uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                            uint64_t t167 = gm_l25;
                                            gm_t72botj6mlufl t168 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t165) + (uintptr_t)t167 * 56));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l65 + 0), t164);
                                            GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l65 + 8), t168);
                                        }
                                        {
                                            {
                                                uint64_t t169 = GM_LD(uint64_t, ((uint8_t *)&gm_l65));
                                                gm_l26 = t169;
                                                memmove(((uint8_t *)&F.l27), (((uint8_t *)&gm_l65) + 8), 56);
                                                void * t170 = gm_l0;
                                                void * t171 = GM_LD(void *, (((uint8_t *)t170) + 64));
                                                uint64_t t172 = GM_LD(uint64_t, ((((uint8_t *)t170) + 64) + 8));
                                                uint64_t t173 = gm_l26;
                                                if ((uintptr_t)t173 >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)t173, t172, gm_srckkag3ue0m9in, 92, 18);
                                                gm_tb31k5l794t7p t174 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t171) + (uintptr_t)t173 * 16));
                                                gm_l28 = t174;
                                                uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 24));
                                                uint8_t t176 = gm_l23;
                                                uint8_t t177 = (!(t175 == t176));
                                                if (t177) {
                                                    goto gm_lb23;
                                                }
                                                uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&F.l27) + 8));
                                                uint8_t t179 = ((t178 == ((uint64_t)0ULL)));
                                                if (t179) {
                                                    gm_l66 = ((uint8_t)1);
                                                } else {
                                                    uint8_t t180 = gm_l23;
                                                    uint8_t t181 = (uint8_t)!t180;
                                                    if (t181) {
                                                        uint32_t t182 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                                        uint8_t t183 = (!(t182 == ((uint32_t)0ULL)));
                                                        gm_l67 = t183;
                                                    } else {
                                                        gm_l67 = ((uint8_t)0);
                                                    }
                                                    uint8_t t184 = gm_l67;
                                                    gm_l66 = t184;
                                                }
                                                uint8_t t185 = gm_l66;
                                                gm_l29 = t185;
                                                {
                                                    {
                                                        uint8_t t186 = gm_l29;
                                                        if (!t186) {
                                                            goto gm_lb27;
                                                        }
                                                        void * t187 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                        uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                        uint64_t t189 = gm_l26;
                                                        if ((uintptr_t)t189 >= (uintptr_t)(t188)) gm_trap_index((uintptr_t)t189, t188, gm_srckkag3ue0m9in, 95, 30);
                                                        uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)t187) + (uintptr_t)t189 * 1));
                                                        uint8_t t191 = (uint8_t)!t190;
                                                        if (!t191) {
                                                            goto gm_lb27;
                                                        }
                                                        goto gm_lb23;
                                                    }
gm_lb27:;
                                                }
gm_lb26:;
                                                gm_closure t192 = gm_l12;
                                                uint8_t t193 = gm_l29;
                                                if (t193) {
                                                    gm_b16_8 t194;
                                                    GM_ST(void *, (uint8_t *)&t194, (void *)(gm_sslmdkmlcp6gf));
                                                    GM_ST(uintptr_t, (uint8_t *)&t194 + 8, (uintptr_t)(2));
                                                    gm_l68 = t194;
                                                } else {
                                                    gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
                                                    gm_l68 = t195;
                                                }
                                                gm_b16_8 t196 = gm_l68;
                                                uint32_t t197 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                                uint8_t t198 = ((t197 == ((uint32_t)4294967295ULL)));
                                                if (t198) {
                                                    gm_l69 = ((uint64_t)0ULL);
                                                } else {
                                                    uint64_t t199 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                    gm_l69 = t199;
                                                }
                                                uint64_t t200 = gm_l69;
                                                uint32_t t201 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                                uint32_t t202 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                                uint8_t t203 = ((t202 == ((uint32_t)0ULL)));
                                                uint8_t t204 = gm_l23;
                                                if (t204) {
                                                    gm_l70 = ((uint8_t)2ULL);
                                                } else {
                                                    gm_l70 = ((uint8_t)3ULL);
                                                }
                                                uint8_t t205 = gm_l70;
                                                gm_closure t206 = t192;
                                                gm_node *ccx207 = t206.cx;
                                                gm_node cn208; { gm_node *f = gm_find(cx, 587034433); if (f) { cn208 = *f; cn208.next = ccx207; ccx207 = &cn208; } }
                                                void * t209 = t206.code;
                                                gm_b0_1 t210;
                                                if (GM_PTR_TAGGED(t209)) {
                                                    ((void (*)(gm_b16_8, uint64_t, uint32_t, uint8_t, uint8_t))GM_PTR_UNTAG(t209))(t196, t200, t201, t203, t205);
                                                } else {
                                                    t210 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t, uint32_t, uint8_t, uint8_t))t209)(t206.env, ccx207, NULL, t196, t200, t201, t203, t205);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll160;
                                                }
                                                void * t211 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                                uint64_t t212 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                uint64_t t213 = gm_l26;
                                                if ((uintptr_t)t213 >= (uintptr_t)(t212)) gm_trap_index((uintptr_t)t213, t212, gm_srckkag3ue0m9in, 97, 13);
                                                uint32_t t214 = gm_l17;
                                                GM_ST(uint32_t, (((uint8_t *)t211) + (uintptr_t)t213 * 4), t214);
                                                uint32_t t215 = gm_l17;
                                                uint32_t r216; bool o217 = __builtin_add_overflow(t215, ((uint32_t)1ULL), &r216);
                                                if (o217) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 98, 13);
                                                uint32_t t218 = r216;
                                                gm_l17 = t218;
                                                goto gm_lb24;
                                            }
gm_lb25:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 91, 9);
                                        }
gm_lb24:;
                                    }
gm_lb23:;
                                    uint64_t t219 = gm_l25;
                                    uint64_t t220 = (uint64_t)((uint64_t)t219 + (uint64_t)((uint64_t)1ULL));
                                    gm_l25 = t220;
                                }
                            }
                            goto gm_ls221;
gm_ll160:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb21; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                            }
                            goto gm_ll150;
gm_ls221:;
gm_lb21:;
                            goto gm_lb19;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 90, 5);
                    }
gm_lb19:;
                }
gm_lb18:;
                uint64_t t222 = gm_l22;
                uint64_t t223 = (uint64_t)((uint64_t)t222 + (uint64_t)((uint64_t)1ULL));
                gm_l22 = t223;
            }
        }
        goto gm_ls224;
gm_ll150:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls224:;
gm_lb16:;
    }
    {
        gm_trqfvmjtt4sij t225;
        gm_f_list_uvfu1k1((void *)&t225, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l30 = t225;
        void * t226 = (void *)((uint8_t *)&F.l30);
        uint8_t t227 = gm_l1;
        if (t227) {
            gm_l71 = ((uint64_t)43620ULL);
        } else {
            gm_l71 = ((uint64_t)34404ULL);
        }
        uint64_t t228 = gm_l71;
        gm_b0_1 t229 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t226, t228, ((uint64_t)2ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t230 = (void *)((uint8_t *)&F.l30);
        void * t231 = gm_l0;
        uint64_t t232 = GM_LD(uint64_t, ((((uint8_t *)t231) + 8) + 8));
        uint64_t t233 = (uint64_t)t232;
        gm_b0_1 t234 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t230, t233, ((uint64_t)2ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t235 = (void *)((uint8_t *)&F.l30);
        gm_b0_1 t236 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t235, ((uint64_t)0ULL), ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)&F.l30) + 8));
        gm_l31 = t237;
        void * t238 = (void *)((uint8_t *)&F.l30);
        gm_b0_1 t239 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t238, ((uint64_t)0ULL), ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t240 = (void *)((uint8_t *)&F.l30);
        uint32_t t241 = gm_l17;
        uint64_t t242 = (uint64_t)t241;
        gm_b0_1 t243 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t240, t242, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t244 = (void *)((uint8_t *)&F.l30);
        gm_b0_1 t245 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t244, ((uint64_t)0ULL), ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t246 = gm_l0;
        uint64_t t247 = GM_LD(uint64_t, ((((uint8_t *)t246) + 8) + 8));
        uint64_t r248; bool o249 = __builtin_mul_overflow(((uint64_t)40ULL), t247, &r248);
        if (o249) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 109, 20);
        uint64_t t250 = r248;
        uint64_t r251; bool o252 = __builtin_add_overflow(((uint64_t)20ULL), t250, &r251);
        if (o252) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 109, 15);
        uint64_t t253 = r251;
        uint64_t t254 = (uint64_t)t253;
        gm_l32 = t254;
        void * t255 = gm_l0;
        gm_b16_8 t256 = GM_LD(gm_b16_8, (((uint8_t *)t255) + 8));
        gm_b16_8 t257 = GM_LD(gm_b16_8, ((uint8_t *)&t256));
        gm_l33 = t257;
        gm_l34 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t259 = gm_l34;
                uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                uint8_t t261 = (t259 < t260);
                if (!t261) {
                    goto gm_lb28;
                }
                {
                    {
                        uint64_t t262 = gm_l34;
                        void * t263 = GM_LD(void *, ((uint8_t *)&gm_l33));
                        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint64_t t265 = gm_l34;
                        gm_tiut22mttpf1c t266 = GM_LD(gm_tiut22mttpf1c, (((uint8_t *)t263) + (uintptr_t)t265 * 112));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l72 + 0), t262);
                        GM_ST(gm_tiut22mttpf1c, ((uint8_t *)&gm_l72 + 8), t266);
                    }
                    {
                        {
                            uint64_t t267 = GM_LD(uint64_t, ((uint8_t *)&gm_l72));
                            gm_l35 = t267;
                            {
                                memmove(((uint8_t *)&F.l36), (((uint8_t *)&gm_l72) + 8), 112);
                            }
                            uint64_t t268 = gm_l35;
                            uint8_t t269 = (t268 < ((uint64_t)7ULL));
                            if (t269) {
                                uint64_t t270 = gm_l35;
                                memmove(((uint8_t *)&gm_l73), (((uint8_t *)gm_cq0v3rhocjc) + (uintptr_t)t270 * 24), 24);
                            } else {
                                gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                                gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                                gm_b16_8 t273;
                                GM_ST(void *, (uint8_t *)&t273, (void *)(gm_shptrfbv5pcir));
                                GM_ST(uintptr_t, (uint8_t *)&t273 + 8, (uintptr_t)(6));
                                gm_b16_8 t274;
                                GM_ST(void *, (uint8_t *)&t274, (void *)(gm_sfp4ra128ubb3));
                                GM_ST(uintptr_t, (uint8_t *)&t274 + 8, (uintptr_t)(6));
                                gm_t6j6smj7qoctu t275;
                                GM_ST(gm_b16_8, ((uint8_t *)&t275 + 0), t273);
                                GM_ST(gm_b16_8, ((uint8_t *)&t275 + 16), t274);
                                uint8_t t276 = 0;
                                if (gm_eq0iqiubfm7e(((uint8_t *)&t275) + 0, ((uint8_t *)&t272))) t276 = 1;
                                if (gm_eq0iqiubfm7e(((uint8_t *)&t275) + 16, ((uint8_t *)&t272))) t276 = 1;
                                uint8_t t277 = (uint8_t)(t276);
                                if (t277) {
                                    gm_l74 = ((uint32_t)1073741888ULL);
                                } else {
                                    gm_l74 = ((uint32_t)1107296320ULL);
                                }
                                uint32_t t278 = gm_l74;
                                GM_ST(uint32_t, (uint8_t *)&gm_l73 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l73 + 0), t271);
                                GM_ST(uint32_t, ((uint8_t *)&gm_l73 + 16), t278);
                            }
                            {
                                memmove(((uint8_t *)&gm_l75), ((uint8_t *)&gm_l73), 24);
                            }
                            gm_b16_8 t279 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l75));
                            gm_l37 = t279;
                            uint32_t t280 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 16));
                            gm_l38 = t280;
                            uint64_t t281 = GM_LD(uint64_t, ((((uint8_t *)&F.l36) + 72) + 8));
                            gm_l39 = t281;
                            gm_closure t282 = F.l11;
                            void * t283 = (void *)((uint8_t *)&F.l30);
                            gm_b16_8 t284 = gm_l37;
                            gm_closure t285 = t282;
                            gm_node *ccx286 = t285.cx;
                            gm_node cn287; { gm_node *f = gm_find(cx, 587034433); if (f) { cn287 = *f; cn287.next = ccx286; ccx286 = &cn287; } }
                            void * t288 = t285.code;
                            gm_b0_1 t289;
                            if (GM_PTR_TAGGED(t288)) {
                                ((void (*)(void *, gm_b16_8, uint8_t))GM_PTR_UNTAG(t288))(t283, t284, ((uint8_t)1));
                            } else {
                                t289 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *, gm_b16_8, uint8_t))t288)(t285.env, ccx286, NULL, t283, t284, ((uint8_t)1));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            void * t290 = (void *)((uint8_t *)&F.l30);
                            gm_b0_1 t291 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t290, ((uint64_t)0ULL), ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            void * t292 = (void *)((uint8_t *)&F.l30);
                            uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&F.l36) + 56));
                            uint64_t t294 = GM_LD(uint64_t, ((((uint8_t *)&F.l36) + 16) + 8));
                            uint64_t t295 = (uint64_t)t294;
                            uint64_t t296 = (t293 > t295 ? t293 : t295);
                            gm_b0_1 t297 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t292, t296, ((uint64_t)4ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            void * t298 = (void *)((uint8_t *)&F.l30);
                            uint64_t t299 = GM_LD(uint64_t, ((((uint8_t *)&F.l36) + 16) + 8));
                            uint8_t t300 = ((t299 == ((uint64_t)0ULL)));
                            if (t300) {
                                gm_l76 = ((uint64_t)0ULL);
                            } else {
                                uint64_t t301 = gm_l32;
                                gm_l76 = t301;
                            }
                            uint64_t t302 = gm_l76;
                            gm_b0_1 t303 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t298, t302, ((uint64_t)4ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            uint64_t t304 = gm_l32;
                            uint64_t t305 = GM_LD(uint64_t, ((((uint8_t *)&F.l36) + 16) + 8));
                            uint64_t t306 = (uint64_t)t305;
                            uint64_t r307; bool o308 = __builtin_add_overflow(t304, t306, &r307);
                            if (o308) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 117, 9);
                            uint64_t t309 = r307;
                            gm_l32 = t309;
                            void * t310 = (void *)((uint8_t *)&F.l30);
                            uint64_t t311 = gm_l39;
                            uint8_t t312 = ((t311 == ((uint64_t)0ULL)));
                            if (t312) {
                                gm_l77 = ((uint64_t)0ULL);
                            } else {
                                uint64_t t313 = gm_l32;
                                gm_l77 = t313;
                            }
                            uint64_t t314 = gm_l77;
                            gm_b0_1 t315 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t310, t314, ((uint64_t)4ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            void * t316 = (void *)((uint8_t *)&F.l30);
                            gm_b0_1 t317 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t316, ((uint64_t)0ULL), ((uint64_t)4ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            uint64_t t318 = gm_l39;
                            uint8_t t319 = (t318 >= ((uint64_t)65535ULL));
                            gm_l40 = t319;
                            void * t320 = (void *)((uint8_t *)&F.l30);
                            uint8_t t321 = gm_l40;
                            if (t321) {
                                gm_l78 = ((uint64_t)65535ULL);
                            } else {
                                uint64_t t322 = gm_l39;
                                uint64_t t323 = (uint64_t)t322;
                                gm_l78 = t323;
                            }
                            uint64_t t324 = gm_l78;
                            gm_b0_1 t325 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t320, t324, ((uint64_t)2ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            void * t326 = (void *)((uint8_t *)&F.l30);
                            gm_b0_1 t327 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t326, ((uint64_t)0ULL), ((uint64_t)2ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            void * t328 = (void *)((uint8_t *)&F.l30);
                            uint32_t t329 = gm_l38;
                            uint64_t t330 = GM_LD(uint64_t, (((uint8_t *)&F.l36) + 64));
                            uint64_t t331 = (t330 < ((uint64_t)8192ULL) ? t330 : ((uint64_t)8192ULL));
                            uint32_t t332 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t331) & (((unsigned __int128)1 << 64) - 1)), 64);
                            uint32_t t333 = (uint32_t)t332;
                            uint32_t r334; bool o335 = __builtin_add_overflow(t333, ((uint32_t)1ULL), &r334);
                            if (o335) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 124, 36);
                            uint32_t t336 = r334;
                            unsigned __int128 n337 = (unsigned __int128)((uint64_t)20ULL);
                            if (n337 >= 32) gm_trap_shift((uint64_t)n337, "u32", gm_srckkag3ue0m9in, 124, 35);
                            uint32_t r338 = (uint32_t)((uint32_t)t336 << (int)n337);
                            bool o339 = (uint32_t)(r338 >> (int)n337) != t336;
                            if (o339) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 124, 35);
                            uint32_t t340 = r338;
                            uint32_t t341 = (uint32_t)(t329 | t340);
                            uint8_t t342 = gm_l40;
                            if (t342) {
                                gm_l79 = ((uint32_t)16777216ULL);
                            } else {
                                gm_l79 = ((uint32_t)0ULL);
                            }
                            uint32_t t343 = gm_l79;
                            uint32_t t344 = (uint32_t)(t341 | t343);
                            uint64_t t345 = (uint64_t)t344;
                            gm_b0_1 t346 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t328, t345, ((uint64_t)4ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            uint64_t t347 = gm_l32;
                            uint64_t t348 = gm_l39;
                            uint8_t t349 = gm_l40;
                            if (t349) {
                                gm_l80 = ((uint64_t)1ULL);
                            } else {
                                gm_l80 = ((uint64_t)0ULL);
                            }
                            uint64_t t350 = gm_l80;
                            uint64_t r351; bool o352 = __builtin_add_overflow(t348, t350, &r351);
                            if (o352) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 125, 19);
                            uint64_t t353 = r351;
                            uint64_t t354 = (uint64_t)t353;
                            uint64_t r355; bool o356 = __builtin_mul_overflow(t354, ((uint64_t)10ULL), &r355);
                            if (o356) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 125, 15);
                            uint64_t t357 = r355;
                            uint64_t r358; bool o359 = __builtin_add_overflow(t347, t357, &r358);
                            if (o359) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 125, 9);
                            uint64_t t360 = r358;
                            gm_l32 = t360;
                            goto gm_lb31;
                        }
gm_lb32:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 110, 5);
                    }
gm_lb31:;
                }
gm_lb30:;
                uint64_t t361 = gm_l34;
                uint64_t t362 = (uint64_t)((uint64_t)t361 + (uint64_t)((uint64_t)1ULL));
                gm_l34 = t362;
            }
        }
        goto gm_ls363;
gm_ll258:;
        if (gm_unw.frame == &F.h && gm_unw.label == 5) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb28; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb30; }
        }
        goto gm_lad;
gm_ls363:;
gm_lb28:;
    }
    {
        gm_l42 = ((uint64_t)0ULL);
        void * t364 = gm_l0;
        uint64_t t365 = GM_LD(uint64_t, ((((uint8_t *)t364) + 8) + 8));
        gm_l41 = t365;
        {
            for (;;) {
                uint64_t t367 = gm_l42;
                uint64_t t368 = gm_l41;
                uint8_t t369 = (t367 < t368);
                if (!t369) {
                    goto gm_lb33;
                }
                {
                    {
                        {
                            uint64_t t370 = gm_l42;
                            gm_l43 = t370;
                            void * t371 = gm_l0;
                            void * t372 = GM_LD(void *, (((uint8_t *)t371) + 8));
                            uint64_t t373 = GM_LD(uint64_t, ((((uint8_t *)t371) + 8) + 8));
                            uint64_t t374 = gm_l43;
                            if ((uintptr_t)t374 >= (uintptr_t)(t373)) gm_trap_index((uintptr_t)t374, t373, gm_srckkag3ue0m9in, 128, 15);
                            void * t375 = (void *)(((uint8_t *)t372) + (uintptr_t)t374 * 112);
                            gm_l44 = t375;
                            void * t376 = gm_l44;
                            gm_b16_8 t377 = GM_LD(gm_b16_8, (((uint8_t *)t376) + 72));
                            gm_l45 = t377;
                            gm_l46 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t379 = gm_l46;
                                    uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                    uint8_t t381 = (t379 < t380);
                                    if (!t381) {
                                        goto gm_lb38;
                                    }
                                    {
                                        void * t382 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                        uint64_t t383 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                        uint64_t t384 = gm_l46;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l47), (((uint8_t *)t382) + (uintptr_t)t384 * 32), 32);
                                                uint64_t t385 = GM_LD(uint64_t, ((uint8_t *)&gm_l47));
                                                uint64_t t386 = (uint64_t)t385;
                                                gm_l48 = t386;
                                                gm_l49 = ((uint32_t)0ULL);
                                                gm_l51 = ((uint64_t)0ULL);
                                                gm_l50 = ((uint64_t)4ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t388 = gm_l51;
                                                        uint64_t t389 = gm_l50;
                                                        uint8_t t390 = (t388 < t389);
                                                        if (!t390) {
                                                            goto gm_lb43;
                                                        }
                                                        {
                                                            {
                                                                {
                                                                    uint64_t t391 = gm_l51;
                                                                    gm_l52 = t391;
                                                                    uint32_t t392 = gm_l49;
                                                                    void * t393 = gm_l44;
                                                                    void * t394 = GM_LD(void *, (((uint8_t *)t393) + 16));
                                                                    uint64_t t395 = GM_LD(uint64_t, ((((uint8_t *)t393) + 16) + 8));
                                                                    uint64_t t396 = gm_l48;
                                                                    uint64_t t397 = gm_l52;
                                                                    uint64_t r398; bool o399 = __builtin_add_overflow(t396, t397, &r398);
                                                                    if (o399) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 133, 48);
                                                                    uint64_t t400 = r398;
                                                                    if ((uintptr_t)t400 >= (uintptr_t)(t395)) gm_trap_index((uintptr_t)t400, t395, gm_srckkag3ue0m9in, 133, 40);
                                                                    uint8_t t401 = GM_LD(uint8_t, (((uint8_t *)t394) + (uintptr_t)t400 * 1));
                                                                    uint32_t t402 = (uint32_t)t401;
                                                                    uint64_t t403 = gm_l52;
                                                                    if (!((uint64_t)(t403) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 133, 65);
                                                                    uint32_t t404 = (uint32_t)t403;
                                                                    uint32_t r405; bool o406 = __builtin_mul_overflow(t404, ((uint32_t)8ULL), &r405);
                                                                    if (o406) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 133, 65);
                                                                    uint32_t t407 = r405;
                                                                    unsigned __int128 n408 = (unsigned __int128)t407;
                                                                    if (n408 >= 32) gm_trap_shift((uint64_t)n408, "u32", gm_srckkag3ue0m9in, 133, 36);
                                                                    uint32_t r409 = (uint32_t)((uint32_t)t402 << (int)n408);
                                                                    bool o410 = (uint32_t)(r409 >> (int)n408) != t402;
                                                                    if (o410) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 133, 36);
                                                                    uint32_t t411 = r409;
                                                                    uint32_t t412 = (uint32_t)(t392 | t411);
                                                                    gm_l49 = t412;
                                                                    goto gm_lb46;
                                                                }
gm_lb47:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 133, 13);
                                                            }
gm_lb46:;
                                                        }
gm_lb45:;
                                                        uint64_t t413 = gm_l51;
                                                        uint64_t t414 = (uint64_t)((uint64_t)t413 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l51 = t414;
                                                    }
                                                }
gm_lb43:;
                                                void * t415 = (void *)((uint8_t *)&gm_l47);
                                                uint32_t t416 = gm_l49;
                                                uint64_t t417 = gm_f_coff_place_pc18ro6(t415, t416);
                                                gm_l53 = t417;
                                                gm_l55 = ((uint64_t)0ULL);
                                                gm_t9qkh0rsooc8d t418 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l47) + 8));
                                                void * t419 = gm_l0;
                                                gm_t9qkh0rsooc8d t420 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t419));
                                                gm_tb31k5l794t7p t421 = gm_f_coff_reloc_5e1pgnh(t418, t420);
                                                gm_l81 = t421;
                                                uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)&gm_l81) + 8));
                                                gm_l54 = t422;
                                                {
                                                    for (;;) {
                                                        uint64_t t424 = gm_l55;
                                                        uint64_t t425 = gm_l54;
                                                        uint8_t t426 = (t424 < t425);
                                                        if (!t426) {
                                                            goto gm_lb48;
                                                        }
                                                        {
                                                            {
                                                                {
                                                                    uint64_t t427 = gm_l55;
                                                                    gm_l56 = t427;
                                                                    void * t428 = gm_l44;
                                                                    void * t429 = GM_LD(void *, (((uint8_t *)t428) + 16));
                                                                    uint64_t t430 = GM_LD(uint64_t, ((((uint8_t *)t428) + 16) + 8));
                                                                    uint64_t t431 = gm_l48;
                                                                    uint64_t t432 = gm_l56;
                                                                    uint64_t r433; bool o434 = __builtin_add_overflow(t431, t432, &r433);
                                                                    if (o434) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 135, 64);
                                                                    uint64_t t435 = r433;
                                                                    if ((uintptr_t)t435 >= (uintptr_t)(t430)) gm_trap_index((uintptr_t)t435, t430, gm_srckkag3ue0m9in, 135, 56);
                                                                    uint64_t t436 = gm_l53;
                                                                    uint64_t t437 = gm_l56;
                                                                    uint64_t r438; bool o439 = __builtin_mul_overflow(((uint64_t)8ULL), t437, &r438);
                                                                    if (o439) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 135, 85);
                                                                    uint64_t t440 = r438;
                                                                    uint64_t t441 = (uint64_t)t440;
                                                                    unsigned __int128 n442 = (unsigned __int128)t441;
                                                                    if (n442 >= 64) gm_trap_shift((uint64_t)n442, "u64", gm_srckkag3ue0m9in, 135, 76);
                                                                    uint64_t t443 = (uint64_t)(t436 >> (int)n442);
                                                                    uint8_t t444 = (uint8_t)t443;
                                                                    GM_ST(uint8_t, (((uint8_t *)t429) + (uintptr_t)t435 * 1), t444);
                                                                    goto gm_lb51;
                                                                }
gm_lb52:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 135, 13);
                                                            }
gm_lb51:;
                                                        }
gm_lb50:;
                                                        uint64_t t445 = gm_l55;
                                                        uint64_t t446 = (uint64_t)((uint64_t)t445 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l55 = t446;
                                                    }
                                                }
gm_lb48:;
                                                goto gm_lb41;
                                            }
gm_lb42:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 130, 9);
                                        }
gm_lb41:;
                                    }
gm_lb40:;
                                    uint64_t t447 = gm_l46;
                                    uint64_t t448 = (uint64_t)((uint64_t)t447 + (uint64_t)((uint64_t)1ULL));
                                    gm_l46 = t448;
                                }
                            }
gm_lb38:;
                            void * t449 = (void *)((uint8_t *)&F.l30);
                            void * t450 = gm_l44;
                            gm_b16_8 t451 = GM_LD(gm_b16_8, (((uint8_t *)t450) + 16));
                            gm_b16_8 t452 = GM_LD(gm_b16_8, ((uint8_t *)&t451));
                            gm_b0_1 t453 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t449, t452);
                            if (gm_unw.kind) {
                                goto gm_ll366;
                            }
                            void * t454 = gm_l44;
                            uint64_t t455 = GM_LD(uint64_t, ((((uint8_t *)t454) + 72) + 8));
                            uint8_t t456 = (t455 >= ((uint64_t)65535ULL));
                            if (t456) {
                                void * t457 = (void *)((uint8_t *)&F.l30);
                                void * t458 = gm_l44;
                                uint64_t t459 = GM_LD(uint64_t, ((((uint8_t *)t458) + 72) + 8));
                                uint64_t r460; bool o461 = __builtin_add_overflow(t459, ((uint64_t)1ULL), &r460);
                                if (o461) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 139, 31);
                                uint64_t t462 = r460;
                                uint64_t t463 = (uint64_t)t462;
                                gm_b0_1 t464 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t457, t463, ((uint64_t)4ULL));
                                if (gm_unw.kind) {
                                    goto gm_ll366;
                                }
                                void * t465 = (void *)((uint8_t *)&F.l30);
                                gm_b0_1 t466 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t465, ((uint64_t)0ULL), ((uint64_t)6ULL));
                                if (gm_unw.kind) {
                                    goto gm_ll366;
                                }
                            }
                            void * t467 = gm_l44;
                            gm_b16_8 t468 = GM_LD(gm_b16_8, (((uint8_t *)t467) + 72));
                            gm_l57 = t468;
                            gm_l58 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t470 = gm_l58;
                                    uint64_t t471 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                                    uint8_t t472 = (t470 < t471);
                                    if (!t472) {
                                        goto gm_lb53;
                                    }
                                    {
                                        void * t473 = GM_LD(void *, ((uint8_t *)&gm_l57));
                                        uint64_t t474 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                                        uint64_t t475 = gm_l58;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l59), (((uint8_t *)t473) + (uintptr_t)t475 * 32), 32);
                                                void * t476 = (void *)((uint8_t *)&F.l30);
                                                uint64_t t477 = GM_LD(uint64_t, ((uint8_t *)&gm_l59));
                                                gm_b0_1 t478 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t476, t477, ((uint64_t)4ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll469;
                                                }
                                                void * t479 = (void *)((uint8_t *)&F.l30);
                                                uint8_t t480 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 16));
                                                if (t480) {
                                                    uint32_t t481 = GM_LD(uint32_t, (((uint8_t *)&gm_l59) + 12));
                                                    gm_l82 = t481;
                                                } else {
                                                    void * t482 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                                    uint64_t t483 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                    uint32_t t484 = GM_LD(uint32_t, (((uint8_t *)&gm_l59) + 12));
                                                    if ((uintptr_t)t484 >= (uintptr_t)(t483)) gm_trap_index((uintptr_t)t484, t483, gm_srckkag3ue0m9in, 144, 58);
                                                    uint32_t t485 = GM_LD(uint32_t, (((uint8_t *)t482) + (uintptr_t)t484 * 4));
                                                    gm_l82 = t485;
                                                }
                                                uint32_t t486 = gm_l82;
                                                uint64_t t487 = (uint64_t)t486;
                                                gm_b0_1 t488 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t479, t487, ((uint64_t)4ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll469;
                                                }
                                                void * t489 = (void *)((uint8_t *)&F.l30);
                                                gm_t9qkh0rsooc8d t490 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l59) + 8));
                                                void * t491 = gm_l0;
                                                gm_t9qkh0rsooc8d t492 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t491));
                                                gm_tb31k5l794t7p t493 = gm_f_coff_reloc_5e1pgnh(t490, t492);
                                                gm_l83 = t493;
                                                uint32_t t494 = GM_LD(uint32_t, ((uint8_t *)&gm_l83));
                                                uint64_t t495 = (uint64_t)t494;
                                                gm_b0_1 t496 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t489, t495, ((uint64_t)2ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll469;
                                                }
                                                goto gm_lb56;
                                            }
gm_lb57:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 142, 9);
                                        }
gm_lb56:;
                                    }
gm_lb55:;
                                    uint64_t t497 = gm_l58;
                                    uint64_t t498 = (uint64_t)((uint64_t)t497 + (uint64_t)((uint64_t)1ULL));
                                    gm_l58 = t498;
                                }
                            }
                            goto gm_ls499;
gm_ll469:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 10) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb53; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb55; }
                            }
                            goto gm_ll366;
gm_ls499:;
gm_lb53:;
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 127, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t500 = gm_l42;
                uint64_t t501 = (uint64_t)((uint64_t)t500 + (uint64_t)((uint64_t)1ULL));
                gm_l42 = t501;
            }
        }
        goto gm_ls502;
gm_ll366:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb33; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb35; }
        }
        goto gm_lad;
gm_ls502:;
gm_lb33:;
    }
    {
        gm_l61 = ((uint64_t)0ULL);
        gm_l60 = ((uint64_t)4ULL);
        {
            for (;;) {
                uint64_t t504 = gm_l61;
                uint64_t t505 = gm_l60;
                uint8_t t506 = (t504 < t505);
                if (!t506) {
                    goto gm_lb58;
                }
                {
                    {
                        {
                            uint64_t t507 = gm_l61;
                            gm_l62 = t507;
                            void * t508 = GM_LD(void *, ((uint8_t *)&F.l30));
                            uint64_t t509 = GM_LD(uint64_t, (((uint8_t *)&F.l30) + 8));
                            uint64_t t510 = gm_l31;
                            uint64_t t511 = gm_l62;
                            uint64_t r512; bool o513 = __builtin_add_overflow(t510, t511, &r512);
                            if (o513) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 148, 25);
                            uint64_t t514 = r512;
                            if ((uintptr_t)t514 >= (uintptr_t)(t509)) gm_trap_index((uintptr_t)t514, t509, gm_srckkag3ue0m9in, 148, 21);
                            uint64_t t515 = gm_l32;
                            uint64_t t516 = gm_l62;
                            uint64_t r517; bool o518 = __builtin_mul_overflow(((uint64_t)8ULL), t516, &r517);
                            if (o518) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 148, 53);
                            uint64_t t519 = r517;
                            uint64_t t520 = (uint64_t)t519;
                            unsigned __int128 n521 = (unsigned __int128)t520;
                            if (n521 >= 64) gm_trap_shift((uint64_t)n521, "u64", gm_srckkag3ue0m9in, 148, 43);
                            uint64_t t522 = (uint64_t)(t515 >> (int)n521);
                            uint8_t t523 = (uint8_t)t522;
                            GM_ST(uint8_t, (((uint8_t *)t508) + (uintptr_t)t514 * 1), t523);
                            goto gm_lb61;
                        }
gm_lb62:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 148, 5);
                    }
gm_lb61:;
                }
gm_lb60:;
                uint64_t t524 = gm_l61;
                uint64_t t525 = (uint64_t)((uint64_t)t524 + (uint64_t)((uint64_t)1ULL));
                gm_l61 = t525;
            }
        }
gm_lb58:;
        void * t526 = (void *)((uint8_t *)&F.l30);
        gm_b16_8 t527 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_b16_8 t528 = GM_LD(gm_b16_8, ((uint8_t *)&t527));
        gm_b0_1 t529 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t526, t528);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t530 = (void *)((uint8_t *)&F.l30);
        uint64_t t531 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
        uint64_t r532; bool o533 = __builtin_add_overflow(t531, ((uint64_t)4ULL), &r532);
        if (o533) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 150, 23);
        uint64_t t534 = r532;
        uint64_t t535 = (uint64_t)t534;
        gm_b0_1 t536 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t530, t535, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t537 = (void *)((uint8_t *)&F.l30);
        gm_b16_8 t538 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
        gm_b16_8 t539 = GM_LD(gm_b16_8, ((uint8_t *)&t538));
        gm_b0_1 t540 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t537, t539);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memmove(gm_out, ((uint8_t *)&F.l30), 40);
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
__attribute__((aligned(4))) void gm_f_write_coff_77euam4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_write_coff_77euam4 F;
    void * gm_l0; /* o */
    uint8_t gm_l1; /* arm */
    gm_b16_8 gm_l2; /* used */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tmmfvjso9i1fl gm_l8; /* r */
    gm_closure gm_l12; /* symbol */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* k */
    uint32_t gm_l17; /* count */
    gm_b16_8 gm_l18; /* index */
    gm_tqs5p4n2tq19v gm_l19; /* <tmp> */
    gm_t5liq177ejcou gm_l20; /* <tmp> */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint8_t gm_l23; /* global */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* s */
    gm_tb31k5l794t7p gm_l28; /* p */
    uint8_t gm_l29; /* plain */
    uint64_t gm_l31; /* symtab_at */
    uint64_t gm_l32; /* at */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* k */
    gm_b16_8 gm_l37; /* name */
    uint32_t gm_l38; /* flags */
    uint64_t gm_l39; /* n */
    uint8_t gm_l40; /* many */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* k */
    void * gm_l44; /* s */
    gm_b16_8 gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    gm_tmmfvjso9i1fl gm_l47; /* r */
    uint64_t gm_l48; /* at_ */
    uint32_t gm_l49; /* old */
    uint64_t gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    uint64_t gm_l52; /* j */
    uint64_t gm_l53; /* v */
    uint64_t gm_l54; /* <tmp> */
    uint64_t gm_l55; /* <tmp> */
    uint64_t gm_l56; /* j */
    gm_b16_8 gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    gm_tmmfvjso9i1fl gm_l59; /* r */
    uint64_t gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    uint64_t gm_l62; /* k */
    GM_STACK_CHECK(&F, 4342u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_td04ogqgmu5tk gm_l63;
    gm_b16_8 gm_l64;
    gm_thleed0bd45mn gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    gm_b16_8 gm_l68;
    uint64_t gm_l69;
    uint8_t gm_l70;
    uint64_t gm_l71;
    gm_td04ogqgmu5tk gm_l72;
    gm_tommf4j9upomc gm_l73;
    uint32_t gm_l74;
    gm_tommf4j9upomc gm_l75;
    uint64_t gm_l76;
    uint64_t gm_l77;
    uint64_t gm_l78;
    uint32_t gm_l79;
    uint64_t gm_l80;
    gm_tb31k5l794t7p gm_l81;
    uint32_t gm_l82;
    gm_tb31k5l794t7p gm_l83;
    {
        void * t64 = gm_l0;
        gm_t9qkh0rsooc8d t65 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t64));
        uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&t65) + 0));
        uint8_t t67 = (uint8_t)((t66 == ((uint8_t)1ULL)));
        gm_t9qkh0rsooc8d t68;
        GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)1ULL));
        gm_l1 = t67;
        uint8_t t69 = gm_l1;
        if (t69) {
            void * t70 = gm_l0;
            gm_b0_1 t71 = gm_f_write_unwind_a64_bmallpo_sso7d0d((void *)NULL, cx, NULL, t70);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t72 = gm_l0;
            gm_b0_1 t73 = gm_f_write_unwind_ko9mdeg_sso7d0d((void *)NULL, cx, NULL, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t74 = gm_l0;
        uint64_t t75 = GM_LD(uint64_t, ((((uint8_t *)t74) + 48) + 8));
        gm_b16_8 t76 = gm_f_make_fill_6j075c3_sso7d0d((void *)NULL, cx, NULL, t75, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kc4vavs6ohl)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t76;
        void * t77 = gm_l0;
        gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)t77) + 8));
        gm_l3 = t78;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t80 = gm_l4;
                uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t82 = (t80 < t81);
                if (!t82) {
                    goto gm_lb1;
                }
                {
                    void * t83 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t85 = gm_l4;
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t83) + (uintptr_t)t85 * 112), 112);
                            gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 72));
                            gm_l6 = t86;
                            gm_l7 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t88 = gm_l7;
                                    uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                    uint8_t t90 = (t88 < t89);
                                    if (!t90) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t91 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t93 = gm_l7;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l8), (((uint8_t *)t91) + (uintptr_t)t93 * 32), 32);
                                                uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 16));
                                                uint8_t t95 = (uint8_t)!t94;
                                                if (t95) {
                                                    void * t96 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                    uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                    uint32_t t98 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 12));
                                                    if ((uintptr_t)t98 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t98, t97, gm_srckkag3ue0m9in, 57, 62);
                                                    GM_ST(uint8_t, (((uint8_t *)t96) + (uintptr_t)t98 * 1), ((uint8_t)1));
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 57, 23);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t99 = gm_l7;
                                    uint64_t t100 = (uint64_t)((uint64_t)t99 + (uint64_t)((uint64_t)1ULL));
                                    gm_l7 = t100;
                                }
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 57, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t101 = gm_l4;
                uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t102;
            }
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t103;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t103, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t103;
        gm_trqfvmjtt4sij t104;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t104, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t104;
        gm_closure t105 = ((gm_closure){(void *)gm_f_put_name_u9qmkqu, (void *)&F.h, cx});
        F.l11 = t105;
        gm_closure t106 = ((gm_closure){(void *)gm_f_symbol_p0fcjdv, (void *)&F.h, cx});
        gm_l12 = t106;
        void * t107 = gm_l0;
        gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)t107) + 8));
        gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
        gm_l13 = t109;
        gm_l14 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t111 = gm_l14;
                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                uint8_t t113 = (t111 < t112);
                if (!t113) {
                    goto gm_lb11;
                }
                {
                    {
                        uint64_t t114 = gm_l14;
                        void * t115 = GM_LD(void *, ((uint8_t *)&gm_l13));
                        uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                        uint64_t t117 = gm_l14;
                        gm_tiut22mttpf1c t118 = GM_LD(gm_tiut22mttpf1c, (((uint8_t *)t115) + (uintptr_t)t117 * 112));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l63 + 0), t114);
                        GM_ST(gm_tiut22mttpf1c, ((uint8_t *)&gm_l63 + 8), t118);
                    }
                    {
                        {
                            uint64_t t119 = GM_LD(uint64_t, ((uint8_t *)&gm_l63));
                            gm_l15 = t119;
                            memmove(((uint8_t *)&F.l16), (((uint8_t *)&gm_l63) + 8), 112);
                            gm_closure t120 = gm_l12;
                            uint64_t t121 = gm_l15;
                            uint8_t t122 = (t121 < ((uint64_t)7ULL));
                            if (t122) {
                                uint64_t t123 = gm_l15;
                                gm_b16_8 t124 = GM_LD(gm_b16_8, (((uint8_t *)gm_cq0v3rhocjc) + (uintptr_t)t123 * 24));
                                gm_l64 = t124;
                            } else {
                                gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                gm_l64 = t125;
                            }
                            gm_b16_8 t126 = gm_l64;
                            uint64_t t127 = gm_l15;
                            if (!((uint64_t)(t127) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 87, 107);
                            uint32_t t128 = (uint32_t)t127;
                            gm_closure t129 = t120;
                            gm_node *ccx130 = t129.cx;
                            gm_node cn131; { gm_node *f = gm_find(cx, 587034433); if (f) { cn131 = *f; cn131.next = ccx130; ccx130 = &cn131; } }
                            void * t132 = t129.code;
                            gm_b0_1 t133;
                            if (GM_PTR_TAGGED(t132)) {
                                ((void (*)(gm_b16_8, uint64_t, uint32_t, uint8_t, uint8_t))GM_PTR_UNTAG(t132))(t126, ((uint64_t)0ULL), t128, ((uint8_t)0), ((uint8_t)3ULL));
                            } else {
                                t133 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t, uint32_t, uint8_t, uint8_t))t132)(t129.env, ccx130, NULL, t126, ((uint64_t)0ULL), t128, ((uint8_t)0), ((uint8_t)3ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll110;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 87, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t134 = gm_l14;
                uint64_t t135 = (uint64_t)((uint64_t)t134 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t135;
            }
        }
        goto gm_ls136;
gm_ll110:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb11; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb13; }
        }
        goto gm_lad;
gm_ls136:;
gm_lb11:;
        void * t137 = gm_l0;
        uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)t137) + 8) + 8));
        if (!((uint64_t)(t138) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 88, 14);
        uint32_t t139 = (uint32_t)t138;
        gm_l17 = t139;
        void * t140 = gm_l0;
        uint64_t t141 = GM_LD(uint64_t, ((((uint8_t *)t140) + 48) + 8));
        gm_b16_8 t142 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t141, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ki1rrjbgsve)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t142;
        gm_tqs5p4n2tq19v t143;
        GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t143 + 1), ((uint8_t)1));
        gm_l19 = t143;
    }
    {
        uint8_t t144 = GM_LD(uint8_t, ((uint8_t *)&gm_l19));
        uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 1));
        gm_t5liq177ejcou t146;
        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), t144);
        GM_ST(uint8_t, ((uint8_t *)&t146 + 1), t145);
        gm_l20 = t146;
        void * t147 = (void *)((uint8_t *)&gm_l20);
        uint64_t t148 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t149;
        GM_ST(void *, (uint8_t *)&t149, (void *)(((uint8_t *)t147 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(t148));
        gm_l21 = t149;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t151 = gm_l22;
                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t153 = (t151 < t152);
                if (!t153) {
                    goto gm_lb16;
                }
                {
                    void * t154 = GM_LD(void *, ((uint8_t *)&gm_l21));
                    uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                    uint64_t t156 = gm_l22;
                    {
                        {
                            uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)t154) + (uintptr_t)t156 * 1));
                            gm_l23 = t157;
                            void * t158 = gm_l0;
                            gm_b16_8 t159 = GM_LD(gm_b16_8, (((uint8_t *)t158) + 48));
                            gm_l24 = t159;
                            gm_l25 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t161 = gm_l25;
                                    uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                    uint8_t t163 = (t161 < t162);
                                    if (!t163) {
                                        goto gm_lb21;
                                    }
                                    {
                                        {
                                            uint64_t t164 = gm_l25;
                                            void * t165 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                            uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                            uint64_t t167 = gm_l25;
                                            gm_t72botj6mlufl t168 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t165) + (uintptr_t)t167 * 56));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l65 + 0), t164);
                                            GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l65 + 8), t168);
                                        }
                                        {
                                            {
                                                uint64_t t169 = GM_LD(uint64_t, ((uint8_t *)&gm_l65));
                                                gm_l26 = t169;
                                                memmove(((uint8_t *)&F.l27), (((uint8_t *)&gm_l65) + 8), 56);
                                                void * t170 = gm_l0;
                                                void * t171 = GM_LD(void *, (((uint8_t *)t170) + 64));
                                                uint64_t t172 = GM_LD(uint64_t, ((((uint8_t *)t170) + 64) + 8));
                                                uint64_t t173 = gm_l26;
                                                if ((uintptr_t)t173 >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)t173, t172, gm_srckkag3ue0m9in, 92, 18);
                                                gm_tb31k5l794t7p t174 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t171) + (uintptr_t)t173 * 16));
                                                gm_l28 = t174;
                                                uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 24));
                                                uint8_t t176 = gm_l23;
                                                uint8_t t177 = (!(t175 == t176));
                                                if (t177) {
                                                    goto gm_lb23;
                                                }
                                                uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&F.l27) + 8));
                                                uint8_t t179 = ((t178 == ((uint64_t)0ULL)));
                                                if (t179) {
                                                    gm_l66 = ((uint8_t)1);
                                                } else {
                                                    uint8_t t180 = gm_l23;
                                                    uint8_t t181 = (uint8_t)!t180;
                                                    if (t181) {
                                                        uint32_t t182 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                                        uint8_t t183 = (!(t182 == ((uint32_t)0ULL)));
                                                        gm_l67 = t183;
                                                    } else {
                                                        gm_l67 = ((uint8_t)0);
                                                    }
                                                    uint8_t t184 = gm_l67;
                                                    gm_l66 = t184;
                                                }
                                                uint8_t t185 = gm_l66;
                                                gm_l29 = t185;
                                                {
                                                    {
                                                        uint8_t t186 = gm_l29;
                                                        if (!t186) {
                                                            goto gm_lb27;
                                                        }
                                                        void * t187 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                        uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                        uint64_t t189 = gm_l26;
                                                        if ((uintptr_t)t189 >= (uintptr_t)(t188)) gm_trap_index((uintptr_t)t189, t188, gm_srckkag3ue0m9in, 95, 30);
                                                        uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)t187) + (uintptr_t)t189 * 1));
                                                        uint8_t t191 = (uint8_t)!t190;
                                                        if (!t191) {
                                                            goto gm_lb27;
                                                        }
                                                        goto gm_lb23;
                                                    }
gm_lb27:;
                                                }
gm_lb26:;
                                                gm_closure t192 = gm_l12;
                                                uint8_t t193 = gm_l29;
                                                if (t193) {
                                                    gm_b16_8 t194;
                                                    GM_ST(void *, (uint8_t *)&t194, (void *)(gm_sslmdkmlcp6gf));
                                                    GM_ST(uintptr_t, (uint8_t *)&t194 + 8, (uintptr_t)(2));
                                                    gm_l68 = t194;
                                                } else {
                                                    gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
                                                    gm_l68 = t195;
                                                }
                                                gm_b16_8 t196 = gm_l68;
                                                uint32_t t197 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                                uint8_t t198 = ((t197 == ((uint32_t)4294967295ULL)));
                                                if (t198) {
                                                    gm_l69 = ((uint64_t)0ULL);
                                                } else {
                                                    uint64_t t199 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                    gm_l69 = t199;
                                                }
                                                uint64_t t200 = gm_l69;
                                                uint32_t t201 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                                uint32_t t202 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                                uint8_t t203 = ((t202 == ((uint32_t)0ULL)));
                                                uint8_t t204 = gm_l23;
                                                if (t204) {
                                                    gm_l70 = ((uint8_t)2ULL);
                                                } else {
                                                    gm_l70 = ((uint8_t)3ULL);
                                                }
                                                uint8_t t205 = gm_l70;
                                                gm_closure t206 = t192;
                                                gm_node *ccx207 = t206.cx;
                                                gm_node cn208; { gm_node *f = gm_find(cx, 587034433); if (f) { cn208 = *f; cn208.next = ccx207; ccx207 = &cn208; } }
                                                void * t209 = t206.code;
                                                gm_b0_1 t210;
                                                if (GM_PTR_TAGGED(t209)) {
                                                    ((void (*)(gm_b16_8, uint64_t, uint32_t, uint8_t, uint8_t))GM_PTR_UNTAG(t209))(t196, t200, t201, t203, t205);
                                                } else {
                                                    t210 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8, uint64_t, uint32_t, uint8_t, uint8_t))t209)(t206.env, ccx207, NULL, t196, t200, t201, t203, t205);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll160;
                                                }
                                                void * t211 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                                uint64_t t212 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                uint64_t t213 = gm_l26;
                                                if ((uintptr_t)t213 >= (uintptr_t)(t212)) gm_trap_index((uintptr_t)t213, t212, gm_srckkag3ue0m9in, 97, 13);
                                                uint32_t t214 = gm_l17;
                                                GM_ST(uint32_t, (((uint8_t *)t211) + (uintptr_t)t213 * 4), t214);
                                                uint32_t t215 = gm_l17;
                                                uint32_t r216; bool o217 = __builtin_add_overflow(t215, ((uint32_t)1ULL), &r216);
                                                if (o217) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 98, 13);
                                                uint32_t t218 = r216;
                                                gm_l17 = t218;
                                                goto gm_lb24;
                                            }
gm_lb25:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 91, 9);
                                        }
gm_lb24:;
                                    }
gm_lb23:;
                                    uint64_t t219 = gm_l25;
                                    uint64_t t220 = (uint64_t)((uint64_t)t219 + (uint64_t)((uint64_t)1ULL));
                                    gm_l25 = t220;
                                }
                            }
                            goto gm_ls221;
gm_ll160:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb21; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb23; }
                            }
                            goto gm_ll150;
gm_ls221:;
gm_lb21:;
                            goto gm_lb19;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 90, 5);
                    }
gm_lb19:;
                }
gm_lb18:;
                uint64_t t222 = gm_l22;
                uint64_t t223 = (uint64_t)((uint64_t)t222 + (uint64_t)((uint64_t)1ULL));
                gm_l22 = t223;
            }
        }
        goto gm_ls224;
gm_ll150:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls224:;
gm_lb16:;
    }
    {
        gm_trqfvmjtt4sij t225;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t225, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l30 = t225;
        void * t226 = (void *)((uint8_t *)&F.l30);
        uint8_t t227 = gm_l1;
        if (t227) {
            gm_l71 = ((uint64_t)43620ULL);
        } else {
            gm_l71 = ((uint64_t)34404ULL);
        }
        uint64_t t228 = gm_l71;
        gm_b0_1 t229 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t226, t228, ((uint64_t)2ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t230 = (void *)((uint8_t *)&F.l30);
        void * t231 = gm_l0;
        uint64_t t232 = GM_LD(uint64_t, ((((uint8_t *)t231) + 8) + 8));
        uint64_t t233 = (uint64_t)t232;
        gm_b0_1 t234 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t230, t233, ((uint64_t)2ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t235 = (void *)((uint8_t *)&F.l30);
        gm_b0_1 t236 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t235, ((uint64_t)0ULL), ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)&F.l30) + 8));
        gm_l31 = t237;
        void * t238 = (void *)((uint8_t *)&F.l30);
        gm_b0_1 t239 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t238, ((uint64_t)0ULL), ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t240 = (void *)((uint8_t *)&F.l30);
        uint32_t t241 = gm_l17;
        uint64_t t242 = (uint64_t)t241;
        gm_b0_1 t243 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t240, t242, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t244 = (void *)((uint8_t *)&F.l30);
        gm_b0_1 t245 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t244, ((uint64_t)0ULL), ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t246 = gm_l0;
        uint64_t t247 = GM_LD(uint64_t, ((((uint8_t *)t246) + 8) + 8));
        uint64_t r248; bool o249 = __builtin_mul_overflow(((uint64_t)40ULL), t247, &r248);
        if (o249) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 109, 20);
        uint64_t t250 = r248;
        uint64_t r251; bool o252 = __builtin_add_overflow(((uint64_t)20ULL), t250, &r251);
        if (o252) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 109, 15);
        uint64_t t253 = r251;
        uint64_t t254 = (uint64_t)t253;
        gm_l32 = t254;
        void * t255 = gm_l0;
        gm_b16_8 t256 = GM_LD(gm_b16_8, (((uint8_t *)t255) + 8));
        gm_b16_8 t257 = GM_LD(gm_b16_8, ((uint8_t *)&t256));
        gm_l33 = t257;
        gm_l34 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t259 = gm_l34;
                uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                uint8_t t261 = (t259 < t260);
                if (!t261) {
                    goto gm_lb28;
                }
                {
                    {
                        uint64_t t262 = gm_l34;
                        void * t263 = GM_LD(void *, ((uint8_t *)&gm_l33));
                        uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint64_t t265 = gm_l34;
                        gm_tiut22mttpf1c t266 = GM_LD(gm_tiut22mttpf1c, (((uint8_t *)t263) + (uintptr_t)t265 * 112));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l72 + 0), t262);
                        GM_ST(gm_tiut22mttpf1c, ((uint8_t *)&gm_l72 + 8), t266);
                    }
                    {
                        {
                            uint64_t t267 = GM_LD(uint64_t, ((uint8_t *)&gm_l72));
                            gm_l35 = t267;
                            {
                                memmove(((uint8_t *)&F.l36), (((uint8_t *)&gm_l72) + 8), 112);
                            }
                            uint64_t t268 = gm_l35;
                            uint8_t t269 = (t268 < ((uint64_t)7ULL));
                            if (t269) {
                                uint64_t t270 = gm_l35;
                                memmove(((uint8_t *)&gm_l73), (((uint8_t *)gm_cq0v3rhocjc) + (uintptr_t)t270 * 24), 24);
                            } else {
                                gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                                gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                                gm_b16_8 t273;
                                GM_ST(void *, (uint8_t *)&t273, (void *)(gm_shptrfbv5pcir));
                                GM_ST(uintptr_t, (uint8_t *)&t273 + 8, (uintptr_t)(6));
                                gm_b16_8 t274;
                                GM_ST(void *, (uint8_t *)&t274, (void *)(gm_sfp4ra128ubb3));
                                GM_ST(uintptr_t, (uint8_t *)&t274 + 8, (uintptr_t)(6));
                                gm_t6j6smj7qoctu t275;
                                GM_ST(gm_b16_8, ((uint8_t *)&t275 + 0), t273);
                                GM_ST(gm_b16_8, ((uint8_t *)&t275 + 16), t274);
                                uint8_t t276 = 0;
                                if (gm_eq0iqiubfm7e(((uint8_t *)&t275) + 0, ((uint8_t *)&t272))) t276 = 1;
                                if (gm_eq0iqiubfm7e(((uint8_t *)&t275) + 16, ((uint8_t *)&t272))) t276 = 1;
                                uint8_t t277 = (uint8_t)(t276);
                                if (t277) {
                                    gm_l74 = ((uint32_t)1073741888ULL);
                                } else {
                                    gm_l74 = ((uint32_t)1107296320ULL);
                                }
                                uint32_t t278 = gm_l74;
                                GM_ST(uint32_t, (uint8_t *)&gm_l73 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l73 + 0), t271);
                                GM_ST(uint32_t, ((uint8_t *)&gm_l73 + 16), t278);
                            }
                            {
                                memmove(((uint8_t *)&gm_l75), ((uint8_t *)&gm_l73), 24);
                            }
                            gm_b16_8 t279 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l75));
                            gm_l37 = t279;
                            uint32_t t280 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 16));
                            gm_l38 = t280;
                            uint64_t t281 = GM_LD(uint64_t, ((((uint8_t *)&F.l36) + 72) + 8));
                            gm_l39 = t281;
                            gm_closure t282 = F.l11;
                            void * t283 = (void *)((uint8_t *)&F.l30);
                            gm_b16_8 t284 = gm_l37;
                            gm_closure t285 = t282;
                            gm_node *ccx286 = t285.cx;
                            gm_node cn287; { gm_node *f = gm_find(cx, 587034433); if (f) { cn287 = *f; cn287.next = ccx286; ccx286 = &cn287; } }
                            void * t288 = t285.code;
                            gm_b0_1 t289;
                            if (GM_PTR_TAGGED(t288)) {
                                ((void (*)(void *, gm_b16_8, uint8_t))GM_PTR_UNTAG(t288))(t283, t284, ((uint8_t)1));
                            } else {
                                t289 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *, gm_b16_8, uint8_t))t288)(t285.env, ccx286, NULL, t283, t284, ((uint8_t)1));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            void * t290 = (void *)((uint8_t *)&F.l30);
                            gm_b0_1 t291 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t290, ((uint64_t)0ULL), ((uint64_t)8ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            void * t292 = (void *)((uint8_t *)&F.l30);
                            uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&F.l36) + 56));
                            uint64_t t294 = GM_LD(uint64_t, ((((uint8_t *)&F.l36) + 16) + 8));
                            uint64_t t295 = (uint64_t)t294;
                            uint64_t t296 = (t293 > t295 ? t293 : t295);
                            gm_b0_1 t297 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t292, t296, ((uint64_t)4ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            void * t298 = (void *)((uint8_t *)&F.l30);
                            uint64_t t299 = GM_LD(uint64_t, ((((uint8_t *)&F.l36) + 16) + 8));
                            uint8_t t300 = ((t299 == ((uint64_t)0ULL)));
                            if (t300) {
                                gm_l76 = ((uint64_t)0ULL);
                            } else {
                                uint64_t t301 = gm_l32;
                                gm_l76 = t301;
                            }
                            uint64_t t302 = gm_l76;
                            gm_b0_1 t303 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t298, t302, ((uint64_t)4ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            uint64_t t304 = gm_l32;
                            uint64_t t305 = GM_LD(uint64_t, ((((uint8_t *)&F.l36) + 16) + 8));
                            uint64_t t306 = (uint64_t)t305;
                            uint64_t r307; bool o308 = __builtin_add_overflow(t304, t306, &r307);
                            if (o308) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 117, 9);
                            uint64_t t309 = r307;
                            gm_l32 = t309;
                            void * t310 = (void *)((uint8_t *)&F.l30);
                            uint64_t t311 = gm_l39;
                            uint8_t t312 = ((t311 == ((uint64_t)0ULL)));
                            if (t312) {
                                gm_l77 = ((uint64_t)0ULL);
                            } else {
                                uint64_t t313 = gm_l32;
                                gm_l77 = t313;
                            }
                            uint64_t t314 = gm_l77;
                            gm_b0_1 t315 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t310, t314, ((uint64_t)4ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            void * t316 = (void *)((uint8_t *)&F.l30);
                            gm_b0_1 t317 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t316, ((uint64_t)0ULL), ((uint64_t)4ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            uint64_t t318 = gm_l39;
                            uint8_t t319 = (t318 >= ((uint64_t)65535ULL));
                            gm_l40 = t319;
                            void * t320 = (void *)((uint8_t *)&F.l30);
                            uint8_t t321 = gm_l40;
                            if (t321) {
                                gm_l78 = ((uint64_t)65535ULL);
                            } else {
                                uint64_t t322 = gm_l39;
                                uint64_t t323 = (uint64_t)t322;
                                gm_l78 = t323;
                            }
                            uint64_t t324 = gm_l78;
                            gm_b0_1 t325 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t320, t324, ((uint64_t)2ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            void * t326 = (void *)((uint8_t *)&F.l30);
                            gm_b0_1 t327 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t326, ((uint64_t)0ULL), ((uint64_t)2ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            void * t328 = (void *)((uint8_t *)&F.l30);
                            uint32_t t329 = gm_l38;
                            uint64_t t330 = GM_LD(uint64_t, (((uint8_t *)&F.l36) + 64));
                            uint64_t t331 = (t330 < ((uint64_t)8192ULL) ? t330 : ((uint64_t)8192ULL));
                            uint32_t t332 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t331) & (((unsigned __int128)1 << 64) - 1)), 64);
                            uint32_t t333 = (uint32_t)t332;
                            uint32_t r334; bool o335 = __builtin_add_overflow(t333, ((uint32_t)1ULL), &r334);
                            if (o335) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 124, 36);
                            uint32_t t336 = r334;
                            unsigned __int128 n337 = (unsigned __int128)((uint64_t)20ULL);
                            if (n337 >= 32) gm_trap_shift((uint64_t)n337, "u32", gm_srckkag3ue0m9in, 124, 35);
                            uint32_t r338 = (uint32_t)((uint32_t)t336 << (int)n337);
                            bool o339 = (uint32_t)(r338 >> (int)n337) != t336;
                            if (o339) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 124, 35);
                            uint32_t t340 = r338;
                            uint32_t t341 = (uint32_t)(t329 | t340);
                            uint8_t t342 = gm_l40;
                            if (t342) {
                                gm_l79 = ((uint32_t)16777216ULL);
                            } else {
                                gm_l79 = ((uint32_t)0ULL);
                            }
                            uint32_t t343 = gm_l79;
                            uint32_t t344 = (uint32_t)(t341 | t343);
                            uint64_t t345 = (uint64_t)t344;
                            gm_b0_1 t346 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t328, t345, ((uint64_t)4ULL));
                            if (gm_unw.kind) {
                                goto gm_ll258;
                            }
                            uint64_t t347 = gm_l32;
                            uint64_t t348 = gm_l39;
                            uint8_t t349 = gm_l40;
                            if (t349) {
                                gm_l80 = ((uint64_t)1ULL);
                            } else {
                                gm_l80 = ((uint64_t)0ULL);
                            }
                            uint64_t t350 = gm_l80;
                            uint64_t r351; bool o352 = __builtin_add_overflow(t348, t350, &r351);
                            if (o352) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 125, 19);
                            uint64_t t353 = r351;
                            uint64_t t354 = (uint64_t)t353;
                            uint64_t r355; bool o356 = __builtin_mul_overflow(t354, ((uint64_t)10ULL), &r355);
                            if (o356) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 125, 15);
                            uint64_t t357 = r355;
                            uint64_t r358; bool o359 = __builtin_add_overflow(t347, t357, &r358);
                            if (o359) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 125, 9);
                            uint64_t t360 = r358;
                            gm_l32 = t360;
                            goto gm_lb31;
                        }
gm_lb32:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 110, 5);
                    }
gm_lb31:;
                }
gm_lb30:;
                uint64_t t361 = gm_l34;
                uint64_t t362 = (uint64_t)((uint64_t)t361 + (uint64_t)((uint64_t)1ULL));
                gm_l34 = t362;
            }
        }
        goto gm_ls363;
gm_ll258:;
        if (gm_unw.frame == &F.h && gm_unw.label == 5) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb28; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb30; }
        }
        goto gm_lad;
gm_ls363:;
gm_lb28:;
    }
    {
        gm_l42 = ((uint64_t)0ULL);
        void * t364 = gm_l0;
        uint64_t t365 = GM_LD(uint64_t, ((((uint8_t *)t364) + 8) + 8));
        gm_l41 = t365;
        {
            for (;;) {
                uint64_t t367 = gm_l42;
                uint64_t t368 = gm_l41;
                uint8_t t369 = (t367 < t368);
                if (!t369) {
                    goto gm_lb33;
                }
                {
                    {
                        {
                            uint64_t t370 = gm_l42;
                            gm_l43 = t370;
                            void * t371 = gm_l0;
                            void * t372 = GM_LD(void *, (((uint8_t *)t371) + 8));
                            uint64_t t373 = GM_LD(uint64_t, ((((uint8_t *)t371) + 8) + 8));
                            uint64_t t374 = gm_l43;
                            if ((uintptr_t)t374 >= (uintptr_t)(t373)) gm_trap_index((uintptr_t)t374, t373, gm_srckkag3ue0m9in, 128, 15);
                            void * t375 = (void *)(((uint8_t *)t372) + (uintptr_t)t374 * 112);
                            gm_l44 = t375;
                            void * t376 = gm_l44;
                            gm_b16_8 t377 = GM_LD(gm_b16_8, (((uint8_t *)t376) + 72));
                            gm_l45 = t377;
                            gm_l46 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t379 = gm_l46;
                                    uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                    uint8_t t381 = (t379 < t380);
                                    if (!t381) {
                                        goto gm_lb38;
                                    }
                                    {
                                        void * t382 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                        uint64_t t383 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                        uint64_t t384 = gm_l46;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l47), (((uint8_t *)t382) + (uintptr_t)t384 * 32), 32);
                                                uint64_t t385 = GM_LD(uint64_t, ((uint8_t *)&gm_l47));
                                                uint64_t t386 = (uint64_t)t385;
                                                gm_l48 = t386;
                                                gm_l49 = ((uint32_t)0ULL);
                                                gm_l51 = ((uint64_t)0ULL);
                                                gm_l50 = ((uint64_t)4ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t388 = gm_l51;
                                                        uint64_t t389 = gm_l50;
                                                        uint8_t t390 = (t388 < t389);
                                                        if (!t390) {
                                                            goto gm_lb43;
                                                        }
                                                        {
                                                            {
                                                                {
                                                                    uint64_t t391 = gm_l51;
                                                                    gm_l52 = t391;
                                                                    uint32_t t392 = gm_l49;
                                                                    void * t393 = gm_l44;
                                                                    void * t394 = GM_LD(void *, (((uint8_t *)t393) + 16));
                                                                    uint64_t t395 = GM_LD(uint64_t, ((((uint8_t *)t393) + 16) + 8));
                                                                    uint64_t t396 = gm_l48;
                                                                    uint64_t t397 = gm_l52;
                                                                    uint64_t r398; bool o399 = __builtin_add_overflow(t396, t397, &r398);
                                                                    if (o399) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 133, 48);
                                                                    uint64_t t400 = r398;
                                                                    if ((uintptr_t)t400 >= (uintptr_t)(t395)) gm_trap_index((uintptr_t)t400, t395, gm_srckkag3ue0m9in, 133, 40);
                                                                    uint8_t t401 = GM_LD(uint8_t, (((uint8_t *)t394) + (uintptr_t)t400 * 1));
                                                                    uint32_t t402 = (uint32_t)t401;
                                                                    uint64_t t403 = gm_l52;
                                                                    if (!((uint64_t)(t403) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 133, 65);
                                                                    uint32_t t404 = (uint32_t)t403;
                                                                    uint32_t r405; bool o406 = __builtin_mul_overflow(t404, ((uint32_t)8ULL), &r405);
                                                                    if (o406) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 133, 65);
                                                                    uint32_t t407 = r405;
                                                                    unsigned __int128 n408 = (unsigned __int128)t407;
                                                                    if (n408 >= 32) gm_trap_shift((uint64_t)n408, "u32", gm_srckkag3ue0m9in, 133, 36);
                                                                    uint32_t r409 = (uint32_t)((uint32_t)t402 << (int)n408);
                                                                    bool o410 = (uint32_t)(r409 >> (int)n408) != t402;
                                                                    if (o410) gm_trap("integer overflow in `<<`", gm_srckkag3ue0m9in, 133, 36);
                                                                    uint32_t t411 = r409;
                                                                    uint32_t t412 = (uint32_t)(t392 | t411);
                                                                    gm_l49 = t412;
                                                                    goto gm_lb46;
                                                                }
gm_lb47:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 133, 13);
                                                            }
gm_lb46:;
                                                        }
gm_lb45:;
                                                        uint64_t t413 = gm_l51;
                                                        uint64_t t414 = (uint64_t)((uint64_t)t413 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l51 = t414;
                                                    }
                                                }
gm_lb43:;
                                                void * t415 = (void *)((uint8_t *)&gm_l47);
                                                uint32_t t416 = gm_l49;
                                                uint64_t t417 = gm_f_coff_place_pc18ro6(t415, t416);
                                                gm_l53 = t417;
                                                gm_l55 = ((uint64_t)0ULL);
                                                gm_t9qkh0rsooc8d t418 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l47) + 8));
                                                void * t419 = gm_l0;
                                                gm_t9qkh0rsooc8d t420 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t419));
                                                gm_tb31k5l794t7p t421 = gm_f_coff_reloc_5e1pgnh(t418, t420);
                                                gm_l81 = t421;
                                                uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)&gm_l81) + 8));
                                                gm_l54 = t422;
                                                {
                                                    for (;;) {
                                                        uint64_t t424 = gm_l55;
                                                        uint64_t t425 = gm_l54;
                                                        uint8_t t426 = (t424 < t425);
                                                        if (!t426) {
                                                            goto gm_lb48;
                                                        }
                                                        {
                                                            {
                                                                {
                                                                    uint64_t t427 = gm_l55;
                                                                    gm_l56 = t427;
                                                                    void * t428 = gm_l44;
                                                                    void * t429 = GM_LD(void *, (((uint8_t *)t428) + 16));
                                                                    uint64_t t430 = GM_LD(uint64_t, ((((uint8_t *)t428) + 16) + 8));
                                                                    uint64_t t431 = gm_l48;
                                                                    uint64_t t432 = gm_l56;
                                                                    uint64_t r433; bool o434 = __builtin_add_overflow(t431, t432, &r433);
                                                                    if (o434) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 135, 64);
                                                                    uint64_t t435 = r433;
                                                                    if ((uintptr_t)t435 >= (uintptr_t)(t430)) gm_trap_index((uintptr_t)t435, t430, gm_srckkag3ue0m9in, 135, 56);
                                                                    uint64_t t436 = gm_l53;
                                                                    uint64_t t437 = gm_l56;
                                                                    uint64_t r438; bool o439 = __builtin_mul_overflow(((uint64_t)8ULL), t437, &r438);
                                                                    if (o439) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 135, 85);
                                                                    uint64_t t440 = r438;
                                                                    uint64_t t441 = (uint64_t)t440;
                                                                    unsigned __int128 n442 = (unsigned __int128)t441;
                                                                    if (n442 >= 64) gm_trap_shift((uint64_t)n442, "u64", gm_srckkag3ue0m9in, 135, 76);
                                                                    uint64_t t443 = (uint64_t)(t436 >> (int)n442);
                                                                    uint8_t t444 = (uint8_t)t443;
                                                                    GM_ST(uint8_t, (((uint8_t *)t429) + (uintptr_t)t435 * 1), t444);
                                                                    goto gm_lb51;
                                                                }
gm_lb52:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 135, 13);
                                                            }
gm_lb51:;
                                                        }
gm_lb50:;
                                                        uint64_t t445 = gm_l55;
                                                        uint64_t t446 = (uint64_t)((uint64_t)t445 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l55 = t446;
                                                    }
                                                }
gm_lb48:;
                                                goto gm_lb41;
                                            }
gm_lb42:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 130, 9);
                                        }
gm_lb41:;
                                    }
gm_lb40:;
                                    uint64_t t447 = gm_l46;
                                    uint64_t t448 = (uint64_t)((uint64_t)t447 + (uint64_t)((uint64_t)1ULL));
                                    gm_l46 = t448;
                                }
                            }
gm_lb38:;
                            void * t449 = (void *)((uint8_t *)&F.l30);
                            void * t450 = gm_l44;
                            gm_b16_8 t451 = GM_LD(gm_b16_8, (((uint8_t *)t450) + 16));
                            gm_b16_8 t452 = GM_LD(gm_b16_8, ((uint8_t *)&t451));
                            gm_b0_1 t453 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t449, t452);
                            if (gm_unw.kind) {
                                goto gm_ll366;
                            }
                            void * t454 = gm_l44;
                            uint64_t t455 = GM_LD(uint64_t, ((((uint8_t *)t454) + 72) + 8));
                            uint8_t t456 = (t455 >= ((uint64_t)65535ULL));
                            if (t456) {
                                void * t457 = (void *)((uint8_t *)&F.l30);
                                void * t458 = gm_l44;
                                uint64_t t459 = GM_LD(uint64_t, ((((uint8_t *)t458) + 72) + 8));
                                uint64_t r460; bool o461 = __builtin_add_overflow(t459, ((uint64_t)1ULL), &r460);
                                if (o461) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 139, 31);
                                uint64_t t462 = r460;
                                uint64_t t463 = (uint64_t)t462;
                                gm_b0_1 t464 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t457, t463, ((uint64_t)4ULL));
                                if (gm_unw.kind) {
                                    goto gm_ll366;
                                }
                                void * t465 = (void *)((uint8_t *)&F.l30);
                                gm_b0_1 t466 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t465, ((uint64_t)0ULL), ((uint64_t)6ULL));
                                if (gm_unw.kind) {
                                    goto gm_ll366;
                                }
                            }
                            void * t467 = gm_l44;
                            gm_b16_8 t468 = GM_LD(gm_b16_8, (((uint8_t *)t467) + 72));
                            gm_l57 = t468;
                            gm_l58 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t470 = gm_l58;
                                    uint64_t t471 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                                    uint8_t t472 = (t470 < t471);
                                    if (!t472) {
                                        goto gm_lb53;
                                    }
                                    {
                                        void * t473 = GM_LD(void *, ((uint8_t *)&gm_l57));
                                        uint64_t t474 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                                        uint64_t t475 = gm_l58;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l59), (((uint8_t *)t473) + (uintptr_t)t475 * 32), 32);
                                                void * t476 = (void *)((uint8_t *)&F.l30);
                                                uint64_t t477 = GM_LD(uint64_t, ((uint8_t *)&gm_l59));
                                                gm_b0_1 t478 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t476, t477, ((uint64_t)4ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll469;
                                                }
                                                void * t479 = (void *)((uint8_t *)&F.l30);
                                                uint8_t t480 = GM_LD(uint8_t, (((uint8_t *)&gm_l59) + 16));
                                                if (t480) {
                                                    uint32_t t481 = GM_LD(uint32_t, (((uint8_t *)&gm_l59) + 12));
                                                    gm_l82 = t481;
                                                } else {
                                                    void * t482 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                                    uint64_t t483 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                    uint32_t t484 = GM_LD(uint32_t, (((uint8_t *)&gm_l59) + 12));
                                                    if ((uintptr_t)t484 >= (uintptr_t)(t483)) gm_trap_index((uintptr_t)t484, t483, gm_srckkag3ue0m9in, 144, 58);
                                                    uint32_t t485 = GM_LD(uint32_t, (((uint8_t *)t482) + (uintptr_t)t484 * 4));
                                                    gm_l82 = t485;
                                                }
                                                uint32_t t486 = gm_l82;
                                                uint64_t t487 = (uint64_t)t486;
                                                gm_b0_1 t488 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t479, t487, ((uint64_t)4ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll469;
                                                }
                                                void * t489 = (void *)((uint8_t *)&F.l30);
                                                gm_t9qkh0rsooc8d t490 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l59) + 8));
                                                void * t491 = gm_l0;
                                                gm_t9qkh0rsooc8d t492 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t491));
                                                gm_tb31k5l794t7p t493 = gm_f_coff_reloc_5e1pgnh(t490, t492);
                                                gm_l83 = t493;
                                                uint32_t t494 = GM_LD(uint32_t, ((uint8_t *)&gm_l83));
                                                uint64_t t495 = (uint64_t)t494;
                                                gm_b0_1 t496 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t489, t495, ((uint64_t)2ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll469;
                                                }
                                                goto gm_lb56;
                                            }
gm_lb57:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 142, 9);
                                        }
gm_lb56:;
                                    }
gm_lb55:;
                                    uint64_t t497 = gm_l58;
                                    uint64_t t498 = (uint64_t)((uint64_t)t497 + (uint64_t)((uint64_t)1ULL));
                                    gm_l58 = t498;
                                }
                            }
                            goto gm_ls499;
gm_ll469:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 10) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb53; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb55; }
                            }
                            goto gm_ll366;
gm_ls499:;
gm_lb53:;
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 127, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t500 = gm_l42;
                uint64_t t501 = (uint64_t)((uint64_t)t500 + (uint64_t)((uint64_t)1ULL));
                gm_l42 = t501;
            }
        }
        goto gm_ls502;
gm_ll366:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb33; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb35; }
        }
        goto gm_lad;
gm_ls502:;
gm_lb33:;
    }
    {
        gm_l61 = ((uint64_t)0ULL);
        gm_l60 = ((uint64_t)4ULL);
        {
            for (;;) {
                uint64_t t504 = gm_l61;
                uint64_t t505 = gm_l60;
                uint8_t t506 = (t504 < t505);
                if (!t506) {
                    goto gm_lb58;
                }
                {
                    {
                        {
                            uint64_t t507 = gm_l61;
                            gm_l62 = t507;
                            void * t508 = GM_LD(void *, ((uint8_t *)&F.l30));
                            uint64_t t509 = GM_LD(uint64_t, (((uint8_t *)&F.l30) + 8));
                            uint64_t t510 = gm_l31;
                            uint64_t t511 = gm_l62;
                            uint64_t r512; bool o513 = __builtin_add_overflow(t510, t511, &r512);
                            if (o513) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 148, 25);
                            uint64_t t514 = r512;
                            if ((uintptr_t)t514 >= (uintptr_t)(t509)) gm_trap_index((uintptr_t)t514, t509, gm_srckkag3ue0m9in, 148, 21);
                            uint64_t t515 = gm_l32;
                            uint64_t t516 = gm_l62;
                            uint64_t r517; bool o518 = __builtin_mul_overflow(((uint64_t)8ULL), t516, &r517);
                            if (o518) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 148, 53);
                            uint64_t t519 = r517;
                            uint64_t t520 = (uint64_t)t519;
                            unsigned __int128 n521 = (unsigned __int128)t520;
                            if (n521 >= 64) gm_trap_shift((uint64_t)n521, "u64", gm_srckkag3ue0m9in, 148, 43);
                            uint64_t t522 = (uint64_t)(t515 >> (int)n521);
                            uint8_t t523 = (uint8_t)t522;
                            GM_ST(uint8_t, (((uint8_t *)t508) + (uintptr_t)t514 * 1), t523);
                            goto gm_lb61;
                        }
gm_lb62:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 148, 5);
                    }
gm_lb61:;
                }
gm_lb60:;
                uint64_t t524 = gm_l61;
                uint64_t t525 = (uint64_t)((uint64_t)t524 + (uint64_t)((uint64_t)1ULL));
                gm_l61 = t525;
            }
        }
gm_lb58:;
        void * t526 = (void *)((uint8_t *)&F.l30);
        gm_b16_8 t527 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_b16_8 t528 = GM_LD(gm_b16_8, ((uint8_t *)&t527));
        gm_b0_1 t529 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t526, t528);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t530 = (void *)((uint8_t *)&F.l30);
        uint64_t t531 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
        uint64_t r532; bool o533 = __builtin_add_overflow(t531, ((uint64_t)4ULL), &r532);
        if (o533) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 150, 23);
        uint64_t t534 = r532;
        uint64_t t535 = (uint64_t)t534;
        gm_b0_1 t536 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t530, t535, ((uint64_t)4ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t537 = (void *)((uint8_t *)&F.l30);
        gm_b16_8 t538 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
        gm_b16_8 t539 = GM_LD(gm_b16_8, ((uint8_t *)&t538));
        gm_b0_1 t540 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t537, t539);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memmove(gm_out, ((uint8_t *)&F.l30), 40);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_unwind_a64_bmallpo(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_write_unwind_a64_bmallpo F;
    void * gm_l0; /* o */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    void * gm_l6; /* c */
    uint32_t gm_l8; /* size */
    gm_closure gm_l9; /* entry */
    gm_tgbk6guhht10s gm_l10; /* first */
    uint32_t gm_l11; /* body */
    uint32_t gm_l12; /* from */
    uint64_t gm_l13; /* k */
    uint32_t gm_l14; /* to */
    uint64_t gm_l15; /* n */
    uint64_t gm_l17; /* at */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* j */
    gm_tgbk6guhht10s gm_l21; /* x */
    GM_STACK_CHECK(&F, 2016u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tcqqnfnaj40fd gm_l23;
    gm_tcqqnfnaj40fd gm_l24;
    gm_tmglumfadgmh6 gm_l25;
    gm_t53eh4c3urqgi gm_l26;
    gm_t53eh4c3urqgi gm_l27;
    uint32_t gm_l28;
    {
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_shptrfbv5pcir));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(6));
        gm_tiut22mttpf1c t23;
        gm_f_new_section_avq76k1((void *)&t23, (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t23;
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sfp4ra128ubb3));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(6));
        gm_tiut22mttpf1c t25;
        gm_f_new_section_avq76k1((void *)&t25, (void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t25;
        GM_ST(uint64_t, (((uint8_t *)&F.l1) + 64), ((uint64_t)4ULL));
        GM_ST(uint64_t, (((uint8_t *)&F.l2) + 64), ((uint64_t)4ULL));
        void * t26 = gm_l0;
        uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t26) + 8) + 8));
        uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
        if (o29) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 218, 14);
        uint64_t t30 = r28;
        if (!((uint64_t)(t30) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 218, 13);
        uint32_t t31 = (uint32_t)t30;
        F.l3 = t31;
        void * t32 = gm_l0;
        gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 96));
        gm_l4 = t33;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t35 = gm_l5;
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t37 = (t35 < t36);
                if (!t37) {
                    goto gm_lb1;
                }
                {
                    void * t38 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t40 = gm_l5;
                    {
                        {
                            void * t41 = GM_LD(void *, (((uint8_t *)t38) + (uintptr_t)t40 * 8));
                            gm_l6 = t41;
                            void * t42 = gm_l0;
                            void * t43 = GM_LD(void *, (((uint8_t *)t42) + 64));
                            uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 64) + 8));
                            void * t45 = gm_l6;
                            uint32_t t46 = GM_LD(uint32_t, ((uint8_t *)t45));
                            if ((uintptr_t)t46 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t46, t44, gm_srckkag3ue0m9in, 220, 17);
                            uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t43) + (uintptr_t)t46 * 16) + 8));
                            F.l7 = t47;
                            void * t48 = gm_l6;
                            uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t48) + 8) + 8));
                            if (!((uint64_t)(t49) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 221, 17);
                            uint32_t t50 = (uint32_t)t49;
                            gm_l8 = t50;
                            gm_closure t51 = ((gm_closure){(void *)gm_f_entry_ag7hi7v, (void *)&F.h, cx});
                            gm_l9 = t51;
                            {
                                {
                                    void * t52 = gm_l6;
                                    void * t53 = GM_LD(void *, (((uint8_t *)t52) + 384));
                                    uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)t52) + 384) + 8));
                                    uint8_t t55 = (((uint64_t)0ULL) < t54);
                                    if (t55) {
                                        gm_tgbk6guhht10s t56 = GM_LD(gm_tgbk6guhht10s, (((uint8_t *)t53) + (uintptr_t)((uint64_t)0ULL) * 16));
                                        GM_ST(uint8_t, (uint8_t *)&gm_l23 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l23 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l23 + 20, 0);
                                        GM_ST(gm_tgbk6guhht10s, ((uint8_t *)&gm_l23), t56);
                                        ((uint8_t *)&gm_l23)[16] = 1;
                                    } else {
                                        memset(&gm_l23, 0, sizeof gm_l23);
                                    }
                                    memmove(((uint8_t *)&gm_l24), ((uint8_t *)&gm_l23), 24);
                                    uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l24))[16] != 0);
                                    if (!t57) {
                                        goto gm_lb7;
                                    }
                                    gm_tgbk6guhht10s t58 = GM_LD(gm_tgbk6guhht10s, ((uint8_t *)&gm_l24));
                                    gm_l10 = t58;
                                    uint32_t t59 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                    gm_l11 = t59;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                uint32_t t60 = gm_l8;
                                gm_l11 = t60;
                            }
gm_lb6:;
                            void * t61 = gm_l6;
                            uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t61) + 264) + 8));
                            uint8_t t63 = (t62 > ((uint64_t)0ULL));
                            if (t63) {
                                gm_l12 = ((uint32_t)0ULL);
                                gm_l13 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint32_t t65 = gm_l12;
                                        uint32_t t66 = gm_l11;
                                        uint8_t t67 = (t65 < t66);
                                        if (!t67) {
                                            goto gm_lb8;
                                        }
                                        {
                                            uint32_t t68 = gm_l11;
                                            uint32_t t69 = gm_l12;
                                            uint32_t r70; bool o71 = __builtin_add_overflow(t69, ((uint32_t)1048572ULL), &r70);
                                            if (o71) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 244, 32);
                                            uint32_t t72 = r70;
                                            uint32_t t73 = (t68 < t72 ? t68 : t72);
                                            gm_l14 = t73;
                                            uint64_t t74 = gm_l13;
                                            gm_l15 = t74;
                                            {
                                                for (;;) {
                                                    uint64_t t76 = gm_l15;
                                                    void * t77 = gm_l6;
                                                    uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t77) + 344) + 8));
                                                    uint8_t t79 = (t76 < t78);
                                                    if (!t79) {
                                                        goto gm_lb11;
                                                    }
                                                    void * t80 = gm_l6;
                                                    void * t81 = GM_LD(void *, (((uint8_t *)t80) + 344));
                                                    uint64_t t82 = GM_LD(uint64_t, ((((uint8_t *)t80) + 344) + 8));
                                                    uint64_t t83 = gm_l15;
                                                    if ((uintptr_t)t83 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t83, t82, gm_srckkag3ue0m9in, 246, 43);
                                                    uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)t81) + (uintptr_t)t83 * 4));
                                                    uint32_t t85 = gm_l14;
                                                    uint8_t t86 = (t84 < t85);
                                                    if (!t86) {
                                                        goto gm_lb11;
                                                    }
                                                    {
                                                        uint64_t t87 = gm_l15;
                                                        uint64_t r88; bool o89 = __builtin_add_overflow(t87, ((uint64_t)1ULL), &r88);
                                                        if (o89) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 246, 61);
                                                        uint64_t t90 = r88;
                                                        gm_l15 = t90;
                                                    }
gm_lb13:;
                                                }
                                            }
gm_lb11:;
                                            {
                                                {
                                                    uint32_t t91 = gm_l14;
                                                    uint32_t t92 = gm_l11;
                                                    uint8_t t93 = (t91 < t92);
                                                    if (!t93) {
                                                        goto gm_lb15;
                                                    }
                                                    uint64_t t94 = gm_l15;
                                                    uint64_t t95 = gm_l13;
                                                    uint8_t t96 = (t94 > t95);
                                                    if (!t96) {
                                                        goto gm_lb15;
                                                    }
                                                    uint32_t t97 = gm_l14;
                                                    void * t98 = gm_l6;
                                                    void * t99 = GM_LD(void *, (((uint8_t *)t98) + 344));
                                                    uint64_t t100 = GM_LD(uint64_t, ((((uint8_t *)t98) + 344) + 8));
                                                    uint64_t t101 = gm_l15;
                                                    uint64_t x104 = t101;
                                                    uint64_t r102 = (uint64_t)(x104 - ((uint64_t)1ULL)); bool o103 = r102 > x104;
                                                    if (o103) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 248, 57);
                                                    uint64_t t105 = r102;
                                                    if ((uintptr_t)t105 >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)t105, t100, gm_srckkag3ue0m9in, 248, 49);
                                                    uint32_t t106 = GM_LD(uint32_t, (((uint8_t *)t99) + (uintptr_t)t105 * 4));
                                                    uint32_t x109 = t97;
                                                    uint32_t r107 = (uint32_t)(x109 - t106); bool o108 = r107 > x109;
                                                    if (o108) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 248, 44);
                                                    uint32_t t110 = r107;
                                                    uint8_t t111 = (t110 < ((uint32_t)256ULL));
                                                    if (!t111) {
                                                        goto gm_lb15;
                                                    }
                                                    uint64_t t112 = gm_l15;
                                                    uint64_t x115 = t112;
                                                    uint64_t r113 = (uint64_t)(x115 - ((uint64_t)1ULL)); bool o114 = r113 > x115;
                                                    if (o114) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 249, 21);
                                                    uint64_t t116 = r113;
                                                    gm_l15 = t116;
                                                    void * t117 = gm_l6;
                                                    void * t118 = GM_LD(void *, (((uint8_t *)t117) + 344));
                                                    uint64_t t119 = GM_LD(uint64_t, ((((uint8_t *)t117) + 344) + 8));
                                                    uint64_t t120 = gm_l15;
                                                    if ((uintptr_t)t120 >= (uintptr_t)(t119)) gm_trap_index((uintptr_t)t120, t119, gm_srckkag3ue0m9in, 250, 26);
                                                    uint32_t t121 = GM_LD(uint32_t, (((uint8_t *)t118) + (uintptr_t)t120 * 4));
                                                    gm_l14 = t121;
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                            }
gm_lb14:;
                                            gm_trqfvmjtt4sij t122;
                                            gm_f_list_uvfu1k1((void *)&t122, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll64;
                                            }
                                            F.l16 = t122;
                                            uint32_t t123 = gm_l12;
                                            uint8_t t124 = (t123 > ((uint32_t)0ULL));
                                            if (t124) {
                                                void * t125 = (void *)((uint8_t *)&F.l16);
                                                gm_b0_1 t126 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t125, ((uint8_t)229ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll64;
                                                }
                                            }
                                            void * t127 = gm_l6;
                                            gm_b16_8 t128 = GM_LD(gm_b16_8, (((uint8_t *)t127) + 264));
                                            gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&t128));
                                            void * t130 = (void *)((uint8_t *)&F.l16);
                                            gm_b0_1 t131 = gm_f_unwind_codes_fd7s2ql((void *)NULL, cx, NULL, t129, ((uint8_t)1), t130);
                                            if (gm_unw.kind) {
                                                goto gm_ll64;
                                            }
                                            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                            gm_l17 = t132;
                                            uint64_t t133 = gm_l15;
                                            uint64_t t134 = gm_l13;
                                            uint8_t t135 = (t133 > t134);
                                            if (t135) {
                                                void * t136 = gm_l6;
                                                gm_b16_8 t137 = GM_LD(gm_b16_8, (((uint8_t *)t136) + 304));
                                                gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&t137));
                                                void * t139 = (void *)((uint8_t *)&F.l16);
                                                gm_b0_1 t140 = gm_f_unwind_codes_fd7s2ql((void *)NULL, cx, NULL, t138, ((uint8_t)0), t139);
                                                if (gm_unw.kind) {
                                                    goto gm_ll64;
                                                }
                                            }
                                            gm_closure t141 = gm_l9;
                                            uint32_t t142 = gm_l12;
                                            uint32_t t143 = gm_l14;
                                            void * t144 = (void *)((uint8_t *)&F.l16);
                                            void * t145 = gm_l6;
                                            void * t146 = GM_LD(void *, (((uint8_t *)t145) + 344));
                                            uint64_t t147 = GM_LD(uint64_t, ((((uint8_t *)t145) + 344) + 8));
                                            uint64_t t148 = gm_l13;
                                            uint64_t t149 = gm_l15;
                                            uint64_t t150 = (uintptr_t)t148;
                                            uint64_t t151 = (uintptr_t)t149;
                                            if (t150 > t151 || t151 > (uintptr_t)t147) gm_trap_slice(t150, t151, t147, gm_srckkag3ue0m9in, 257, 41);
                                            uint64_t t152 = ((uintptr_t)t149) - (uintptr_t)t148;
                                            gm_b16_8 t153;
                                            GM_ST(void *, (uint8_t *)&t153, (void *)(((uint8_t *)t146 + (uintptr_t)t148 * 4)));
                                            GM_ST(uintptr_t, (uint8_t *)&t153 + 8, (uintptr_t)(t152));
                                            gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&t153));
                                            uint64_t t155 = gm_l17;
                                            gm_closure t156 = t141;
                                            gm_node *ccx157 = t156.cx;
                                            gm_node cn158; { gm_node *f = gm_find(cx, 587034433); if (f) { cn158 = *f; cn158.next = ccx157; ccx157 = &cn158; } }
                                            void * t159 = t156.code;
                                            gm_b0_1 t160;
                                            if (GM_PTR_TAGGED(t159)) {
                                                ((void (*)(uint32_t, uint32_t, void *, gm_b16_8, uint64_t))GM_PTR_UNTAG(t159))(t142, t143, t144, t154, t155);
                                            } else {
                                                t160 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, void *, gm_b16_8, uint64_t))t159)(t156.env, ccx157, NULL, t142, t143, t144, t154, t155);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll64;
                                            }
                                            uint32_t t161 = gm_l14;
                                            gm_l12 = t161;
                                            uint64_t t162 = gm_l15;
                                            gm_l13 = t162;
                                        }
gm_lb10:;
                                    }
                                }
                                goto gm_ls163;
gm_ll64:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                if (gm_unw.kind == GM_BREAK) {
                                gm_unw.kind = GM_NONE; goto gm_lb8; }
                                if (gm_unw.kind == GM_CONTINUE) {
                                gm_unw.kind = GM_NONE; goto gm_lb10; }
                                }
                                goto gm_ll34;
gm_ls163:;
gm_lb8:;
                            }
                            void * t164 = gm_l6;
                            gm_b16_8 t165 = GM_LD(gm_b16_8, (((uint8_t *)t164) + 384));
                            gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&t165));
                            gm_l18 = t166;
                            gm_l19 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t168 = gm_l19;
                                    uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                    uint8_t t170 = (t168 < t169);
                                    if (!t170) {
                                        goto gm_lb16;
                                    }
                                    {
                                        uint64_t t171 = gm_l19;
                                        void * t172 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                        uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                        uint64_t t174 = gm_l19;
                                        gm_tgbk6guhht10s t175 = GM_LD(gm_tgbk6guhht10s, (((uint8_t *)t172) + (uintptr_t)t174 * 16));
                                        GM_ST(uint64_t, ((uint8_t *)&gm_l25 + 0), t171);
                                        GM_ST(gm_tgbk6guhht10s, ((uint8_t *)&gm_l25 + 8), t175);
                                        {
                                            {
                                                uint64_t t176 = GM_LD(uint64_t, ((uint8_t *)&gm_l25));
                                                gm_l20 = t176;
                                                gm_tgbk6guhht10s t177 = GM_LD(gm_tgbk6guhht10s, (((uint8_t *)&gm_l25) + 8));
                                                gm_l21 = t177;
                                                gm_trqfvmjtt4sij t178;
                                                gm_f_list_uvfu1k1((void *)&t178, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_ll167;
                                                }
                                                F.l22 = t178;
                                                void * t179 = (void *)((uint8_t *)&F.l22);
                                                gm_b0_1 t180 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t179, ((uint8_t)229ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll167;
                                                }
                                                int64_t t181 = GM_LD(int64_t, (((uint8_t *)&gm_l21) + 8));
                                                uint8_t t182 = (t181 < ((int64_t)0LL));
                                                if (t182) {
                                                    gm_t53eh4c3urqgi t183;
                                                    GM_ST(uint8_t, (uint8_t *)&t183 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t183 + 6, 0);
                                                    GM_ST(uint8_t, (uint8_t *)&t183 + 17, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t183 + 18, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t183 + 20, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t183 + 0), ((uint32_t)0ULL));
                                                    GM_ST(uint8_t, ((uint8_t *)&t183 + 4), ((uint8_t)29ULL));
                                                    GM_ST(int64_t, ((uint8_t *)&t183 + 8), ((int64_t)16LL));
                                                    GM_ST(uint8_t, ((uint8_t *)&t183 + 16), ((uint8_t)1));
                                                    gm_l26 = t183;
                                                    void * t184 = (void *)((uint8_t *)&gm_l26);
                                                    void * t185 = (void *)((uint8_t *)&F.l22);
                                                    gm_b0_1 t186 = gm_f_unwind_code_0kpk6o5((void *)NULL, cx, NULL, t184, t185);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll167;
                                                    }
                                                } else {
                                                    int64_t t187 = GM_LD(int64_t, (((uint8_t *)&gm_l21) + 8));
                                                    gm_t53eh4c3urqgi t188;
                                                    GM_ST(uint8_t, (uint8_t *)&t188 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t188 + 6, 0);
                                                    GM_ST(uint8_t, (uint8_t *)&t188 + 17, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t188 + 18, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t188 + 20, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t188 + 0), ((uint32_t)0ULL));
                                                    GM_ST(uint8_t, ((uint8_t *)&t188 + 4), ((uint8_t)30ULL));
                                                    GM_ST(int64_t, ((uint8_t *)&t188 + 8), t187);
                                                    GM_ST(uint8_t, ((uint8_t *)&t188 + 16), ((uint8_t)0));
                                                    gm_l27 = t188;
                                                    void * t189 = (void *)((uint8_t *)&gm_l27);
                                                    void * t190 = (void *)((uint8_t *)&F.l22);
                                                    gm_b0_1 t191 = gm_f_unwind_code_0kpk6o5((void *)NULL, cx, NULL, t189, t190);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll167;
                                                    }
                                                    void * t192 = gm_l6;
                                                    gm_b16_8 t193 = GM_LD(gm_b16_8, (((uint8_t *)t192) + 264));
                                                    gm_b16_8 t194 = GM_LD(gm_b16_8, ((uint8_t *)&t193));
                                                    void * t195 = (void *)((uint8_t *)&F.l22);
                                                    gm_b0_1 t196 = gm_f_unwind_codes_fd7s2ql((void *)NULL, cx, NULL, t194, ((uint8_t)1), t195);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll167;
                                                    }
                                                }
                                                int64_t t197 = GM_LD(int64_t, (((uint8_t *)&gm_l21) + 8));
                                                uint8_t t198 = (t197 < ((int64_t)0LL));
                                                if (t198) {
                                                    void * t199 = (void *)((uint8_t *)&F.l22);
                                                    gm_b0_1 t200 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t199, ((uint8_t)228ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll167;
                                                    }
                                                }
                                                gm_closure t201 = gm_l9;
                                                uint32_t t202 = GM_LD(uint32_t, ((uint8_t *)&gm_l21));
                                                uint64_t t203 = gm_l20;
                                                uint64_t r204; bool o205 = __builtin_add_overflow(t203, ((uint64_t)1ULL), &r204);
                                                if (o205) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 271, 27);
                                                uint64_t t206 = r204;
                                                void * t207 = gm_l6;
                                                uint64_t t208 = GM_LD(uint64_t, ((((uint8_t *)t207) + 384) + 8));
                                                uint8_t t209 = (t206 < t208);
                                                if (t209) {
                                                    void * t210 = gm_l6;
                                                    void * t211 = GM_LD(void *, (((uint8_t *)t210) + 384));
                                                    uint64_t t212 = GM_LD(uint64_t, ((((uint8_t *)t210) + 384) + 8));
                                                    uint64_t t213 = gm_l20;
                                                    uint64_t r214; bool o215 = __builtin_add_overflow(t213, ((uint64_t)1ULL), &r214);
                                                    if (o215) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 271, 58);
                                                    uint64_t t216 = r214;
                                                    if ((uintptr_t)t216 >= (uintptr_t)(t212)) gm_trap_index((uintptr_t)t216, t212, gm_srckkag3ue0m9in, 271, 50);
                                                    uint32_t t217 = GM_LD(uint32_t, (((uint8_t *)t211) + (uintptr_t)t216 * 16));
                                                    gm_l28 = t217;
                                                } else {
                                                    uint32_t t218 = gm_l8;
                                                    gm_l28 = t218;
                                                }
                                                uint32_t t219 = gm_l28;
                                                void * t220 = (void *)((uint8_t *)&F.l22);
                                                gm_b16_8 t221 = gm_f_empty_slice_d914i5u();
                                                gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
                                                gm_closure t223 = t201;
                                                gm_node *ccx224 = t223.cx;
                                                gm_node cn225; { gm_node *f = gm_find(cx, 587034433); if (f) { cn225 = *f; cn225.next = ccx224; ccx224 = &cn225; } }
                                                void * t226 = t223.code;
                                                gm_b0_1 t227;
                                                if (GM_PTR_TAGGED(t226)) {
                                                    ((void (*)(uint32_t, uint32_t, void *, gm_b16_8, uint64_t))GM_PTR_UNTAG(t226))(t202, t219, t220, t222, ((uint64_t)0ULL));
                                                } else {
                                                    t227 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, void *, gm_b16_8, uint64_t))t226)(t223.env, ccx224, NULL, t202, t219, t220, t222, ((uint64_t)0ULL));
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll167;
                                                }
                                                goto gm_lb19;
                                            }
gm_lb20:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 262, 9);
                                        }
gm_lb19:;
                                    }
gm_lb18:;
                                    uint64_t t228 = gm_l19;
                                    uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                                    gm_l19 = t229;
                                }
                            }
                            goto gm_ls230;
gm_ll167:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb16; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb18; }
                            }
                            goto gm_ll34;
gm_ls230:;
gm_lb16:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 219, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t231 = gm_l5;
                uint64_t t232 = (uint64_t)((uint64_t)t231 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t232;
            }
        }
        goto gm_ls233;
gm_ll34:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls233:;
gm_lb1:;
    }
    {
        void * t234 = gm_l0;
        void * t235 = (void *)(((uint8_t *)t234) + 8);
        gm_b0_1 t236 = gm_f_push_gcfo68g((void *)NULL, cx, NULL, t235, &(*(gm_tiut22mttpf1c *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t237 = gm_l0;
        void * t238 = (void *)(((uint8_t *)t237) + 8);
        gm_b0_1 t239 = gm_f_push_gcfo68g((void *)NULL, cx, NULL, t238, &(*(gm_tiut22mttpf1c *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_unwind_a64_bmallpo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_write_unwind_a64_bmallpo F;
    void * gm_l0; /* o */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    void * gm_l6; /* c */
    uint32_t gm_l8; /* size */
    gm_closure gm_l9; /* entry */
    gm_tgbk6guhht10s gm_l10; /* first */
    uint32_t gm_l11; /* body */
    uint32_t gm_l12; /* from */
    uint64_t gm_l13; /* k */
    uint32_t gm_l14; /* to */
    uint64_t gm_l15; /* n */
    uint64_t gm_l17; /* at */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* j */
    gm_tgbk6guhht10s gm_l21; /* x */
    GM_STACK_CHECK(&F, 2016u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tcqqnfnaj40fd gm_l23;
    gm_tcqqnfnaj40fd gm_l24;
    gm_tmglumfadgmh6 gm_l25;
    gm_t53eh4c3urqgi gm_l26;
    gm_t53eh4c3urqgi gm_l27;
    uint32_t gm_l28;
    {
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_shptrfbv5pcir));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(6));
        gm_tiut22mttpf1c t23;
        gm_f_new_section_avq76k1_sso7d0d((void *)&t23, (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t23;
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sfp4ra128ubb3));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(6));
        gm_tiut22mttpf1c t25;
        gm_f_new_section_avq76k1_sso7d0d((void *)&t25, (void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t25;
        GM_ST(uint64_t, (((uint8_t *)&F.l1) + 64), ((uint64_t)4ULL));
        GM_ST(uint64_t, (((uint8_t *)&F.l2) + 64), ((uint64_t)4ULL));
        void * t26 = gm_l0;
        uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t26) + 8) + 8));
        uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
        if (o29) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 218, 14);
        uint64_t t30 = r28;
        if (!((uint64_t)(t30) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 218, 13);
        uint32_t t31 = (uint32_t)t30;
        F.l3 = t31;
        void * t32 = gm_l0;
        gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 96));
        gm_l4 = t33;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t35 = gm_l5;
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t37 = (t35 < t36);
                if (!t37) {
                    goto gm_lb1;
                }
                {
                    void * t38 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t40 = gm_l5;
                    {
                        {
                            void * t41 = GM_LD(void *, (((uint8_t *)t38) + (uintptr_t)t40 * 8));
                            gm_l6 = t41;
                            void * t42 = gm_l0;
                            void * t43 = GM_LD(void *, (((uint8_t *)t42) + 64));
                            uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 64) + 8));
                            void * t45 = gm_l6;
                            uint32_t t46 = GM_LD(uint32_t, ((uint8_t *)t45));
                            if ((uintptr_t)t46 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t46, t44, gm_srckkag3ue0m9in, 220, 17);
                            uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t43) + (uintptr_t)t46 * 16) + 8));
                            F.l7 = t47;
                            void * t48 = gm_l6;
                            uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t48) + 8) + 8));
                            if (!((uint64_t)(t49) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 221, 17);
                            uint32_t t50 = (uint32_t)t49;
                            gm_l8 = t50;
                            gm_closure t51 = ((gm_closure){(void *)gm_f_entry_ag7hi7v, (void *)&F.h, cx});
                            gm_l9 = t51;
                            {
                                {
                                    void * t52 = gm_l6;
                                    void * t53 = GM_LD(void *, (((uint8_t *)t52) + 384));
                                    uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)t52) + 384) + 8));
                                    uint8_t t55 = (((uint64_t)0ULL) < t54);
                                    if (t55) {
                                        gm_tgbk6guhht10s t56 = GM_LD(gm_tgbk6guhht10s, (((uint8_t *)t53) + (uintptr_t)((uint64_t)0ULL) * 16));
                                        GM_ST(uint8_t, (uint8_t *)&gm_l23 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l23 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l23 + 20, 0);
                                        GM_ST(gm_tgbk6guhht10s, ((uint8_t *)&gm_l23), t56);
                                        ((uint8_t *)&gm_l23)[16] = 1;
                                    } else {
                                        memset(&gm_l23, 0, sizeof gm_l23);
                                    }
                                    memmove(((uint8_t *)&gm_l24), ((uint8_t *)&gm_l23), 24);
                                    uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l24))[16] != 0);
                                    if (!t57) {
                                        goto gm_lb7;
                                    }
                                    gm_tgbk6guhht10s t58 = GM_LD(gm_tgbk6guhht10s, ((uint8_t *)&gm_l24));
                                    gm_l10 = t58;
                                    uint32_t t59 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                    gm_l11 = t59;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                uint32_t t60 = gm_l8;
                                gm_l11 = t60;
                            }
gm_lb6:;
                            void * t61 = gm_l6;
                            uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t61) + 264) + 8));
                            uint8_t t63 = (t62 > ((uint64_t)0ULL));
                            if (t63) {
                                gm_l12 = ((uint32_t)0ULL);
                                gm_l13 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint32_t t65 = gm_l12;
                                        uint32_t t66 = gm_l11;
                                        uint8_t t67 = (t65 < t66);
                                        if (!t67) {
                                            goto gm_lb8;
                                        }
                                        {
                                            uint32_t t68 = gm_l11;
                                            uint32_t t69 = gm_l12;
                                            uint32_t r70; bool o71 = __builtin_add_overflow(t69, ((uint32_t)1048572ULL), &r70);
                                            if (o71) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 244, 32);
                                            uint32_t t72 = r70;
                                            uint32_t t73 = (t68 < t72 ? t68 : t72);
                                            gm_l14 = t73;
                                            uint64_t t74 = gm_l13;
                                            gm_l15 = t74;
                                            {
                                                for (;;) {
                                                    uint64_t t76 = gm_l15;
                                                    void * t77 = gm_l6;
                                                    uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t77) + 344) + 8));
                                                    uint8_t t79 = (t76 < t78);
                                                    if (!t79) {
                                                        goto gm_lb11;
                                                    }
                                                    void * t80 = gm_l6;
                                                    void * t81 = GM_LD(void *, (((uint8_t *)t80) + 344));
                                                    uint64_t t82 = GM_LD(uint64_t, ((((uint8_t *)t80) + 344) + 8));
                                                    uint64_t t83 = gm_l15;
                                                    if ((uintptr_t)t83 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t83, t82, gm_srckkag3ue0m9in, 246, 43);
                                                    uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)t81) + (uintptr_t)t83 * 4));
                                                    uint32_t t85 = gm_l14;
                                                    uint8_t t86 = (t84 < t85);
                                                    if (!t86) {
                                                        goto gm_lb11;
                                                    }
                                                    {
                                                        uint64_t t87 = gm_l15;
                                                        uint64_t r88; bool o89 = __builtin_add_overflow(t87, ((uint64_t)1ULL), &r88);
                                                        if (o89) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 246, 61);
                                                        uint64_t t90 = r88;
                                                        gm_l15 = t90;
                                                    }
gm_lb13:;
                                                }
                                            }
gm_lb11:;
                                            {
                                                {
                                                    uint32_t t91 = gm_l14;
                                                    uint32_t t92 = gm_l11;
                                                    uint8_t t93 = (t91 < t92);
                                                    if (!t93) {
                                                        goto gm_lb15;
                                                    }
                                                    uint64_t t94 = gm_l15;
                                                    uint64_t t95 = gm_l13;
                                                    uint8_t t96 = (t94 > t95);
                                                    if (!t96) {
                                                        goto gm_lb15;
                                                    }
                                                    uint32_t t97 = gm_l14;
                                                    void * t98 = gm_l6;
                                                    void * t99 = GM_LD(void *, (((uint8_t *)t98) + 344));
                                                    uint64_t t100 = GM_LD(uint64_t, ((((uint8_t *)t98) + 344) + 8));
                                                    uint64_t t101 = gm_l15;
                                                    uint64_t x104 = t101;
                                                    uint64_t r102 = (uint64_t)(x104 - ((uint64_t)1ULL)); bool o103 = r102 > x104;
                                                    if (o103) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 248, 57);
                                                    uint64_t t105 = r102;
                                                    if ((uintptr_t)t105 >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)t105, t100, gm_srckkag3ue0m9in, 248, 49);
                                                    uint32_t t106 = GM_LD(uint32_t, (((uint8_t *)t99) + (uintptr_t)t105 * 4));
                                                    uint32_t x109 = t97;
                                                    uint32_t r107 = (uint32_t)(x109 - t106); bool o108 = r107 > x109;
                                                    if (o108) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 248, 44);
                                                    uint32_t t110 = r107;
                                                    uint8_t t111 = (t110 < ((uint32_t)256ULL));
                                                    if (!t111) {
                                                        goto gm_lb15;
                                                    }
                                                    uint64_t t112 = gm_l15;
                                                    uint64_t x115 = t112;
                                                    uint64_t r113 = (uint64_t)(x115 - ((uint64_t)1ULL)); bool o114 = r113 > x115;
                                                    if (o114) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 249, 21);
                                                    uint64_t t116 = r113;
                                                    gm_l15 = t116;
                                                    void * t117 = gm_l6;
                                                    void * t118 = GM_LD(void *, (((uint8_t *)t117) + 344));
                                                    uint64_t t119 = GM_LD(uint64_t, ((((uint8_t *)t117) + 344) + 8));
                                                    uint64_t t120 = gm_l15;
                                                    if ((uintptr_t)t120 >= (uintptr_t)(t119)) gm_trap_index((uintptr_t)t120, t119, gm_srckkag3ue0m9in, 250, 26);
                                                    uint32_t t121 = GM_LD(uint32_t, (((uint8_t *)t118) + (uintptr_t)t120 * 4));
                                                    gm_l14 = t121;
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                            }
gm_lb14:;
                                            gm_trqfvmjtt4sij t122;
                                            gm_f_list_uvfu1k1_sso7d0d((void *)&t122, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll64;
                                            }
                                            F.l16 = t122;
                                            uint32_t t123 = gm_l12;
                                            uint8_t t124 = (t123 > ((uint32_t)0ULL));
                                            if (t124) {
                                                void * t125 = (void *)((uint8_t *)&F.l16);
                                                gm_b0_1 t126 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t125, ((uint8_t)229ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll64;
                                                }
                                            }
                                            void * t127 = gm_l6;
                                            gm_b16_8 t128 = GM_LD(gm_b16_8, (((uint8_t *)t127) + 264));
                                            gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&t128));
                                            void * t130 = (void *)((uint8_t *)&F.l16);
                                            gm_b0_1 t131 = gm_f_unwind_codes_fd7s2ql_sso7d0d((void *)NULL, cx, NULL, t129, ((uint8_t)1), t130);
                                            if (gm_unw.kind) {
                                                goto gm_ll64;
                                            }
                                            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                            gm_l17 = t132;
                                            uint64_t t133 = gm_l15;
                                            uint64_t t134 = gm_l13;
                                            uint8_t t135 = (t133 > t134);
                                            if (t135) {
                                                void * t136 = gm_l6;
                                                gm_b16_8 t137 = GM_LD(gm_b16_8, (((uint8_t *)t136) + 304));
                                                gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&t137));
                                                void * t139 = (void *)((uint8_t *)&F.l16);
                                                gm_b0_1 t140 = gm_f_unwind_codes_fd7s2ql_sso7d0d((void *)NULL, cx, NULL, t138, ((uint8_t)0), t139);
                                                if (gm_unw.kind) {
                                                    goto gm_ll64;
                                                }
                                            }
                                            gm_closure t141 = gm_l9;
                                            uint32_t t142 = gm_l12;
                                            uint32_t t143 = gm_l14;
                                            void * t144 = (void *)((uint8_t *)&F.l16);
                                            void * t145 = gm_l6;
                                            void * t146 = GM_LD(void *, (((uint8_t *)t145) + 344));
                                            uint64_t t147 = GM_LD(uint64_t, ((((uint8_t *)t145) + 344) + 8));
                                            uint64_t t148 = gm_l13;
                                            uint64_t t149 = gm_l15;
                                            uint64_t t150 = (uintptr_t)t148;
                                            uint64_t t151 = (uintptr_t)t149;
                                            if (t150 > t151 || t151 > (uintptr_t)t147) gm_trap_slice(t150, t151, t147, gm_srckkag3ue0m9in, 257, 41);
                                            uint64_t t152 = ((uintptr_t)t149) - (uintptr_t)t148;
                                            gm_b16_8 t153;
                                            GM_ST(void *, (uint8_t *)&t153, (void *)(((uint8_t *)t146 + (uintptr_t)t148 * 4)));
                                            GM_ST(uintptr_t, (uint8_t *)&t153 + 8, (uintptr_t)(t152));
                                            gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&t153));
                                            uint64_t t155 = gm_l17;
                                            gm_closure t156 = t141;
                                            gm_node *ccx157 = t156.cx;
                                            gm_node cn158; { gm_node *f = gm_find(cx, 587034433); if (f) { cn158 = *f; cn158.next = ccx157; ccx157 = &cn158; } }
                                            void * t159 = t156.code;
                                            gm_b0_1 t160;
                                            if (GM_PTR_TAGGED(t159)) {
                                                ((void (*)(uint32_t, uint32_t, void *, gm_b16_8, uint64_t))GM_PTR_UNTAG(t159))(t142, t143, t144, t154, t155);
                                            } else {
                                                t160 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, void *, gm_b16_8, uint64_t))t159)(t156.env, ccx157, NULL, t142, t143, t144, t154, t155);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll64;
                                            }
                                            uint32_t t161 = gm_l14;
                                            gm_l12 = t161;
                                            uint64_t t162 = gm_l15;
                                            gm_l13 = t162;
                                        }
gm_lb10:;
                                    }
                                }
                                goto gm_ls163;
gm_ll64:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                if (gm_unw.kind == GM_BREAK) {
                                gm_unw.kind = GM_NONE; goto gm_lb8; }
                                if (gm_unw.kind == GM_CONTINUE) {
                                gm_unw.kind = GM_NONE; goto gm_lb10; }
                                }
                                goto gm_ll34;
gm_ls163:;
gm_lb8:;
                            }
                            void * t164 = gm_l6;
                            gm_b16_8 t165 = GM_LD(gm_b16_8, (((uint8_t *)t164) + 384));
                            gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&t165));
                            gm_l18 = t166;
                            gm_l19 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t168 = gm_l19;
                                    uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                    uint8_t t170 = (t168 < t169);
                                    if (!t170) {
                                        goto gm_lb16;
                                    }
                                    {
                                        uint64_t t171 = gm_l19;
                                        void * t172 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                        uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                        uint64_t t174 = gm_l19;
                                        gm_tgbk6guhht10s t175 = GM_LD(gm_tgbk6guhht10s, (((uint8_t *)t172) + (uintptr_t)t174 * 16));
                                        GM_ST(uint64_t, ((uint8_t *)&gm_l25 + 0), t171);
                                        GM_ST(gm_tgbk6guhht10s, ((uint8_t *)&gm_l25 + 8), t175);
                                        {
                                            {
                                                uint64_t t176 = GM_LD(uint64_t, ((uint8_t *)&gm_l25));
                                                gm_l20 = t176;
                                                gm_tgbk6guhht10s t177 = GM_LD(gm_tgbk6guhht10s, (((uint8_t *)&gm_l25) + 8));
                                                gm_l21 = t177;
                                                gm_trqfvmjtt4sij t178;
                                                gm_f_list_uvfu1k1_sso7d0d((void *)&t178, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_ll167;
                                                }
                                                F.l22 = t178;
                                                void * t179 = (void *)((uint8_t *)&F.l22);
                                                gm_b0_1 t180 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t179, ((uint8_t)229ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll167;
                                                }
                                                int64_t t181 = GM_LD(int64_t, (((uint8_t *)&gm_l21) + 8));
                                                uint8_t t182 = (t181 < ((int64_t)0LL));
                                                if (t182) {
                                                    gm_t53eh4c3urqgi t183;
                                                    GM_ST(uint8_t, (uint8_t *)&t183 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t183 + 6, 0);
                                                    GM_ST(uint8_t, (uint8_t *)&t183 + 17, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t183 + 18, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t183 + 20, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t183 + 0), ((uint32_t)0ULL));
                                                    GM_ST(uint8_t, ((uint8_t *)&t183 + 4), ((uint8_t)29ULL));
                                                    GM_ST(int64_t, ((uint8_t *)&t183 + 8), ((int64_t)16LL));
                                                    GM_ST(uint8_t, ((uint8_t *)&t183 + 16), ((uint8_t)1));
                                                    gm_l26 = t183;
                                                    void * t184 = (void *)((uint8_t *)&gm_l26);
                                                    void * t185 = (void *)((uint8_t *)&F.l22);
                                                    gm_b0_1 t186 = gm_f_unwind_code_0kpk6o5_sso7d0d((void *)NULL, cx, NULL, t184, t185);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll167;
                                                    }
                                                } else {
                                                    int64_t t187 = GM_LD(int64_t, (((uint8_t *)&gm_l21) + 8));
                                                    gm_t53eh4c3urqgi t188;
                                                    GM_ST(uint8_t, (uint8_t *)&t188 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t188 + 6, 0);
                                                    GM_ST(uint8_t, (uint8_t *)&t188 + 17, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t188 + 18, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t188 + 20, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t188 + 0), ((uint32_t)0ULL));
                                                    GM_ST(uint8_t, ((uint8_t *)&t188 + 4), ((uint8_t)30ULL));
                                                    GM_ST(int64_t, ((uint8_t *)&t188 + 8), t187);
                                                    GM_ST(uint8_t, ((uint8_t *)&t188 + 16), ((uint8_t)0));
                                                    gm_l27 = t188;
                                                    void * t189 = (void *)((uint8_t *)&gm_l27);
                                                    void * t190 = (void *)((uint8_t *)&F.l22);
                                                    gm_b0_1 t191 = gm_f_unwind_code_0kpk6o5_sso7d0d((void *)NULL, cx, NULL, t189, t190);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll167;
                                                    }
                                                    void * t192 = gm_l6;
                                                    gm_b16_8 t193 = GM_LD(gm_b16_8, (((uint8_t *)t192) + 264));
                                                    gm_b16_8 t194 = GM_LD(gm_b16_8, ((uint8_t *)&t193));
                                                    void * t195 = (void *)((uint8_t *)&F.l22);
                                                    gm_b0_1 t196 = gm_f_unwind_codes_fd7s2ql_sso7d0d((void *)NULL, cx, NULL, t194, ((uint8_t)1), t195);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll167;
                                                    }
                                                }
                                                int64_t t197 = GM_LD(int64_t, (((uint8_t *)&gm_l21) + 8));
                                                uint8_t t198 = (t197 < ((int64_t)0LL));
                                                if (t198) {
                                                    void * t199 = (void *)((uint8_t *)&F.l22);
                                                    gm_b0_1 t200 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t199, ((uint8_t)228ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll167;
                                                    }
                                                }
                                                gm_closure t201 = gm_l9;
                                                uint32_t t202 = GM_LD(uint32_t, ((uint8_t *)&gm_l21));
                                                uint64_t t203 = gm_l20;
                                                uint64_t r204; bool o205 = __builtin_add_overflow(t203, ((uint64_t)1ULL), &r204);
                                                if (o205) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 271, 27);
                                                uint64_t t206 = r204;
                                                void * t207 = gm_l6;
                                                uint64_t t208 = GM_LD(uint64_t, ((((uint8_t *)t207) + 384) + 8));
                                                uint8_t t209 = (t206 < t208);
                                                if (t209) {
                                                    void * t210 = gm_l6;
                                                    void * t211 = GM_LD(void *, (((uint8_t *)t210) + 384));
                                                    uint64_t t212 = GM_LD(uint64_t, ((((uint8_t *)t210) + 384) + 8));
                                                    uint64_t t213 = gm_l20;
                                                    uint64_t r214; bool o215 = __builtin_add_overflow(t213, ((uint64_t)1ULL), &r214);
                                                    if (o215) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 271, 58);
                                                    uint64_t t216 = r214;
                                                    if ((uintptr_t)t216 >= (uintptr_t)(t212)) gm_trap_index((uintptr_t)t216, t212, gm_srckkag3ue0m9in, 271, 50);
                                                    uint32_t t217 = GM_LD(uint32_t, (((uint8_t *)t211) + (uintptr_t)t216 * 16));
                                                    gm_l28 = t217;
                                                } else {
                                                    uint32_t t218 = gm_l8;
                                                    gm_l28 = t218;
                                                }
                                                uint32_t t219 = gm_l28;
                                                void * t220 = (void *)((uint8_t *)&F.l22);
                                                gm_b16_8 t221 = gm_f_empty_slice_d914i5u();
                                                gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
                                                gm_closure t223 = t201;
                                                gm_node *ccx224 = t223.cx;
                                                gm_node cn225; { gm_node *f = gm_find(cx, 587034433); if (f) { cn225 = *f; cn225.next = ccx224; ccx224 = &cn225; } }
                                                void * t226 = t223.code;
                                                gm_b0_1 t227;
                                                if (GM_PTR_TAGGED(t226)) {
                                                    ((void (*)(uint32_t, uint32_t, void *, gm_b16_8, uint64_t))GM_PTR_UNTAG(t226))(t202, t219, t220, t222, ((uint64_t)0ULL));
                                                } else {
                                                    t227 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t, uint32_t, void *, gm_b16_8, uint64_t))t226)(t223.env, ccx224, NULL, t202, t219, t220, t222, ((uint64_t)0ULL));
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll167;
                                                }
                                                goto gm_lb19;
                                            }
gm_lb20:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 262, 9);
                                        }
gm_lb19:;
                                    }
gm_lb18:;
                                    uint64_t t228 = gm_l19;
                                    uint64_t t229 = (uint64_t)((uint64_t)t228 + (uint64_t)((uint64_t)1ULL));
                                    gm_l19 = t229;
                                }
                            }
                            goto gm_ls230;
gm_ll167:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb16; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb18; }
                            }
                            goto gm_ll34;
gm_ls230:;
gm_lb16:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 219, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t231 = gm_l5;
                uint64_t t232 = (uint64_t)((uint64_t)t231 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t232;
            }
        }
        goto gm_ls233;
gm_ll34:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls233:;
gm_lb1:;
    }
    {
        void * t234 = gm_l0;
        void * t235 = (void *)(((uint8_t *)t234) + 8);
        gm_b0_1 t236 = gm_f_push_gcfo68g_sso7d0d((void *)NULL, cx, NULL, t235, &(*(gm_tiut22mttpf1c *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t237 = gm_l0;
        void * t238 = (void *)(((uint8_t *)t237) + 8);
        gm_b0_1 t239 = gm_f_push_gcfo68g_sso7d0d((void *)NULL, cx, NULL, t238, &(*(gm_tiut22mttpf1c *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_unwind_ko9mdeg(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_write_unwind_ko9mdeg F;
    void * gm_l0; /* o */
    uint32_t gm_l4; /* xsec */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    void * gm_l7; /* c */
    uint64_t gm_l9; /* k */
    gm_closure gm_l11; /* put */
    gm_t2abnvcnt53ot gm_l13; /* <tmp> */
    gm_tpvg3mjn3dp06 gm_l14; /* <tmp> */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint8_t gm_l17; /* x */
    uint64_t gm_l18; /* n */
    uint64_t gm_l19; /* at */
    uint64_t gm_l20; /* from */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint32_t gm_l25; /* sec */
    uint64_t gm_l26; /* x */
    GM_STACK_CHECK(&F, 2222u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l27;
    {
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_shptrfbv5pcir));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(6));
        gm_tiut22mttpf1c t21;
        gm_f_new_section_avq76k1((void *)&t21, (void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t21;
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sfp4ra128ubb3));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(6));
        gm_tiut22mttpf1c t23;
        gm_f_new_section_avq76k1((void *)&t23, (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t23;
        GM_ST(uint64_t, (((uint8_t *)&F.l1) + 64), ((uint64_t)4ULL));
        GM_ST(uint64_t, (((uint8_t *)&F.l2) + 64), ((uint64_t)4ULL));
        gm_ti1pf1a08scv7 t24;
        gm_f_hash_map_f21u7fu((void *)&t24, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t24;
        void * t25 = gm_l0;
        uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
        uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
        if (o28) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 163, 14);
        uint64_t t29 = r27;
        if (!((uint64_t)(t29) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 163, 13);
        uint32_t t30 = (uint32_t)t29;
        gm_l4 = t30;
        void * t31 = gm_l0;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 96));
        gm_l5 = t32;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t34 = gm_l6;
                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t36 = (t34 < t35);
                if (!t36) {
                    goto gm_lb1;
                }
                {
                    void * t37 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t39 = gm_l6;
                    {
                        {
                            void * t40 = GM_LD(void *, (((uint8_t *)t37) + (uintptr_t)t39 * 8));
                            gm_l7 = t40;
                            void * t41 = gm_l7;
                            uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t41) + 264) + 8));
                            uint8_t t43 = ((t42 == ((uint64_t)0ULL)));
                            if (t43) {
                                goto gm_lb3;
                            }
                            {
                                gm_trqfvmjtt4sij t44;
                                gm_f_list_uvfu1k1((void *)&t44, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll33;
                                }
                                F.l8 = t44;
                            }
                            void * t45 = gm_l7;
                            uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 264) + 8));
                            gm_l9 = t46;
                            {
                                for (;;) {
                                    uint64_t t48 = gm_l9;
                                    uint8_t t49 = (t48 > ((uint64_t)0ULL));
                                    if (!t49) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t50 = gm_l9;
                                        uint64_t x53 = t50;
                                        uint64_t r51 = (uint64_t)(x53 - ((uint64_t)1ULL)); bool o52 = r51 > x53;
                                        if (o52) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 169, 13);
                                        uint64_t t54 = r51;
                                        gm_l9 = t54;
                                        void * t55 = gm_l7;
                                        void * t56 = GM_LD(void *, (((uint8_t *)t55) + 264));
                                        uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t55) + 264) + 8));
                                        uint64_t t58 = gm_l9;
                                        if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srckkag3ue0m9in, 170, 18);
                                        memmove(((uint8_t *)&F.l10), (((uint8_t *)t56) + (uintptr_t)t58 * 24), 24);
                                        gm_closure t59 = ((gm_closure){(void *)gm_f_put_8v8k9ec, (void *)&F.h, cx});
                                        gm_l11 = t59;
                                        uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 4));
                                        uint8_t t61 = ((t60 == ((uint8_t)255ULL)));
                                        if (t61) {
                                            int64_t t62 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                            uint8_t t63 = (t62 <= ((int64_t)128LL));
                                            if (t63) {
                                                gm_closure t64 = gm_l11;
                                                int64_t t65 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                if (((int64_t)8LL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 176, 41);
                                                if (t65 == ((int64_t)(-9223372036854775807LL - 1)) && ((int64_t)8LL) == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srckkag3ue0m9in, 176, 41);
                                                int64_t t66 = (int64_t)(t65 / ((int64_t)8LL));
                                                int64_t r67; bool o68 = __builtin_sub_overflow(t66, ((int64_t)1LL), &r67);
                                                if (o68) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 176, 41);
                                                int64_t t69 = r67;
                                                if (!((int64_t)(t69) >= 0 && (int64_t)(t69) <= 255LL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 176, 40);
                                                uint8_t t70 = (uint8_t)t69;
                                                gm_closure t71 = t64;
                                                gm_node *ccx72 = t71.cx;
                                                gm_node cn73; { gm_node *f = gm_find(cx, 587034433); if (f) { cn73 = *f; cn73.next = ccx72; ccx72 = &cn73; } }
                                                void * t74 = t71.code;
                                                gm_b0_1 t75;
                                                if (GM_PTR_TAGGED(t74)) {
                                                    ((void (*)(uint8_t, uint8_t))GM_PTR_UNTAG(t74))(((uint8_t)2ULL), t70);
                                                } else {
                                                    t75 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t, uint8_t))t74)(t71.env, ccx72, NULL, ((uint8_t)2ULL), t70);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll47;
                                                }
                                            } else {
                                                int64_t t76 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                int64_t r77; bool o78 = __builtin_mul_overflow(((int64_t)8LL), ((int64_t)65536LL), &r77);
                                                if (o78) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 176, 78);
                                                int64_t t79 = r77;
                                                uint8_t t80 = (t76 < t79);
                                                if (t80) {
                                                    gm_closure t81 = gm_l11;
                                                    gm_closure t82 = t81;
                                                    gm_node *ccx83 = t82.cx;
                                                    gm_node cn84; { gm_node *f = gm_find(cx, 587034433); if (f) { cn84 = *f; cn84.next = ccx83; ccx83 = &cn84; } }
                                                    void * t85 = t82.code;
                                                    gm_b0_1 t86;
                                                    if (GM_PTR_TAGGED(t85)) {
                                                        ((void (*)(uint8_t, uint8_t))GM_PTR_UNTAG(t85))(((uint8_t)1ULL), ((uint8_t)0ULL));
                                                    } else {
                                                        t86 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t, uint8_t))t85)(t82.env, ccx83, NULL, ((uint8_t)1ULL), ((uint8_t)0ULL));
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                    void * t87 = (void *)((uint8_t *)&F.l8);
                                                    int64_t t88 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                    if (((int64_t)8LL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 178, 38);
                                                    if (t88 == ((int64_t)(-9223372036854775807LL - 1)) && ((int64_t)8LL) == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srckkag3ue0m9in, 178, 38);
                                                    int64_t t89 = (int64_t)(t88 / ((int64_t)8LL));
                                                    if (!((int64_t)(t89) >= 0)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 178, 37);
                                                    uint64_t t90 = (uint64_t)t89;
                                                    gm_b0_1 t91 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t87, t90, ((uint64_t)2ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                } else {
                                                    gm_closure t92 = gm_l11;
                                                    gm_closure t93 = t92;
                                                    gm_node *ccx94 = t93.cx;
                                                    gm_node cn95; { gm_node *f = gm_find(cx, 587034433); if (f) { cn95 = *f; cn95.next = ccx94; ccx94 = &cn95; } }
                                                    void * t96 = t93.code;
                                                    gm_b0_1 t97;
                                                    if (GM_PTR_TAGGED(t96)) {
                                                        ((void (*)(uint8_t, uint8_t))GM_PTR_UNTAG(t96))(((uint8_t)1ULL), ((uint8_t)1ULL));
                                                    } else {
                                                        t97 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t, uint8_t))t96)(t93.env, ccx94, NULL, ((uint8_t)1ULL), ((uint8_t)1ULL));
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                    void * t98 = (void *)((uint8_t *)&F.l8);
                                                    int64_t t99 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                    if (!((int64_t)(t99) >= 0)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 181, 37);
                                                    uint64_t t100 = (uint64_t)t99;
                                                    gm_b0_1 t101 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t98, t100, ((uint64_t)4ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                }
                                            }
                                        } else {
                                            uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 4));
                                            uint8_t t103 = gm_f_is_xmm_00vtghg(t102);
                                            uint8_t t104 = (uint8_t)!t103;
                                            if (t104) {
                                                gm_closure t105 = gm_l11;
                                                uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 4));
                                                gm_closure t107 = t105;
                                                gm_node *ccx108 = t107.cx;
                                                gm_node cn109; { gm_node *f = gm_find(cx, 587034433); if (f) { cn109 = *f; cn109.next = ccx108; ccx108 = &cn109; } }
                                                void * t110 = t107.code;
                                                gm_b0_1 t111;
                                                if (GM_PTR_TAGGED(t110)) {
                                                    ((void (*)(uint8_t, uint8_t))GM_PTR_UNTAG(t110))(((uint8_t)0ULL), t106);
                                                } else {
                                                    t111 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t, uint8_t))t110)(t107.env, ccx108, NULL, ((uint8_t)0ULL), t106);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll47;
                                                }
                                            } else {
                                                int64_t t112 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                int64_t r113; bool o114 = __builtin_mul_overflow(((int64_t)16LL), ((int64_t)65536LL), &r113);
                                                if (o114) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 183, 73);
                                                int64_t t115 = r113;
                                                uint8_t t116 = (t112 < t115);
                                                if (t116) {
                                                    gm_closure t117 = gm_l11;
                                                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 4));
                                                    uint8_t x121 = t118;
                                                    uint8_t r119 = (uint8_t)(x121 - ((uint8_t)32ULL)); bool o120 = r119 > x121;
                                                    if (o120) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 184, 24);
                                                    uint8_t t122 = r119;
                                                    gm_closure t123 = t117;
                                                    gm_node *ccx124 = t123.cx;
                                                    gm_node cn125; { gm_node *f = gm_find(cx, 587034433); if (f) { cn125 = *f; cn125.next = ccx124; ccx124 = &cn125; } }
                                                    void * t126 = t123.code;
                                                    gm_b0_1 t127;
                                                    if (GM_PTR_TAGGED(t126)) {
                                                        ((void (*)(uint8_t, uint8_t))GM_PTR_UNTAG(t126))(((uint8_t)8ULL), t122);
                                                    } else {
                                                        t127 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t, uint8_t))t126)(t123.env, ccx124, NULL, ((uint8_t)8ULL), t122);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                    void * t128 = (void *)((uint8_t *)&F.l8);
                                                    int64_t t129 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                    if (((int64_t)16LL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 185, 34);
                                                    if (t129 == ((int64_t)(-9223372036854775807LL - 1)) && ((int64_t)16LL) == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srckkag3ue0m9in, 185, 34);
                                                    int64_t t130 = (int64_t)(t129 / ((int64_t)16LL));
                                                    if (!((int64_t)(t130) >= 0)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 185, 33);
                                                    uint64_t t131 = (uint64_t)t130;
                                                    gm_b0_1 t132 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t128, t131, ((uint64_t)2ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                } else {
                                                    gm_closure t133 = gm_l11;
                                                    uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 4));
                                                    uint8_t x137 = t134;
                                                    uint8_t r135 = (uint8_t)(x137 - ((uint8_t)32ULL)); bool o136 = r135 > x137;
                                                    if (o136) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 187, 24);
                                                    uint8_t t138 = r135;
                                                    gm_closure t139 = t133;
                                                    gm_node *ccx140 = t139.cx;
                                                    gm_node cn141; { gm_node *f = gm_find(cx, 587034433); if (f) { cn141 = *f; cn141.next = ccx140; ccx140 = &cn141; } }
                                                    void * t142 = t139.code;
                                                    gm_b0_1 t143;
                                                    if (GM_PTR_TAGGED(t142)) {
                                                        ((void (*)(uint8_t, uint8_t))GM_PTR_UNTAG(t142))(((uint8_t)9ULL), t138);
                                                    } else {
                                                        t143 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t, uint8_t))t142)(t139.env, ccx140, NULL, ((uint8_t)9ULL), t138);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                    void * t144 = (void *)((uint8_t *)&F.l8);
                                                    int64_t t145 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                    if (!((int64_t)(t145) >= 0)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 188, 33);
                                                    uint64_t t146 = (uint64_t)t145;
                                                    gm_b0_1 t147 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t144, t146, ((uint64_t)4ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                }
                                            }
                                        }
                                    }
gm_lb8:;
                                }
                            }
                            goto gm_ls148;
gm_ll47:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb6; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb8; }
                            }
                            goto gm_ll33;
gm_ls148:;
gm_lb6:;
                            {
                                gm_trqfvmjtt4sij t149;
                                gm_f_list_uvfu1k1((void *)&t149, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll33;
                                }
                                F.l12 = t149;
                            }
                            void * t150 = gm_l7;
                            void * t151 = GM_LD(void *, (((uint8_t *)t150) + 264));
                            uint64_t t152 = GM_LD(uint64_t, ((((uint8_t *)t150) + 264) + 8));
                            void * t153 = gm_l7;
                            uint64_t t154 = GM_LD(uint64_t, ((((uint8_t *)t153) + 264) + 8));
                            uint64_t x157 = t154;
                            uint64_t r155 = (uint64_t)(x157 - ((uint64_t)1ULL)); bool o156 = r155 > x157;
                            if (o156) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 192, 36);
                            uint64_t t158 = r155;
                            if ((uintptr_t)t158 >= (uintptr_t)(t152)) gm_trap_index((uintptr_t)t158, t152, gm_srckkag3ue0m9in, 192, 26);
                            uint32_t t159 = GM_LD(uint32_t, (((uint8_t *)t151) + (uintptr_t)t158 * 24));
                            if (!((uint64_t)(t159) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 192, 26);
                            uint8_t t160 = (uint8_t)t159;
                            uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                            if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 192, 67);
                            uint64_t t162 = (uint64_t)(t161 / ((uint64_t)2ULL));
                            if (!((uint64_t)(t162) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 192, 66);
                            uint8_t t163 = (uint8_t)t162;
                            gm_t2abnvcnt53ot t164;
                            GM_ST(uint8_t, ((uint8_t *)&t164 + 0), ((uint8_t)1ULL));
                            GM_ST(uint8_t, ((uint8_t *)&t164 + 1), t160);
                            GM_ST(uint8_t, ((uint8_t *)&t164 + 2), t163);
                            GM_ST(uint8_t, ((uint8_t *)&t164 + 3), ((uint8_t)0ULL));
                            gm_l13 = t164;
                            uint8_t t165 = GM_LD(uint8_t, ((uint8_t *)&gm_l13));
                            uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 1));
                            uint8_t t167 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 2));
                            uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 3));
                            gm_tpvg3mjn3dp06 t169;
                            GM_ST(uint8_t, ((uint8_t *)&t169 + 0), t165);
                            GM_ST(uint8_t, ((uint8_t *)&t169 + 1), t166);
                            GM_ST(uint8_t, ((uint8_t *)&t169 + 2), t167);
                            GM_ST(uint8_t, ((uint8_t *)&t169 + 3), t168);
                            gm_l14 = t169;
                            void * t170 = (void *)((uint8_t *)&gm_l14);
                            uint64_t t171 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t172;
                            GM_ST(void *, (uint8_t *)&t172, (void *)(((uint8_t *)t170 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(t171));
                            gm_l15 = t172;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t174 = gm_l16;
                                    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t176 = (t174 < t175);
                                    if (!t176) {
                                        goto gm_lb9;
                                    }
                                    {
                                        void * t177 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                        uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint64_t t179 = gm_l16;
                                        {
                                            {
                                                uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)t177) + (uintptr_t)t179 * 1));
                                                gm_l17 = t180;
                                                void * t181 = (void *)((uint8_t *)&F.l12);
                                                uint8_t t182 = gm_l17;
                                                gm_b0_1 t183 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t181, t182);
                                                if (gm_unw.kind) {
                                                    goto gm_ll173;
                                                }
                                                goto gm_lb12;
                                            }
gm_lb13:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 192, 9);
                                        }
gm_lb12:;
                                    }
gm_lb11:;
                                    uint64_t t184 = gm_l16;
                                    uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                                    gm_l16 = t185;
                                }
                            }
                            goto gm_ls186;
gm_ll173:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb9; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb11; }
                            }
                            goto gm_ll33;
gm_ls186:;
gm_lb9:;
                            void * t187 = (void *)((uint8_t *)&F.l12);
                            gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&t188));
                            gm_b0_1 t190 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t187, t189);
                            if (gm_unw.kind) {
                                goto gm_ll33;
                            }
                            void * t191 = (void *)((uint8_t *)&F.l12);
                            gm_b0_1 t192 = gm_f_pad_to_jsqssjv((void *)NULL, cx, NULL, t191, ((uint64_t)4ULL));
                            if (gm_unw.kind) {
                                goto gm_ll33;
                            }
                            void * t193 = (void *)((uint8_t *)&F.l3);
                            gm_b16_8 t194 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                            gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&t194));
                            gm_tf5srh4mp4b3i t196 = gm_f_get_gsmiekl(t193, t195);
                            gm_l27 = t196;
                            uint8_t t197 = (uint8_t)((((uint8_t *)&gm_l27))[8] != 0);
                            if (t197) {
                                uint64_t t198 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                                gm_l19 = t198;
                            } else {
                                uint64_t t199 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 16) + 8));
                                uint64_t t200 = (uint64_t)t199;
                                gm_l18 = t200;
                                void * t201 = (void *)(((uint8_t *)&F.l2) + 16);
                                gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&t202));
                                gm_b0_1 t204 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t201, t203);
                                if (gm_unw.kind) {
                                    goto gm_ll33;
                                }
                                void * t205 = (void *)((uint8_t *)&F.l3);
                                gm_b16_8 t206 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                gm_b16_8 t207 = GM_LD(gm_b16_8, ((uint8_t *)&t206));
                                uint64_t t208 = gm_l18;
                                gm_b0_1 t209 = gm_f_put_pd37a47((void *)NULL, cx, NULL, t205, t207, t208);
                                if (gm_unw.kind) {
                                    goto gm_ll33;
                                }
                                uint64_t t210 = gm_l18;
                                gm_l19 = t210;
                            }
                            uint64_t t211 = gm_l19;
                            gm_l19 = t211;
                            void * t212 = gm_l0;
                            void * t213 = GM_LD(void *, (((uint8_t *)t212) + 64));
                            uint64_t t214 = GM_LD(uint64_t, ((((uint8_t *)t212) + 64) + 8));
                            void * t215 = gm_l7;
                            uint32_t t216 = GM_LD(uint32_t, ((uint8_t *)t215));
                            if ((uintptr_t)t216 >= (uintptr_t)(t214)) gm_trap_index((uintptr_t)t216, t214, gm_srckkag3ue0m9in, 201, 17);
                            uint64_t t217 = GM_LD(uint64_t, ((((uint8_t *)t213) + (uintptr_t)t216 * 16) + 8));
                            gm_l20 = t217;
                            {
                                uint64_t t218 = gm_l20;
                                gm_tb31k5l794t7p t219;
                                GM_ST(uint32_t, (uint8_t *)&t219 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t219 + 0), ((uint32_t)0ULL));
                                GM_ST(uint64_t, ((uint8_t *)&t219 + 8), t218);
                                uint64_t t220 = gm_l20;
                                void * t221 = gm_l7;
                                uint64_t t222 = GM_LD(uint64_t, ((((uint8_t *)t221) + 8) + 8));
                                uint64_t t223 = (uint64_t)t222;
                                uint64_t r224; bool o225 = __builtin_add_overflow(t220, t223, &r224);
                                if (o225) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 202, 47);
                                uint64_t t226 = r224;
                                gm_tb31k5l794t7p t227;
                                GM_ST(uint32_t, (uint8_t *)&t227 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t227 + 0), ((uint32_t)0ULL));
                                GM_ST(uint64_t, ((uint8_t *)&t227 + 8), t226);
                                uint32_t t228 = gm_l4;
                                uint64_t t229 = gm_l19;
                                gm_tb31k5l794t7p t230;
                                GM_ST(uint32_t, (uint8_t *)&t230 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t230 + 0), t228);
                                GM_ST(uint64_t, ((uint8_t *)&t230 + 8), t229);
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&F.l21 + 0), t219);
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&F.l21 + 16), t227);
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&F.l21 + 32), t230);
                            }
                            {
                                gm_tb31k5l794t7p t231 = GM_LD(gm_tb31k5l794t7p, ((uint8_t *)&F.l21));
                                gm_tb31k5l794t7p t232 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)&F.l21) + 16));
                                gm_tb31k5l794t7p t233 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)&F.l21) + 32));
                                gm_tiifb1o8v4jph t234;
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t234 + 0), t231);
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t234 + 16), t232);
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t234 + 32), t233);
                                F.l22 = t234;
                            }
                            void * t235 = (void *)((uint8_t *)&F.l22);
                            uint64_t t236 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t237;
                            GM_ST(void *, (uint8_t *)&t237, (void *)(((uint8_t *)t235 + (uintptr_t)((uint64_t)0ULL) * 16)));
                            GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(t236));
                            gm_l23 = t237;
                            gm_l24 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t239 = gm_l24;
                                    uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                    uint8_t t241 = (t239 < t240);
                                    if (!t241) {
                                        goto gm_lb14;
                                    }
                                    {
                                        void * t242 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                        uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                        uint64_t t244 = gm_l24;
                                        {
                                            {
                                                uint32_t t245 = GM_LD(uint32_t, (((uint8_t *)t242) + (uintptr_t)t244 * 16));
                                                gm_l25 = t245;
                                                uint64_t t246 = GM_LD(uint64_t, ((((uint8_t *)t242) + (uintptr_t)t244 * 16) + 8));
                                                gm_l26 = t246;
                                                void * t247 = (void *)(((uint8_t *)&F.l1) + 72);
                                                uint64_t t248 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 16) + 8));
                                                uint64_t t249 = (uint64_t)t248;
                                                uint32_t t250 = gm_l25;
                                                uint64_t t251 = gm_l26;
                                                gm_t9qkh0rsooc8d t252;
                                                GM_ST(uint8_t, ((uint8_t *)&t252 + 0), ((uint8_t)22ULL));
                                                if (!((uint64_t)(t251) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 203, 111);
                                                int64_t t253 = (int64_t)t251;
                                                gm_tmmfvjso9i1fl t254;
                                                GM_ST(uint8_t, (uint8_t *)&t254 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t254 + 10, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t254 + 17, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t254 + 18, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t254 + 20, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t254 + 0), t249);
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t254 + 8), t252);
                                                GM_ST(uint32_t, ((uint8_t *)&t254 + 12), t250);
                                                GM_ST(uint8_t, ((uint8_t *)&t254 + 16), ((uint8_t)1));
                                                GM_ST(int64_t, ((uint8_t *)&t254 + 24), t253);
                                                gm_b0_1 t255 = gm_f_push_1u676uc((void *)NULL, cx, NULL, t247, &t254);
                                                if (gm_unw.kind) {
                                                    goto gm_ll238;
                                                }
                                                void * t256 = (void *)(((uint8_t *)&F.l1) + 16);
                                                gm_b0_1 t257 = gm_f_put_int_lcm5fgf((void *)NULL, cx, NULL, t256, ((uint64_t)0ULL), ((uint64_t)4ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll238;
                                                }
                                                goto gm_lb17;
                                            }
gm_lb18:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 202, 9);
                                        }
gm_lb17:;
                                    }
gm_lb16:;
                                    uint64_t t258 = gm_l24;
                                    uint64_t t259 = (uint64_t)((uint64_t)t258 + (uint64_t)((uint64_t)1ULL));
                                    gm_l24 = t259;
                                }
                            }
                            goto gm_ls260;
gm_ll238:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb14; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb16; }
                            }
                            goto gm_ll33;
gm_ls260:;
gm_lb14:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 164, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t261 = gm_l6;
                uint64_t t262 = (uint64_t)((uint64_t)t261 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t262;
            }
        }
        goto gm_ls263;
gm_ll33:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls263:;
gm_lb1:;
    }
    {
        void * t264 = gm_l0;
        void * t265 = (void *)(((uint8_t *)t264) + 8);
        gm_b0_1 t266 = gm_f_push_gcfo68g((void *)NULL, cx, NULL, t265, &(*(gm_tiut22mttpf1c *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t267 = gm_l0;
        void * t268 = (void *)(((uint8_t *)t267) + 8);
        gm_b0_1 t269 = gm_f_push_gcfo68g((void *)NULL, cx, NULL, t268, &(*(gm_tiut22mttpf1c *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_unwind_ko9mdeg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_write_unwind_ko9mdeg F;
    void * gm_l0; /* o */
    uint32_t gm_l4; /* xsec */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    void * gm_l7; /* c */
    uint64_t gm_l9; /* k */
    gm_closure gm_l11; /* put */
    gm_t2abnvcnt53ot gm_l13; /* <tmp> */
    gm_tpvg3mjn3dp06 gm_l14; /* <tmp> */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint8_t gm_l17; /* x */
    uint64_t gm_l18; /* n */
    uint64_t gm_l19; /* at */
    uint64_t gm_l20; /* from */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint32_t gm_l25; /* sec */
    uint64_t gm_l26; /* x */
    GM_STACK_CHECK(&F, 2222u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l27;
    {
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_shptrfbv5pcir));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(6));
        gm_tiut22mttpf1c t21;
        gm_f_new_section_avq76k1_sso7d0d((void *)&t21, (void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t21;
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sfp4ra128ubb3));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(6));
        gm_tiut22mttpf1c t23;
        gm_f_new_section_avq76k1_sso7d0d((void *)&t23, (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t23;
        GM_ST(uint64_t, (((uint8_t *)&F.l1) + 64), ((uint64_t)4ULL));
        GM_ST(uint64_t, (((uint8_t *)&F.l2) + 64), ((uint64_t)4ULL));
        gm_ti1pf1a08scv7 t24;
        gm_f_hash_map_f21u7fu_sso7d0d((void *)&t24, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t24;
        void * t25 = gm_l0;
        uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
        uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
        if (o28) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 163, 14);
        uint64_t t29 = r27;
        if (!((uint64_t)(t29) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 163, 13);
        uint32_t t30 = (uint32_t)t29;
        gm_l4 = t30;
        void * t31 = gm_l0;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 96));
        gm_l5 = t32;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t34 = gm_l6;
                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t36 = (t34 < t35);
                if (!t36) {
                    goto gm_lb1;
                }
                {
                    void * t37 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t39 = gm_l6;
                    {
                        {
                            void * t40 = GM_LD(void *, (((uint8_t *)t37) + (uintptr_t)t39 * 8));
                            gm_l7 = t40;
                            void * t41 = gm_l7;
                            uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t41) + 264) + 8));
                            uint8_t t43 = ((t42 == ((uint64_t)0ULL)));
                            if (t43) {
                                goto gm_lb3;
                            }
                            {
                                gm_trqfvmjtt4sij t44;
                                gm_f_list_uvfu1k1_sso7d0d((void *)&t44, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll33;
                                }
                                F.l8 = t44;
                            }
                            void * t45 = gm_l7;
                            uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 264) + 8));
                            gm_l9 = t46;
                            {
                                for (;;) {
                                    uint64_t t48 = gm_l9;
                                    uint8_t t49 = (t48 > ((uint64_t)0ULL));
                                    if (!t49) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t50 = gm_l9;
                                        uint64_t x53 = t50;
                                        uint64_t r51 = (uint64_t)(x53 - ((uint64_t)1ULL)); bool o52 = r51 > x53;
                                        if (o52) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 169, 13);
                                        uint64_t t54 = r51;
                                        gm_l9 = t54;
                                        void * t55 = gm_l7;
                                        void * t56 = GM_LD(void *, (((uint8_t *)t55) + 264));
                                        uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t55) + 264) + 8));
                                        uint64_t t58 = gm_l9;
                                        if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srckkag3ue0m9in, 170, 18);
                                        memmove(((uint8_t *)&F.l10), (((uint8_t *)t56) + (uintptr_t)t58 * 24), 24);
                                        gm_closure t59 = ((gm_closure){(void *)gm_f_put_8v8k9ec, (void *)&F.h, cx});
                                        gm_l11 = t59;
                                        uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 4));
                                        uint8_t t61 = ((t60 == ((uint8_t)255ULL)));
                                        if (t61) {
                                            int64_t t62 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                            uint8_t t63 = (t62 <= ((int64_t)128LL));
                                            if (t63) {
                                                gm_closure t64 = gm_l11;
                                                int64_t t65 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                if (((int64_t)8LL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 176, 41);
                                                if (t65 == ((int64_t)(-9223372036854775807LL - 1)) && ((int64_t)8LL) == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srckkag3ue0m9in, 176, 41);
                                                int64_t t66 = (int64_t)(t65 / ((int64_t)8LL));
                                                int64_t r67; bool o68 = __builtin_sub_overflow(t66, ((int64_t)1LL), &r67);
                                                if (o68) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 176, 41);
                                                int64_t t69 = r67;
                                                if (!((int64_t)(t69) >= 0 && (int64_t)(t69) <= 255LL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 176, 40);
                                                uint8_t t70 = (uint8_t)t69;
                                                gm_closure t71 = t64;
                                                gm_node *ccx72 = t71.cx;
                                                gm_node cn73; { gm_node *f = gm_find(cx, 587034433); if (f) { cn73 = *f; cn73.next = ccx72; ccx72 = &cn73; } }
                                                void * t74 = t71.code;
                                                gm_b0_1 t75;
                                                if (GM_PTR_TAGGED(t74)) {
                                                    ((void (*)(uint8_t, uint8_t))GM_PTR_UNTAG(t74))(((uint8_t)2ULL), t70);
                                                } else {
                                                    t75 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t, uint8_t))t74)(t71.env, ccx72, NULL, ((uint8_t)2ULL), t70);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll47;
                                                }
                                            } else {
                                                int64_t t76 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                int64_t r77; bool o78 = __builtin_mul_overflow(((int64_t)8LL), ((int64_t)65536LL), &r77);
                                                if (o78) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 176, 78);
                                                int64_t t79 = r77;
                                                uint8_t t80 = (t76 < t79);
                                                if (t80) {
                                                    gm_closure t81 = gm_l11;
                                                    gm_closure t82 = t81;
                                                    gm_node *ccx83 = t82.cx;
                                                    gm_node cn84; { gm_node *f = gm_find(cx, 587034433); if (f) { cn84 = *f; cn84.next = ccx83; ccx83 = &cn84; } }
                                                    void * t85 = t82.code;
                                                    gm_b0_1 t86;
                                                    if (GM_PTR_TAGGED(t85)) {
                                                        ((void (*)(uint8_t, uint8_t))GM_PTR_UNTAG(t85))(((uint8_t)1ULL), ((uint8_t)0ULL));
                                                    } else {
                                                        t86 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t, uint8_t))t85)(t82.env, ccx83, NULL, ((uint8_t)1ULL), ((uint8_t)0ULL));
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                    void * t87 = (void *)((uint8_t *)&F.l8);
                                                    int64_t t88 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                    if (((int64_t)8LL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 178, 38);
                                                    if (t88 == ((int64_t)(-9223372036854775807LL - 1)) && ((int64_t)8LL) == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srckkag3ue0m9in, 178, 38);
                                                    int64_t t89 = (int64_t)(t88 / ((int64_t)8LL));
                                                    if (!((int64_t)(t89) >= 0)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 178, 37);
                                                    uint64_t t90 = (uint64_t)t89;
                                                    gm_b0_1 t91 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t87, t90, ((uint64_t)2ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                } else {
                                                    gm_closure t92 = gm_l11;
                                                    gm_closure t93 = t92;
                                                    gm_node *ccx94 = t93.cx;
                                                    gm_node cn95; { gm_node *f = gm_find(cx, 587034433); if (f) { cn95 = *f; cn95.next = ccx94; ccx94 = &cn95; } }
                                                    void * t96 = t93.code;
                                                    gm_b0_1 t97;
                                                    if (GM_PTR_TAGGED(t96)) {
                                                        ((void (*)(uint8_t, uint8_t))GM_PTR_UNTAG(t96))(((uint8_t)1ULL), ((uint8_t)1ULL));
                                                    } else {
                                                        t97 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t, uint8_t))t96)(t93.env, ccx94, NULL, ((uint8_t)1ULL), ((uint8_t)1ULL));
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                    void * t98 = (void *)((uint8_t *)&F.l8);
                                                    int64_t t99 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                    if (!((int64_t)(t99) >= 0)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 181, 37);
                                                    uint64_t t100 = (uint64_t)t99;
                                                    gm_b0_1 t101 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t98, t100, ((uint64_t)4ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                }
                                            }
                                        } else {
                                            uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 4));
                                            uint8_t t103 = gm_f_is_xmm_00vtghg(t102);
                                            uint8_t t104 = (uint8_t)!t103;
                                            if (t104) {
                                                gm_closure t105 = gm_l11;
                                                uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 4));
                                                gm_closure t107 = t105;
                                                gm_node *ccx108 = t107.cx;
                                                gm_node cn109; { gm_node *f = gm_find(cx, 587034433); if (f) { cn109 = *f; cn109.next = ccx108; ccx108 = &cn109; } }
                                                void * t110 = t107.code;
                                                gm_b0_1 t111;
                                                if (GM_PTR_TAGGED(t110)) {
                                                    ((void (*)(uint8_t, uint8_t))GM_PTR_UNTAG(t110))(((uint8_t)0ULL), t106);
                                                } else {
                                                    t111 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t, uint8_t))t110)(t107.env, ccx108, NULL, ((uint8_t)0ULL), t106);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll47;
                                                }
                                            } else {
                                                int64_t t112 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                int64_t r113; bool o114 = __builtin_mul_overflow(((int64_t)16LL), ((int64_t)65536LL), &r113);
                                                if (o114) gm_trap("integer overflow in `*`", gm_srckkag3ue0m9in, 183, 73);
                                                int64_t t115 = r113;
                                                uint8_t t116 = (t112 < t115);
                                                if (t116) {
                                                    gm_closure t117 = gm_l11;
                                                    uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 4));
                                                    uint8_t x121 = t118;
                                                    uint8_t r119 = (uint8_t)(x121 - ((uint8_t)32ULL)); bool o120 = r119 > x121;
                                                    if (o120) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 184, 24);
                                                    uint8_t t122 = r119;
                                                    gm_closure t123 = t117;
                                                    gm_node *ccx124 = t123.cx;
                                                    gm_node cn125; { gm_node *f = gm_find(cx, 587034433); if (f) { cn125 = *f; cn125.next = ccx124; ccx124 = &cn125; } }
                                                    void * t126 = t123.code;
                                                    gm_b0_1 t127;
                                                    if (GM_PTR_TAGGED(t126)) {
                                                        ((void (*)(uint8_t, uint8_t))GM_PTR_UNTAG(t126))(((uint8_t)8ULL), t122);
                                                    } else {
                                                        t127 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t, uint8_t))t126)(t123.env, ccx124, NULL, ((uint8_t)8ULL), t122);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                    void * t128 = (void *)((uint8_t *)&F.l8);
                                                    int64_t t129 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                    if (((int64_t)16LL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 185, 34);
                                                    if (t129 == ((int64_t)(-9223372036854775807LL - 1)) && ((int64_t)16LL) == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srckkag3ue0m9in, 185, 34);
                                                    int64_t t130 = (int64_t)(t129 / ((int64_t)16LL));
                                                    if (!((int64_t)(t130) >= 0)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 185, 33);
                                                    uint64_t t131 = (uint64_t)t130;
                                                    gm_b0_1 t132 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t128, t131, ((uint64_t)2ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                } else {
                                                    gm_closure t133 = gm_l11;
                                                    uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 4));
                                                    uint8_t x137 = t134;
                                                    uint8_t r135 = (uint8_t)(x137 - ((uint8_t)32ULL)); bool o136 = r135 > x137;
                                                    if (o136) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 187, 24);
                                                    uint8_t t138 = r135;
                                                    gm_closure t139 = t133;
                                                    gm_node *ccx140 = t139.cx;
                                                    gm_node cn141; { gm_node *f = gm_find(cx, 587034433); if (f) { cn141 = *f; cn141.next = ccx140; ccx140 = &cn141; } }
                                                    void * t142 = t139.code;
                                                    gm_b0_1 t143;
                                                    if (GM_PTR_TAGGED(t142)) {
                                                        ((void (*)(uint8_t, uint8_t))GM_PTR_UNTAG(t142))(((uint8_t)9ULL), t138);
                                                    } else {
                                                        t143 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint8_t, uint8_t))t142)(t139.env, ccx140, NULL, ((uint8_t)9ULL), t138);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                    void * t144 = (void *)((uint8_t *)&F.l8);
                                                    int64_t t145 = GM_LD(int64_t, (((uint8_t *)&F.l10) + 8));
                                                    if (!((int64_t)(t145) >= 0)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 188, 33);
                                                    uint64_t t146 = (uint64_t)t145;
                                                    gm_b0_1 t147 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t144, t146, ((uint64_t)4ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll47;
                                                    }
                                                }
                                            }
                                        }
                                    }
gm_lb8:;
                                }
                            }
                            goto gm_ls148;
gm_ll47:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb6; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb8; }
                            }
                            goto gm_ll33;
gm_ls148:;
gm_lb6:;
                            {
                                gm_trqfvmjtt4sij t149;
                                gm_f_list_uvfu1k1_sso7d0d((void *)&t149, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll33;
                                }
                                F.l12 = t149;
                            }
                            void * t150 = gm_l7;
                            void * t151 = GM_LD(void *, (((uint8_t *)t150) + 264));
                            uint64_t t152 = GM_LD(uint64_t, ((((uint8_t *)t150) + 264) + 8));
                            void * t153 = gm_l7;
                            uint64_t t154 = GM_LD(uint64_t, ((((uint8_t *)t153) + 264) + 8));
                            uint64_t x157 = t154;
                            uint64_t r155 = (uint64_t)(x157 - ((uint64_t)1ULL)); bool o156 = r155 > x157;
                            if (o156) gm_trap("integer overflow in `-`", gm_srckkag3ue0m9in, 192, 36);
                            uint64_t t158 = r155;
                            if ((uintptr_t)t158 >= (uintptr_t)(t152)) gm_trap_index((uintptr_t)t158, t152, gm_srckkag3ue0m9in, 192, 26);
                            uint32_t t159 = GM_LD(uint32_t, (((uint8_t *)t151) + (uintptr_t)t158 * 24));
                            if (!((uint64_t)(t159) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 192, 26);
                            uint8_t t160 = (uint8_t)t159;
                            uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                            if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srckkag3ue0m9in, 192, 67);
                            uint64_t t162 = (uint64_t)(t161 / ((uint64_t)2ULL));
                            if (!((uint64_t)(t162) <= 255ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 192, 66);
                            uint8_t t163 = (uint8_t)t162;
                            gm_t2abnvcnt53ot t164;
                            GM_ST(uint8_t, ((uint8_t *)&t164 + 0), ((uint8_t)1ULL));
                            GM_ST(uint8_t, ((uint8_t *)&t164 + 1), t160);
                            GM_ST(uint8_t, ((uint8_t *)&t164 + 2), t163);
                            GM_ST(uint8_t, ((uint8_t *)&t164 + 3), ((uint8_t)0ULL));
                            gm_l13 = t164;
                            uint8_t t165 = GM_LD(uint8_t, ((uint8_t *)&gm_l13));
                            uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 1));
                            uint8_t t167 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 2));
                            uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 3));
                            gm_tpvg3mjn3dp06 t169;
                            GM_ST(uint8_t, ((uint8_t *)&t169 + 0), t165);
                            GM_ST(uint8_t, ((uint8_t *)&t169 + 1), t166);
                            GM_ST(uint8_t, ((uint8_t *)&t169 + 2), t167);
                            GM_ST(uint8_t, ((uint8_t *)&t169 + 3), t168);
                            gm_l14 = t169;
                            void * t170 = (void *)((uint8_t *)&gm_l14);
                            uint64_t t171 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t172;
                            GM_ST(void *, (uint8_t *)&t172, (void *)(((uint8_t *)t170 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(t171));
                            gm_l15 = t172;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t174 = gm_l16;
                                    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t176 = (t174 < t175);
                                    if (!t176) {
                                        goto gm_lb9;
                                    }
                                    {
                                        void * t177 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                        uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint64_t t179 = gm_l16;
                                        {
                                            {
                                                uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)t177) + (uintptr_t)t179 * 1));
                                                gm_l17 = t180;
                                                void * t181 = (void *)((uint8_t *)&F.l12);
                                                uint8_t t182 = gm_l17;
                                                gm_b0_1 t183 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t181, t182);
                                                if (gm_unw.kind) {
                                                    goto gm_ll173;
                                                }
                                                goto gm_lb12;
                                            }
gm_lb13:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 192, 9);
                                        }
gm_lb12:;
                                    }
gm_lb11:;
                                    uint64_t t184 = gm_l16;
                                    uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                                    gm_l16 = t185;
                                }
                            }
                            goto gm_ls186;
gm_ll173:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb9; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb11; }
                            }
                            goto gm_ll33;
gm_ls186:;
gm_lb9:;
                            void * t187 = (void *)((uint8_t *)&F.l12);
                            gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&t188));
                            gm_b0_1 t190 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t187, t189);
                            if (gm_unw.kind) {
                                goto gm_ll33;
                            }
                            void * t191 = (void *)((uint8_t *)&F.l12);
                            gm_b0_1 t192 = gm_f_pad_to_jsqssjv_sso7d0d((void *)NULL, cx, NULL, t191, ((uint64_t)4ULL));
                            if (gm_unw.kind) {
                                goto gm_ll33;
                            }
                            void * t193 = (void *)((uint8_t *)&F.l3);
                            gm_b16_8 t194 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                            gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&t194));
                            gm_tf5srh4mp4b3i t196 = gm_f_get_gsmiekl(t193, t195);
                            gm_l27 = t196;
                            uint8_t t197 = (uint8_t)((((uint8_t *)&gm_l27))[8] != 0);
                            if (t197) {
                                uint64_t t198 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                                gm_l19 = t198;
                            } else {
                                uint64_t t199 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 16) + 8));
                                uint64_t t200 = (uint64_t)t199;
                                gm_l18 = t200;
                                void * t201 = (void *)(((uint8_t *)&F.l2) + 16);
                                gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&t202));
                                gm_b0_1 t204 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t201, t203);
                                if (gm_unw.kind) {
                                    goto gm_ll33;
                                }
                                void * t205 = (void *)((uint8_t *)&F.l3);
                                gm_b16_8 t206 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                gm_b16_8 t207 = GM_LD(gm_b16_8, ((uint8_t *)&t206));
                                uint64_t t208 = gm_l18;
                                gm_b0_1 t209 = gm_f_put_pd37a47_sso7d0d((void *)NULL, cx, NULL, t205, t207, t208);
                                if (gm_unw.kind) {
                                    goto gm_ll33;
                                }
                                uint64_t t210 = gm_l18;
                                gm_l19 = t210;
                            }
                            uint64_t t211 = gm_l19;
                            gm_l19 = t211;
                            void * t212 = gm_l0;
                            void * t213 = GM_LD(void *, (((uint8_t *)t212) + 64));
                            uint64_t t214 = GM_LD(uint64_t, ((((uint8_t *)t212) + 64) + 8));
                            void * t215 = gm_l7;
                            uint32_t t216 = GM_LD(uint32_t, ((uint8_t *)t215));
                            if ((uintptr_t)t216 >= (uintptr_t)(t214)) gm_trap_index((uintptr_t)t216, t214, gm_srckkag3ue0m9in, 201, 17);
                            uint64_t t217 = GM_LD(uint64_t, ((((uint8_t *)t213) + (uintptr_t)t216 * 16) + 8));
                            gm_l20 = t217;
                            {
                                uint64_t t218 = gm_l20;
                                gm_tb31k5l794t7p t219;
                                GM_ST(uint32_t, (uint8_t *)&t219 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t219 + 0), ((uint32_t)0ULL));
                                GM_ST(uint64_t, ((uint8_t *)&t219 + 8), t218);
                                uint64_t t220 = gm_l20;
                                void * t221 = gm_l7;
                                uint64_t t222 = GM_LD(uint64_t, ((((uint8_t *)t221) + 8) + 8));
                                uint64_t t223 = (uint64_t)t222;
                                uint64_t r224; bool o225 = __builtin_add_overflow(t220, t223, &r224);
                                if (o225) gm_trap("integer overflow in `+`", gm_srckkag3ue0m9in, 202, 47);
                                uint64_t t226 = r224;
                                gm_tb31k5l794t7p t227;
                                GM_ST(uint32_t, (uint8_t *)&t227 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t227 + 0), ((uint32_t)0ULL));
                                GM_ST(uint64_t, ((uint8_t *)&t227 + 8), t226);
                                uint32_t t228 = gm_l4;
                                uint64_t t229 = gm_l19;
                                gm_tb31k5l794t7p t230;
                                GM_ST(uint32_t, (uint8_t *)&t230 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t230 + 0), t228);
                                GM_ST(uint64_t, ((uint8_t *)&t230 + 8), t229);
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&F.l21 + 0), t219);
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&F.l21 + 16), t227);
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&F.l21 + 32), t230);
                            }
                            {
                                gm_tb31k5l794t7p t231 = GM_LD(gm_tb31k5l794t7p, ((uint8_t *)&F.l21));
                                gm_tb31k5l794t7p t232 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)&F.l21) + 16));
                                gm_tb31k5l794t7p t233 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)&F.l21) + 32));
                                gm_tiifb1o8v4jph t234;
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t234 + 0), t231);
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t234 + 16), t232);
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t234 + 32), t233);
                                F.l22 = t234;
                            }
                            void * t235 = (void *)((uint8_t *)&F.l22);
                            uint64_t t236 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t237;
                            GM_ST(void *, (uint8_t *)&t237, (void *)(((uint8_t *)t235 + (uintptr_t)((uint64_t)0ULL) * 16)));
                            GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(t236));
                            gm_l23 = t237;
                            gm_l24 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t239 = gm_l24;
                                    uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                    uint8_t t241 = (t239 < t240);
                                    if (!t241) {
                                        goto gm_lb14;
                                    }
                                    {
                                        void * t242 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                        uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                        uint64_t t244 = gm_l24;
                                        {
                                            {
                                                uint32_t t245 = GM_LD(uint32_t, (((uint8_t *)t242) + (uintptr_t)t244 * 16));
                                                gm_l25 = t245;
                                                uint64_t t246 = GM_LD(uint64_t, ((((uint8_t *)t242) + (uintptr_t)t244 * 16) + 8));
                                                gm_l26 = t246;
                                                void * t247 = (void *)(((uint8_t *)&F.l1) + 72);
                                                uint64_t t248 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 16) + 8));
                                                uint64_t t249 = (uint64_t)t248;
                                                uint32_t t250 = gm_l25;
                                                uint64_t t251 = gm_l26;
                                                gm_t9qkh0rsooc8d t252;
                                                GM_ST(uint8_t, ((uint8_t *)&t252 + 0), ((uint8_t)22ULL));
                                                if (!((uint64_t)(t251) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srckkag3ue0m9in, 203, 111);
                                                int64_t t253 = (int64_t)t251;
                                                gm_tmmfvjso9i1fl t254;
                                                GM_ST(uint8_t, (uint8_t *)&t254 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t254 + 10, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t254 + 17, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t254 + 18, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t254 + 20, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t254 + 0), t249);
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t254 + 8), t252);
                                                GM_ST(uint32_t, ((uint8_t *)&t254 + 12), t250);
                                                GM_ST(uint8_t, ((uint8_t *)&t254 + 16), ((uint8_t)1));
                                                GM_ST(int64_t, ((uint8_t *)&t254 + 24), t253);
                                                gm_b0_1 t255 = gm_f_push_1u676uc_sso7d0d((void *)NULL, cx, NULL, t247, &t254);
                                                if (gm_unw.kind) {
                                                    goto gm_ll238;
                                                }
                                                void * t256 = (void *)(((uint8_t *)&F.l1) + 16);
                                                gm_b0_1 t257 = gm_f_put_int_lcm5fgf_sso7d0d((void *)NULL, cx, NULL, t256, ((uint64_t)0ULL), ((uint64_t)4ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_ll238;
                                                }
                                                goto gm_lb17;
                                            }
gm_lb18:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 202, 9);
                                        }
gm_lb17:;
                                    }
gm_lb16:;
                                    uint64_t t258 = gm_l24;
                                    uint64_t t259 = (uint64_t)((uint64_t)t258 + (uint64_t)((uint64_t)1ULL));
                                    gm_l24 = t259;
                                }
                            }
                            goto gm_ls260;
gm_ll238:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb14; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb16; }
                            }
                            goto gm_ll33;
gm_ls260:;
gm_lb14:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srckkag3ue0m9in, 164, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t261 = gm_l6;
                uint64_t t262 = (uint64_t)((uint64_t)t261 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t262;
            }
        }
        goto gm_ls263;
gm_ll33:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls263:;
gm_lb1:;
    }
    {
        void * t264 = gm_l0;
        void * t265 = (void *)(((uint8_t *)t264) + 8);
        gm_b0_1 t266 = gm_f_push_gcfo68g_sso7d0d((void *)NULL, cx, NULL, t265, &(*(gm_tiut22mttpf1c *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t267 = gm_l0;
        void * t268 = (void *)(((uint8_t *)t267) + 8);
        gm_b0_1 t269 = gm_f_push_gcfo68g_sso7d0d((void *)NULL, cx, NULL, t268, &(*(gm_tiut22mttpf1c *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
