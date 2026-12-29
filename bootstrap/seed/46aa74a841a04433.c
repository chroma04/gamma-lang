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
typedef struct { const void *f0; const void *f1; const void *f2; uint8_t f3[8]; } gm_cjlj93gp0or_t;
typedef struct gm_cs6mnftt383dnt { void * f0; void * f1; } gm_cs6mnftt383dnt;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k70547j2saq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k7cjf51u3fi_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfm1qbbcsmt_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { int16_t f0; uint8_t f1; uint8_t pe[1]; } gm_t407o7g9g56uv;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { int32_t f0; uint8_t f1; uint8_t f2; uint8_t pe[2]; } gm_teamvef8a65le;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; } gm_tglsobi2b8441;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_cs6mnftt383dnt) == 16 && _Alignof(gm_cs6mnftt383dnt) == 8 && offsetof(gm_cs6mnftt383dnt, f0) == 0 && offsetof(gm_cs6mnftt383dnt, f1) == 8, "layout of `Allocator`");
typedef struct { gm_tglsobi2b8441 f0; uint8_t f1; uint8_t pe[3]; } gm_t1ndeq366i37e;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t407o7g9g56uv) == 4 && _Alignof(gm_t407o7g9g56uv) == 2 && offsetof(gm_t407o7g9g56uv, f0) == 0 && offsetof(gm_t407o7g9g56uv, f1) == 2, "layout of `?i16`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_teamvef8a65le) == 8 && _Alignof(gm_teamvef8a65le) == 4 && offsetof(gm_teamvef8a65le, f0) == 0 && offsetof(gm_teamvef8a65le, f1) == 4 && offsetof(gm_teamvef8a65le, f2) == 5, "layout of `Date`");
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tglsobi2b8441) == 8 && _Alignof(gm_tglsobi2b8441) == 4 && offsetof(gm_tglsobi2b8441, f0) == 0 && offsetof(gm_tglsobi2b8441, f1) == 1 && offsetof(gm_tglsobi2b8441, f2) == 2 && offsetof(gm_tglsobi2b8441, f3) == 4, "layout of `Time`");
typedef struct { gm_tb31k5l794t7p f0; uint8_t f1; uint8_t pe[7]; } gm_tgmjda3f8g6hg;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { gm_t3mf58gv9kf3n f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; } gm_tjt4ka19str13;
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { gm_teamvef8a65le f0; uint8_t f1; uint8_t pe[3]; } gm_tmj88sb67iu07;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; uint32_t f3; uint8_t p4[4]; gm_ti1pf1a08scv7 f4; } gm_t0oo5ffpspu9o;
_Static_assert(sizeof(gm_t1ndeq366i37e) == 12 && _Alignof(gm_t1ndeq366i37e) == 4 && offsetof(gm_t1ndeq366i37e, f0) == 0 && offsetof(gm_t1ndeq366i37e, f1) == 8, "layout of `?Time`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[3]; gm_trqfvmjtt4sij f2; } gm_t4p7ik5t96lds;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { gm_tmj88sb67iu07 f0; gm_t1ndeq366i37e f1; gm_t407o7g9g56uv f2; } gm_tdt8gkqcl7b0m;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tgmjda3f8g6hg) == 24 && _Alignof(gm_tgmjda3f8g6hg) == 8 && offsetof(gm_tgmjda3f8g6hg, f0) == 0 && offsetof(gm_tgmjda3f8g6hg, f1) == 16, "layout of `?(u32, usize)`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tjt4ka19str13) == 48 && _Alignof(gm_tjt4ka19str13) == 8 && offsetof(gm_tjt4ka19str13, f0) == 0 && offsetof(gm_tjt4ka19str13, f1) == 16 && offsetof(gm_tjt4ka19str13, f2) == 24 && offsetof(gm_tjt4ka19str13, f3) == 32 && offsetof(gm_tjt4ka19str13, f4) == 40, "layout of `Arena`");
_Static_assert(sizeof(gm_tmj88sb67iu07) == 12 && _Alignof(gm_tmj88sb67iu07) == 4 && offsetof(gm_tmj88sb67iu07, f0) == 0 && offsetof(gm_tmj88sb67iu07, f1) == 8, "layout of `?Date`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; uint64_t v1; } f1; } gm_tso43fu85qq15;
_Static_assert(sizeof(gm_t0oo5ffpspu9o) == 104 && _Alignof(gm_t0oo5ffpspu9o) == 8 && offsetof(gm_t0oo5ffpspu9o, f0) == 0 && offsetof(gm_t0oo5ffpspu9o, f1) == 16 && offsetof(gm_t0oo5ffpspu9o, f2) == 24 && offsetof(gm_t0oo5ffpspu9o, f3) == 32 && offsetof(gm_t0oo5ffpspu9o, f4) == 40, "layout of `Parser`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tso43fu85qq15 v0; } f1; } gm_t2oi2qsqnlbq4;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t4p7ik5t96lds) == 48 && _Alignof(gm_t4p7ik5t96lds) == 8 && offsetof(gm_t4p7ik5t96lds, f0) == 0 && offsetof(gm_t4p7ik5t96lds, f1) == 4 && offsetof(gm_t4p7ik5t96lds, f2) == 8, "layout of `Table`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tso43fu85qq15 v0; gm_b16_8 v1; } f1; } gm_t77v06s6g9b1l;
_Static_assert(sizeof(gm_tdt8gkqcl7b0m) == 28 && _Alignof(gm_tdt8gkqcl7b0m) == 4 && offsetof(gm_tdt8gkqcl7b0m, f0) == 0 && offsetof(gm_tdt8gkqcl7b0m, f1) == 12 && offsetof(gm_tdt8gkqcl7b0m, f2) == 24, "layout of `Datetime`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tso43fu85qq15 v0; gm_trqfvmjtt4sij v1; } f1; } gm_tpe5rg1uivd2a;
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; int64_t v1; double v2; uint8_t v3; gm_tdt8gkqcl7b0m v4; gm_b16_8 v5; gm_b16_8 v6; } f1; } gm_ts70rdvc2i1hf;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tso43fu85qq15 v0; void * v1; } f1; } gm_tshici5s2gpq0;
_Static_assert(sizeof(gm_tso43fu85qq15) == 32 && _Alignof(gm_tso43fu85qq15) == 8 && offsetof(gm_tso43fu85qq15, f0) == 0 && offsetof(gm_tso43fu85qq15, f1) == 8, "layout of `Error`");
_Static_assert(sizeof(gm_t2oi2qsqnlbq4) == 40 && _Alignof(gm_t2oi2qsqnlbq4) == 8 && offsetof(gm_t2oi2qsqnlbq4, f0) == 0 && offsetof(gm_t2oi2qsqnlbq4, f1) == 8, "layout of `Error!()`");
typedef struct { gm_ts70rdvc2i1hf f0; gm_tjt4ka19str13 f1; } gm_t51t7drssbkl6;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ts70rdvc2i1hf v0; void * v1; void * v2; } f1; } gm_t6gp1u1ti95e1;
_Static_assert(sizeof(gm_t77v06s6g9b1l) == 40 && _Alignof(gm_t77v06s6g9b1l) == 8 && offsetof(gm_t77v06s6g9b1l, f0) == 0 && offsetof(gm_t77v06s6g9b1l, f1) == 8, "layout of `Error!string`");
typedef struct { gm_b16_8 f0; gm_ts70rdvc2i1hf f1; uint64_t f2; } gm_tep2d78qpo8mq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tso43fu85qq15 v0; gm_ts70rdvc2i1hf v1; } f1; } gm_toptd69a3t78f;
_Static_assert(sizeof(gm_tpe5rg1uivd2a) == 48 && _Alignof(gm_tpe5rg1uivd2a) == 8 && offsetof(gm_tpe5rg1uivd2a, f0) == 0 && offsetof(gm_tpe5rg1uivd2a, f1) == 8, "layout of `Error!List(Key)`");
_Static_assert(sizeof(gm_ts70rdvc2i1hf) == 40 && _Alignof(gm_ts70rdvc2i1hf) == 8 && offsetof(gm_ts70rdvc2i1hf, f0) == 0 && offsetof(gm_ts70rdvc2i1hf, f1) == 8, "layout of `Value`");
_Static_assert(sizeof(gm_tshici5s2gpq0) == 40 && _Alignof(gm_tshici5s2gpq0) == 8 && offsetof(gm_tshici5s2gpq0, f0) == 0 && offsetof(gm_tshici5s2gpq0, f1) == 8, "layout of `Error!^Table`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t6gp1u1ti95e1 f2; } gm_t0haoo53vskgv;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tso43fu85qq15 v0; gm_t6gp1u1ti95e1 v1; } f1; } gm_t1m3ts3v567f7;
_Static_assert(sizeof(gm_t51t7drssbkl6) == 88 && _Alignof(gm_t51t7drssbkl6) == 8 && offsetof(gm_t51t7drssbkl6, f0) == 0 && offsetof(gm_t51t7drssbkl6, f1) == 40, "layout of `Document`");
_Static_assert(sizeof(gm_t6gp1u1ti95e1) == 48 && _Alignof(gm_t6gp1u1ti95e1) == 8 && offsetof(gm_t6gp1u1ti95e1, f0) == 0 && offsetof(gm_t6gp1u1ti95e1, f1) == 8, "layout of `Node`");
_Static_assert(sizeof(gm_tep2d78qpo8mq) == 64 && _Alignof(gm_tep2d78qpo8mq) == 8 && offsetof(gm_tep2d78qpo8mq, f0) == 0 && offsetof(gm_tep2d78qpo8mq, f1) == 16 && offsetof(gm_tep2d78qpo8mq, f2) == 56, "layout of `Entry`");
_Static_assert(sizeof(gm_toptd69a3t78f) == 48 && _Alignof(gm_toptd69a3t78f) == 8 && offsetof(gm_toptd69a3t78f, f0) == 0 && offsetof(gm_toptd69a3t78f, f1) == 8, "layout of `Error!Value`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tso43fu85qq15 v0; gm_t51t7drssbkl6 v1; } f1; } gm_tp1kh09gn6hr5;
_Static_assert(sizeof(gm_t0haoo53vskgv) == 72 && _Alignof(gm_t0haoo53vskgv) == 8 && offsetof(gm_t0haoo53vskgv, f0) == 0 && offsetof(gm_t0haoo53vskgv, f1) == 16 && offsetof(gm_t0haoo53vskgv, f2) == 24, "layout of `Slot`");
_Static_assert(sizeof(gm_t1m3ts3v567f7) == 56 && _Alignof(gm_t1m3ts3v567f7) == 8 && offsetof(gm_t1m3ts3v567f7, f0) == 0 && offsetof(gm_t1m3ts3v567f7, f1) == 8, "layout of `Error!Node`");
_Static_assert(sizeof(gm_tp1kh09gn6hr5) == 96 && _Alignof(gm_tp1kh09gn6hr5) == 8 && offsetof(gm_tp1kh09gn6hr5, f0) == 0 && offsetof(gm_tp1kh09gn6hr5, f1) == 8, "layout of `Error!Document`");
struct gm_fr_add_18t77mp {
    gm_frame h;
    gm_t6gp1u1ti95e1 l3; /* node */
    gm_t2oi2qsqnlbq4 ret;
};
struct gm_fr_allocator_5m783ja {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_array_47gdgov {
    gm_frame h;
    gm_t1m3ts3v567f7 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_slice_cec3mdf_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dheabhi_3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_hfi3og8_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_kvf8gur {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_mja1o69 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s9ldsue {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_end_of_line_lcfas64 {
    gm_frame h;
    gm_t2oi2qsqnlbq4 ret;
};
struct gm_fr_entry_me1vask {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_fail_294e7p8 {
    gm_frame h;
    gm_tso43fu85qq15 ret;
};
struct gm_fr_find_atllrfh {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_ki2cbf8 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_i258v8l {
    gm_frame h;
    void * ret;
};
struct gm_fr_fn_b1hf3tu_49 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_freeze_0j3jqrq {
    gm_frame h;
    gm_t6gp1u1ti95e1 l0; /* n */
    gm_ts70rdvc2i1hf l1; /* v */
    gm_trqfvmjtt4sij l3; /* entries */
    gm_t0haoo53vskgv l6; /* s */
    gm_trqfvmjtt4sij l8; /* items */
    gm_t6gp1u1ti95e1 l11; /* x */
    gm_toptd69a3t78f ret;
};
struct gm_fr_get_70cv07s {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_u4jjksf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_map_o2mrmv8 {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_header_rio1re1 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* path */
    gm_tshici5s2gpq0 ret;
};
struct gm_fr_inline_table_r26vlcp {
    gm_frame h;
    gm_t1m3ts3v567f7 ret;
};
struct gm_fr_is_bare_4hlsdtc {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_digit_2hoggnj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_e05to7o {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_4r9ue8o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_path_pkmchhi {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* parts */
    gm_tpe5rg1uivd2a ret;
};
struct gm_fr_key_value_p4f5m5l {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* path */
    gm_t6gp1u1ti95e1 l4; /* node */
    gm_t2oi2qsqnlbq4 ret;
};
struct gm_fr_list_0202sdh_3 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ij5gnos_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_qeqmcmu {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_rtjbtdo_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vvcbrjf {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_new_jr5ejs0 {
    gm_frame h;
    gm_tjt4ka19str13 ret;
};
struct gm_fr_new_table_meuroic {
    gm_frame h;
    gm_tshici5s2gpq0 ret;
};
struct gm_fr_newline_a5gtrqk {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_parse_4ofdccj {
    gm_frame h;
    gm_tjt4ka19str13 l2; /* a */
    gm_toptd69a3t78f l3; /* res */
    gm_t0oo5ffpspu9o l4; /* p */
    gm_tp1kh09gn6hr5 ret;
    gm_b0_1 w0;
};
struct gm_fr_parse_document_eh64tmr {
    gm_frame h;
    gm_toptd69a3t78f ret;
};
struct gm_fr_peek_rusdqs4 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_push_0pgacsj_3 {
    gm_frame h;
    gm_ts70rdvc2i1hf l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_2pp1ri6 {
    gm_frame h;
    gm_tep2d78qpo8mq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_aegcdh8_2 {
    gm_frame h;
    gm_t6gp1u1ti95e1 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d61dqrj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_j6369tc_2 {
    gm_frame h;
    gm_t0haoo53vskgv l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_put_sigb60u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2o1229b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_7gggbhd_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ddqa9t6_3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_o2oupjk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_obl3gdc_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_79dchi5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_uujtjbc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_seal_g69cn0o {
    gm_frame h;
    gm_t0haoo53vskgv l3; /* s */
    gm_b0_1 ret;
};
struct gm_fr_skip_blank_evspndh {
    gm_frame h;
    gm_t2oi2qsqnlbq4 ret;
};
struct gm_fr_skip_comment_2l734v3 {
    gm_frame h;
    gm_t2oi2qsqnlbq4 ret;
};
struct gm_fr_skip_space_m9dkkq7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_value_onsf7as {
    gm_frame h;
    gm_t1m3ts3v567f7 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb44cb3cf1n(const uint8_t *a, const uint8_t *b);
inline bool gm_eqi1jkm8p1sd(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void gm_f_add_18t77mp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, const void * a3);
__attribute__((aligned(4))) void gm_f_add_18t77mp_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, const void * a3);
__attribute__((aligned(4))) void gm_f_add_18t77mp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, const void * a3);
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_allocator_5m783ja(void * a0);
__attribute__((aligned(4))) void gm_f_array_47gdgov(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_array_47gdgov_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_array_47gdgov_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_basic_string_8csbisp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_basic_string_8csbisp_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_basic_string_8csbisp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_datetime_706mitn(void *gm_out, void * a0);
__attribute__((aligned(4))) void gm_f_decode_rune_ugbib8e(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_deinit_sejdpqv(void * a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_digits_8uosj0u(gm_b16_8 a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_cec3mdf_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi_3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hfi3og8_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kvf8gur(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_mja1o69(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s9ldsue(void);
__attribute__((aligned(4))) void gm_f_end_of_line_lcfas64(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_t2oi2qsqnlbq4 gm_f_end_of_line_lcfas64_c(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_me1vask(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_me1vask_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_me1vask_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_fail_294e7p8(void *gm_out, uint64_t a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tso43fu85qq15 gm_f_fail_294e7p8_c(uint64_t a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_atllrfh(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_ki2cbf8(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) void * gm_f_find_i258v8l(void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_49(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_freeze_0j3jqrq(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_freeze_0j3jqrq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_freeze_0j3jqrq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_70cv07s(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_u4jjksf(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_u4jjksf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_u4jjksf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_o2mrmv8_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_o2mrmv8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_header_rio1re1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_header_rio1re1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_header_rio1re1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_inline_table_r26vlcp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_inline_table_r26vlcp_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_inline_table_r26vlcp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_bare_4hlsdtc(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_digit_2hoggnj(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_e05to7o(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_4r9ue8o(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_key_path_pkmchhi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_key_path_pkmchhi_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_key_path_pkmchhi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_key_value_p4f5m5l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_key_value_p4f5m5l_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_key_value_p4f5m5l_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_3(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ij5gnos_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ij5gnos_2_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ij5gnos_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_qeqmcmu(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_qeqmcmu_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_qeqmcmu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rtjbtdo_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rtjbtdo_2_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rtjbtdo_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vvcbrjf(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vvcbrjf_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vvcbrjf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_literal_string_pmdj6a5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_literal_string_pmdj6a5_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_literal_string_pmdj6a5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) void gm_f_multiline_basic_s97emjb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_multiline_basic_s97emjb_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_multiline_basic_s97emjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_multiline_literal_3ea80rp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_multiline_literal_3ea80rp_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_multiline_literal_3ea80rp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_new_9ani70g(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_9ani70g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_9ani70g_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_jqoc6t5(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_jqoc6t5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_jqoc6t5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_new_table_meuroic(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_new_table_meuroic_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_new_table_meuroic_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) uint8_t gm_f_newline_a5gtrqk(void * a0);
__attribute__((aligned(4))) void gm_f_number_d0grir3(void *gm_out, void * a0);
__attribute__((aligned(4))) void gm_f_parse_4ofdccj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_parse_4ofdccj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_parse_document_eh64tmr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_document_eh64tmr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_document_eh64tmr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_peek_rusdqs4(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_2pp1ri6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_2pp1ri6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_2pp1ri6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_aegcdh8_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_aegcdh8_2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_aegcdh8_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d61dqrj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d61dqrj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d61dqrj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_j6369tc_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_j6369tc_2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_j6369tc_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_sigb60u(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_sigb60u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_sigb60u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2o1229b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2o1229b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2o1229b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7gggbhd_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7gggbhd_2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7gggbhd_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o2oupjk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o2oupjk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o2oupjk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_obl3gdc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_obl3gdc_2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_obl3gdc_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_79dchi5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_79dchi5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_79dchi5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_uujtjbc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_uujtjbc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_uujtjbc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_seal_g69cn0o(void * a0);
__attribute__((aligned(4))) void gm_f_skip_blank_evspndh(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_t2oi2qsqnlbq4 gm_f_skip_blank_evspndh_c(void * a0);
__attribute__((aligned(4))) void gm_f_skip_comment_2l734v3(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_t2oi2qsqnlbq4 gm_f_skip_comment_2l734v3_c(void * a0);
__attribute__((aligned(4))) void gm_f_skip_space_m9dkkq7(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_value_onsf7as(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_value_onsf7as_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_value_onsf7as_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashi1jkm8p1sd(const uint8_t *v, uint64_t h);
extern const gm_cjlj93gp0or_t gm_cjlj93gp0or[1] __attribute__((aligned(8)));
extern void *const gm_hd3t1u951rul[];
extern void *const gm_hd3t1u951rul_sso7d0d[];
extern const gm_k70547j2saq_t gm_k70547j2saq[1] __attribute__((aligned(8)));
extern const gm_k7cjf51u3fi_t gm_k7cjf51u3fi[1] __attribute__((aligned(8)));
extern const gm_kfm1qbbcsmt_t gm_kfm1qbbcsmt[1] __attribute__((aligned(8)));
extern const uint8_t gm_s01rvc889j6uu[32];
extern const uint8_t gm_s1qg2o3u87i5l[32];
extern const uint8_t gm_s3bgun93e4bhc[29];
extern const uint8_t gm_s50b6ntdra4ac[51];
extern const uint8_t gm_s727uqd76kmdk[31];
extern const uint8_t gm_s8ok0gll25gsd[38];
extern const uint8_t gm_s8rm42n03sfss[4];
extern const uint8_t gm_sat861m2egoe3[35];
extern const uint8_t gm_sdktcbllvu90k[15];
extern const uint8_t gm_segg9fp6ae3nr[25];
extern const uint8_t gm_sehko5bb96s6p[5];
extern const uint8_t gm_sf2ds7mbb8r4c[17];
extern const uint8_t gm_sftj29akdpqd4[29];
extern const uint8_t gm_sgeq7puuekvle[53];
extern const uint8_t gm_si2irjm45jo31[14];
extern const uint8_t gm_sitdk9ha0of5a[27];
extern const uint8_t gm_sje7f0tutf03b[18];
extern const uint8_t gm_skhh714mlpjei[34];
extern const uint8_t gm_skiffh4urhl7e[14];
extern const uint8_t gm_slilkr4rsqrjg[32];
extern const uint8_t gm_so4pbfab3r5oj[39];
extern const uint8_t gm_soakgb2h3g40i[4];
extern const uint8_t gm_sogehh8t1m7tn[6];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcip69en21ht7v[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcvn94halp7d1n[];
extern const uint8_t gm_suhnii5dt7q7u[36];
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eqb44cb3cf1n(const uint8_t *a, const uint8_t *b) {
    if (a[1] != b[1]) return false;
    return !a[1] || gm_eqjmccqdb90f(a, b);
}
inline bool gm_eqi1jkm8p1sd(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq0iqiubfm7e(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_allocator_5m783ja(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_allocator_5m783ja F;
    void * gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    void * t4 = (void *)((uint8_t *)gm_cjlj93gp0or);
    gm_t3mf58gv9kf3n t5;
    GM_ST(void *, ((uint8_t *)&t5 + 0), t3);
    GM_ST(void *, ((uint8_t *)&t5 + 8), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
gm_fprop:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_cec3mdf_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_cec3mdf_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi_3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dheabhi_3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hfi3og8_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_hfi3og8_2 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kvf8gur(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_kvf8gur F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_mja1o69(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_mja1o69 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s9ldsue(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s9ldsue F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_me1vask(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2) {
    struct gm_fr_entry_me1vask F;
    void * gm_l0; /* m */
    gm_tiilmfd16v3fc gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 581u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_4r9ue8o(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_ki2cbf8(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 32) + 24);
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
        gm_b0_1 t29 = gm_f_grow_u4jjksf((void *)NULL, cx, NULL, t28);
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
        uint32_t t63 = gm_l2;
        gm_tiilmfd16v3fc t64 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l1));
        gm_t419mo45g7j0a t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 28, 0);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t65 + 0), t64);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 24), t63);
        GM_ST(gm_t419mo45g7j0a, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 24);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_me1vask_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2) {
    struct gm_fr_entry_me1vask F;
    void * gm_l0; /* m */
    gm_tiilmfd16v3fc gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 581u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_4r9ue8o(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_ki2cbf8(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 32) + 24);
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
        gm_b0_1 t29 = gm_f_grow_u4jjksf_s8bq5vr((void *)NULL, cx, NULL, t28);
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
        uint32_t t63 = gm_l2;
        gm_tiilmfd16v3fc t64 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l1));
        gm_t419mo45g7j0a t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 28, 0);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t65 + 0), t64);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 24), t63);
        GM_ST(gm_t419mo45g7j0a, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 24);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_me1vask_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2) {
    struct gm_fr_entry_me1vask F;
    void * gm_l0; /* m */
    gm_tiilmfd16v3fc gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 581u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_4r9ue8o(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_ki2cbf8(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 32) + 24);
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
        gm_b0_1 t29 = gm_f_grow_u4jjksf_sso7d0d((void *)NULL, cx, NULL, t28);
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
        uint32_t t63 = gm_l2;
        gm_tiilmfd16v3fc t64 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l1));
        gm_t419mo45g7j0a t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 28, 0);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t65 + 0), t64);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 24), t63);
        GM_ST(gm_t419mo45g7j0a, ((uint8_t *)t62), t65);
    }
    {
        void * t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)t66);
        void * t68 = gm_l6;
        void * t69 = (void *)(((uint8_t *)t68) + 24);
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
inline __attribute__((aligned(4))) void gm_f_fail_294e7p8(void *gm_out, uint64_t a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fail_294e7p8 F;
    uint64_t gm_l0; /* at */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_tf1bjg81u0glv t4;
    GM_ST(uint64_t, ((uint8_t *)&t4 + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 8), t3);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tso43fu85qq15 *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tso43fu85qq15 *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tso43fu85qq15 *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tso43fu85qq15 *)gm_out) + 0), ((uint8_t)0ULL));
    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tso43fu85qq15 *)gm_out) + 8), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_atllrfh(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_atllrfh F;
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
    uint64_t t11 = gm_f_key_hash_4r9ue8o(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_ki2cbf8(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_ki2cbf8(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_ki2cbf8 F;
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
                            uint8_t t62 = gm_f_key_eq_e05to7o(t60, t61);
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
inline __attribute__((aligned(4))) void * gm_f_find_i258v8l(void * a0, void * a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_i258v8l F;
    void * gm_l0; /* p */
    void * gm_l1; /* t */
    gm_b16_8 gm_l2; /* key */
    uint32_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l4;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    void * t4 = gm_l1;
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)t4));
    gm_b16_8 t6 = gm_l2;
    gm_tiilmfd16v3fc t7;
    GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&t7 + 0), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t6);
    gm_t9805qtonbsag t8 = gm_f_get_70cv07s(t3, &t7);
    gm_l4 = t8;
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
    if (t9) {
        uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
        gm_l3 = t10;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t11 = gm_l1;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 8));
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t11) + 8) + 8));
    uint32_t t14 = gm_l3;
    if ((uintptr_t)t14 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t14, t13, gm_srcvn94halp7d1n, 68, 6);
    void * t15 = (void *)(((uint8_t *)t12) + (uintptr_t)t14 * 72);
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_49(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_49 F;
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
    uint64_t t6 = gm_f_key_hash_4r9ue8o(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_70cv07s(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_70cv07s F;
    void * gm_l0; /* m */
    gm_tiilmfd16v3fc gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_atllrfh(t2, t3);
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
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 32) + 24));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_u4jjksf(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_u4jjksf F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)32ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_49));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_u4jjksf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_u4jjksf F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_s8bq5vr((void *)NULL, cx, NULL, t3, ((uint64_t)32ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_49));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_u4jjksf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_u4jjksf F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)32ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_49));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_hash_map_o2mrmv8_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_o2mrmv8 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_s9ldsue();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_o2mrmv8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_o2mrmv8 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_s9ldsue();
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
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_e05to7o(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_e05to7o F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 141u);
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
    {
        void * t11 = gm_l0;
        void * t12 = gm_l1;
        gm_tiilmfd16v3fc t13 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)t11));
        gm_tiilmfd16v3fc t14 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)t12));
        uint8_t t15 = (gm_eqi1jkm8p1sd(((uint8_t *)&t13), ((uint8_t *)&t14)));
        F.ret = t15;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_4r9ue8o(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_4r9ue8o F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 145u);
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
    uint64_t t12 = gm_l1;
    gm_tiilmfd16v3fc t13 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)t11));
    uint64_t t14 = gm_hashi1jkm8p1sd(((uint8_t *)&t13), 0xcbf29ce484222325ULL ^ (uint64_t)t12);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_3(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh_3 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_3();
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh_3 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_3();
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh_3 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_3();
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
inline __attribute__((aligned(4))) void gm_f_list_ij5gnos_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ij5gnos_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_cec3mdf_2();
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
inline __attribute__((aligned(4))) void gm_f_list_ij5gnos_2_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ij5gnos_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_cec3mdf_2();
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
inline __attribute__((aligned(4))) void gm_f_list_ij5gnos_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ij5gnos_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_cec3mdf_2();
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
inline __attribute__((aligned(4))) void gm_f_list_qeqmcmu(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_qeqmcmu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_kvf8gur();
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
inline __attribute__((aligned(4))) void gm_f_list_qeqmcmu_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_qeqmcmu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_kvf8gur();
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
inline __attribute__((aligned(4))) void gm_f_list_qeqmcmu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_qeqmcmu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_kvf8gur();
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
inline __attribute__((aligned(4))) void gm_f_list_rtjbtdo_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rtjbtdo_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hfi3og8_2();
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
inline __attribute__((aligned(4))) void gm_f_list_rtjbtdo_2_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rtjbtdo_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hfi3og8_2();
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
inline __attribute__((aligned(4))) void gm_f_list_rtjbtdo_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rtjbtdo_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hfi3og8_2();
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
inline __attribute__((aligned(4))) void gm_f_list_vvcbrjf(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vvcbrjf F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_mja1o69();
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
inline __attribute__((aligned(4))) void gm_f_list_vvcbrjf_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vvcbrjf F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_mja1o69();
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
inline __attribute__((aligned(4))) void gm_f_list_vvcbrjf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vvcbrjf F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_mja1o69();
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
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_jr5ejs0 F;
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_node *pn2 = gm_find(cx, 587034433);
    if (!pn2) gm_trap("no handler installed for effect `Alloc`", gm_srcip69en21ht7v, 43, 55);
    gm_t3mf58gv9kf3n t3;
    t3 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 0), t3);
    GM_ST(void *, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 16), ((void *)0));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 32), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 40), ((uint64_t)0ULL));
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
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_jr5ejs0 F;
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t3mf58gv9kf3n t2 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 0), t2);
    GM_ST(void *, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 16), ((void *)0));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 32), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 40), ((uint64_t)0ULL));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_peek_rusdqs4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_peek_rusdqs4 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 16));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 8));
    uint8_t t6 = (t3 < t5);
    if (t6) {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        void * t10 = gm_l0;
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 16));
        if ((uintptr_t)t11 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t11, t9, gm_srcvn94halp7d1n, 133, 64);
        uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t8) + (uintptr_t)t11 * 1));
        gm_l1 = t12;
    } else {
        gm_l1 = ((uint8_t)0ULL);
    }
    uint8_t t13 = gm_l1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj_3 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi_3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj_3 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi_3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_3_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj_3 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi_3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_2pp1ri6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_2pp1ri6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_mja1o69();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2o1229b((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_2pp1ri6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_2pp1ri6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_mja1o69();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2o1229b_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_2pp1ri6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_2pp1ri6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_mja1o69();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2o1229b_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_aegcdh8_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_aegcdh8_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_hfi3og8_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7gggbhd_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_aegcdh8_2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_aegcdh8_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_hfi3og8_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7gggbhd_2_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_aegcdh8_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_aegcdh8_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_hfi3og8_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7gggbhd_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d61dqrj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d61dqrj F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_kvf8gur();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_o2oupjk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d61dqrj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d61dqrj F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_kvf8gur();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_o2oupjk_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d61dqrj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d61dqrj F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_kvf8gur();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_o2oupjk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_j6369tc_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_j6369tc_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_cec3mdf_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_obl3gdc_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_j6369tc_2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_j6369tc_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_cec3mdf_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_obl3gdc_2_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_j6369tc_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_j6369tc_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_cec3mdf_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_obl3gdc_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_sigb60u(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2) {
    struct gm_fr_put_sigb60u F;
    void * gm_l0; /* m */
    gm_tiilmfd16v3fc gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l2;
        gm_tiilmfd16v3fc t4 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)a1));
        gm_f_entry_me1vask((void *)&gm_l3, (void *)NULL, cx, NULL, t2, &t4, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_sigb60u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2) {
    struct gm_fr_put_sigb60u F;
    void * gm_l0; /* m */
    gm_tiilmfd16v3fc gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l2;
        gm_tiilmfd16v3fc t4 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)a1));
        gm_f_entry_me1vask_s8bq5vr((void *)&gm_l3, (void *)NULL, cx, NULL, t2, &t4, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_sigb60u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2) {
    struct gm_fr_put_sigb60u F;
    void * gm_l0; /* m */
    gm_tiilmfd16v3fc gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l2;
        gm_tiilmfd16v3fc t4 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)a1));
        gm_f_entry_me1vask_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, &t4, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2o1229b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2o1229b F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2o1229b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2o1229b F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)64ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2o1229b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2o1229b F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7gggbhd_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7gggbhd_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7gggbhd_2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7gggbhd_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7gggbhd_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7gggbhd_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6_3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6_3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6_3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o2oupjk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_o2oupjk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o2oupjk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_o2oupjk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o2oupjk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_o2oupjk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_obl3gdc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_obl3gdc_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_obl3gdc_2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_obl3gdc_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_obl3gdc_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_obl3gdc_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_79dchi5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_79dchi5 F;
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
    gm_b16_8 t15 = gm_f_empty_slice_dheabhi_3();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_ddqa9t6_3((void *)NULL, cx, NULL, t13, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_79dchi5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_79dchi5 F;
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
    gm_b16_8 t15 = gm_f_empty_slice_dheabhi_3();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_ddqa9t6_3_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_79dchi5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_79dchi5 F;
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
    gm_b16_8 t15 = gm_f_empty_slice_dheabhi_3();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_ddqa9t6_3_sso7d0d((void *)NULL, cx, NULL, t13, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_uujtjbc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_uujtjbc F;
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
    gm_b16_8 t15 = gm_f_empty_slice_mja1o69();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2o1229b((void *)NULL, cx, NULL, t13, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_uujtjbc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_uujtjbc F;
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
    gm_b16_8 t15 = gm_f_empty_slice_mja1o69();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2o1229b_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_uujtjbc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_uujtjbc F;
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
    gm_b16_8 t15 = gm_f_empty_slice_mja1o69();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2o1229b_sso7d0d((void *)NULL, cx, NULL, t13, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h) {
    uint64_t n = GM_LD(uintptr_t, v + 8); const uint8_t *d = GM_LD(void *, v);
    h = gm_mix64(h, n);
    h = gm_mix_bytes(h, d, n);
    return h;
}
inline uint64_t gm_hashi1jkm8p1sd(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_hash0iqiubfm7e(v + 8, h);
    return h;
}
inline __attribute__((aligned(4))) void gm_f_add_18t77mp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, const void * a3) {
    struct gm_fr_add_18t77mp F;
    void * gm_l0; /* p */
    void * gm_l1; /* t */
    gm_t3877pk7lv748 gm_l2; /* key */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l3, a3, sizeof F.l3);
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 40);
        void * t4 = gm_l1;
        uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)t4));
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_tiilmfd16v3fc t7;
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t7 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t6);
        void * t8 = gm_l1;
        uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 8) + 8));
        if (!((uint64_t)(t9) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvn94halp7d1n, 72, 35);
        uint32_t t10 = (uint32_t)t9;
        gm_b0_1 t11 = gm_f_put_sigb60u((void *)NULL, cx, NULL, t3, &t7, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t12 = gm_l1;
        void * t13 = (void *)(((uint8_t *)t12) + 8);
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)a2) + 16));
        gm_t6gp1u1ti95e1 t16 = GM_LD(gm_t6gp1u1ti95e1, ((uint8_t *)&F.l3));
        gm_t0haoo53vskgv t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t14);
        GM_ST(uint64_t, ((uint8_t *)&t17 + 16), t15);
        GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&t17 + 24), t16);
        gm_b0_1 t18 = gm_f_push_j6369tc_2((void *)NULL, cx, NULL, t13, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memset(&(*(gm_t2oi2qsqnlbq4 *)gm_out), 0, sizeof (*(gm_t2oi2qsqnlbq4 *)gm_out));
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_add_18t77mp_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, const void * a3) {
    struct gm_fr_add_18t77mp F;
    void * gm_l0; /* p */
    void * gm_l1; /* t */
    gm_t3877pk7lv748 gm_l2; /* key */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l3, a3, sizeof F.l3);
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 40);
        void * t4 = gm_l1;
        uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)t4));
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_tiilmfd16v3fc t7;
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t7 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t6);
        void * t8 = gm_l1;
        uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 8) + 8));
        if (!((uint64_t)(t9) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvn94halp7d1n, 72, 35);
        uint32_t t10 = (uint32_t)t9;
        gm_b0_1 t11 = gm_f_put_sigb60u_s8bq5vr((void *)NULL, cx, NULL, t3, &t7, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t12 = gm_l1;
        void * t13 = (void *)(((uint8_t *)t12) + 8);
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)a2) + 16));
        gm_t6gp1u1ti95e1 t16 = GM_LD(gm_t6gp1u1ti95e1, ((uint8_t *)&F.l3));
        gm_t0haoo53vskgv t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t14);
        GM_ST(uint64_t, ((uint8_t *)&t17 + 16), t15);
        GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&t17 + 24), t16);
        gm_b0_1 t18 = gm_f_push_j6369tc_2_s8bq5vr((void *)NULL, cx, NULL, t13, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memset(&(*(gm_t2oi2qsqnlbq4 *)gm_out), 0, sizeof (*(gm_t2oi2qsqnlbq4 *)gm_out));
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_add_18t77mp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, const void * a3) {
    struct gm_fr_add_18t77mp F;
    void * gm_l0; /* p */
    void * gm_l1; /* t */
    gm_t3877pk7lv748 gm_l2; /* key */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l3, a3, sizeof F.l3);
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 40);
        void * t4 = gm_l1;
        uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)t4));
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_tiilmfd16v3fc t7;
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t7 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t6);
        void * t8 = gm_l1;
        uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 8) + 8));
        if (!((uint64_t)(t9) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvn94halp7d1n, 72, 35);
        uint32_t t10 = (uint32_t)t9;
        gm_b0_1 t11 = gm_f_put_sigb60u_sso7d0d((void *)NULL, cx, NULL, t3, &t7, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t12 = gm_l1;
        void * t13 = (void *)(((uint8_t *)t12) + 8);
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)a2) + 16));
        gm_t6gp1u1ti95e1 t16 = GM_LD(gm_t6gp1u1ti95e1, ((uint8_t *)&F.l3));
        gm_t0haoo53vskgv t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t14);
        GM_ST(uint64_t, ((uint8_t *)&t17 + 16), t15);
        GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&t17 + 24), t16);
        gm_b0_1 t18 = gm_f_push_j6369tc_2_sso7d0d((void *)NULL, cx, NULL, t13, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memset(&(*(gm_t2oi2qsqnlbq4 *)gm_out), 0, sizeof (*(gm_t2oi2qsqnlbq4 *)gm_out));
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_array_47gdgov(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_array_47gdgov F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    void * gm_l2; /* a */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK(&F, 651u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t2oi2qsqnlbq4 gm_l4;
    gm_t1m3ts3v567f7 gm_l5;
    gm_t2oi2qsqnlbq4 gm_l6;
    void * t5 = gm_l0;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 16));
    uint64_t r8; bool o9 = __builtin_add_overflow(t7, ((uint64_t)1ULL), &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 350, 5);
    uint64_t t10 = r8;
    GM_ST(uint64_t, (((uint8_t *)t5) + 16), t10);
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_rtjbtdo_2((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tqetrgo0q24b5 t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&t12 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 0), t11);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 40), ((uint8_t)0));
        void * t13 = gm_f_new_jqoc6t5((void *)NULL, cx, NULL, &t12, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kfm1qbbcsmt)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t13;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    void * t14 = gm_l0;
                    gm_f_skip_blank_evspndh((void *)&gm_l4, t14);
                }
                uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
                if (t15) {
                } else {
                    gm_tso43fu85qq15 t16 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l4) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t16);
                    goto gm_fdone;
                }
                void * t17 = gm_l0;
                uint8_t t18 = gm_f_peek_rusdqs4(t17);
                uint8_t t19 = ((t18 == ((uint8_t)93ULL)));
                if (t19) {
                    goto gm_lb1;
                }
                {
                    void * t20 = gm_l2;
                    void * t21 = (void *)((uint8_t *)t20);
                    void * t22 = gm_l0;
                    uint64_t t23 = gm_l1;
                    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
                    if (o25) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 355, 35);
                    uint64_t t26 = r24;
                    gm_f_value_onsf7as((void *)&gm_l5, (void *)NULL, cx, NULL, t22, t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                    if (t27) {
                    } else {
                        gm_tso43fu85qq15 t28 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l5) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t28);
                        goto gm_fdone;
                    }
                    gm_b0_1 t29 = gm_f_push_aegcdh8_2((void *)NULL, cx, NULL, t21, &(*(gm_t6gp1u1ti95e1 *)(((uint8_t *)&gm_l5) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t30 = gm_l0;
                    gm_f_skip_blank_evspndh((void *)&gm_l6, t30);
                }
                uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                if (t31) {
                } else {
                    gm_tso43fu85qq15 t32 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l6) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t32);
                    goto gm_fdone;
                }
                void * t33 = gm_l0;
                uint8_t t34 = gm_f_peek_rusdqs4(t33);
                gm_l3 = t34;
                uint8_t t35 = gm_l3;
                uint8_t t36 = ((t35 == ((uint8_t)44ULL)));
                if (t36) {
                    void * t37 = gm_l0;
                    void * t38 = gm_l0;
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 16));
                    uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                    if (o41) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 359, 13);
                    uint64_t t42 = r40;
                    GM_ST(uint64_t, (((uint8_t *)t37) + 16), t42);
                } else {
                    uint8_t t43 = gm_l3;
                    uint8_t t44 = (!(t43 == ((uint8_t)93ULL)));
                    if (t44) {
                        void * t45 = gm_l0;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 16));
                        gm_b16_8 t47;
                        GM_ST(void *, (uint8_t *)&t47, (void *)(gm_s01rvc889j6uu));
                        GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(31));
                        gm_tso43fu85qq15 t48;
                        gm_f_fail_294e7p8((void *)&t48, t46, t47);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t48);
                        goto gm_fdone;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t49 = gm_l0;
    void * t50 = gm_l0;
    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 16));
    uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
    if (o53) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 364, 5);
    uint64_t t54 = r52;
    GM_ST(uint64_t, (((uint8_t *)t49) + 16), t54);
    {
        void * t55 = gm_l2;
        gm_t6gp1u1ti95e1 t56;
        memset(&t56, 0, sizeof t56);
        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t56 + 8), t55);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
        GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t56);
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
inline __attribute__((aligned(4))) void gm_f_array_47gdgov_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_array_47gdgov F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    void * gm_l2; /* a */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK(&F, 651u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t2oi2qsqnlbq4 gm_l4;
    gm_t1m3ts3v567f7 gm_l5;
    gm_t2oi2qsqnlbq4 gm_l6;
    void * t5 = gm_l0;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 16));
    uint64_t r8; bool o9 = __builtin_add_overflow(t7, ((uint64_t)1ULL), &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 350, 5);
    uint64_t t10 = r8;
    GM_ST(uint64_t, (((uint8_t *)t5) + 16), t10);
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_rtjbtdo_2_s8bq5vr((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tqetrgo0q24b5 t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&t12 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 0), t11);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 40), ((uint8_t)0));
        void * t13 = gm_f_new_jqoc6t5_s8bq5vr((void *)NULL, cx, NULL, &t12, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kfm1qbbcsmt)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t13;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    void * t14 = gm_l0;
                    gm_f_skip_blank_evspndh((void *)&gm_l4, t14);
                }
                uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
                if (t15) {
                } else {
                    gm_tso43fu85qq15 t16 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l4) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t16);
                    goto gm_fdone;
                }
                void * t17 = gm_l0;
                uint8_t t18 = gm_f_peek_rusdqs4(t17);
                uint8_t t19 = ((t18 == ((uint8_t)93ULL)));
                if (t19) {
                    goto gm_lb1;
                }
                {
                    void * t20 = gm_l2;
                    void * t21 = (void *)((uint8_t *)t20);
                    void * t22 = gm_l0;
                    uint64_t t23 = gm_l1;
                    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
                    if (o25) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 355, 35);
                    uint64_t t26 = r24;
                    gm_f_value_onsf7as_s8bq5vr((void *)&gm_l5, (void *)NULL, cx, NULL, t22, t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                    if (t27) {
                    } else {
                        gm_tso43fu85qq15 t28 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l5) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t28);
                        goto gm_fdone;
                    }
                    gm_b0_1 t29 = gm_f_push_aegcdh8_2_s8bq5vr((void *)NULL, cx, NULL, t21, &(*(gm_t6gp1u1ti95e1 *)(((uint8_t *)&gm_l5) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t30 = gm_l0;
                    gm_f_skip_blank_evspndh((void *)&gm_l6, t30);
                }
                uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                if (t31) {
                } else {
                    gm_tso43fu85qq15 t32 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l6) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t32);
                    goto gm_fdone;
                }
                void * t33 = gm_l0;
                uint8_t t34 = gm_f_peek_rusdqs4(t33);
                gm_l3 = t34;
                uint8_t t35 = gm_l3;
                uint8_t t36 = ((t35 == ((uint8_t)44ULL)));
                if (t36) {
                    void * t37 = gm_l0;
                    void * t38 = gm_l0;
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 16));
                    uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                    if (o41) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 359, 13);
                    uint64_t t42 = r40;
                    GM_ST(uint64_t, (((uint8_t *)t37) + 16), t42);
                } else {
                    uint8_t t43 = gm_l3;
                    uint8_t t44 = (!(t43 == ((uint8_t)93ULL)));
                    if (t44) {
                        void * t45 = gm_l0;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 16));
                        gm_b16_8 t47;
                        GM_ST(void *, (uint8_t *)&t47, (void *)(gm_s01rvc889j6uu));
                        GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(31));
                        gm_tso43fu85qq15 t48;
                        gm_f_fail_294e7p8((void *)&t48, t46, t47);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t48);
                        goto gm_fdone;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t49 = gm_l0;
    void * t50 = gm_l0;
    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 16));
    uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
    if (o53) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 364, 5);
    uint64_t t54 = r52;
    GM_ST(uint64_t, (((uint8_t *)t49) + 16), t54);
    {
        void * t55 = gm_l2;
        gm_t6gp1u1ti95e1 t56;
        memset(&t56, 0, sizeof t56);
        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t56 + 8), t55);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
        GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t56);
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
inline __attribute__((aligned(4))) void gm_f_array_47gdgov_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_array_47gdgov F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    void * gm_l2; /* a */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK(&F, 651u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t2oi2qsqnlbq4 gm_l4;
    gm_t1m3ts3v567f7 gm_l5;
    gm_t2oi2qsqnlbq4 gm_l6;
    void * t5 = gm_l0;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 16));
    uint64_t r8; bool o9 = __builtin_add_overflow(t7, ((uint64_t)1ULL), &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 350, 5);
    uint64_t t10 = r8;
    GM_ST(uint64_t, (((uint8_t *)t5) + 16), t10);
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_rtjbtdo_2_sso7d0d((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tqetrgo0q24b5 t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&t12 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 0), t11);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 40), ((uint8_t)0));
        void * t13 = gm_f_new_jqoc6t5_sso7d0d((void *)NULL, cx, NULL, &t12, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kfm1qbbcsmt)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t13;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    void * t14 = gm_l0;
                    gm_f_skip_blank_evspndh((void *)&gm_l4, t14);
                }
                uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
                if (t15) {
                } else {
                    gm_tso43fu85qq15 t16 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l4) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t16);
                    goto gm_fdone;
                }
                void * t17 = gm_l0;
                uint8_t t18 = gm_f_peek_rusdqs4(t17);
                uint8_t t19 = ((t18 == ((uint8_t)93ULL)));
                if (t19) {
                    goto gm_lb1;
                }
                {
                    void * t20 = gm_l2;
                    void * t21 = (void *)((uint8_t *)t20);
                    void * t22 = gm_l0;
                    uint64_t t23 = gm_l1;
                    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
                    if (o25) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 355, 35);
                    uint64_t t26 = r24;
                    gm_f_value_onsf7as_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t22, t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                    if (t27) {
                    } else {
                        gm_tso43fu85qq15 t28 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l5) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t28);
                        goto gm_fdone;
                    }
                    gm_b0_1 t29 = gm_f_push_aegcdh8_2_sso7d0d((void *)NULL, cx, NULL, t21, &(*(gm_t6gp1u1ti95e1 *)(((uint8_t *)&gm_l5) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t30 = gm_l0;
                    gm_f_skip_blank_evspndh((void *)&gm_l6, t30);
                }
                uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                if (t31) {
                } else {
                    gm_tso43fu85qq15 t32 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l6) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t32);
                    goto gm_fdone;
                }
                void * t33 = gm_l0;
                uint8_t t34 = gm_f_peek_rusdqs4(t33);
                gm_l3 = t34;
                uint8_t t35 = gm_l3;
                uint8_t t36 = ((t35 == ((uint8_t)44ULL)));
                if (t36) {
                    void * t37 = gm_l0;
                    void * t38 = gm_l0;
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 16));
                    uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                    if (o41) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 359, 13);
                    uint64_t t42 = r40;
                    GM_ST(uint64_t, (((uint8_t *)t37) + 16), t42);
                } else {
                    uint8_t t43 = gm_l3;
                    uint8_t t44 = (!(t43 == ((uint8_t)93ULL)));
                    if (t44) {
                        void * t45 = gm_l0;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 16));
                        gm_b16_8 t47;
                        GM_ST(void *, (uint8_t *)&t47, (void *)(gm_s01rvc889j6uu));
                        GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(31));
                        gm_tso43fu85qq15 t48;
                        gm_f_fail_294e7p8((void *)&t48, t46, t47);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t48);
                        goto gm_fdone;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t49 = gm_l0;
    void * t50 = gm_l0;
    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 16));
    uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
    if (o53) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 364, 5);
    uint64_t t54 = r52;
    GM_ST(uint64_t, (((uint8_t *)t49) + 16), t54);
    {
        void * t55 = gm_l2;
        gm_t6gp1u1ti95e1 t56;
        memset(&t56, 0, sizeof t56);
        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t56 + 8), t55);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
        GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t56);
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
inline __attribute__((aligned(4))) void gm_f_end_of_line_lcfas64(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_end_of_line_lcfas64 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 205u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2oi2qsqnlbq4 gm_l1;
    uint8_t gm_l2;
    void * t2 = gm_l0;
    gm_f_skip_space_m9dkkq7(t2);
    {
        void * t3 = gm_l0;
        gm_f_skip_comment_2l734v3((void *)&gm_l1, t3);
    }
    uint8_t t4 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t4) {
    } else {
        gm_tso43fu85qq15 t5 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l1) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t5);
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 16));
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint8_t t10 = (t7 >= t9);
    if (t10) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t11 = gm_l0;
        uint8_t t12 = gm_f_newline_a5gtrqk(t11);
        gm_l2 = t12;
    }
    uint8_t t13 = gm_l2;
    if (t13) {
        memset(&(*(gm_t2oi2qsqnlbq4 *)gm_out), 0, sizeof (*(gm_t2oi2qsqnlbq4 *)gm_out));
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t14 = gm_l0;
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 16));
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_s3bgun93e4bhc));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(28));
        gm_tso43fu85qq15 t17;
        gm_f_fail_294e7p8((void *)&t17, t15, t16);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t17);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t2oi2qsqnlbq4 gm_f_end_of_line_lcfas64_c(void * a0) { gm_t2oi2qsqnlbq4 gm_r; gm_f_end_of_line_lcfas64(&gm_r, a0); return gm_r; }
extern __attribute__((aligned(4))) void gm_f_fail_294e7p8(void *gm_out, uint64_t a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tso43fu85qq15 gm_f_fail_294e7p8_c(uint64_t a0, gm_b16_8 a1) { gm_tso43fu85qq15 gm_r; gm_f_fail_294e7p8(&gm_r, a0, a1); return gm_r; }
extern __attribute__((aligned(4))) void * gm_f_find_i258v8l(void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_freeze_0j3jqrq(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_freeze_0j3jqrq F;
    void * gm_l2; /* t */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    void * gm_l7; /* a */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    GM_STACK_CHECK(&F, 978u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_toptd69a3t78f gm_l12;
    gm_toptd69a3t78f gm_l13;
    gm_toptd69a3t78f gm_l14;
    {
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
            if (!t17) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l1), (((uint8_t *)&F.l0) + 8), 40);
            }
            {
                gm_ts70rdvc2i1hf t18 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l1));
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                ((uint8_t *)&gm_l12)[0] = 0;
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&gm_l12 + 8), t18);
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
            if (!t20) {
                goto gm_lb3;
            }
            void * t21 = GM_LD(void *, (((uint8_t *)&F.l0) + 8));
            gm_l2 = t21;
            {
                gm_trqfvmjtt4sij t22;
                gm_f_list_vvcbrjf((void *)&t22, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t22;
            }
            void * t23 = (void *)((uint8_t *)&F.l3);
            void * t24 = gm_l2;
            uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t24) + 8) + 8));
            gm_b0_1 t26 = gm_f_reserve_uujtjbc((void *)NULL, cx, NULL, t23, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t27 = gm_l2;
            gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 8));
            gm_l4 = t28;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t29 = gm_l5;
                    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t31 = (t29 < t30);
                    if (!t31) {
                        goto gm_lb4;
                    }
                    {
                        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t34 = gm_l5;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l6), (((uint8_t *)t32) + (uintptr_t)t34 * 72), 72);
                                }
                                {
                                    void * t35 = (void *)((uint8_t *)&F.l3);
                                    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                                    gm_t6gp1u1ti95e1 t37 = GM_LD(gm_t6gp1u1ti95e1, (((uint8_t *)&F.l6) + 24));
                                    gm_f_freeze_0j3jqrq((void *)&gm_l13, (void *)NULL, cx, NULL, &t37);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                                    if (t38) {
                                    } else {
                                        gm_tso43fu85qq15 t39 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l13) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                                        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t39);
                                        goto gm_fdone;
                                    }
                                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 16));
                                    gm_ts70rdvc2i1hf t41 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&gm_l13) + 8));
                                    gm_tep2d78qpo8mq t42;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t36);
                                    GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t42 + 16), t41);
                                    GM_ST(uint64_t, ((uint8_t *)&t42 + 56), t40);
                                    gm_b0_1 t43 = gm_f_push_2pp1ri6((void *)NULL, cx, NULL, t35, &t42);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 122, 9);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t44 = gm_l5;
                    uint64_t t45 = (uint64_t)((uint64_t)t44 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t45;
                }
            }
gm_lb4:;
            {
                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_ts70rdvc2i1hf t47;
                GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t47 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t47 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)6ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 8), t46);
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                ((uint8_t *)&gm_l12)[0] = 0;
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&gm_l12 + 8), t47);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)2ULL));
            if (!t49) {
                goto gm_lb9;
            }
            void * t50 = GM_LD(void *, (((uint8_t *)&F.l0) + 8));
            gm_l7 = t50;
            {
                gm_trqfvmjtt4sij t51;
                gm_f_list_0202sdh_3((void *)&t51, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l8 = t51;
            }
            void * t52 = (void *)((uint8_t *)&F.l8);
            void * t53 = gm_l7;
            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
            gm_b0_1 t55 = gm_f_reserve_79dchi5((void *)NULL, cx, NULL, t52, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t56 = gm_l7;
            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)t56));
            gm_l9 = t57;
            gm_l10 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t58 = gm_l10;
                    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t60 = (t58 < t59);
                    if (!t60) {
                        goto gm_lb10;
                    }
                    {
                        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint64_t t63 = gm_l10;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l11), (((uint8_t *)t61) + (uintptr_t)t63 * 48), 48);
                                }
                                {
                                    void * t64 = (void *)((uint8_t *)&F.l8);
                                    gm_t6gp1u1ti95e1 t65 = GM_LD(gm_t6gp1u1ti95e1, ((uint8_t *)&F.l11));
                                    gm_f_freeze_0j3jqrq((void *)&gm_l14, (void *)NULL, cx, NULL, &t65);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t66 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                                    if (t66) {
                                    } else {
                                        gm_tso43fu85qq15 t67 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l14) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                                        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t67);
                                        goto gm_fdone;
                                    }
                                    gm_b0_1 t68 = gm_f_push_0pgacsj_3((void *)NULL, cx, NULL, t64, &(*(gm_ts70rdvc2i1hf *)(((uint8_t *)&gm_l14) + 8)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 128, 9);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t69 = gm_l10;
                    uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t70;
                }
            }
gm_lb10:;
            {
                gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                gm_ts70rdvc2i1hf t72;
                GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t72 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t72 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)5ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 8), t71);
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                ((uint8_t *)&gm_l12)[0] = 0;
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&gm_l12 + 8), t72);
            }
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 117, 53);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l12), 48);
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
__attribute__((aligned(4))) void gm_f_freeze_0j3jqrq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_freeze_0j3jqrq F;
    void * gm_l2; /* t */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    void * gm_l7; /* a */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    GM_STACK_CHECK(&F, 978u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_toptd69a3t78f gm_l12;
    gm_toptd69a3t78f gm_l13;
    gm_toptd69a3t78f gm_l14;
    {
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
            if (!t17) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l1), (((uint8_t *)&F.l0) + 8), 40);
            }
            {
                gm_ts70rdvc2i1hf t18 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l1));
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                ((uint8_t *)&gm_l12)[0] = 0;
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&gm_l12 + 8), t18);
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
            if (!t20) {
                goto gm_lb3;
            }
            void * t21 = GM_LD(void *, (((uint8_t *)&F.l0) + 8));
            gm_l2 = t21;
            {
                gm_trqfvmjtt4sij t22;
                gm_f_list_vvcbrjf_s8bq5vr((void *)&t22, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t22;
            }
            void * t23 = (void *)((uint8_t *)&F.l3);
            void * t24 = gm_l2;
            uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t24) + 8) + 8));
            gm_b0_1 t26 = gm_f_reserve_uujtjbc_s8bq5vr((void *)NULL, cx, NULL, t23, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t27 = gm_l2;
            gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 8));
            gm_l4 = t28;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t29 = gm_l5;
                    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t31 = (t29 < t30);
                    if (!t31) {
                        goto gm_lb4;
                    }
                    {
                        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t34 = gm_l5;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l6), (((uint8_t *)t32) + (uintptr_t)t34 * 72), 72);
                                }
                                {
                                    void * t35 = (void *)((uint8_t *)&F.l3);
                                    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                                    gm_t6gp1u1ti95e1 t37 = GM_LD(gm_t6gp1u1ti95e1, (((uint8_t *)&F.l6) + 24));
                                    gm_f_freeze_0j3jqrq_s8bq5vr((void *)&gm_l13, (void *)NULL, cx, NULL, &t37);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                                    if (t38) {
                                    } else {
                                        gm_tso43fu85qq15 t39 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l13) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                                        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t39);
                                        goto gm_fdone;
                                    }
                                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 16));
                                    gm_ts70rdvc2i1hf t41 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&gm_l13) + 8));
                                    gm_tep2d78qpo8mq t42;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t36);
                                    GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t42 + 16), t41);
                                    GM_ST(uint64_t, ((uint8_t *)&t42 + 56), t40);
                                    gm_b0_1 t43 = gm_f_push_2pp1ri6_s8bq5vr((void *)NULL, cx, NULL, t35, &t42);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 122, 9);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t44 = gm_l5;
                    uint64_t t45 = (uint64_t)((uint64_t)t44 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t45;
                }
            }
gm_lb4:;
            {
                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_ts70rdvc2i1hf t47;
                GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t47 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t47 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)6ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 8), t46);
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                ((uint8_t *)&gm_l12)[0] = 0;
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&gm_l12 + 8), t47);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)2ULL));
            if (!t49) {
                goto gm_lb9;
            }
            void * t50 = GM_LD(void *, (((uint8_t *)&F.l0) + 8));
            gm_l7 = t50;
            {
                gm_trqfvmjtt4sij t51;
                gm_f_list_0202sdh_3_s8bq5vr((void *)&t51, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l8 = t51;
            }
            void * t52 = (void *)((uint8_t *)&F.l8);
            void * t53 = gm_l7;
            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
            gm_b0_1 t55 = gm_f_reserve_79dchi5_s8bq5vr((void *)NULL, cx, NULL, t52, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t56 = gm_l7;
            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)t56));
            gm_l9 = t57;
            gm_l10 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t58 = gm_l10;
                    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t60 = (t58 < t59);
                    if (!t60) {
                        goto gm_lb10;
                    }
                    {
                        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint64_t t63 = gm_l10;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l11), (((uint8_t *)t61) + (uintptr_t)t63 * 48), 48);
                                }
                                {
                                    void * t64 = (void *)((uint8_t *)&F.l8);
                                    gm_t6gp1u1ti95e1 t65 = GM_LD(gm_t6gp1u1ti95e1, ((uint8_t *)&F.l11));
                                    gm_f_freeze_0j3jqrq_s8bq5vr((void *)&gm_l14, (void *)NULL, cx, NULL, &t65);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t66 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                                    if (t66) {
                                    } else {
                                        gm_tso43fu85qq15 t67 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l14) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                                        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t67);
                                        goto gm_fdone;
                                    }
                                    gm_b0_1 t68 = gm_f_push_0pgacsj_3_s8bq5vr((void *)NULL, cx, NULL, t64, &(*(gm_ts70rdvc2i1hf *)(((uint8_t *)&gm_l14) + 8)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 128, 9);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t69 = gm_l10;
                    uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t70;
                }
            }
gm_lb10:;
            {
                gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                gm_ts70rdvc2i1hf t72;
                GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t72 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t72 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)5ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 8), t71);
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                ((uint8_t *)&gm_l12)[0] = 0;
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&gm_l12 + 8), t72);
            }
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 117, 53);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l12), 48);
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
__attribute__((aligned(4))) void gm_f_freeze_0j3jqrq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_freeze_0j3jqrq F;
    void * gm_l2; /* t */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    void * gm_l7; /* a */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    GM_STACK_CHECK(&F, 978u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_toptd69a3t78f gm_l12;
    gm_toptd69a3t78f gm_l13;
    gm_toptd69a3t78f gm_l14;
    {
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
            if (!t17) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l1), (((uint8_t *)&F.l0) + 8), 40);
            }
            {
                gm_ts70rdvc2i1hf t18 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l1));
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                ((uint8_t *)&gm_l12)[0] = 0;
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&gm_l12 + 8), t18);
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
            if (!t20) {
                goto gm_lb3;
            }
            void * t21 = GM_LD(void *, (((uint8_t *)&F.l0) + 8));
            gm_l2 = t21;
            {
                gm_trqfvmjtt4sij t22;
                gm_f_list_vvcbrjf_sso7d0d((void *)&t22, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t22;
            }
            void * t23 = (void *)((uint8_t *)&F.l3);
            void * t24 = gm_l2;
            uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t24) + 8) + 8));
            gm_b0_1 t26 = gm_f_reserve_uujtjbc_sso7d0d((void *)NULL, cx, NULL, t23, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t27 = gm_l2;
            gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 8));
            gm_l4 = t28;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t29 = gm_l5;
                    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t31 = (t29 < t30);
                    if (!t31) {
                        goto gm_lb4;
                    }
                    {
                        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t34 = gm_l5;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l6), (((uint8_t *)t32) + (uintptr_t)t34 * 72), 72);
                                }
                                {
                                    void * t35 = (void *)((uint8_t *)&F.l3);
                                    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                                    gm_t6gp1u1ti95e1 t37 = GM_LD(gm_t6gp1u1ti95e1, (((uint8_t *)&F.l6) + 24));
                                    gm_f_freeze_0j3jqrq_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, &t37);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                                    if (t38) {
                                    } else {
                                        gm_tso43fu85qq15 t39 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l13) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                                        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t39);
                                        goto gm_fdone;
                                    }
                                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 16));
                                    gm_ts70rdvc2i1hf t41 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&gm_l13) + 8));
                                    gm_tep2d78qpo8mq t42;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t36);
                                    GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t42 + 16), t41);
                                    GM_ST(uint64_t, ((uint8_t *)&t42 + 56), t40);
                                    gm_b0_1 t43 = gm_f_push_2pp1ri6_sso7d0d((void *)NULL, cx, NULL, t35, &t42);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 122, 9);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t44 = gm_l5;
                    uint64_t t45 = (uint64_t)((uint64_t)t44 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t45;
                }
            }
gm_lb4:;
            {
                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_ts70rdvc2i1hf t47;
                GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t47 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t47 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)6ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 8), t46);
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                ((uint8_t *)&gm_l12)[0] = 0;
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&gm_l12 + 8), t47);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)2ULL));
            if (!t49) {
                goto gm_lb9;
            }
            void * t50 = GM_LD(void *, (((uint8_t *)&F.l0) + 8));
            gm_l7 = t50;
            {
                gm_trqfvmjtt4sij t51;
                gm_f_list_0202sdh_3_sso7d0d((void *)&t51, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l8 = t51;
            }
            void * t52 = (void *)((uint8_t *)&F.l8);
            void * t53 = gm_l7;
            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
            gm_b0_1 t55 = gm_f_reserve_79dchi5_sso7d0d((void *)NULL, cx, NULL, t52, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t56 = gm_l7;
            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)t56));
            gm_l9 = t57;
            gm_l10 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t58 = gm_l10;
                    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t60 = (t58 < t59);
                    if (!t60) {
                        goto gm_lb10;
                    }
                    {
                        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint64_t t63 = gm_l10;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l11), (((uint8_t *)t61) + (uintptr_t)t63 * 48), 48);
                                }
                                {
                                    void * t64 = (void *)((uint8_t *)&F.l8);
                                    gm_t6gp1u1ti95e1 t65 = GM_LD(gm_t6gp1u1ti95e1, ((uint8_t *)&F.l11));
                                    gm_f_freeze_0j3jqrq_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, &t65);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t66 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                                    if (t66) {
                                    } else {
                                        gm_tso43fu85qq15 t67 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l14) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                                        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t67);
                                        goto gm_fdone;
                                    }
                                    gm_b0_1 t68 = gm_f_push_0pgacsj_3_sso7d0d((void *)NULL, cx, NULL, t64, &(*(gm_ts70rdvc2i1hf *)(((uint8_t *)&gm_l14) + 8)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 128, 9);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t69 = gm_l10;
                    uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t70;
                }
            }
gm_lb10:;
            {
                gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                gm_ts70rdvc2i1hf t72;
                GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t72 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t72 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)5ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 8), t71);
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                ((uint8_t *)&gm_l12)[0] = 0;
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&gm_l12 + 8), t72);
            }
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 117, 53);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l12), 48);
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
__attribute__((aligned(4))) void gm_f_header_rio1re1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_header_rio1re1 F;
    void * gm_l0; /* p */
    void * gm_l1; /* root */
    uint8_t gm_l2; /* many */
    gm_b16_8 gm_l4; /* keys */
    void * gm_l5; /* t */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t3877pk7lv748 gm_l8; /* k */
    void * gm_l9; /* s */
    void * gm_l10; /* sub */
    void * gm_l11; /* a */
    void * gm_l12; /* sub */
    void * gm_l13; /* sub */
    gm_t3877pk7lv748 gm_l14; /* last */
    void * gm_l15; /* existing */
    void * gm_l16; /* s */
    void * gm_l17; /* a */
    void * gm_l18; /* a */
    void * gm_l19; /* a */
    void * gm_l20; /* sub */
    void * gm_l21; /* s */
    void * gm_l22; /* sub */
    void * gm_l23; /* sub */
    GM_STACK_CHECK(&F, 2572u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l24;
    uint64_t gm_l25;
    gm_tpe5rg1uivd2a gm_l26;
    void * gm_l27;
    void * gm_l28;
    gm_tshici5s2gpq0 gm_l29;
    gm_t2oi2qsqnlbq4 gm_l30;
    void * gm_l31;
    gm_t2oi2qsqnlbq4 gm_l32;
    gm_tshici5s2gpq0 gm_l33;
    gm_tshici5s2gpq0 gm_l34;
    gm_t2oi2qsqnlbq4 gm_l35;
    {
        void * t25 = gm_l0;
        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 16));
        uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
        if (o28) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 251, 13);
        uint64_t t29 = r27;
        void * t30 = gm_l0;
        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 8));
        uint8_t t32 = (t29 < t31);
        if (t32) {
            void * t33 = gm_l0;
            void * t34 = GM_LD(void *, ((uint8_t *)t33));
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t33) + 8));
            void * t36 = gm_l0;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)t36) + 16));
            uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
            if (o39) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 251, 47);
            uint64_t t40 = r38;
            if ((uintptr_t)t40 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t40, t35, gm_srcvn94halp7d1n, 251, 40);
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t40 * 1));
            uint8_t t42 = ((t41 == ((uint8_t)91ULL)));
            gm_l24 = t42;
        } else {
            gm_l24 = ((uint8_t)0);
        }
        uint8_t t43 = gm_l24;
        gm_l2 = t43;
        void * t44 = gm_l0;
        void * t45 = gm_l0;
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 16));
        uint8_t t47 = gm_l2;
        if (t47) {
            gm_l25 = ((uint64_t)2ULL);
        } else {
            gm_l25 = ((uint64_t)1ULL);
        }
        uint64_t t48 = gm_l25;
        uint64_t r49; bool o50 = __builtin_add_overflow(t46, t48, &r49);
        if (o50) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 252, 5);
        uint64_t t51 = r49;
        GM_ST(uint64_t, (((uint8_t *)t44) + 16), t51);
        void * t52 = gm_l0;
        gm_f_skip_space_m9dkkq7(t52);
        void * t53 = gm_l0;
        gm_f_key_path_pkmchhi((void *)&gm_l26, (void *)NULL, cx, NULL, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t54 = (uint8_t)!((((uint8_t *)&gm_l26))[0] != 0);
        if (t54) {
        } else {
            gm_tso43fu85qq15 t55 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l26) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t55);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l26) + 8), 40);
        void * t56 = gm_l0;
        uint8_t t57 = gm_f_peek_rusdqs4(t56);
        uint8_t t58 = (!(t57 == ((uint8_t)93ULL)));
        if (t58) {
            void * t59 = gm_l0;
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)t59) + 16));
            gm_b16_8 t61;
            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_slilkr4rsqrjg));
            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(31));
            gm_tso43fu85qq15 t62;
            gm_f_fail_294e7p8((void *)&t62, t60, t61);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t62);
            goto gm_fdone;
        }
        void * t63 = gm_l0;
        void * t64 = gm_l0;
        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)t64) + 16));
        uint64_t r66; bool o67 = __builtin_add_overflow(t65, ((uint64_t)1ULL), &r66);
        if (o67) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 256, 5);
        uint64_t t68 = r66;
        GM_ST(uint64_t, (((uint8_t *)t63) + 16), t68);
        uint8_t t69 = gm_l2;
        if (t69) {
            void * t70 = gm_l0;
            uint8_t t71 = gm_f_peek_rusdqs4(t70);
            uint8_t t72 = (!(t71 == ((uint8_t)93ULL)));
            if (t72) {
                void * t73 = gm_l0;
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)t73) + 16));
                gm_b16_8 t75;
                GM_ST(void *, (uint8_t *)&t75, (void *)(gm_s50b6ntdra4ac));
                GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(50));
                gm_tso43fu85qq15 t76;
                gm_f_fail_294e7p8((void *)&t76, t74, t75);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t76);
                goto gm_fdone;
            }
            void * t77 = gm_l0;
            void * t78 = gm_l0;
            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)t78) + 16));
            uint64_t r80; bool o81 = __builtin_add_overflow(t79, ((uint64_t)1ULL), &r80);
            if (o81) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 259, 9);
            uint64_t t82 = r80;
            GM_ST(uint64_t, (((uint8_t *)t77) + 16), t82);
        }
    }
    {
        gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_l4 = t83;
        void * t84 = gm_l1;
        gm_l5 = t84;
        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t x90 = t87;
        uint64_t r88 = (uint64_t)(x90 - ((uint64_t)1ULL)); bool o89 = r88 > x90;
        if (o89) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 263, 22);
        uint64_t t91 = r88;
        uint64_t t92 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t93 = (uintptr_t)t91;
        if (t92 > t93 || t93 > (uintptr_t)t86) gm_trap_slice(t92, t93, t86, gm_srcvn94halp7d1n, 263, 14);
        uint64_t t94 = ((uintptr_t)t91) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t95;
        GM_ST(void *, (uint8_t *)&t95, (void *)(((uint8_t *)t85 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(t94));
        gm_l6 = t95;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t96 = gm_l7;
                uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t98 = (t96 < t97);
                if (!t98) {
                    goto gm_lb1;
                }
                {
                    void * t99 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t101 = gm_l7;
                    {
                        {
                            memmove(((uint8_t *)&gm_l8), (((uint8_t *)t99) + (uintptr_t)t101 * 24), 24);
                            {
                                {
                                    void * t102 = gm_l0;
                                    void * t103 = gm_l5;
                                    gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                                    void * t105 = gm_f_find_i258v8l(t102, t103, t104);
                                    gm_l27 = t105;
                                    uint8_t t106 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l27)) != 0);
                                    if (!t106) {
                                        goto gm_lb7;
                                    }
                                    void * t107 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                    gm_l9 = t107;
                                    void * t108 = gm_l9;
                                    {
                                        {
                                            uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)t108) + 24) + 0));
                                            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)1ULL));
                                            if (!t110) {
                                                goto gm_lb9;
                                            }
                                            void * t111 = GM_LD(void *, ((((uint8_t *)t108) + 24) + 8));
                                            gm_l10 = t111;
                                            void * t112 = gm_l10;
                                            gm_t9qkh0rsooc8d t113 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t112) + 4));
                                            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&t113) + 0));
                                            uint8_t t115 = (uint8_t)((t114 == ((uint8_t)3ULL)));
                                            gm_t9qkh0rsooc8d t116;
                                            GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)3ULL));
                                            if (t115) {
                                                uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 16));
                                                gm_b16_8 t118;
                                                GM_ST(void *, (uint8_t *)&t118, (void *)(gm_sat861m2egoe3));
                                                GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(34));
                                                gm_tso43fu85qq15 t119;
                                                gm_f_fail_294e7p8((void *)&t119, t117, t118);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t119);
                                                goto gm_fdone;
                                            }
                                            void * t120 = gm_l10;
                                            gm_l5 = t120;
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        {
                                            uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)t108) + 24) + 0));
                                            uint8_t t122 = (uint8_t)(t121 == ((uint8_t)2ULL));
                                            if (!t122) {
                                                goto gm_lb10;
                                            }
                                            void * t123 = GM_LD(void *, ((((uint8_t *)t108) + 24) + 8));
                                            gm_l11 = t123;
                                            void * t124 = gm_l11;
                                            uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)t124) + 40));
                                            uint8_t t126 = (uint8_t)!t125;
                                            if (t126) {
                                                uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 16));
                                                gm_b16_8 t128;
                                                GM_ST(void *, (uint8_t *)&t128, (void *)(gm_skhh714mlpjei));
                                                GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(33));
                                                gm_tso43fu85qq15 t129;
                                                gm_f_fail_294e7p8((void *)&t129, t127, t128);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t129);
                                                goto gm_fdone;
                                            }
                                            void * t130 = gm_l11;
                                            void * t131 = GM_LD(void *, ((uint8_t *)t130));
                                            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)t130) + 8));
                                            void * t133 = gm_l11;
                                            uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)t133) + 8));
                                            uint64_t x137 = t134;
                                            uint64_t r135 = (uint64_t)(x137 - ((uint64_t)1ULL)); bool o136 = r135 > x137;
                                            if (o136) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 272, 39);
                                            uint64_t t138 = r135;
                                            if ((uintptr_t)t138 >= (uintptr_t)(t132)) gm_trap_index((uintptr_t)t138, t132, gm_srcvn94halp7d1n, 272, 31);
                                            {
                                                {
                                                    uint8_t t139 = GM_LD(uint8_t, ((((uint8_t *)t131) + (uintptr_t)t138 * 48) + 0));
                                                    uint8_t t140 = (uint8_t)(t139 == ((uint8_t)1ULL));
                                                    if (!t140) {
                                                        goto gm_lb12;
                                                    }
                                                    void * t141 = GM_LD(void *, ((((uint8_t *)t131) + (uintptr_t)t138 * 48) + 8));
                                                    gm_l12 = t141;
                                                    void * t142 = gm_l12;
                                                    gm_l28 = t142;
                                                    goto gm_lb11;
                                                }
gm_lb12:;
                                                {
                                                    gm_b16_8 t143;
                                                    GM_ST(void *, (uint8_t *)&t143, (void *)(gm_s1qg2o3u87i5l));
                                                    GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(31));
                                                    gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t143)), GM_LD(uintptr_t, ((uint8_t *)&t143) + 8), gm_srcvn94halp7d1n, 274, 30);
                                                }
gm_lb13:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 272, 25);
                                            }
gm_lb11:;
                                            void * t144 = gm_l28;
                                            gm_l5 = t144;
                                            goto gm_lb8;
                                        }
gm_lb10:;
                                        {
                                            uint8_t t145 = GM_LD(uint8_t, ((((uint8_t *)t108) + 24) + 0));
                                            uint8_t t146 = (uint8_t)(t145 == ((uint8_t)0ULL));
                                            if (!t146) {
                                                goto gm_lb14;
                                            }
                                            {
                                                uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 16));
                                                gm_b16_8 t148;
                                                GM_ST(void *, (uint8_t *)&t148, (void *)(gm_s8ok0gll25gsd));
                                                GM_ST(uintptr_t, (uint8_t *)&t148 + 8, (uintptr_t)(37));
                                                gm_tso43fu85qq15 t149;
                                                gm_f_fail_294e7p8((void *)&t149, t147, t148);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t149);
                                                goto gm_fdone;
                                            }
                                        }
gm_lb14:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 265, 13);
                                    }
gm_lb8:;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    void * t150 = gm_l0;
                                    gm_t9qkh0rsooc8d t151;
                                    GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)0ULL));
                                    gm_f_new_table_meuroic((void *)&gm_l29, (void *)NULL, cx, NULL, t150, t151);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t152 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                                if (t152) {
                                } else {
                                    gm_tso43fu85qq15 t153 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l29) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t153);
                                    goto gm_fdone;
                                }
                                void * t154 = GM_LD(void *, (((uint8_t *)&gm_l29) + 8));
                                gm_l13 = t154;
                                {
                                    void * t155 = gm_l0;
                                    void * t156 = gm_l5;
                                    void * t157 = gm_l13;
                                    gm_t3877pk7lv748 t158 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l8));
                                    gm_t6gp1u1ti95e1 t159;
                                    memset(&t159, 0, sizeof t159);
                                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)1ULL));
                                    GM_ST(void *, ((uint8_t *)&t159 + 8), t157);
                                    gm_f_add_18t77mp((void *)&gm_l30, (void *)NULL, cx, NULL, t155, t156, &t158, &t159);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t160 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                if (t160) {
                                } else {
                                    gm_tso43fu85qq15 t161 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l30) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t161);
                                    goto gm_fdone;
                                }
                                void * t162 = gm_l13;
                                gm_l5 = t162;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 263, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t163 = gm_l7;
                uint64_t t164 = (uint64_t)((uint64_t)t163 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t164;
            }
        }
gm_lb1:;
    }
    {
        void * t165 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t x170 = t167;
        uint64_t r168 = (uint64_t)(x170 - ((uint64_t)1ULL)); bool o169 = r168 > x170;
        if (o169) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 285, 18);
        uint64_t t171 = r168;
        if ((uintptr_t)t171 >= (uintptr_t)(t166)) gm_trap_index((uintptr_t)t171, t166, gm_srcvn94halp7d1n, 285, 13);
        memmove(((uint8_t *)&gm_l14), (((uint8_t *)t165) + (uintptr_t)t171 * 24), 24);
        void * t172 = gm_l0;
        void * t173 = gm_l5;
        gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
        void * t175 = gm_f_find_i258v8l(t172, t173, t174);
        gm_l15 = t175;
        uint8_t t176 = gm_l2;
        if (t176) {
            {
                {
                    uint8_t t177 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
                    if (!t177) {
                        goto gm_lb16;
                    }
                    void * t178 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    gm_l16 = t178;
                    void * t179 = gm_l16;
                    {
                        {
                            uint8_t t180 = GM_LD(uint8_t, ((((uint8_t *)t179) + 24) + 0));
                            uint8_t t181 = (uint8_t)(t180 == ((uint8_t)2ULL));
                            if (!t181) {
                                goto gm_lb18;
                            }
                            void * t182 = GM_LD(void *, ((((uint8_t *)t179) + 24) + 8));
                            gm_l17 = t182;
                            void * t183 = gm_l17;
                            uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)t183) + 40));
                            uint8_t t185 = (uint8_t)!t184;
                            if (t185) {
                                uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 16));
                                gm_b16_8 t187;
                                GM_ST(void *, (uint8_t *)&t187, (void *)(gm_skhh714mlpjei));
                                GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(33));
                                gm_tso43fu85qq15 t188;
                                gm_f_fail_294e7p8((void *)&t188, t186, t187);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t188);
                                goto gm_fdone;
                            }
                            void * t189 = gm_l17;
                            gm_l31 = t189;
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 16));
                            gm_b16_8 t191;
                            GM_ST(void *, (uint8_t *)&t191, (void *)(gm_sitdk9ha0of5a));
                            GM_ST(uintptr_t, (uint8_t *)&t191 + 8, (uintptr_t)(26));
                            gm_tso43fu85qq15 t192;
                            gm_f_fail_294e7p8((void *)&t192, t190, t191);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t192);
                            goto gm_fdone;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 289, 13);
                    }
gm_lb17:;
                    void * t193 = gm_l31;
                    gm_l19 = t193;
                    goto gm_lb15;
                }
gm_lb16:;
                {
                    gm_trqfvmjtt4sij t194;
                    gm_f_list_rtjbtdo_2((void *)&t194, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tqetrgo0q24b5 t195;
                    GM_ST(uint8_t, (uint8_t *)&t195 + 41, 0);
                    GM_ST(uint16_t, (uint8_t *)&t195 + 42, 0);
                    GM_ST(uint32_t, (uint8_t *)&t195 + 44, 0);
                    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t195 + 0), t194);
                    GM_ST(uint8_t, ((uint8_t *)&t195 + 40), ((uint8_t)1));
                    void * t196 = gm_f_new_jqoc6t5((void *)NULL, cx, NULL, &t195, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k70547j2saq)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t196;
                }
                {
                    void * t197 = gm_l0;
                    void * t198 = gm_l5;
                    void * t199 = gm_l18;
                    gm_t3877pk7lv748 t200 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l14));
                    gm_t6gp1u1ti95e1 t201;
                    memset(&t201, 0, sizeof t201);
                    GM_ST(uint8_t, ((uint8_t *)&t201 + 0), ((uint8_t)2ULL));
                    GM_ST(void *, ((uint8_t *)&t201 + 8), t199);
                    gm_f_add_18t77mp((void *)&gm_l32, (void *)NULL, cx, NULL, t197, t198, &t200, &t201);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t202 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                if (t202) {
                } else {
                    gm_tso43fu85qq15 t203 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l32) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t203);
                    goto gm_fdone;
                }
                void * t204 = gm_l18;
                gm_l19 = t204;
            }
gm_lb15:;
            void * t205 = gm_l19;
            gm_l19 = t205;
            {
                void * t206 = gm_l0;
                gm_t9qkh0rsooc8d t207;
                GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)1ULL));
                gm_f_new_table_meuroic((void *)&gm_l33, (void *)NULL, cx, NULL, t206, t207);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t208 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
            if (t208) {
            } else {
                gm_tso43fu85qq15 t209 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l33) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t209);
                goto gm_fdone;
            }
            void * t210 = GM_LD(void *, (((uint8_t *)&gm_l33) + 8));
            gm_l20 = t210;
            {
                void * t211 = gm_l19;
                void * t212 = (void *)((uint8_t *)t211);
                void * t213 = gm_l20;
                gm_t6gp1u1ti95e1 t214;
                memset(&t214, 0, sizeof t214);
                GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)1ULL));
                GM_ST(void *, ((uint8_t *)&t214 + 8), t213);
                gm_b0_1 t215 = gm_f_push_aegcdh8_2((void *)NULL, cx, NULL, t212, &t214);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t216 = gm_l20;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 0;
                GM_ST(void *, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t216);
                goto gm_fdone;
            }
        }
    }
    {
        {
            {
                uint8_t t217 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
                if (!t217) {
                    goto gm_lb21;
                }
                void * t218 = GM_LD(void *, ((uint8_t *)&gm_l15));
                gm_l21 = t218;
                {
                    {
                        void * t219 = gm_l21;
                        uint8_t t220 = GM_LD(uint8_t, ((((uint8_t *)t219) + 24) + 0));
                        uint8_t t221 = (uint8_t)(t220 == ((uint8_t)1ULL));
                        if (!t221) {
                            goto gm_lb23;
                        }
                        void * t222 = GM_LD(void *, ((((uint8_t *)t219) + 24) + 8));
                        gm_l22 = t222;
                        void * t223 = gm_l22;
                        gm_t9qkh0rsooc8d t224 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t223) + 4));
                        uint8_t t225 = GM_LD(uint8_t, (((uint8_t *)&t224) + 0));
                        uint8_t t226 = (uint8_t)((t225 == ((uint8_t)0ULL)));
                        if (!t226) {
                            goto gm_lb23;
                        }
                        void * t227 = gm_l22;
                        gm_t9qkh0rsooc8d t228;
                        GM_ST(uint8_t, ((uint8_t *)&t228 + 0), ((uint8_t)0ULL));
                        gm_t9qkh0rsooc8d t229;
                        GM_ST(uint8_t, ((uint8_t *)&t229 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t227) + 4), t229);
                        void * t230 = gm_l21;
                        uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 16));
                        GM_ST(uint64_t, (((uint8_t *)t230) + 16), t231);
                        void * t232 = gm_l22;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 32, 0);
                        ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 0;
                        GM_ST(void *, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t232);
                        goto gm_fdone;
                    }
gm_lb23:;
                }
gm_lb22:;
                {
                    uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 16));
                    gm_b16_8 t234;
                    GM_ST(void *, (uint8_t *)&t234, (void *)(gm_sftj29akdpqd4));
                    GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(28));
                    gm_tso43fu85qq15 t235;
                    gm_f_fail_294e7p8((void *)&t235, t233, t234);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t235);
                    goto gm_fdone;
                }
            }
gm_lb21:;
        }
gm_lb20:;
        void * t236 = gm_l0;
        gm_t9qkh0rsooc8d t237;
        GM_ST(uint8_t, ((uint8_t *)&t237 + 0), ((uint8_t)1ULL));
        gm_f_new_table_meuroic((void *)&gm_l34, (void *)NULL, cx, NULL, t236, t237);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t238 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
        if (t238) {
        } else {
            gm_tso43fu85qq15 t239 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l34) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t239);
            goto gm_fdone;
        }
        void * t240 = GM_LD(void *, (((uint8_t *)&gm_l34) + 8));
        gm_l23 = t240;
        void * t241 = gm_l0;
        void * t242 = gm_l5;
        void * t243 = gm_l23;
        gm_t3877pk7lv748 t244 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l14));
        gm_t6gp1u1ti95e1 t245;
        memset(&t245, 0, sizeof t245);
        GM_ST(uint8_t, ((uint8_t *)&t245 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t245 + 8), t243);
        gm_f_add_18t77mp((void *)&gm_l35, (void *)NULL, cx, NULL, t241, t242, &t244, &t245);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t246 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
        if (t246) {
        } else {
            gm_tso43fu85qq15 t247 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l35) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t247);
            goto gm_fdone;
        }
        void * t248 = gm_l23;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 0;
        GM_ST(void *, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t248);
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
__attribute__((aligned(4))) void gm_f_header_rio1re1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_header_rio1re1 F;
    void * gm_l0; /* p */
    void * gm_l1; /* root */
    uint8_t gm_l2; /* many */
    gm_b16_8 gm_l4; /* keys */
    void * gm_l5; /* t */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t3877pk7lv748 gm_l8; /* k */
    void * gm_l9; /* s */
    void * gm_l10; /* sub */
    void * gm_l11; /* a */
    void * gm_l12; /* sub */
    void * gm_l13; /* sub */
    gm_t3877pk7lv748 gm_l14; /* last */
    void * gm_l15; /* existing */
    void * gm_l16; /* s */
    void * gm_l17; /* a */
    void * gm_l18; /* a */
    void * gm_l19; /* a */
    void * gm_l20; /* sub */
    void * gm_l21; /* s */
    void * gm_l22; /* sub */
    void * gm_l23; /* sub */
    GM_STACK_CHECK(&F, 2572u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l24;
    uint64_t gm_l25;
    gm_tpe5rg1uivd2a gm_l26;
    void * gm_l27;
    void * gm_l28;
    gm_tshici5s2gpq0 gm_l29;
    gm_t2oi2qsqnlbq4 gm_l30;
    void * gm_l31;
    gm_t2oi2qsqnlbq4 gm_l32;
    gm_tshici5s2gpq0 gm_l33;
    gm_tshici5s2gpq0 gm_l34;
    gm_t2oi2qsqnlbq4 gm_l35;
    {
        void * t25 = gm_l0;
        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 16));
        uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
        if (o28) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 251, 13);
        uint64_t t29 = r27;
        void * t30 = gm_l0;
        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 8));
        uint8_t t32 = (t29 < t31);
        if (t32) {
            void * t33 = gm_l0;
            void * t34 = GM_LD(void *, ((uint8_t *)t33));
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t33) + 8));
            void * t36 = gm_l0;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)t36) + 16));
            uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
            if (o39) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 251, 47);
            uint64_t t40 = r38;
            if ((uintptr_t)t40 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t40, t35, gm_srcvn94halp7d1n, 251, 40);
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t40 * 1));
            uint8_t t42 = ((t41 == ((uint8_t)91ULL)));
            gm_l24 = t42;
        } else {
            gm_l24 = ((uint8_t)0);
        }
        uint8_t t43 = gm_l24;
        gm_l2 = t43;
        void * t44 = gm_l0;
        void * t45 = gm_l0;
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 16));
        uint8_t t47 = gm_l2;
        if (t47) {
            gm_l25 = ((uint64_t)2ULL);
        } else {
            gm_l25 = ((uint64_t)1ULL);
        }
        uint64_t t48 = gm_l25;
        uint64_t r49; bool o50 = __builtin_add_overflow(t46, t48, &r49);
        if (o50) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 252, 5);
        uint64_t t51 = r49;
        GM_ST(uint64_t, (((uint8_t *)t44) + 16), t51);
        void * t52 = gm_l0;
        gm_f_skip_space_m9dkkq7(t52);
        void * t53 = gm_l0;
        gm_f_key_path_pkmchhi_s8bq5vr((void *)&gm_l26, (void *)NULL, cx, NULL, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t54 = (uint8_t)!((((uint8_t *)&gm_l26))[0] != 0);
        if (t54) {
        } else {
            gm_tso43fu85qq15 t55 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l26) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t55);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l26) + 8), 40);
        void * t56 = gm_l0;
        uint8_t t57 = gm_f_peek_rusdqs4(t56);
        uint8_t t58 = (!(t57 == ((uint8_t)93ULL)));
        if (t58) {
            void * t59 = gm_l0;
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)t59) + 16));
            gm_b16_8 t61;
            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_slilkr4rsqrjg));
            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(31));
            gm_tso43fu85qq15 t62;
            gm_f_fail_294e7p8((void *)&t62, t60, t61);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t62);
            goto gm_fdone;
        }
        void * t63 = gm_l0;
        void * t64 = gm_l0;
        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)t64) + 16));
        uint64_t r66; bool o67 = __builtin_add_overflow(t65, ((uint64_t)1ULL), &r66);
        if (o67) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 256, 5);
        uint64_t t68 = r66;
        GM_ST(uint64_t, (((uint8_t *)t63) + 16), t68);
        uint8_t t69 = gm_l2;
        if (t69) {
            void * t70 = gm_l0;
            uint8_t t71 = gm_f_peek_rusdqs4(t70);
            uint8_t t72 = (!(t71 == ((uint8_t)93ULL)));
            if (t72) {
                void * t73 = gm_l0;
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)t73) + 16));
                gm_b16_8 t75;
                GM_ST(void *, (uint8_t *)&t75, (void *)(gm_s50b6ntdra4ac));
                GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(50));
                gm_tso43fu85qq15 t76;
                gm_f_fail_294e7p8((void *)&t76, t74, t75);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t76);
                goto gm_fdone;
            }
            void * t77 = gm_l0;
            void * t78 = gm_l0;
            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)t78) + 16));
            uint64_t r80; bool o81 = __builtin_add_overflow(t79, ((uint64_t)1ULL), &r80);
            if (o81) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 259, 9);
            uint64_t t82 = r80;
            GM_ST(uint64_t, (((uint8_t *)t77) + 16), t82);
        }
    }
    {
        gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_l4 = t83;
        void * t84 = gm_l1;
        gm_l5 = t84;
        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t x90 = t87;
        uint64_t r88 = (uint64_t)(x90 - ((uint64_t)1ULL)); bool o89 = r88 > x90;
        if (o89) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 263, 22);
        uint64_t t91 = r88;
        uint64_t t92 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t93 = (uintptr_t)t91;
        if (t92 > t93 || t93 > (uintptr_t)t86) gm_trap_slice(t92, t93, t86, gm_srcvn94halp7d1n, 263, 14);
        uint64_t t94 = ((uintptr_t)t91) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t95;
        GM_ST(void *, (uint8_t *)&t95, (void *)(((uint8_t *)t85 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(t94));
        gm_l6 = t95;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t96 = gm_l7;
                uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t98 = (t96 < t97);
                if (!t98) {
                    goto gm_lb1;
                }
                {
                    void * t99 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t101 = gm_l7;
                    {
                        {
                            memmove(((uint8_t *)&gm_l8), (((uint8_t *)t99) + (uintptr_t)t101 * 24), 24);
                            {
                                {
                                    void * t102 = gm_l0;
                                    void * t103 = gm_l5;
                                    gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                                    void * t105 = gm_f_find_i258v8l(t102, t103, t104);
                                    gm_l27 = t105;
                                    uint8_t t106 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l27)) != 0);
                                    if (!t106) {
                                        goto gm_lb7;
                                    }
                                    void * t107 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                    gm_l9 = t107;
                                    void * t108 = gm_l9;
                                    {
                                        {
                                            uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)t108) + 24) + 0));
                                            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)1ULL));
                                            if (!t110) {
                                                goto gm_lb9;
                                            }
                                            void * t111 = GM_LD(void *, ((((uint8_t *)t108) + 24) + 8));
                                            gm_l10 = t111;
                                            void * t112 = gm_l10;
                                            gm_t9qkh0rsooc8d t113 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t112) + 4));
                                            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&t113) + 0));
                                            uint8_t t115 = (uint8_t)((t114 == ((uint8_t)3ULL)));
                                            gm_t9qkh0rsooc8d t116;
                                            GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)3ULL));
                                            if (t115) {
                                                uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 16));
                                                gm_b16_8 t118;
                                                GM_ST(void *, (uint8_t *)&t118, (void *)(gm_sat861m2egoe3));
                                                GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(34));
                                                gm_tso43fu85qq15 t119;
                                                gm_f_fail_294e7p8((void *)&t119, t117, t118);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t119);
                                                goto gm_fdone;
                                            }
                                            void * t120 = gm_l10;
                                            gm_l5 = t120;
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        {
                                            uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)t108) + 24) + 0));
                                            uint8_t t122 = (uint8_t)(t121 == ((uint8_t)2ULL));
                                            if (!t122) {
                                                goto gm_lb10;
                                            }
                                            void * t123 = GM_LD(void *, ((((uint8_t *)t108) + 24) + 8));
                                            gm_l11 = t123;
                                            void * t124 = gm_l11;
                                            uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)t124) + 40));
                                            uint8_t t126 = (uint8_t)!t125;
                                            if (t126) {
                                                uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 16));
                                                gm_b16_8 t128;
                                                GM_ST(void *, (uint8_t *)&t128, (void *)(gm_skhh714mlpjei));
                                                GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(33));
                                                gm_tso43fu85qq15 t129;
                                                gm_f_fail_294e7p8((void *)&t129, t127, t128);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t129);
                                                goto gm_fdone;
                                            }
                                            void * t130 = gm_l11;
                                            void * t131 = GM_LD(void *, ((uint8_t *)t130));
                                            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)t130) + 8));
                                            void * t133 = gm_l11;
                                            uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)t133) + 8));
                                            uint64_t x137 = t134;
                                            uint64_t r135 = (uint64_t)(x137 - ((uint64_t)1ULL)); bool o136 = r135 > x137;
                                            if (o136) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 272, 39);
                                            uint64_t t138 = r135;
                                            if ((uintptr_t)t138 >= (uintptr_t)(t132)) gm_trap_index((uintptr_t)t138, t132, gm_srcvn94halp7d1n, 272, 31);
                                            {
                                                {
                                                    uint8_t t139 = GM_LD(uint8_t, ((((uint8_t *)t131) + (uintptr_t)t138 * 48) + 0));
                                                    uint8_t t140 = (uint8_t)(t139 == ((uint8_t)1ULL));
                                                    if (!t140) {
                                                        goto gm_lb12;
                                                    }
                                                    void * t141 = GM_LD(void *, ((((uint8_t *)t131) + (uintptr_t)t138 * 48) + 8));
                                                    gm_l12 = t141;
                                                    void * t142 = gm_l12;
                                                    gm_l28 = t142;
                                                    goto gm_lb11;
                                                }
gm_lb12:;
                                                {
                                                    gm_b16_8 t143;
                                                    GM_ST(void *, (uint8_t *)&t143, (void *)(gm_s1qg2o3u87i5l));
                                                    GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(31));
                                                    gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t143)), GM_LD(uintptr_t, ((uint8_t *)&t143) + 8), gm_srcvn94halp7d1n, 274, 30);
                                                }
gm_lb13:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 272, 25);
                                            }
gm_lb11:;
                                            void * t144 = gm_l28;
                                            gm_l5 = t144;
                                            goto gm_lb8;
                                        }
gm_lb10:;
                                        {
                                            uint8_t t145 = GM_LD(uint8_t, ((((uint8_t *)t108) + 24) + 0));
                                            uint8_t t146 = (uint8_t)(t145 == ((uint8_t)0ULL));
                                            if (!t146) {
                                                goto gm_lb14;
                                            }
                                            {
                                                uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 16));
                                                gm_b16_8 t148;
                                                GM_ST(void *, (uint8_t *)&t148, (void *)(gm_s8ok0gll25gsd));
                                                GM_ST(uintptr_t, (uint8_t *)&t148 + 8, (uintptr_t)(37));
                                                gm_tso43fu85qq15 t149;
                                                gm_f_fail_294e7p8((void *)&t149, t147, t148);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t149);
                                                goto gm_fdone;
                                            }
                                        }
gm_lb14:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 265, 13);
                                    }
gm_lb8:;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    void * t150 = gm_l0;
                                    gm_t9qkh0rsooc8d t151;
                                    GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)0ULL));
                                    gm_f_new_table_meuroic_s8bq5vr((void *)&gm_l29, (void *)NULL, cx, NULL, t150, t151);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t152 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                                if (t152) {
                                } else {
                                    gm_tso43fu85qq15 t153 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l29) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t153);
                                    goto gm_fdone;
                                }
                                void * t154 = GM_LD(void *, (((uint8_t *)&gm_l29) + 8));
                                gm_l13 = t154;
                                {
                                    void * t155 = gm_l0;
                                    void * t156 = gm_l5;
                                    void * t157 = gm_l13;
                                    gm_t3877pk7lv748 t158 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l8));
                                    gm_t6gp1u1ti95e1 t159;
                                    memset(&t159, 0, sizeof t159);
                                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)1ULL));
                                    GM_ST(void *, ((uint8_t *)&t159 + 8), t157);
                                    gm_f_add_18t77mp_s8bq5vr((void *)&gm_l30, (void *)NULL, cx, NULL, t155, t156, &t158, &t159);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t160 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                if (t160) {
                                } else {
                                    gm_tso43fu85qq15 t161 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l30) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t161);
                                    goto gm_fdone;
                                }
                                void * t162 = gm_l13;
                                gm_l5 = t162;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 263, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t163 = gm_l7;
                uint64_t t164 = (uint64_t)((uint64_t)t163 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t164;
            }
        }
gm_lb1:;
    }
    {
        void * t165 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t x170 = t167;
        uint64_t r168 = (uint64_t)(x170 - ((uint64_t)1ULL)); bool o169 = r168 > x170;
        if (o169) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 285, 18);
        uint64_t t171 = r168;
        if ((uintptr_t)t171 >= (uintptr_t)(t166)) gm_trap_index((uintptr_t)t171, t166, gm_srcvn94halp7d1n, 285, 13);
        memmove(((uint8_t *)&gm_l14), (((uint8_t *)t165) + (uintptr_t)t171 * 24), 24);
        void * t172 = gm_l0;
        void * t173 = gm_l5;
        gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
        void * t175 = gm_f_find_i258v8l(t172, t173, t174);
        gm_l15 = t175;
        uint8_t t176 = gm_l2;
        if (t176) {
            {
                {
                    uint8_t t177 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
                    if (!t177) {
                        goto gm_lb16;
                    }
                    void * t178 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    gm_l16 = t178;
                    void * t179 = gm_l16;
                    {
                        {
                            uint8_t t180 = GM_LD(uint8_t, ((((uint8_t *)t179) + 24) + 0));
                            uint8_t t181 = (uint8_t)(t180 == ((uint8_t)2ULL));
                            if (!t181) {
                                goto gm_lb18;
                            }
                            void * t182 = GM_LD(void *, ((((uint8_t *)t179) + 24) + 8));
                            gm_l17 = t182;
                            void * t183 = gm_l17;
                            uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)t183) + 40));
                            uint8_t t185 = (uint8_t)!t184;
                            if (t185) {
                                uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 16));
                                gm_b16_8 t187;
                                GM_ST(void *, (uint8_t *)&t187, (void *)(gm_skhh714mlpjei));
                                GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(33));
                                gm_tso43fu85qq15 t188;
                                gm_f_fail_294e7p8((void *)&t188, t186, t187);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t188);
                                goto gm_fdone;
                            }
                            void * t189 = gm_l17;
                            gm_l31 = t189;
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 16));
                            gm_b16_8 t191;
                            GM_ST(void *, (uint8_t *)&t191, (void *)(gm_sitdk9ha0of5a));
                            GM_ST(uintptr_t, (uint8_t *)&t191 + 8, (uintptr_t)(26));
                            gm_tso43fu85qq15 t192;
                            gm_f_fail_294e7p8((void *)&t192, t190, t191);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t192);
                            goto gm_fdone;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 289, 13);
                    }
gm_lb17:;
                    void * t193 = gm_l31;
                    gm_l19 = t193;
                    goto gm_lb15;
                }
gm_lb16:;
                {
                    gm_trqfvmjtt4sij t194;
                    gm_f_list_rtjbtdo_2_s8bq5vr((void *)&t194, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tqetrgo0q24b5 t195;
                    GM_ST(uint8_t, (uint8_t *)&t195 + 41, 0);
                    GM_ST(uint16_t, (uint8_t *)&t195 + 42, 0);
                    GM_ST(uint32_t, (uint8_t *)&t195 + 44, 0);
                    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t195 + 0), t194);
                    GM_ST(uint8_t, ((uint8_t *)&t195 + 40), ((uint8_t)1));
                    void * t196 = gm_f_new_jqoc6t5_s8bq5vr((void *)NULL, cx, NULL, &t195, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k70547j2saq)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t196;
                }
                {
                    void * t197 = gm_l0;
                    void * t198 = gm_l5;
                    void * t199 = gm_l18;
                    gm_t3877pk7lv748 t200 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l14));
                    gm_t6gp1u1ti95e1 t201;
                    memset(&t201, 0, sizeof t201);
                    GM_ST(uint8_t, ((uint8_t *)&t201 + 0), ((uint8_t)2ULL));
                    GM_ST(void *, ((uint8_t *)&t201 + 8), t199);
                    gm_f_add_18t77mp_s8bq5vr((void *)&gm_l32, (void *)NULL, cx, NULL, t197, t198, &t200, &t201);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t202 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                if (t202) {
                } else {
                    gm_tso43fu85qq15 t203 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l32) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t203);
                    goto gm_fdone;
                }
                void * t204 = gm_l18;
                gm_l19 = t204;
            }
gm_lb15:;
            void * t205 = gm_l19;
            gm_l19 = t205;
            {
                void * t206 = gm_l0;
                gm_t9qkh0rsooc8d t207;
                GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)1ULL));
                gm_f_new_table_meuroic_s8bq5vr((void *)&gm_l33, (void *)NULL, cx, NULL, t206, t207);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t208 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
            if (t208) {
            } else {
                gm_tso43fu85qq15 t209 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l33) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t209);
                goto gm_fdone;
            }
            void * t210 = GM_LD(void *, (((uint8_t *)&gm_l33) + 8));
            gm_l20 = t210;
            {
                void * t211 = gm_l19;
                void * t212 = (void *)((uint8_t *)t211);
                void * t213 = gm_l20;
                gm_t6gp1u1ti95e1 t214;
                memset(&t214, 0, sizeof t214);
                GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)1ULL));
                GM_ST(void *, ((uint8_t *)&t214 + 8), t213);
                gm_b0_1 t215 = gm_f_push_aegcdh8_2_s8bq5vr((void *)NULL, cx, NULL, t212, &t214);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t216 = gm_l20;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 0;
                GM_ST(void *, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t216);
                goto gm_fdone;
            }
        }
    }
    {
        {
            {
                uint8_t t217 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
                if (!t217) {
                    goto gm_lb21;
                }
                void * t218 = GM_LD(void *, ((uint8_t *)&gm_l15));
                gm_l21 = t218;
                {
                    {
                        void * t219 = gm_l21;
                        uint8_t t220 = GM_LD(uint8_t, ((((uint8_t *)t219) + 24) + 0));
                        uint8_t t221 = (uint8_t)(t220 == ((uint8_t)1ULL));
                        if (!t221) {
                            goto gm_lb23;
                        }
                        void * t222 = GM_LD(void *, ((((uint8_t *)t219) + 24) + 8));
                        gm_l22 = t222;
                        void * t223 = gm_l22;
                        gm_t9qkh0rsooc8d t224 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t223) + 4));
                        uint8_t t225 = GM_LD(uint8_t, (((uint8_t *)&t224) + 0));
                        uint8_t t226 = (uint8_t)((t225 == ((uint8_t)0ULL)));
                        if (!t226) {
                            goto gm_lb23;
                        }
                        void * t227 = gm_l22;
                        gm_t9qkh0rsooc8d t228;
                        GM_ST(uint8_t, ((uint8_t *)&t228 + 0), ((uint8_t)0ULL));
                        gm_t9qkh0rsooc8d t229;
                        GM_ST(uint8_t, ((uint8_t *)&t229 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t227) + 4), t229);
                        void * t230 = gm_l21;
                        uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 16));
                        GM_ST(uint64_t, (((uint8_t *)t230) + 16), t231);
                        void * t232 = gm_l22;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 32, 0);
                        ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 0;
                        GM_ST(void *, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t232);
                        goto gm_fdone;
                    }
gm_lb23:;
                }
gm_lb22:;
                {
                    uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 16));
                    gm_b16_8 t234;
                    GM_ST(void *, (uint8_t *)&t234, (void *)(gm_sftj29akdpqd4));
                    GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(28));
                    gm_tso43fu85qq15 t235;
                    gm_f_fail_294e7p8((void *)&t235, t233, t234);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t235);
                    goto gm_fdone;
                }
            }
gm_lb21:;
        }
gm_lb20:;
        void * t236 = gm_l0;
        gm_t9qkh0rsooc8d t237;
        GM_ST(uint8_t, ((uint8_t *)&t237 + 0), ((uint8_t)1ULL));
        gm_f_new_table_meuroic_s8bq5vr((void *)&gm_l34, (void *)NULL, cx, NULL, t236, t237);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t238 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
        if (t238) {
        } else {
            gm_tso43fu85qq15 t239 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l34) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t239);
            goto gm_fdone;
        }
        void * t240 = GM_LD(void *, (((uint8_t *)&gm_l34) + 8));
        gm_l23 = t240;
        void * t241 = gm_l0;
        void * t242 = gm_l5;
        void * t243 = gm_l23;
        gm_t3877pk7lv748 t244 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l14));
        gm_t6gp1u1ti95e1 t245;
        memset(&t245, 0, sizeof t245);
        GM_ST(uint8_t, ((uint8_t *)&t245 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t245 + 8), t243);
        gm_f_add_18t77mp_s8bq5vr((void *)&gm_l35, (void *)NULL, cx, NULL, t241, t242, &t244, &t245);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t246 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
        if (t246) {
        } else {
            gm_tso43fu85qq15 t247 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l35) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t247);
            goto gm_fdone;
        }
        void * t248 = gm_l23;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 0;
        GM_ST(void *, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t248);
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
__attribute__((aligned(4))) void gm_f_header_rio1re1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_header_rio1re1 F;
    void * gm_l0; /* p */
    void * gm_l1; /* root */
    uint8_t gm_l2; /* many */
    gm_b16_8 gm_l4; /* keys */
    void * gm_l5; /* t */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_t3877pk7lv748 gm_l8; /* k */
    void * gm_l9; /* s */
    void * gm_l10; /* sub */
    void * gm_l11; /* a */
    void * gm_l12; /* sub */
    void * gm_l13; /* sub */
    gm_t3877pk7lv748 gm_l14; /* last */
    void * gm_l15; /* existing */
    void * gm_l16; /* s */
    void * gm_l17; /* a */
    void * gm_l18; /* a */
    void * gm_l19; /* a */
    void * gm_l20; /* sub */
    void * gm_l21; /* s */
    void * gm_l22; /* sub */
    void * gm_l23; /* sub */
    GM_STACK_CHECK(&F, 2572u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l24;
    uint64_t gm_l25;
    gm_tpe5rg1uivd2a gm_l26;
    void * gm_l27;
    void * gm_l28;
    gm_tshici5s2gpq0 gm_l29;
    gm_t2oi2qsqnlbq4 gm_l30;
    void * gm_l31;
    gm_t2oi2qsqnlbq4 gm_l32;
    gm_tshici5s2gpq0 gm_l33;
    gm_tshici5s2gpq0 gm_l34;
    gm_t2oi2qsqnlbq4 gm_l35;
    {
        void * t25 = gm_l0;
        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 16));
        uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
        if (o28) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 251, 13);
        uint64_t t29 = r27;
        void * t30 = gm_l0;
        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 8));
        uint8_t t32 = (t29 < t31);
        if (t32) {
            void * t33 = gm_l0;
            void * t34 = GM_LD(void *, ((uint8_t *)t33));
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t33) + 8));
            void * t36 = gm_l0;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)t36) + 16));
            uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
            if (o39) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 251, 47);
            uint64_t t40 = r38;
            if ((uintptr_t)t40 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t40, t35, gm_srcvn94halp7d1n, 251, 40);
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t40 * 1));
            uint8_t t42 = ((t41 == ((uint8_t)91ULL)));
            gm_l24 = t42;
        } else {
            gm_l24 = ((uint8_t)0);
        }
        uint8_t t43 = gm_l24;
        gm_l2 = t43;
        void * t44 = gm_l0;
        void * t45 = gm_l0;
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 16));
        uint8_t t47 = gm_l2;
        if (t47) {
            gm_l25 = ((uint64_t)2ULL);
        } else {
            gm_l25 = ((uint64_t)1ULL);
        }
        uint64_t t48 = gm_l25;
        uint64_t r49; bool o50 = __builtin_add_overflow(t46, t48, &r49);
        if (o50) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 252, 5);
        uint64_t t51 = r49;
        GM_ST(uint64_t, (((uint8_t *)t44) + 16), t51);
        void * t52 = gm_l0;
        gm_f_skip_space_m9dkkq7(t52);
        void * t53 = gm_l0;
        gm_f_key_path_pkmchhi_sso7d0d((void *)&gm_l26, (void *)NULL, cx, NULL, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t54 = (uint8_t)!((((uint8_t *)&gm_l26))[0] != 0);
        if (t54) {
        } else {
            gm_tso43fu85qq15 t55 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l26) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t55);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l26) + 8), 40);
        void * t56 = gm_l0;
        uint8_t t57 = gm_f_peek_rusdqs4(t56);
        uint8_t t58 = (!(t57 == ((uint8_t)93ULL)));
        if (t58) {
            void * t59 = gm_l0;
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)t59) + 16));
            gm_b16_8 t61;
            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_slilkr4rsqrjg));
            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(31));
            gm_tso43fu85qq15 t62;
            gm_f_fail_294e7p8((void *)&t62, t60, t61);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t62);
            goto gm_fdone;
        }
        void * t63 = gm_l0;
        void * t64 = gm_l0;
        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)t64) + 16));
        uint64_t r66; bool o67 = __builtin_add_overflow(t65, ((uint64_t)1ULL), &r66);
        if (o67) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 256, 5);
        uint64_t t68 = r66;
        GM_ST(uint64_t, (((uint8_t *)t63) + 16), t68);
        uint8_t t69 = gm_l2;
        if (t69) {
            void * t70 = gm_l0;
            uint8_t t71 = gm_f_peek_rusdqs4(t70);
            uint8_t t72 = (!(t71 == ((uint8_t)93ULL)));
            if (t72) {
                void * t73 = gm_l0;
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)t73) + 16));
                gm_b16_8 t75;
                GM_ST(void *, (uint8_t *)&t75, (void *)(gm_s50b6ntdra4ac));
                GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(50));
                gm_tso43fu85qq15 t76;
                gm_f_fail_294e7p8((void *)&t76, t74, t75);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t76);
                goto gm_fdone;
            }
            void * t77 = gm_l0;
            void * t78 = gm_l0;
            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)t78) + 16));
            uint64_t r80; bool o81 = __builtin_add_overflow(t79, ((uint64_t)1ULL), &r80);
            if (o81) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 259, 9);
            uint64_t t82 = r80;
            GM_ST(uint64_t, (((uint8_t *)t77) + 16), t82);
        }
    }
    {
        gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_l4 = t83;
        void * t84 = gm_l1;
        gm_l5 = t84;
        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t x90 = t87;
        uint64_t r88 = (uint64_t)(x90 - ((uint64_t)1ULL)); bool o89 = r88 > x90;
        if (o89) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 263, 22);
        uint64_t t91 = r88;
        uint64_t t92 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t93 = (uintptr_t)t91;
        if (t92 > t93 || t93 > (uintptr_t)t86) gm_trap_slice(t92, t93, t86, gm_srcvn94halp7d1n, 263, 14);
        uint64_t t94 = ((uintptr_t)t91) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t95;
        GM_ST(void *, (uint8_t *)&t95, (void *)(((uint8_t *)t85 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(t94));
        gm_l6 = t95;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t96 = gm_l7;
                uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t98 = (t96 < t97);
                if (!t98) {
                    goto gm_lb1;
                }
                {
                    void * t99 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t101 = gm_l7;
                    {
                        {
                            memmove(((uint8_t *)&gm_l8), (((uint8_t *)t99) + (uintptr_t)t101 * 24), 24);
                            {
                                {
                                    void * t102 = gm_l0;
                                    void * t103 = gm_l5;
                                    gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                                    void * t105 = gm_f_find_i258v8l(t102, t103, t104);
                                    gm_l27 = t105;
                                    uint8_t t106 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l27)) != 0);
                                    if (!t106) {
                                        goto gm_lb7;
                                    }
                                    void * t107 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                    gm_l9 = t107;
                                    void * t108 = gm_l9;
                                    {
                                        {
                                            uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)t108) + 24) + 0));
                                            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)1ULL));
                                            if (!t110) {
                                                goto gm_lb9;
                                            }
                                            void * t111 = GM_LD(void *, ((((uint8_t *)t108) + 24) + 8));
                                            gm_l10 = t111;
                                            void * t112 = gm_l10;
                                            gm_t9qkh0rsooc8d t113 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t112) + 4));
                                            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&t113) + 0));
                                            uint8_t t115 = (uint8_t)((t114 == ((uint8_t)3ULL)));
                                            gm_t9qkh0rsooc8d t116;
                                            GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)3ULL));
                                            if (t115) {
                                                uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 16));
                                                gm_b16_8 t118;
                                                GM_ST(void *, (uint8_t *)&t118, (void *)(gm_sat861m2egoe3));
                                                GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(34));
                                                gm_tso43fu85qq15 t119;
                                                gm_f_fail_294e7p8((void *)&t119, t117, t118);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t119);
                                                goto gm_fdone;
                                            }
                                            void * t120 = gm_l10;
                                            gm_l5 = t120;
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        {
                                            uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)t108) + 24) + 0));
                                            uint8_t t122 = (uint8_t)(t121 == ((uint8_t)2ULL));
                                            if (!t122) {
                                                goto gm_lb10;
                                            }
                                            void * t123 = GM_LD(void *, ((((uint8_t *)t108) + 24) + 8));
                                            gm_l11 = t123;
                                            void * t124 = gm_l11;
                                            uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)t124) + 40));
                                            uint8_t t126 = (uint8_t)!t125;
                                            if (t126) {
                                                uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 16));
                                                gm_b16_8 t128;
                                                GM_ST(void *, (uint8_t *)&t128, (void *)(gm_skhh714mlpjei));
                                                GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(33));
                                                gm_tso43fu85qq15 t129;
                                                gm_f_fail_294e7p8((void *)&t129, t127, t128);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t129);
                                                goto gm_fdone;
                                            }
                                            void * t130 = gm_l11;
                                            void * t131 = GM_LD(void *, ((uint8_t *)t130));
                                            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)t130) + 8));
                                            void * t133 = gm_l11;
                                            uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)t133) + 8));
                                            uint64_t x137 = t134;
                                            uint64_t r135 = (uint64_t)(x137 - ((uint64_t)1ULL)); bool o136 = r135 > x137;
                                            if (o136) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 272, 39);
                                            uint64_t t138 = r135;
                                            if ((uintptr_t)t138 >= (uintptr_t)(t132)) gm_trap_index((uintptr_t)t138, t132, gm_srcvn94halp7d1n, 272, 31);
                                            {
                                                {
                                                    uint8_t t139 = GM_LD(uint8_t, ((((uint8_t *)t131) + (uintptr_t)t138 * 48) + 0));
                                                    uint8_t t140 = (uint8_t)(t139 == ((uint8_t)1ULL));
                                                    if (!t140) {
                                                        goto gm_lb12;
                                                    }
                                                    void * t141 = GM_LD(void *, ((((uint8_t *)t131) + (uintptr_t)t138 * 48) + 8));
                                                    gm_l12 = t141;
                                                    void * t142 = gm_l12;
                                                    gm_l28 = t142;
                                                    goto gm_lb11;
                                                }
gm_lb12:;
                                                {
                                                    gm_b16_8 t143;
                                                    GM_ST(void *, (uint8_t *)&t143, (void *)(gm_s1qg2o3u87i5l));
                                                    GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(31));
                                                    gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t143)), GM_LD(uintptr_t, ((uint8_t *)&t143) + 8), gm_srcvn94halp7d1n, 274, 30);
                                                }
gm_lb13:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 272, 25);
                                            }
gm_lb11:;
                                            void * t144 = gm_l28;
                                            gm_l5 = t144;
                                            goto gm_lb8;
                                        }
gm_lb10:;
                                        {
                                            uint8_t t145 = GM_LD(uint8_t, ((((uint8_t *)t108) + 24) + 0));
                                            uint8_t t146 = (uint8_t)(t145 == ((uint8_t)0ULL));
                                            if (!t146) {
                                                goto gm_lb14;
                                            }
                                            {
                                                uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 16));
                                                gm_b16_8 t148;
                                                GM_ST(void *, (uint8_t *)&t148, (void *)(gm_s8ok0gll25gsd));
                                                GM_ST(uintptr_t, (uint8_t *)&t148 + 8, (uintptr_t)(37));
                                                gm_tso43fu85qq15 t149;
                                                gm_f_fail_294e7p8((void *)&t149, t147, t148);
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t149);
                                                goto gm_fdone;
                                            }
                                        }
gm_lb14:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 265, 13);
                                    }
gm_lb8:;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    void * t150 = gm_l0;
                                    gm_t9qkh0rsooc8d t151;
                                    GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)0ULL));
                                    gm_f_new_table_meuroic_sso7d0d((void *)&gm_l29, (void *)NULL, cx, NULL, t150, t151);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t152 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                                if (t152) {
                                } else {
                                    gm_tso43fu85qq15 t153 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l29) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t153);
                                    goto gm_fdone;
                                }
                                void * t154 = GM_LD(void *, (((uint8_t *)&gm_l29) + 8));
                                gm_l13 = t154;
                                {
                                    void * t155 = gm_l0;
                                    void * t156 = gm_l5;
                                    void * t157 = gm_l13;
                                    gm_t3877pk7lv748 t158 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l8));
                                    gm_t6gp1u1ti95e1 t159;
                                    memset(&t159, 0, sizeof t159);
                                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)1ULL));
                                    GM_ST(void *, ((uint8_t *)&t159 + 8), t157);
                                    gm_f_add_18t77mp_sso7d0d((void *)&gm_l30, (void *)NULL, cx, NULL, t155, t156, &t158, &t159);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t160 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                if (t160) {
                                } else {
                                    gm_tso43fu85qq15 t161 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l30) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t161);
                                    goto gm_fdone;
                                }
                                void * t162 = gm_l13;
                                gm_l5 = t162;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 263, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t163 = gm_l7;
                uint64_t t164 = (uint64_t)((uint64_t)t163 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t164;
            }
        }
gm_lb1:;
    }
    {
        void * t165 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t x170 = t167;
        uint64_t r168 = (uint64_t)(x170 - ((uint64_t)1ULL)); bool o169 = r168 > x170;
        if (o169) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 285, 18);
        uint64_t t171 = r168;
        if ((uintptr_t)t171 >= (uintptr_t)(t166)) gm_trap_index((uintptr_t)t171, t166, gm_srcvn94halp7d1n, 285, 13);
        memmove(((uint8_t *)&gm_l14), (((uint8_t *)t165) + (uintptr_t)t171 * 24), 24);
        void * t172 = gm_l0;
        void * t173 = gm_l5;
        gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
        void * t175 = gm_f_find_i258v8l(t172, t173, t174);
        gm_l15 = t175;
        uint8_t t176 = gm_l2;
        if (t176) {
            {
                {
                    uint8_t t177 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
                    if (!t177) {
                        goto gm_lb16;
                    }
                    void * t178 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    gm_l16 = t178;
                    void * t179 = gm_l16;
                    {
                        {
                            uint8_t t180 = GM_LD(uint8_t, ((((uint8_t *)t179) + 24) + 0));
                            uint8_t t181 = (uint8_t)(t180 == ((uint8_t)2ULL));
                            if (!t181) {
                                goto gm_lb18;
                            }
                            void * t182 = GM_LD(void *, ((((uint8_t *)t179) + 24) + 8));
                            gm_l17 = t182;
                            void * t183 = gm_l17;
                            uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)t183) + 40));
                            uint8_t t185 = (uint8_t)!t184;
                            if (t185) {
                                uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 16));
                                gm_b16_8 t187;
                                GM_ST(void *, (uint8_t *)&t187, (void *)(gm_skhh714mlpjei));
                                GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(33));
                                gm_tso43fu85qq15 t188;
                                gm_f_fail_294e7p8((void *)&t188, t186, t187);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t188);
                                goto gm_fdone;
                            }
                            void * t189 = gm_l17;
                            gm_l31 = t189;
                            goto gm_lb17;
                        }
gm_lb18:;
                        {
                            uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 16));
                            gm_b16_8 t191;
                            GM_ST(void *, (uint8_t *)&t191, (void *)(gm_sitdk9ha0of5a));
                            GM_ST(uintptr_t, (uint8_t *)&t191 + 8, (uintptr_t)(26));
                            gm_tso43fu85qq15 t192;
                            gm_f_fail_294e7p8((void *)&t192, t190, t191);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t192);
                            goto gm_fdone;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 289, 13);
                    }
gm_lb17:;
                    void * t193 = gm_l31;
                    gm_l19 = t193;
                    goto gm_lb15;
                }
gm_lb16:;
                {
                    gm_trqfvmjtt4sij t194;
                    gm_f_list_rtjbtdo_2_sso7d0d((void *)&t194, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tqetrgo0q24b5 t195;
                    GM_ST(uint8_t, (uint8_t *)&t195 + 41, 0);
                    GM_ST(uint16_t, (uint8_t *)&t195 + 42, 0);
                    GM_ST(uint32_t, (uint8_t *)&t195 + 44, 0);
                    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t195 + 0), t194);
                    GM_ST(uint8_t, ((uint8_t *)&t195 + 40), ((uint8_t)1));
                    void * t196 = gm_f_new_jqoc6t5_sso7d0d((void *)NULL, cx, NULL, &t195, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k70547j2saq)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t196;
                }
                {
                    void * t197 = gm_l0;
                    void * t198 = gm_l5;
                    void * t199 = gm_l18;
                    gm_t3877pk7lv748 t200 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l14));
                    gm_t6gp1u1ti95e1 t201;
                    memset(&t201, 0, sizeof t201);
                    GM_ST(uint8_t, ((uint8_t *)&t201 + 0), ((uint8_t)2ULL));
                    GM_ST(void *, ((uint8_t *)&t201 + 8), t199);
                    gm_f_add_18t77mp_sso7d0d((void *)&gm_l32, (void *)NULL, cx, NULL, t197, t198, &t200, &t201);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t202 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                if (t202) {
                } else {
                    gm_tso43fu85qq15 t203 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l32) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t203);
                    goto gm_fdone;
                }
                void * t204 = gm_l18;
                gm_l19 = t204;
            }
gm_lb15:;
            void * t205 = gm_l19;
            gm_l19 = t205;
            {
                void * t206 = gm_l0;
                gm_t9qkh0rsooc8d t207;
                GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)1ULL));
                gm_f_new_table_meuroic_sso7d0d((void *)&gm_l33, (void *)NULL, cx, NULL, t206, t207);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t208 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
            if (t208) {
            } else {
                gm_tso43fu85qq15 t209 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l33) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t209);
                goto gm_fdone;
            }
            void * t210 = GM_LD(void *, (((uint8_t *)&gm_l33) + 8));
            gm_l20 = t210;
            {
                void * t211 = gm_l19;
                void * t212 = (void *)((uint8_t *)t211);
                void * t213 = gm_l20;
                gm_t6gp1u1ti95e1 t214;
                memset(&t214, 0, sizeof t214);
                GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)1ULL));
                GM_ST(void *, ((uint8_t *)&t214 + 8), t213);
                gm_b0_1 t215 = gm_f_push_aegcdh8_2_sso7d0d((void *)NULL, cx, NULL, t212, &t214);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t216 = gm_l20;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 32, 0);
                ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 0;
                GM_ST(void *, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t216);
                goto gm_fdone;
            }
        }
    }
    {
        {
            {
                uint8_t t217 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
                if (!t217) {
                    goto gm_lb21;
                }
                void * t218 = GM_LD(void *, ((uint8_t *)&gm_l15));
                gm_l21 = t218;
                {
                    {
                        void * t219 = gm_l21;
                        uint8_t t220 = GM_LD(uint8_t, ((((uint8_t *)t219) + 24) + 0));
                        uint8_t t221 = (uint8_t)(t220 == ((uint8_t)1ULL));
                        if (!t221) {
                            goto gm_lb23;
                        }
                        void * t222 = GM_LD(void *, ((((uint8_t *)t219) + 24) + 8));
                        gm_l22 = t222;
                        void * t223 = gm_l22;
                        gm_t9qkh0rsooc8d t224 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t223) + 4));
                        uint8_t t225 = GM_LD(uint8_t, (((uint8_t *)&t224) + 0));
                        uint8_t t226 = (uint8_t)((t225 == ((uint8_t)0ULL)));
                        if (!t226) {
                            goto gm_lb23;
                        }
                        void * t227 = gm_l22;
                        gm_t9qkh0rsooc8d t228;
                        GM_ST(uint8_t, ((uint8_t *)&t228 + 0), ((uint8_t)0ULL));
                        gm_t9qkh0rsooc8d t229;
                        GM_ST(uint8_t, ((uint8_t *)&t229 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t227) + 4), t229);
                        void * t230 = gm_l21;
                        uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 16));
                        GM_ST(uint64_t, (((uint8_t *)t230) + 16), t231);
                        void * t232 = gm_l22;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 32, 0);
                        ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 0;
                        GM_ST(void *, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t232);
                        goto gm_fdone;
                    }
gm_lb23:;
                }
gm_lb22:;
                {
                    uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 16));
                    gm_b16_8 t234;
                    GM_ST(void *, (uint8_t *)&t234, (void *)(gm_sftj29akdpqd4));
                    GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(28));
                    gm_tso43fu85qq15 t235;
                    gm_f_fail_294e7p8((void *)&t235, t233, t234);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t235);
                    goto gm_fdone;
                }
            }
gm_lb21:;
        }
gm_lb20:;
        void * t236 = gm_l0;
        gm_t9qkh0rsooc8d t237;
        GM_ST(uint8_t, ((uint8_t *)&t237 + 0), ((uint8_t)1ULL));
        gm_f_new_table_meuroic_sso7d0d((void *)&gm_l34, (void *)NULL, cx, NULL, t236, t237);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t238 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
        if (t238) {
        } else {
            gm_tso43fu85qq15 t239 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l34) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t239);
            goto gm_fdone;
        }
        void * t240 = GM_LD(void *, (((uint8_t *)&gm_l34) + 8));
        gm_l23 = t240;
        void * t241 = gm_l0;
        void * t242 = gm_l5;
        void * t243 = gm_l23;
        gm_t3877pk7lv748 t244 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l14));
        gm_t6gp1u1ti95e1 t245;
        memset(&t245, 0, sizeof t245);
        GM_ST(uint8_t, ((uint8_t *)&t245 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t245 + 8), t243);
        gm_f_add_18t77mp_sso7d0d((void *)&gm_l35, (void *)NULL, cx, NULL, t241, t242, &t244, &t245);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t246 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
        if (t246) {
        } else {
            gm_tso43fu85qq15 t247 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l35) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t247);
            goto gm_fdone;
        }
        void * t248 = gm_l23;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 0;
        GM_ST(void *, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t248);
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
inline __attribute__((aligned(4))) void gm_f_inline_table_r26vlcp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_inline_table_r26vlcp F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    void * gm_l2; /* t */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK(&F, 499u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tshici5s2gpq0 gm_l4;
    gm_t2oi2qsqnlbq4 gm_l5;
    void * t5 = gm_l0;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 16));
    uint64_t r8; bool o9 = __builtin_add_overflow(t7, ((uint64_t)1ULL), &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 369, 5);
    uint64_t t10 = r8;
    GM_ST(uint64_t, (((uint8_t *)t5) + 16), t10);
    {
        void * t11 = gm_l0;
        gm_t9qkh0rsooc8d t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)2ULL));
        gm_f_new_table_meuroic((void *)&gm_l4, (void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t13) {
    } else {
        gm_tso43fu85qq15 t14 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l4) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    void * t15 = GM_LD(void *, (((uint8_t *)&gm_l4) + 8));
    gm_l2 = t15;
    void * t16 = gm_l0;
    gm_f_skip_space_m9dkkq7(t16);
    void * t17 = gm_l0;
    uint8_t t18 = gm_f_peek_rusdqs4(t17);
    uint8_t t19 = ((t18 == ((uint8_t)125ULL)));
    if (t19) {
        void * t20 = gm_l0;
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 16));
        uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
        if (o24) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 373, 9);
        uint64_t t25 = r23;
        GM_ST(uint64_t, (((uint8_t *)t20) + 16), t25);
    } else {
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb1;
                }
                {
                    void * t26 = gm_l0;
                    gm_f_skip_space_m9dkkq7(t26);
                    void * t27 = gm_l0;
                    void * t28 = gm_l2;
                    uint64_t t29 = gm_l1;
                    uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                    if (o31) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 377, 33);
                    uint64_t t32 = r30;
                    gm_f_key_value_p4f5m5l((void *)&gm_l5, (void *)NULL, cx, NULL, t27, t28, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                    if (t33) {
                    } else {
                        gm_tso43fu85qq15 t34 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l5) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t34);
                        goto gm_fdone;
                    }
                    void * t35 = gm_l0;
                    gm_f_skip_space_m9dkkq7(t35);
                    void * t36 = gm_l0;
                    uint8_t t37 = gm_f_peek_rusdqs4(t36);
                    gm_l3 = t37;
                    void * t38 = gm_l0;
                    void * t39 = gm_l0;
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
                    uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
                    if (o42) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 380, 13);
                    uint64_t t43 = r41;
                    GM_ST(uint64_t, (((uint8_t *)t38) + 16), t43);
                    uint8_t t44 = gm_l3;
                    uint8_t t45 = ((t44 == ((uint8_t)125ULL)));
                    if (t45) {
                        goto gm_lb1;
                    }
                    uint8_t t46 = gm_l3;
                    uint8_t t47 = (!(t46 == ((uint8_t)44ULL)));
                    if (t47) {
                        void * t48 = gm_l0;
                        uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)t48) + 16));
                        uint64_t x52 = t49;
                        uint64_t r50 = (uint64_t)(x52 - ((uint64_t)1ULL)); bool o51 = r50 > x52;
                        if (o51) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 382, 44);
                        uint64_t t53 = r50;
                        gm_b16_8 t54;
                        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_so4pbfab3r5oj));
                        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(38));
                        gm_tso43fu85qq15 t55;
                        gm_f_fail_294e7p8((void *)&t55, t53, t54);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t55);
                        goto gm_fdone;
                    }
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    void * t56 = gm_l2;
    gm_f_seal_g69cn0o(t56);
    {
        void * t57 = gm_l2;
        gm_t6gp1u1ti95e1 t58;
        memset(&t58, 0, sizeof t58);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t58 + 8), t57);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
        GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t58);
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
inline __attribute__((aligned(4))) void gm_f_inline_table_r26vlcp_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_inline_table_r26vlcp F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    void * gm_l2; /* t */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK(&F, 499u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tshici5s2gpq0 gm_l4;
    gm_t2oi2qsqnlbq4 gm_l5;
    void * t5 = gm_l0;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 16));
    uint64_t r8; bool o9 = __builtin_add_overflow(t7, ((uint64_t)1ULL), &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 369, 5);
    uint64_t t10 = r8;
    GM_ST(uint64_t, (((uint8_t *)t5) + 16), t10);
    {
        void * t11 = gm_l0;
        gm_t9qkh0rsooc8d t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)2ULL));
        gm_f_new_table_meuroic_s8bq5vr((void *)&gm_l4, (void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t13) {
    } else {
        gm_tso43fu85qq15 t14 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l4) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    void * t15 = GM_LD(void *, (((uint8_t *)&gm_l4) + 8));
    gm_l2 = t15;
    void * t16 = gm_l0;
    gm_f_skip_space_m9dkkq7(t16);
    void * t17 = gm_l0;
    uint8_t t18 = gm_f_peek_rusdqs4(t17);
    uint8_t t19 = ((t18 == ((uint8_t)125ULL)));
    if (t19) {
        void * t20 = gm_l0;
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 16));
        uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
        if (o24) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 373, 9);
        uint64_t t25 = r23;
        GM_ST(uint64_t, (((uint8_t *)t20) + 16), t25);
    } else {
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb1;
                }
                {
                    void * t26 = gm_l0;
                    gm_f_skip_space_m9dkkq7(t26);
                    void * t27 = gm_l0;
                    void * t28 = gm_l2;
                    uint64_t t29 = gm_l1;
                    uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                    if (o31) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 377, 33);
                    uint64_t t32 = r30;
                    gm_f_key_value_p4f5m5l_s8bq5vr((void *)&gm_l5, (void *)NULL, cx, NULL, t27, t28, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                    if (t33) {
                    } else {
                        gm_tso43fu85qq15 t34 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l5) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t34);
                        goto gm_fdone;
                    }
                    void * t35 = gm_l0;
                    gm_f_skip_space_m9dkkq7(t35);
                    void * t36 = gm_l0;
                    uint8_t t37 = gm_f_peek_rusdqs4(t36);
                    gm_l3 = t37;
                    void * t38 = gm_l0;
                    void * t39 = gm_l0;
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
                    uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
                    if (o42) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 380, 13);
                    uint64_t t43 = r41;
                    GM_ST(uint64_t, (((uint8_t *)t38) + 16), t43);
                    uint8_t t44 = gm_l3;
                    uint8_t t45 = ((t44 == ((uint8_t)125ULL)));
                    if (t45) {
                        goto gm_lb1;
                    }
                    uint8_t t46 = gm_l3;
                    uint8_t t47 = (!(t46 == ((uint8_t)44ULL)));
                    if (t47) {
                        void * t48 = gm_l0;
                        uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)t48) + 16));
                        uint64_t x52 = t49;
                        uint64_t r50 = (uint64_t)(x52 - ((uint64_t)1ULL)); bool o51 = r50 > x52;
                        if (o51) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 382, 44);
                        uint64_t t53 = r50;
                        gm_b16_8 t54;
                        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_so4pbfab3r5oj));
                        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(38));
                        gm_tso43fu85qq15 t55;
                        gm_f_fail_294e7p8((void *)&t55, t53, t54);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t55);
                        goto gm_fdone;
                    }
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    void * t56 = gm_l2;
    gm_f_seal_g69cn0o(t56);
    {
        void * t57 = gm_l2;
        gm_t6gp1u1ti95e1 t58;
        memset(&t58, 0, sizeof t58);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t58 + 8), t57);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
        GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t58);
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
inline __attribute__((aligned(4))) void gm_f_inline_table_r26vlcp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_inline_table_r26vlcp F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    void * gm_l2; /* t */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK(&F, 499u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tshici5s2gpq0 gm_l4;
    gm_t2oi2qsqnlbq4 gm_l5;
    void * t5 = gm_l0;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 16));
    uint64_t r8; bool o9 = __builtin_add_overflow(t7, ((uint64_t)1ULL), &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 369, 5);
    uint64_t t10 = r8;
    GM_ST(uint64_t, (((uint8_t *)t5) + 16), t10);
    {
        void * t11 = gm_l0;
        gm_t9qkh0rsooc8d t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)2ULL));
        gm_f_new_table_meuroic_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t13) {
    } else {
        gm_tso43fu85qq15 t14 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l4) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    void * t15 = GM_LD(void *, (((uint8_t *)&gm_l4) + 8));
    gm_l2 = t15;
    void * t16 = gm_l0;
    gm_f_skip_space_m9dkkq7(t16);
    void * t17 = gm_l0;
    uint8_t t18 = gm_f_peek_rusdqs4(t17);
    uint8_t t19 = ((t18 == ((uint8_t)125ULL)));
    if (t19) {
        void * t20 = gm_l0;
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 16));
        uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
        if (o24) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 373, 9);
        uint64_t t25 = r23;
        GM_ST(uint64_t, (((uint8_t *)t20) + 16), t25);
    } else {
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb1;
                }
                {
                    void * t26 = gm_l0;
                    gm_f_skip_space_m9dkkq7(t26);
                    void * t27 = gm_l0;
                    void * t28 = gm_l2;
                    uint64_t t29 = gm_l1;
                    uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                    if (o31) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 377, 33);
                    uint64_t t32 = r30;
                    gm_f_key_value_p4f5m5l_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t27, t28, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                    if (t33) {
                    } else {
                        gm_tso43fu85qq15 t34 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l5) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t34);
                        goto gm_fdone;
                    }
                    void * t35 = gm_l0;
                    gm_f_skip_space_m9dkkq7(t35);
                    void * t36 = gm_l0;
                    uint8_t t37 = gm_f_peek_rusdqs4(t36);
                    gm_l3 = t37;
                    void * t38 = gm_l0;
                    void * t39 = gm_l0;
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
                    uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
                    if (o42) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 380, 13);
                    uint64_t t43 = r41;
                    GM_ST(uint64_t, (((uint8_t *)t38) + 16), t43);
                    uint8_t t44 = gm_l3;
                    uint8_t t45 = ((t44 == ((uint8_t)125ULL)));
                    if (t45) {
                        goto gm_lb1;
                    }
                    uint8_t t46 = gm_l3;
                    uint8_t t47 = (!(t46 == ((uint8_t)44ULL)));
                    if (t47) {
                        void * t48 = gm_l0;
                        uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)t48) + 16));
                        uint64_t x52 = t49;
                        uint64_t r50 = (uint64_t)(x52 - ((uint64_t)1ULL)); bool o51 = r50 > x52;
                        if (o51) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 382, 44);
                        uint64_t t53 = r50;
                        gm_b16_8 t54;
                        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_so4pbfab3r5oj));
                        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(38));
                        gm_tso43fu85qq15 t55;
                        gm_f_fail_294e7p8((void *)&t55, t53, t54);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t55);
                        goto gm_fdone;
                    }
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    void * t56 = gm_l2;
    gm_f_seal_g69cn0o(t56);
    {
        void * t57 = gm_l2;
        gm_t6gp1u1ti95e1 t58;
        memset(&t58, 0, sizeof t58);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t58 + 8), t57);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
        GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t58);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_bare_4hlsdtc(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_bare_4hlsdtc F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 33u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint8_t)97ULL));
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (t4 <= ((uint8_t)122ULL));
        gm_l5 = t5;
    } else {
        gm_l5 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l5;
    if (t6) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t7 = gm_l0;
        uint8_t t8 = (t7 >= ((uint8_t)65ULL));
        if (t8) {
            uint8_t t9 = gm_l0;
            uint8_t t10 = (t9 <= ((uint8_t)90ULL));
            gm_l6 = t10;
        } else {
            gm_l6 = ((uint8_t)0);
        }
        uint8_t t11 = gm_l6;
        gm_l4 = t11;
    }
    uint8_t t12 = gm_l4;
    if (t12) {
        gm_l3 = ((uint8_t)1);
    } else {
        uint8_t t13 = gm_l0;
        uint8_t t14 = (t13 >= ((uint8_t)48ULL));
        if (t14) {
            uint8_t t15 = gm_l0;
            uint8_t t16 = (t15 <= ((uint8_t)57ULL));
            gm_l7 = t16;
        } else {
            gm_l7 = ((uint8_t)0);
        }
        uint8_t t17 = gm_l7;
        gm_l3 = t17;
    }
    uint8_t t18 = gm_l3;
    if (t18) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint8_t t19 = gm_l0;
        uint8_t t20 = ((t19 == ((uint8_t)95ULL)));
        gm_l2 = t20;
    }
    uint8_t t21 = gm_l2;
    if (t21) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t22 = gm_l0;
        uint8_t t23 = ((t22 == ((uint8_t)45ULL)));
        gm_l1 = t23;
    }
    uint8_t t24 = gm_l1;
    F.ret = t24;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_key_path_pkmchhi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_key_path_pkmchhi F;
    void * gm_l0; /* p */
    uint64_t gm_l2; /* at */
    uint8_t gm_l3; /* c */
    gm_b16_8 gm_l4; /* name */
    GM_STACK_CHECK(&F, 1137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t77v06s6g9b1l gm_l5;
    gm_b16_8 gm_l6;
    gm_t77v06s6g9b1l gm_l7;
    {
        gm_trqfvmjtt4sij t8;
        gm_f_list_qeqmcmu((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t8;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
                void * t10 = gm_l0;
                uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 24));
                uint8_t t12 = (t9 >= t11);
                if (t12) {
                    void * t13 = gm_l0;
                    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 16));
                    gm_tso43fu85qq15 t15;
                    GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t15 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t15 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)1ULL));
                    GM_ST(uint64_t, ((uint8_t *)&t15 + 8), t14);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                    ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t15);
                    goto gm_fdone;
                }
                void * t16 = gm_l0;
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 16));
                gm_l2 = t17;
                void * t18 = gm_l0;
                uint8_t t19 = gm_f_peek_rusdqs4(t18);
                gm_l3 = t19;
                uint8_t t20 = gm_l3;
                uint8_t t21 = ((t20 == ((uint8_t)34ULL)));
                if (t21) {
                    void * t22 = gm_l0;
                    void * t23 = GM_LD(void *, ((uint8_t *)t22));
                    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
                    void * t25 = gm_l0;
                    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 16));
                    uint64_t t27 = (uintptr_t)t26;
                    uint64_t t28 = (uintptr_t)t24;
                    if (t27 > t28 || t28 > (uintptr_t)t24) gm_trap_slice(t27, t28, t24, gm_srcvn94halp7d1n, 200, 16);
                    uint64_t t29 = ((uintptr_t)t24) - (uintptr_t)t26;
                    gm_b16_8 t30;
                    GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t23 + (uintptr_t)t26 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
                    gm_b16_8 t31;
                    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_s8rm42n03sfss));
                    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(3));
                    uint8_t t32 = gm_f_starts_with_6vvt01e(t30, t31);
                    if (t32) {
                        uint64_t t33 = gm_l2;
                        gm_b16_8 t34;
                        GM_ST(void *, (uint8_t *)&t34, (void *)(gm_suhnii5dt7q7u));
                        GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(35));
                        gm_tso43fu85qq15 t35;
                        gm_f_fail_294e7p8((void *)&t35, t33, t34);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t35);
                        goto gm_fdone;
                    }
                    void * t36 = gm_l0;
                    gm_f_basic_string_8csbisp((void *)&gm_l5, (void *)NULL, cx, NULL, t36);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                    if (t37) {
                    } else {
                        gm_tso43fu85qq15 t38 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l5) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t38);
                        goto gm_fdone;
                    }
                    gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                    gm_l4 = t39;
                } else {
                    uint8_t t40 = gm_l3;
                    uint8_t t41 = ((t40 == ((uint8_t)39ULL)));
                    if (t41) {
                        void * t42 = gm_l0;
                        void * t43 = GM_LD(void *, ((uint8_t *)t42));
                        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)t42) + 8));
                        void * t45 = gm_l0;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 16));
                        uint64_t t47 = (uintptr_t)t46;
                        uint64_t t48 = (uintptr_t)t44;
                        if (t47 > t48 || t48 > (uintptr_t)t44) gm_trap_slice(t47, t48, t44, gm_srcvn94halp7d1n, 203, 16);
                        uint64_t t49 = ((uintptr_t)t44) - (uintptr_t)t46;
                        gm_b16_8 t50;
                        GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t43 + (uintptr_t)t46 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
                        gm_b16_8 t51;
                        GM_ST(void *, (uint8_t *)&t51, (void *)(gm_soakgb2h3g40i));
                        GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(3));
                        uint8_t t52 = gm_f_starts_with_6vvt01e(t50, t51);
                        if (t52) {
                            uint64_t t53 = gm_l2;
                            gm_b16_8 t54;
                            GM_ST(void *, (uint8_t *)&t54, (void *)(gm_suhnii5dt7q7u));
                            GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(35));
                            gm_tso43fu85qq15 t55;
                            gm_f_fail_294e7p8((void *)&t55, t53, t54);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                            ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t55);
                            goto gm_fdone;
                        }
                        void * t56 = gm_l0;
                        gm_f_literal_string_pmdj6a5((void *)&gm_l7, (void *)NULL, cx, NULL, t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t57 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                        if (t57) {
                        } else {
                            gm_tso43fu85qq15 t58 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l7) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                            ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t58);
                            goto gm_fdone;
                        }
                        gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                        gm_l6 = t59;
                    } else {
                        {
                            for (;;) {
                                void * t60 = gm_l0;
                                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)t60) + 16));
                                void * t62 = gm_l0;
                                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
                                uint8_t t64 = (t61 < t63);
                                if (!t64) {
                                    goto gm_lb4;
                                }
                                void * t65 = gm_l0;
                                void * t66 = GM_LD(void *, ((uint8_t *)t65));
                                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)t65) + 8));
                                void * t68 = gm_l0;
                                uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)t68) + 16));
                                if ((uintptr_t)t69 >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)t69, t67, gm_srcvn94halp7d1n, 206, 50);
                                uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)t66) + (uintptr_t)t69 * 1));
                                uint8_t t71 = gm_f_is_bare_4hlsdtc(t70);
                                if (!t71) {
                                    goto gm_lb4;
                                }
                                {
                                    void * t72 = gm_l0;
                                    void * t73 = gm_l0;
                                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)t73) + 16));
                                    uint64_t r75; bool o76 = __builtin_add_overflow(t74, ((uint64_t)1ULL), &r75);
                                    if (o76) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 206, 67);
                                    uint64_t t77 = r75;
                                    GM_ST(uint64_t, (((uint8_t *)t72) + 16), t77);
                                }
gm_lb6:;
                            }
                        }
gm_lb4:;
                        void * t78 = gm_l0;
                        uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)t78) + 16));
                        uint64_t t80 = gm_l2;
                        uint8_t t81 = ((t79 == t80));
                        if (t81) {
                            uint64_t t82 = gm_l2;
                            gm_b16_8 t83;
                            GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sdktcbllvu90k));
                            GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(14));
                            gm_tso43fu85qq15 t84;
                            gm_f_fail_294e7p8((void *)&t84, t82, t83);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                            ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t84);
                            goto gm_fdone;
                        }
                        void * t85 = gm_l0;
                        void * t86 = GM_LD(void *, ((uint8_t *)t85));
                        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)t85) + 8));
                        uint64_t t88 = gm_l2;
                        void * t89 = gm_l0;
                        uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)t89) + 16));
                        uint64_t t91 = (uintptr_t)t88;
                        uint64_t t92 = (uintptr_t)t90;
                        if (t91 > t92 || t92 > (uintptr_t)t87) gm_trap_slice(t91, t92, t87, gm_srcvn94halp7d1n, 208, 13);
                        uint64_t t93 = ((uintptr_t)t90) - (uintptr_t)t88;
                        gm_b16_8 t94;
                        GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t86 + (uintptr_t)t88 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                        gm_l6 = t94;
                    }
                    gm_b16_8 t95 = gm_l6;
                    gm_l4 = t95;
                }
                void * t96 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t97 = gm_l4;
                uint64_t t98 = gm_l2;
                gm_t3877pk7lv748 t99;
                GM_ST(gm_b16_8, ((uint8_t *)&t99 + 0), t97);
                GM_ST(uint64_t, ((uint8_t *)&t99 + 16), t98);
                gm_b0_1 t100 = gm_f_push_d61dqrj((void *)NULL, cx, NULL, t96, &t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t101 = gm_l0;
                gm_f_skip_space_m9dkkq7(t101);
                void * t102 = gm_l0;
                uint8_t t103 = gm_f_peek_rusdqs4(t102);
                uint8_t t104 = (!(t103 == ((uint8_t)46ULL)));
                if (t104) {
                    goto gm_lb1;
                }
                void * t105 = gm_l0;
                void * t106 = gm_l0;
                uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)t106) + 16));
                uint64_t r108; bool o109 = __builtin_add_overflow(t107, ((uint64_t)1ULL), &r108);
                if (o109) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 213, 9);
                uint64_t t110 = r108;
                GM_ST(uint64_t, (((uint8_t *)t105) + 16), t110);
                void * t111 = gm_l0;
                gm_f_skip_space_m9dkkq7(t111);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t112 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 0;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t112);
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
__attribute__((aligned(4))) void gm_f_key_path_pkmchhi_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_key_path_pkmchhi F;
    void * gm_l0; /* p */
    uint64_t gm_l2; /* at */
    uint8_t gm_l3; /* c */
    gm_b16_8 gm_l4; /* name */
    GM_STACK_CHECK(&F, 1137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t77v06s6g9b1l gm_l5;
    gm_b16_8 gm_l6;
    gm_t77v06s6g9b1l gm_l7;
    {
        gm_trqfvmjtt4sij t8;
        gm_f_list_qeqmcmu_s8bq5vr((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t8;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
                void * t10 = gm_l0;
                uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 24));
                uint8_t t12 = (t9 >= t11);
                if (t12) {
                    void * t13 = gm_l0;
                    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 16));
                    gm_tso43fu85qq15 t15;
                    GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t15 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t15 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)1ULL));
                    GM_ST(uint64_t, ((uint8_t *)&t15 + 8), t14);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                    ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t15);
                    goto gm_fdone;
                }
                void * t16 = gm_l0;
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 16));
                gm_l2 = t17;
                void * t18 = gm_l0;
                uint8_t t19 = gm_f_peek_rusdqs4(t18);
                gm_l3 = t19;
                uint8_t t20 = gm_l3;
                uint8_t t21 = ((t20 == ((uint8_t)34ULL)));
                if (t21) {
                    void * t22 = gm_l0;
                    void * t23 = GM_LD(void *, ((uint8_t *)t22));
                    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
                    void * t25 = gm_l0;
                    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 16));
                    uint64_t t27 = (uintptr_t)t26;
                    uint64_t t28 = (uintptr_t)t24;
                    if (t27 > t28 || t28 > (uintptr_t)t24) gm_trap_slice(t27, t28, t24, gm_srcvn94halp7d1n, 200, 16);
                    uint64_t t29 = ((uintptr_t)t24) - (uintptr_t)t26;
                    gm_b16_8 t30;
                    GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t23 + (uintptr_t)t26 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
                    gm_b16_8 t31;
                    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_s8rm42n03sfss));
                    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(3));
                    uint8_t t32 = gm_f_starts_with_6vvt01e(t30, t31);
                    if (t32) {
                        uint64_t t33 = gm_l2;
                        gm_b16_8 t34;
                        GM_ST(void *, (uint8_t *)&t34, (void *)(gm_suhnii5dt7q7u));
                        GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(35));
                        gm_tso43fu85qq15 t35;
                        gm_f_fail_294e7p8((void *)&t35, t33, t34);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t35);
                        goto gm_fdone;
                    }
                    void * t36 = gm_l0;
                    gm_f_basic_string_8csbisp_s8bq5vr((void *)&gm_l5, (void *)NULL, cx, NULL, t36);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                    if (t37) {
                    } else {
                        gm_tso43fu85qq15 t38 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l5) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t38);
                        goto gm_fdone;
                    }
                    gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                    gm_l4 = t39;
                } else {
                    uint8_t t40 = gm_l3;
                    uint8_t t41 = ((t40 == ((uint8_t)39ULL)));
                    if (t41) {
                        void * t42 = gm_l0;
                        void * t43 = GM_LD(void *, ((uint8_t *)t42));
                        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)t42) + 8));
                        void * t45 = gm_l0;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 16));
                        uint64_t t47 = (uintptr_t)t46;
                        uint64_t t48 = (uintptr_t)t44;
                        if (t47 > t48 || t48 > (uintptr_t)t44) gm_trap_slice(t47, t48, t44, gm_srcvn94halp7d1n, 203, 16);
                        uint64_t t49 = ((uintptr_t)t44) - (uintptr_t)t46;
                        gm_b16_8 t50;
                        GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t43 + (uintptr_t)t46 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
                        gm_b16_8 t51;
                        GM_ST(void *, (uint8_t *)&t51, (void *)(gm_soakgb2h3g40i));
                        GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(3));
                        uint8_t t52 = gm_f_starts_with_6vvt01e(t50, t51);
                        if (t52) {
                            uint64_t t53 = gm_l2;
                            gm_b16_8 t54;
                            GM_ST(void *, (uint8_t *)&t54, (void *)(gm_suhnii5dt7q7u));
                            GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(35));
                            gm_tso43fu85qq15 t55;
                            gm_f_fail_294e7p8((void *)&t55, t53, t54);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                            ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t55);
                            goto gm_fdone;
                        }
                        void * t56 = gm_l0;
                        gm_f_literal_string_pmdj6a5_s8bq5vr((void *)&gm_l7, (void *)NULL, cx, NULL, t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t57 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                        if (t57) {
                        } else {
                            gm_tso43fu85qq15 t58 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l7) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                            ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t58);
                            goto gm_fdone;
                        }
                        gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                        gm_l6 = t59;
                    } else {
                        {
                            for (;;) {
                                void * t60 = gm_l0;
                                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)t60) + 16));
                                void * t62 = gm_l0;
                                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
                                uint8_t t64 = (t61 < t63);
                                if (!t64) {
                                    goto gm_lb4;
                                }
                                void * t65 = gm_l0;
                                void * t66 = GM_LD(void *, ((uint8_t *)t65));
                                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)t65) + 8));
                                void * t68 = gm_l0;
                                uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)t68) + 16));
                                if ((uintptr_t)t69 >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)t69, t67, gm_srcvn94halp7d1n, 206, 50);
                                uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)t66) + (uintptr_t)t69 * 1));
                                uint8_t t71 = gm_f_is_bare_4hlsdtc(t70);
                                if (!t71) {
                                    goto gm_lb4;
                                }
                                {
                                    void * t72 = gm_l0;
                                    void * t73 = gm_l0;
                                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)t73) + 16));
                                    uint64_t r75; bool o76 = __builtin_add_overflow(t74, ((uint64_t)1ULL), &r75);
                                    if (o76) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 206, 67);
                                    uint64_t t77 = r75;
                                    GM_ST(uint64_t, (((uint8_t *)t72) + 16), t77);
                                }
gm_lb6:;
                            }
                        }
gm_lb4:;
                        void * t78 = gm_l0;
                        uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)t78) + 16));
                        uint64_t t80 = gm_l2;
                        uint8_t t81 = ((t79 == t80));
                        if (t81) {
                            uint64_t t82 = gm_l2;
                            gm_b16_8 t83;
                            GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sdktcbllvu90k));
                            GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(14));
                            gm_tso43fu85qq15 t84;
                            gm_f_fail_294e7p8((void *)&t84, t82, t83);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                            ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t84);
                            goto gm_fdone;
                        }
                        void * t85 = gm_l0;
                        void * t86 = GM_LD(void *, ((uint8_t *)t85));
                        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)t85) + 8));
                        uint64_t t88 = gm_l2;
                        void * t89 = gm_l0;
                        uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)t89) + 16));
                        uint64_t t91 = (uintptr_t)t88;
                        uint64_t t92 = (uintptr_t)t90;
                        if (t91 > t92 || t92 > (uintptr_t)t87) gm_trap_slice(t91, t92, t87, gm_srcvn94halp7d1n, 208, 13);
                        uint64_t t93 = ((uintptr_t)t90) - (uintptr_t)t88;
                        gm_b16_8 t94;
                        GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t86 + (uintptr_t)t88 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                        gm_l6 = t94;
                    }
                    gm_b16_8 t95 = gm_l6;
                    gm_l4 = t95;
                }
                void * t96 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t97 = gm_l4;
                uint64_t t98 = gm_l2;
                gm_t3877pk7lv748 t99;
                GM_ST(gm_b16_8, ((uint8_t *)&t99 + 0), t97);
                GM_ST(uint64_t, ((uint8_t *)&t99 + 16), t98);
                gm_b0_1 t100 = gm_f_push_d61dqrj_s8bq5vr((void *)NULL, cx, NULL, t96, &t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t101 = gm_l0;
                gm_f_skip_space_m9dkkq7(t101);
                void * t102 = gm_l0;
                uint8_t t103 = gm_f_peek_rusdqs4(t102);
                uint8_t t104 = (!(t103 == ((uint8_t)46ULL)));
                if (t104) {
                    goto gm_lb1;
                }
                void * t105 = gm_l0;
                void * t106 = gm_l0;
                uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)t106) + 16));
                uint64_t r108; bool o109 = __builtin_add_overflow(t107, ((uint64_t)1ULL), &r108);
                if (o109) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 213, 9);
                uint64_t t110 = r108;
                GM_ST(uint64_t, (((uint8_t *)t105) + 16), t110);
                void * t111 = gm_l0;
                gm_f_skip_space_m9dkkq7(t111);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t112 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 0;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t112);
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
__attribute__((aligned(4))) void gm_f_key_path_pkmchhi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_key_path_pkmchhi F;
    void * gm_l0; /* p */
    uint64_t gm_l2; /* at */
    uint8_t gm_l3; /* c */
    gm_b16_8 gm_l4; /* name */
    GM_STACK_CHECK(&F, 1137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t77v06s6g9b1l gm_l5;
    gm_b16_8 gm_l6;
    gm_t77v06s6g9b1l gm_l7;
    {
        gm_trqfvmjtt4sij t8;
        gm_f_list_qeqmcmu_sso7d0d((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t8;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
                void * t10 = gm_l0;
                uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 24));
                uint8_t t12 = (t9 >= t11);
                if (t12) {
                    void * t13 = gm_l0;
                    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 16));
                    gm_tso43fu85qq15 t15;
                    GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t15 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t15 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)1ULL));
                    GM_ST(uint64_t, ((uint8_t *)&t15 + 8), t14);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                    ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t15);
                    goto gm_fdone;
                }
                void * t16 = gm_l0;
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 16));
                gm_l2 = t17;
                void * t18 = gm_l0;
                uint8_t t19 = gm_f_peek_rusdqs4(t18);
                gm_l3 = t19;
                uint8_t t20 = gm_l3;
                uint8_t t21 = ((t20 == ((uint8_t)34ULL)));
                if (t21) {
                    void * t22 = gm_l0;
                    void * t23 = GM_LD(void *, ((uint8_t *)t22));
                    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
                    void * t25 = gm_l0;
                    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 16));
                    uint64_t t27 = (uintptr_t)t26;
                    uint64_t t28 = (uintptr_t)t24;
                    if (t27 > t28 || t28 > (uintptr_t)t24) gm_trap_slice(t27, t28, t24, gm_srcvn94halp7d1n, 200, 16);
                    uint64_t t29 = ((uintptr_t)t24) - (uintptr_t)t26;
                    gm_b16_8 t30;
                    GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t23 + (uintptr_t)t26 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
                    gm_b16_8 t31;
                    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_s8rm42n03sfss));
                    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(3));
                    uint8_t t32 = gm_f_starts_with_6vvt01e(t30, t31);
                    if (t32) {
                        uint64_t t33 = gm_l2;
                        gm_b16_8 t34;
                        GM_ST(void *, (uint8_t *)&t34, (void *)(gm_suhnii5dt7q7u));
                        GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(35));
                        gm_tso43fu85qq15 t35;
                        gm_f_fail_294e7p8((void *)&t35, t33, t34);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t35);
                        goto gm_fdone;
                    }
                    void * t36 = gm_l0;
                    gm_f_basic_string_8csbisp_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t36);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                    if (t37) {
                    } else {
                        gm_tso43fu85qq15 t38 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l5) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t38);
                        goto gm_fdone;
                    }
                    gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                    gm_l4 = t39;
                } else {
                    uint8_t t40 = gm_l3;
                    uint8_t t41 = ((t40 == ((uint8_t)39ULL)));
                    if (t41) {
                        void * t42 = gm_l0;
                        void * t43 = GM_LD(void *, ((uint8_t *)t42));
                        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)t42) + 8));
                        void * t45 = gm_l0;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 16));
                        uint64_t t47 = (uintptr_t)t46;
                        uint64_t t48 = (uintptr_t)t44;
                        if (t47 > t48 || t48 > (uintptr_t)t44) gm_trap_slice(t47, t48, t44, gm_srcvn94halp7d1n, 203, 16);
                        uint64_t t49 = ((uintptr_t)t44) - (uintptr_t)t46;
                        gm_b16_8 t50;
                        GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t43 + (uintptr_t)t46 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
                        gm_b16_8 t51;
                        GM_ST(void *, (uint8_t *)&t51, (void *)(gm_soakgb2h3g40i));
                        GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(3));
                        uint8_t t52 = gm_f_starts_with_6vvt01e(t50, t51);
                        if (t52) {
                            uint64_t t53 = gm_l2;
                            gm_b16_8 t54;
                            GM_ST(void *, (uint8_t *)&t54, (void *)(gm_suhnii5dt7q7u));
                            GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(35));
                            gm_tso43fu85qq15 t55;
                            gm_f_fail_294e7p8((void *)&t55, t53, t54);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                            ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t55);
                            goto gm_fdone;
                        }
                        void * t56 = gm_l0;
                        gm_f_literal_string_pmdj6a5_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t57 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                        if (t57) {
                        } else {
                            gm_tso43fu85qq15 t58 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l7) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                            ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t58);
                            goto gm_fdone;
                        }
                        gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                        gm_l6 = t59;
                    } else {
                        {
                            for (;;) {
                                void * t60 = gm_l0;
                                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)t60) + 16));
                                void * t62 = gm_l0;
                                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)t62) + 8));
                                uint8_t t64 = (t61 < t63);
                                if (!t64) {
                                    goto gm_lb4;
                                }
                                void * t65 = gm_l0;
                                void * t66 = GM_LD(void *, ((uint8_t *)t65));
                                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)t65) + 8));
                                void * t68 = gm_l0;
                                uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)t68) + 16));
                                if ((uintptr_t)t69 >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)t69, t67, gm_srcvn94halp7d1n, 206, 50);
                                uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)t66) + (uintptr_t)t69 * 1));
                                uint8_t t71 = gm_f_is_bare_4hlsdtc(t70);
                                if (!t71) {
                                    goto gm_lb4;
                                }
                                {
                                    void * t72 = gm_l0;
                                    void * t73 = gm_l0;
                                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)t73) + 16));
                                    uint64_t r75; bool o76 = __builtin_add_overflow(t74, ((uint64_t)1ULL), &r75);
                                    if (o76) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 206, 67);
                                    uint64_t t77 = r75;
                                    GM_ST(uint64_t, (((uint8_t *)t72) + 16), t77);
                                }
gm_lb6:;
                            }
                        }
gm_lb4:;
                        void * t78 = gm_l0;
                        uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)t78) + 16));
                        uint64_t t80 = gm_l2;
                        uint8_t t81 = ((t79 == t80));
                        if (t81) {
                            uint64_t t82 = gm_l2;
                            gm_b16_8 t83;
                            GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sdktcbllvu90k));
                            GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(14));
                            gm_tso43fu85qq15 t84;
                            gm_f_fail_294e7p8((void *)&t84, t82, t83);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 40, 0);
                            ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 1;
                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t84);
                            goto gm_fdone;
                        }
                        void * t85 = gm_l0;
                        void * t86 = GM_LD(void *, ((uint8_t *)t85));
                        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)t85) + 8));
                        uint64_t t88 = gm_l2;
                        void * t89 = gm_l0;
                        uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)t89) + 16));
                        uint64_t t91 = (uintptr_t)t88;
                        uint64_t t92 = (uintptr_t)t90;
                        if (t91 > t92 || t92 > (uintptr_t)t87) gm_trap_slice(t91, t92, t87, gm_srcvn94halp7d1n, 208, 13);
                        uint64_t t93 = ((uintptr_t)t90) - (uintptr_t)t88;
                        gm_b16_8 t94;
                        GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t86 + (uintptr_t)t88 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                        gm_l6 = t94;
                    }
                    gm_b16_8 t95 = gm_l6;
                    gm_l4 = t95;
                }
                void * t96 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t97 = gm_l4;
                uint64_t t98 = gm_l2;
                gm_t3877pk7lv748 t99;
                GM_ST(gm_b16_8, ((uint8_t *)&t99 + 0), t97);
                GM_ST(uint64_t, ((uint8_t *)&t99 + 16), t98);
                gm_b0_1 t100 = gm_f_push_d61dqrj_sso7d0d((void *)NULL, cx, NULL, t96, &t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t101 = gm_l0;
                gm_f_skip_space_m9dkkq7(t101);
                void * t102 = gm_l0;
                uint8_t t103 = gm_f_peek_rusdqs4(t102);
                uint8_t t104 = (!(t103 == ((uint8_t)46ULL)));
                if (t104) {
                    goto gm_lb1;
                }
                void * t105 = gm_l0;
                void * t106 = gm_l0;
                uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)t106) + 16));
                uint64_t r108; bool o109 = __builtin_add_overflow(t107, ((uint64_t)1ULL), &r108);
                if (o109) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 213, 9);
                uint64_t t110 = r108;
                GM_ST(uint64_t, (((uint8_t *)t105) + 16), t110);
                void * t111 = gm_l0;
                gm_f_skip_space_m9dkkq7(t111);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t112 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out))[0] = 0;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tpe5rg1uivd2a *)gm_out) + 8), t112);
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
__attribute__((aligned(4))) void gm_f_key_value_p4f5m5l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2) {
    struct gm_fr_key_value_p4f5m5l F;
    void * gm_l0; /* p */
    void * gm_l1; /* t */
    uint64_t gm_l2; /* depth */
    gm_b16_8 gm_l5; /* keys */
    void * gm_l6; /* target */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_t3877pk7lv748 gm_l9; /* k */
    void * gm_l10; /* s */
    void * gm_l11; /* sub */
    void * gm_l12; /* sub */
    gm_t3877pk7lv748 gm_l13; /* last */
    GM_STACK_CHECK(&F, 1416u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tpe5rg1uivd2a gm_l14;
    gm_t1m3ts3v567f7 gm_l15;
    void * gm_l16;
    gm_tshici5s2gpq0 gm_l17;
    gm_t2oi2qsqnlbq4 gm_l18;
    uint8_t gm_l19;
    void * gm_l20;
    gm_t2oi2qsqnlbq4 gm_l21;
    {
        void * t15 = gm_l0;
        gm_f_key_path_pkmchhi((void *)&gm_l14, (void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (t16) {
    } else {
        gm_tso43fu85qq15 t17 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l14) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t17);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l14) + 8), 40);
    }
    void * t18 = gm_l0;
    uint8_t t19 = gm_f_peek_rusdqs4(t18);
    uint8_t t20 = (!(t19 == ((uint8_t)61ULL)));
    if (t20) {
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 16));
        gm_b16_8 t23;
        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_segg9fp6ae3nr));
        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(24));
        gm_tso43fu85qq15 t24;
        gm_f_fail_294e7p8((void *)&t24, t22, t23);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t24);
        goto gm_fdone;
    }
    void * t25 = gm_l0;
    void * t26 = gm_l0;
    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t26) + 16));
    uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
    if (o29) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 223, 5);
    uint64_t t30 = r28;
    GM_ST(uint64_t, (((uint8_t *)t25) + 16), t30);
    void * t31 = gm_l0;
    gm_f_skip_space_m9dkkq7(t31);
    {
        void * t32 = gm_l0;
        uint64_t t33 = gm_l2;
        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
        uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
        if (o36) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 225, 26);
        uint64_t t37 = r35;
        gm_f_value_onsf7as((void *)&gm_l15, (void *)NULL, cx, NULL, t32, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t38) {
    } else {
        gm_tso43fu85qq15 t39 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l15) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t39);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l15) + 8), 48);
    }
    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_l5 = t40;
    void * t41 = gm_l1;
    gm_l6 = t41;
    void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t x47 = t44;
    uint64_t r45 = (uint64_t)(x47 - ((uint64_t)1ULL)); bool o46 = r45 > x47;
    if (o46) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 228, 22);
    uint64_t t48 = r45;
    uint64_t t49 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t50 = (uintptr_t)t48;
    if (t49 > t50 || t50 > (uintptr_t)t43) gm_trap_slice(t49, t50, t43, gm_srcvn94halp7d1n, 228, 14);
    uint64_t t51 = ((uintptr_t)t48) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t52;
    GM_ST(void *, (uint8_t *)&t52, (void *)(((uint8_t *)t42 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(t51));
    gm_l7 = t52;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t53 = gm_l8;
            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t55 = (t53 < t54);
            if (!t55) {
                goto gm_lb1;
            }
            {
                void * t56 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t58 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&gm_l9), (((uint8_t *)t56) + (uintptr_t)t58 * 24), 24);
                        {
                            {
                                void * t59 = gm_l0;
                                void * t60 = gm_l6;
                                gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                                void * t62 = gm_f_find_i258v8l(t59, t60, t61);
                                gm_l16 = t62;
                                uint8_t t63 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
                                if (!t63) {
                                    goto gm_lb7;
                                }
                                void * t64 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                gm_l10 = t64;
                                void * t65 = gm_l10;
                                {
                                    {
                                        uint8_t t66 = GM_LD(uint8_t, ((((uint8_t *)t65) + 24) + 0));
                                        uint8_t t67 = (uint8_t)(t66 == ((uint8_t)1ULL));
                                        if (!t67) {
                                            goto gm_lb9;
                                        }
                                        void * t68 = GM_LD(void *, ((((uint8_t *)t65) + 24) + 8));
                                        gm_l11 = t68;
                                        void * t69 = gm_l11;
                                        gm_t9qkh0rsooc8d t70 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t69) + 4));
                                        uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&t70) + 0));
                                        uint8_t t72 = (uint8_t)((t71 == ((uint8_t)0ULL)));
                                        gm_t9qkh0rsooc8d t73;
                                        GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)0ULL));
                                        if (t72) {
                                            void * t74 = gm_l11;
                                            gm_t9qkh0rsooc8d t75;
                                            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)2ULL));
                                            GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t74) + 4), t75);
                                        }
                                        void * t76 = gm_l11;
                                        gm_t9qkh0rsooc8d t77 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t76) + 4));
                                        uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&t77) + 0));
                                        uint8_t t79 = (uint8_t)(!(t78 == ((uint8_t)2ULL)));
                                        gm_t9qkh0rsooc8d t80;
                                        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)2ULL));
                                        if (t79) {
                                            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 16));
                                            gm_b16_8 t82;
                                            GM_ST(void *, (uint8_t *)&t82, (void *)(gm_sgeq7puuekvle));
                                            GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(52));
                                            gm_tso43fu85qq15 t83;
                                            gm_f_fail_294e7p8((void *)&t83, t81, t82);
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t83);
                                            goto gm_fdone;
                                        }
                                        void * t84 = gm_l11;
                                        gm_l6 = t84;
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 16));
                                        gm_b16_8 t86;
                                        GM_ST(void *, (uint8_t *)&t86, (void *)(gm_s8ok0gll25gsd));
                                        GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(37));
                                        gm_tso43fu85qq15 t87;
                                        gm_f_fail_294e7p8((void *)&t87, t85, t86);
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t87);
                                        goto gm_fdone;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 230, 13);
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                void * t88 = gm_l0;
                                gm_t9qkh0rsooc8d t89;
                                GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)2ULL));
                                gm_f_new_table_meuroic((void *)&gm_l17, (void *)NULL, cx, NULL, t88, t89);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t90 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                            if (t90) {
                            } else {
                                gm_tso43fu85qq15 t91 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l17) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t91);
                                goto gm_fdone;
                            }
                            void * t92 = GM_LD(void *, (((uint8_t *)&gm_l17) + 8));
                            gm_l12 = t92;
                            {
                                void * t93 = gm_l0;
                                void * t94 = gm_l6;
                                void * t95 = gm_l12;
                                gm_t3877pk7lv748 t96 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l9));
                                gm_t6gp1u1ti95e1 t97;
                                memset(&t97, 0, sizeof t97);
                                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)1ULL));
                                GM_ST(void *, ((uint8_t *)&t97 + 8), t95);
                                gm_f_add_18t77mp((void *)&gm_l18, (void *)NULL, cx, NULL, t93, t94, &t96, &t97);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t98 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                            if (t98) {
                            } else {
                                gm_tso43fu85qq15 t99 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l18) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t99);
                                goto gm_fdone;
                            }
                            void * t100 = gm_l12;
                            gm_l6 = t100;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 228, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t101 = gm_l8;
            uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t102;
        }
    }
gm_lb1:;
    {
        void * t103 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t x108 = t105;
        uint64_t r106 = (uint64_t)(x108 - ((uint64_t)1ULL)); bool o107 = r106 > x108;
        if (o107) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 244, 18);
        uint64_t t109 = r106;
        if ((uintptr_t)t109 >= (uintptr_t)(t104)) gm_trap_index((uintptr_t)t109, t104, gm_srcvn94halp7d1n, 244, 13);
        memmove(((uint8_t *)&gm_l13), (((uint8_t *)t103) + (uintptr_t)t109 * 24), 24);
    }
    void * t110 = gm_l0;
    void * t111 = gm_l6;
    gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
    void * t113 = gm_f_find_i258v8l(t110, t111, t112);
    gm_l20 = t113;
    {
        {
            uint8_t t114 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l20)) != 0);
            if (t114) {
                goto gm_lb12;
            }
            gm_l19 = ((uint8_t)0);
            goto gm_lb11;
        }
gm_lb12:;
        {
            gm_l19 = ((uint8_t)1);
            goto gm_lb11;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 245, 8);
    }
gm_lb11:;
    uint8_t t115 = gm_l19;
    if (t115) {
        uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 16));
        gm_b16_8 t117;
        GM_ST(void *, (uint8_t *)&t117, (void *)(gm_skiffh4urhl7e));
        GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(13));
        gm_tso43fu85qq15 t118;
        gm_f_fail_294e7p8((void *)&t118, t116, t117);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t118);
        goto gm_fdone;
    }
    {
        void * t119 = gm_l0;
        void * t120 = gm_l6;
        gm_t3877pk7lv748 t121 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l13));
        gm_t6gp1u1ti95e1 t122 = GM_LD(gm_t6gp1u1ti95e1, ((uint8_t *)&F.l4));
        gm_f_add_18t77mp((void *)&gm_l21, (void *)NULL, cx, NULL, t119, t120, &t121, &t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t123 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
    if (t123) {
    } else {
        gm_tso43fu85qq15 t124 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l21) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t124);
        goto gm_fdone;
    }
    {
        memset(&(*(gm_t2oi2qsqnlbq4 *)gm_out), 0, sizeof (*(gm_t2oi2qsqnlbq4 *)gm_out));
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_key_value_p4f5m5l_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2) {
    struct gm_fr_key_value_p4f5m5l F;
    void * gm_l0; /* p */
    void * gm_l1; /* t */
    uint64_t gm_l2; /* depth */
    gm_b16_8 gm_l5; /* keys */
    void * gm_l6; /* target */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_t3877pk7lv748 gm_l9; /* k */
    void * gm_l10; /* s */
    void * gm_l11; /* sub */
    void * gm_l12; /* sub */
    gm_t3877pk7lv748 gm_l13; /* last */
    GM_STACK_CHECK(&F, 1416u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tpe5rg1uivd2a gm_l14;
    gm_t1m3ts3v567f7 gm_l15;
    void * gm_l16;
    gm_tshici5s2gpq0 gm_l17;
    gm_t2oi2qsqnlbq4 gm_l18;
    uint8_t gm_l19;
    void * gm_l20;
    gm_t2oi2qsqnlbq4 gm_l21;
    {
        void * t15 = gm_l0;
        gm_f_key_path_pkmchhi_s8bq5vr((void *)&gm_l14, (void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (t16) {
    } else {
        gm_tso43fu85qq15 t17 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l14) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t17);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l14) + 8), 40);
    }
    void * t18 = gm_l0;
    uint8_t t19 = gm_f_peek_rusdqs4(t18);
    uint8_t t20 = (!(t19 == ((uint8_t)61ULL)));
    if (t20) {
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 16));
        gm_b16_8 t23;
        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_segg9fp6ae3nr));
        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(24));
        gm_tso43fu85qq15 t24;
        gm_f_fail_294e7p8((void *)&t24, t22, t23);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t24);
        goto gm_fdone;
    }
    void * t25 = gm_l0;
    void * t26 = gm_l0;
    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t26) + 16));
    uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
    if (o29) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 223, 5);
    uint64_t t30 = r28;
    GM_ST(uint64_t, (((uint8_t *)t25) + 16), t30);
    void * t31 = gm_l0;
    gm_f_skip_space_m9dkkq7(t31);
    {
        void * t32 = gm_l0;
        uint64_t t33 = gm_l2;
        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
        uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
        if (o36) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 225, 26);
        uint64_t t37 = r35;
        gm_f_value_onsf7as_s8bq5vr((void *)&gm_l15, (void *)NULL, cx, NULL, t32, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t38) {
    } else {
        gm_tso43fu85qq15 t39 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l15) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t39);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l15) + 8), 48);
    }
    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_l5 = t40;
    void * t41 = gm_l1;
    gm_l6 = t41;
    void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t x47 = t44;
    uint64_t r45 = (uint64_t)(x47 - ((uint64_t)1ULL)); bool o46 = r45 > x47;
    if (o46) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 228, 22);
    uint64_t t48 = r45;
    uint64_t t49 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t50 = (uintptr_t)t48;
    if (t49 > t50 || t50 > (uintptr_t)t43) gm_trap_slice(t49, t50, t43, gm_srcvn94halp7d1n, 228, 14);
    uint64_t t51 = ((uintptr_t)t48) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t52;
    GM_ST(void *, (uint8_t *)&t52, (void *)(((uint8_t *)t42 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(t51));
    gm_l7 = t52;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t53 = gm_l8;
            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t55 = (t53 < t54);
            if (!t55) {
                goto gm_lb1;
            }
            {
                void * t56 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t58 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&gm_l9), (((uint8_t *)t56) + (uintptr_t)t58 * 24), 24);
                        {
                            {
                                void * t59 = gm_l0;
                                void * t60 = gm_l6;
                                gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                                void * t62 = gm_f_find_i258v8l(t59, t60, t61);
                                gm_l16 = t62;
                                uint8_t t63 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
                                if (!t63) {
                                    goto gm_lb7;
                                }
                                void * t64 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                gm_l10 = t64;
                                void * t65 = gm_l10;
                                {
                                    {
                                        uint8_t t66 = GM_LD(uint8_t, ((((uint8_t *)t65) + 24) + 0));
                                        uint8_t t67 = (uint8_t)(t66 == ((uint8_t)1ULL));
                                        if (!t67) {
                                            goto gm_lb9;
                                        }
                                        void * t68 = GM_LD(void *, ((((uint8_t *)t65) + 24) + 8));
                                        gm_l11 = t68;
                                        void * t69 = gm_l11;
                                        gm_t9qkh0rsooc8d t70 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t69) + 4));
                                        uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&t70) + 0));
                                        uint8_t t72 = (uint8_t)((t71 == ((uint8_t)0ULL)));
                                        gm_t9qkh0rsooc8d t73;
                                        GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)0ULL));
                                        if (t72) {
                                            void * t74 = gm_l11;
                                            gm_t9qkh0rsooc8d t75;
                                            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)2ULL));
                                            GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t74) + 4), t75);
                                        }
                                        void * t76 = gm_l11;
                                        gm_t9qkh0rsooc8d t77 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t76) + 4));
                                        uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&t77) + 0));
                                        uint8_t t79 = (uint8_t)(!(t78 == ((uint8_t)2ULL)));
                                        gm_t9qkh0rsooc8d t80;
                                        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)2ULL));
                                        if (t79) {
                                            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 16));
                                            gm_b16_8 t82;
                                            GM_ST(void *, (uint8_t *)&t82, (void *)(gm_sgeq7puuekvle));
                                            GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(52));
                                            gm_tso43fu85qq15 t83;
                                            gm_f_fail_294e7p8((void *)&t83, t81, t82);
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t83);
                                            goto gm_fdone;
                                        }
                                        void * t84 = gm_l11;
                                        gm_l6 = t84;
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 16));
                                        gm_b16_8 t86;
                                        GM_ST(void *, (uint8_t *)&t86, (void *)(gm_s8ok0gll25gsd));
                                        GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(37));
                                        gm_tso43fu85qq15 t87;
                                        gm_f_fail_294e7p8((void *)&t87, t85, t86);
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t87);
                                        goto gm_fdone;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 230, 13);
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                void * t88 = gm_l0;
                                gm_t9qkh0rsooc8d t89;
                                GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)2ULL));
                                gm_f_new_table_meuroic_s8bq5vr((void *)&gm_l17, (void *)NULL, cx, NULL, t88, t89);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t90 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                            if (t90) {
                            } else {
                                gm_tso43fu85qq15 t91 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l17) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t91);
                                goto gm_fdone;
                            }
                            void * t92 = GM_LD(void *, (((uint8_t *)&gm_l17) + 8));
                            gm_l12 = t92;
                            {
                                void * t93 = gm_l0;
                                void * t94 = gm_l6;
                                void * t95 = gm_l12;
                                gm_t3877pk7lv748 t96 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l9));
                                gm_t6gp1u1ti95e1 t97;
                                memset(&t97, 0, sizeof t97);
                                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)1ULL));
                                GM_ST(void *, ((uint8_t *)&t97 + 8), t95);
                                gm_f_add_18t77mp_s8bq5vr((void *)&gm_l18, (void *)NULL, cx, NULL, t93, t94, &t96, &t97);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t98 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                            if (t98) {
                            } else {
                                gm_tso43fu85qq15 t99 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l18) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t99);
                                goto gm_fdone;
                            }
                            void * t100 = gm_l12;
                            gm_l6 = t100;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 228, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t101 = gm_l8;
            uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t102;
        }
    }
gm_lb1:;
    {
        void * t103 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t x108 = t105;
        uint64_t r106 = (uint64_t)(x108 - ((uint64_t)1ULL)); bool o107 = r106 > x108;
        if (o107) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 244, 18);
        uint64_t t109 = r106;
        if ((uintptr_t)t109 >= (uintptr_t)(t104)) gm_trap_index((uintptr_t)t109, t104, gm_srcvn94halp7d1n, 244, 13);
        memmove(((uint8_t *)&gm_l13), (((uint8_t *)t103) + (uintptr_t)t109 * 24), 24);
    }
    void * t110 = gm_l0;
    void * t111 = gm_l6;
    gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
    void * t113 = gm_f_find_i258v8l(t110, t111, t112);
    gm_l20 = t113;
    {
        {
            uint8_t t114 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l20)) != 0);
            if (t114) {
                goto gm_lb12;
            }
            gm_l19 = ((uint8_t)0);
            goto gm_lb11;
        }
gm_lb12:;
        {
            gm_l19 = ((uint8_t)1);
            goto gm_lb11;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 245, 8);
    }
gm_lb11:;
    uint8_t t115 = gm_l19;
    if (t115) {
        uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 16));
        gm_b16_8 t117;
        GM_ST(void *, (uint8_t *)&t117, (void *)(gm_skiffh4urhl7e));
        GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(13));
        gm_tso43fu85qq15 t118;
        gm_f_fail_294e7p8((void *)&t118, t116, t117);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t118);
        goto gm_fdone;
    }
    {
        void * t119 = gm_l0;
        void * t120 = gm_l6;
        gm_t3877pk7lv748 t121 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l13));
        gm_t6gp1u1ti95e1 t122 = GM_LD(gm_t6gp1u1ti95e1, ((uint8_t *)&F.l4));
        gm_f_add_18t77mp_s8bq5vr((void *)&gm_l21, (void *)NULL, cx, NULL, t119, t120, &t121, &t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t123 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
    if (t123) {
    } else {
        gm_tso43fu85qq15 t124 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l21) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t124);
        goto gm_fdone;
    }
    {
        memset(&(*(gm_t2oi2qsqnlbq4 *)gm_out), 0, sizeof (*(gm_t2oi2qsqnlbq4 *)gm_out));
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_key_value_p4f5m5l_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2) {
    struct gm_fr_key_value_p4f5m5l F;
    void * gm_l0; /* p */
    void * gm_l1; /* t */
    uint64_t gm_l2; /* depth */
    gm_b16_8 gm_l5; /* keys */
    void * gm_l6; /* target */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_t3877pk7lv748 gm_l9; /* k */
    void * gm_l10; /* s */
    void * gm_l11; /* sub */
    void * gm_l12; /* sub */
    gm_t3877pk7lv748 gm_l13; /* last */
    GM_STACK_CHECK(&F, 1416u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tpe5rg1uivd2a gm_l14;
    gm_t1m3ts3v567f7 gm_l15;
    void * gm_l16;
    gm_tshici5s2gpq0 gm_l17;
    gm_t2oi2qsqnlbq4 gm_l18;
    uint8_t gm_l19;
    void * gm_l20;
    gm_t2oi2qsqnlbq4 gm_l21;
    {
        void * t15 = gm_l0;
        gm_f_key_path_pkmchhi_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (t16) {
    } else {
        gm_tso43fu85qq15 t17 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l14) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t17);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l14) + 8), 40);
    }
    void * t18 = gm_l0;
    uint8_t t19 = gm_f_peek_rusdqs4(t18);
    uint8_t t20 = (!(t19 == ((uint8_t)61ULL)));
    if (t20) {
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 16));
        gm_b16_8 t23;
        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_segg9fp6ae3nr));
        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(24));
        gm_tso43fu85qq15 t24;
        gm_f_fail_294e7p8((void *)&t24, t22, t23);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t24);
        goto gm_fdone;
    }
    void * t25 = gm_l0;
    void * t26 = gm_l0;
    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t26) + 16));
    uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
    if (o29) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 223, 5);
    uint64_t t30 = r28;
    GM_ST(uint64_t, (((uint8_t *)t25) + 16), t30);
    void * t31 = gm_l0;
    gm_f_skip_space_m9dkkq7(t31);
    {
        void * t32 = gm_l0;
        uint64_t t33 = gm_l2;
        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
        uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
        if (o36) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 225, 26);
        uint64_t t37 = r35;
        gm_f_value_onsf7as_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t32, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t38) {
    } else {
        gm_tso43fu85qq15 t39 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l15) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t39);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l15) + 8), 48);
    }
    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_l5 = t40;
    void * t41 = gm_l1;
    gm_l6 = t41;
    void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t x47 = t44;
    uint64_t r45 = (uint64_t)(x47 - ((uint64_t)1ULL)); bool o46 = r45 > x47;
    if (o46) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 228, 22);
    uint64_t t48 = r45;
    uint64_t t49 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t50 = (uintptr_t)t48;
    if (t49 > t50 || t50 > (uintptr_t)t43) gm_trap_slice(t49, t50, t43, gm_srcvn94halp7d1n, 228, 14);
    uint64_t t51 = ((uintptr_t)t48) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t52;
    GM_ST(void *, (uint8_t *)&t52, (void *)(((uint8_t *)t42 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(t51));
    gm_l7 = t52;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t53 = gm_l8;
            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t55 = (t53 < t54);
            if (!t55) {
                goto gm_lb1;
            }
            {
                void * t56 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t58 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&gm_l9), (((uint8_t *)t56) + (uintptr_t)t58 * 24), 24);
                        {
                            {
                                void * t59 = gm_l0;
                                void * t60 = gm_l6;
                                gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                                void * t62 = gm_f_find_i258v8l(t59, t60, t61);
                                gm_l16 = t62;
                                uint8_t t63 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
                                if (!t63) {
                                    goto gm_lb7;
                                }
                                void * t64 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                gm_l10 = t64;
                                void * t65 = gm_l10;
                                {
                                    {
                                        uint8_t t66 = GM_LD(uint8_t, ((((uint8_t *)t65) + 24) + 0));
                                        uint8_t t67 = (uint8_t)(t66 == ((uint8_t)1ULL));
                                        if (!t67) {
                                            goto gm_lb9;
                                        }
                                        void * t68 = GM_LD(void *, ((((uint8_t *)t65) + 24) + 8));
                                        gm_l11 = t68;
                                        void * t69 = gm_l11;
                                        gm_t9qkh0rsooc8d t70 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t69) + 4));
                                        uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&t70) + 0));
                                        uint8_t t72 = (uint8_t)((t71 == ((uint8_t)0ULL)));
                                        gm_t9qkh0rsooc8d t73;
                                        GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)0ULL));
                                        if (t72) {
                                            void * t74 = gm_l11;
                                            gm_t9qkh0rsooc8d t75;
                                            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)2ULL));
                                            GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t74) + 4), t75);
                                        }
                                        void * t76 = gm_l11;
                                        gm_t9qkh0rsooc8d t77 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t76) + 4));
                                        uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&t77) + 0));
                                        uint8_t t79 = (uint8_t)(!(t78 == ((uint8_t)2ULL)));
                                        gm_t9qkh0rsooc8d t80;
                                        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)2ULL));
                                        if (t79) {
                                            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 16));
                                            gm_b16_8 t82;
                                            GM_ST(void *, (uint8_t *)&t82, (void *)(gm_sgeq7puuekvle));
                                            GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(52));
                                            gm_tso43fu85qq15 t83;
                                            gm_f_fail_294e7p8((void *)&t83, t81, t82);
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                                            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t83);
                                            goto gm_fdone;
                                        }
                                        void * t84 = gm_l11;
                                        gm_l6 = t84;
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 16));
                                        gm_b16_8 t86;
                                        GM_ST(void *, (uint8_t *)&t86, (void *)(gm_s8ok0gll25gsd));
                                        GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(37));
                                        gm_tso43fu85qq15 t87;
                                        gm_f_fail_294e7p8((void *)&t87, t85, t86);
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t87);
                                        goto gm_fdone;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 230, 13);
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                void * t88 = gm_l0;
                                gm_t9qkh0rsooc8d t89;
                                GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)2ULL));
                                gm_f_new_table_meuroic_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t88, t89);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t90 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                            if (t90) {
                            } else {
                                gm_tso43fu85qq15 t91 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l17) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t91);
                                goto gm_fdone;
                            }
                            void * t92 = GM_LD(void *, (((uint8_t *)&gm_l17) + 8));
                            gm_l12 = t92;
                            {
                                void * t93 = gm_l0;
                                void * t94 = gm_l6;
                                void * t95 = gm_l12;
                                gm_t3877pk7lv748 t96 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l9));
                                gm_t6gp1u1ti95e1 t97;
                                memset(&t97, 0, sizeof t97);
                                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)1ULL));
                                GM_ST(void *, ((uint8_t *)&t97 + 8), t95);
                                gm_f_add_18t77mp_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t93, t94, &t96, &t97);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t98 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                            if (t98) {
                            } else {
                                gm_tso43fu85qq15 t99 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l18) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t99);
                                goto gm_fdone;
                            }
                            void * t100 = gm_l12;
                            gm_l6 = t100;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 228, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t101 = gm_l8;
            uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t102;
        }
    }
gm_lb1:;
    {
        void * t103 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t x108 = t105;
        uint64_t r106 = (uint64_t)(x108 - ((uint64_t)1ULL)); bool o107 = r106 > x108;
        if (o107) gm_trap("integer overflow in `-`", gm_srcvn94halp7d1n, 244, 18);
        uint64_t t109 = r106;
        if ((uintptr_t)t109 >= (uintptr_t)(t104)) gm_trap_index((uintptr_t)t109, t104, gm_srcvn94halp7d1n, 244, 13);
        memmove(((uint8_t *)&gm_l13), (((uint8_t *)t103) + (uintptr_t)t109 * 24), 24);
    }
    void * t110 = gm_l0;
    void * t111 = gm_l6;
    gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
    void * t113 = gm_f_find_i258v8l(t110, t111, t112);
    gm_l20 = t113;
    {
        {
            uint8_t t114 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l20)) != 0);
            if (t114) {
                goto gm_lb12;
            }
            gm_l19 = ((uint8_t)0);
            goto gm_lb11;
        }
gm_lb12:;
        {
            gm_l19 = ((uint8_t)1);
            goto gm_lb11;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 245, 8);
    }
gm_lb11:;
    uint8_t t115 = gm_l19;
    if (t115) {
        uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 16));
        gm_b16_8 t117;
        GM_ST(void *, (uint8_t *)&t117, (void *)(gm_skiffh4urhl7e));
        GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(13));
        gm_tso43fu85qq15 t118;
        gm_f_fail_294e7p8((void *)&t118, t116, t117);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t118);
        goto gm_fdone;
    }
    {
        void * t119 = gm_l0;
        void * t120 = gm_l6;
        gm_t3877pk7lv748 t121 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)&gm_l13));
        gm_t6gp1u1ti95e1 t122 = GM_LD(gm_t6gp1u1ti95e1, ((uint8_t *)&F.l4));
        gm_f_add_18t77mp_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t119, t120, &t121, &t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t123 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
    if (t123) {
    } else {
        gm_tso43fu85qq15 t124 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l21) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t124);
        goto gm_fdone;
    }
    {
        memset(&(*(gm_t2oi2qsqnlbq4 *)gm_out), 0, sizeof (*(gm_t2oi2qsqnlbq4 *)gm_out));
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_new_table_meuroic(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_new_table_meuroic F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* kind */
    GM_STACK_CHECK(&F, 142u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 32));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 62, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 32), t7);
    {
        void * t8 = gm_l0;
        uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 32));
        gm_t9qkh0rsooc8d t10 = gm_l1;
        gm_trqfvmjtt4sij t11;
        gm_f_list_ij5gnos_2((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t4p7ik5t96lds t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t12 + 0), t9);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12 + 4), t10);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 8), t11);
        void * t13 = gm_f_new_9ani70g((void *)NULL, cx, NULL, &t12, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k7cjf51u3fi)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 0;
        GM_ST(void *, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t13);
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
inline __attribute__((aligned(4))) void gm_f_new_table_meuroic_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_new_table_meuroic F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* kind */
    GM_STACK_CHECK(&F, 142u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 32));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 62, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 32), t7);
    {
        void * t8 = gm_l0;
        uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 32));
        gm_t9qkh0rsooc8d t10 = gm_l1;
        gm_trqfvmjtt4sij t11;
        gm_f_list_ij5gnos_2_s8bq5vr((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t4p7ik5t96lds t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t12 + 0), t9);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12 + 4), t10);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 8), t11);
        void * t13 = gm_f_new_9ani70g_s8bq5vr((void *)NULL, cx, NULL, &t12, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k7cjf51u3fi)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 0;
        GM_ST(void *, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t13);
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
inline __attribute__((aligned(4))) void gm_f_new_table_meuroic_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_new_table_meuroic F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* kind */
    GM_STACK_CHECK(&F, 142u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 32));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 62, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 32), t7);
    {
        void * t8 = gm_l0;
        uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 32));
        gm_t9qkh0rsooc8d t10 = gm_l1;
        gm_trqfvmjtt4sij t11;
        gm_f_list_ij5gnos_2_sso7d0d((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t4p7ik5t96lds t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t12 + 0), t9);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12 + 4), t10);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 8), t11);
        void * t13 = gm_f_new_9ani70g_sso7d0d((void *)NULL, cx, NULL, &t12, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k7cjf51u3fi)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out))[0] = 0;
        GM_ST(void *, ((uint8_t *)&(*(gm_tshici5s2gpq0 *)gm_out) + 8), t13);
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
inline __attribute__((aligned(4))) uint8_t gm_f_newline_a5gtrqk(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_newline_a5gtrqk F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 179u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t4 = gm_l0;
    uint8_t t5 = gm_f_peek_rusdqs4(t4);
    gm_l1 = t5;
    uint8_t t6 = gm_l1;
    uint8_t t7 = ((t6 == ((uint8_t)10ULL)));
    if (t7) {
        void * t8 = gm_l0;
        void * t9 = gm_l0;
        uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 16));
        uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
        if (o12) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 163, 9);
        uint64_t t13 = r11;
        GM_ST(uint64_t, (((uint8_t *)t8) + 16), t13);
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    {
        {
            uint8_t t14 = gm_l1;
            uint8_t t15 = ((t14 == ((uint8_t)13ULL)));
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = gm_l0;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 16));
            uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
            if (o19) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 166, 22);
            uint64_t t20 = r18;
            void * t21 = gm_l0;
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 8));
            uint8_t t23 = (t20 < t22);
            if (!t23) {
                goto gm_lb2;
            }
            void * t24 = gm_l0;
            void * t25 = GM_LD(void *, ((uint8_t *)t24));
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t24) + 8));
            void * t27 = gm_l0;
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)t27) + 16));
            uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
            if (o30) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 166, 56);
            uint64_t t31 = r29;
            if ((uintptr_t)t31 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t31, t26, gm_srcvn94halp7d1n, 166, 49);
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t25) + (uintptr_t)t31 * 1));
            uint8_t t33 = ((t32 == ((uint8_t)10ULL)));
            if (!t33) {
                goto gm_lb2;
            }
            void * t34 = gm_l0;
            void * t35 = gm_l0;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)t35) + 16));
            uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)2ULL), &r37);
            if (o38) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 167, 9);
            uint64_t t39 = r37;
            GM_ST(uint64_t, (((uint8_t *)t34) + 16), t39);
            F.ret = ((uint8_t)1);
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
inline __attribute__((aligned(4))) void gm_f_parse_4ofdccj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_parse_4ofdccj F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l1; /* max_depth */
    GM_STACK_CHECK(&F, 657u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t51t7drssbkl6 gm_l5;
    {
        {
            gm_tjt4ka19str13 t5;
            gm_f_new_jr5ejs0((void *)&t5, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l2 = t5;
        }
        {
            gm_ts70rdvc2i1hf t6;
            memset(&t6, 0, sizeof t6);
            GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)3ULL));
            GM_ST(uint8_t, ((uint8_t *)&t6 + 8), ((uint8_t)0));
            GM_ST(uint8_t, (uint8_t *)&F.l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.l3 + 4, 0);
            ((uint8_t *)&F.l3)[0] = 0;
            GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l3 + 8), t6);
        }
        {
            void * t7 = (void *)((uint8_t *)&F.l2);
            gm_t3mf58gv9kf3n t8 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_5m783ja(t7));
            gm_t3mf58gv9kf3n t9 = t8;
            gm_node wn10 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul, .env = (void *)&t9, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            {
                gm_b16_8 t13 = gm_l0;
                uint64_t t14 = gm_l1;
                gm_ti1pf1a08scv7 t15;
                gm_f_hash_map_o2mrmv8_sso7d0d((void *)&t15, (void *)NULL, (&wn10), NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_ll12;
                }
                gm_t0oo5ffpspu9o t16;
                GM_ST(uint32_t, (uint8_t *)&t16 + 36, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t13);
                GM_ST(uint64_t, ((uint8_t *)&t16 + 16), ((uint64_t)0ULL));
                GM_ST(uint64_t, ((uint8_t *)&t16 + 24), t14);
                GM_ST(uint32_t, ((uint8_t *)&t16 + 32), ((uint32_t)0ULL));
                GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t16 + 40), t15);
                F.l4 = t16;
            }
            {
                void * t17 = (void *)((uint8_t *)&F.l4);
                gm_f_parse_document_eh64tmr_sso7d0d((void *)&F.l3, (void *)NULL, (&wn10), NULL, t17);
                if (gm_unw.kind) {
                    goto gm_ll12;
                }
            }
        }
        goto gm_ls18;
gm_ll12:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
        gm_unw.kind = GM_NONE; goto we11; }
        goto gm_ld4_1;
gm_ls18:;
gm_lb2:;
we11:;
        uint8_t t19 = (uint8_t)!((((uint8_t *)&F.l3))[0] != 0);
        if (t19) {
        } else {
            gm_tso43fu85qq15 t20 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&F.l3) + 8));
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&F.ret + 8), t20);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld4_1;
        }
        {
            gm_ts70rdvc2i1hf t21 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l3) + 8));
            gm_tjt4ka19str13 t22 = GM_LD(gm_tjt4ka19str13, ((uint8_t *)&F.l2));
            GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&gm_l5 + 0), t21);
            GM_ST(gm_tjt4ka19str13, ((uint8_t *)&gm_l5 + 40), t22);
        }
    }
    goto gm_ls23;
gm_ld4_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t25 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_sejdpqv(t25);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls23:;
gm_lb1:;
    {
        gm_t51t7drssbkl6 t26 = GM_LD(gm_t51t7drssbkl6, ((uint8_t *)&gm_l5));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tp1kh09gn6hr5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tp1kh09gn6hr5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tp1kh09gn6hr5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tp1kh09gn6hr5 *)gm_out))[0] = 0;
        GM_ST(gm_t51t7drssbkl6, ((uint8_t *)&(*(gm_tp1kh09gn6hr5 *)gm_out) + 8), t26);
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
inline __attribute__((aligned(4))) void gm_f_parse_4ofdccj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_parse_4ofdccj F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l1; /* max_depth */
    GM_STACK_CHECK(&F, 657u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t51t7drssbkl6 gm_l5;
    {
        {
            gm_tjt4ka19str13 t5;
            gm_f_new_jr5ejs0_sso7d0d((void *)&t5, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l2 = t5;
        }
        {
            gm_ts70rdvc2i1hf t6;
            memset(&t6, 0, sizeof t6);
            GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)3ULL));
            GM_ST(uint8_t, ((uint8_t *)&t6 + 8), ((uint8_t)0));
            GM_ST(uint8_t, (uint8_t *)&F.l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.l3 + 4, 0);
            ((uint8_t *)&F.l3)[0] = 0;
            GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l3 + 8), t6);
        }
        {
            void * t7 = (void *)((uint8_t *)&F.l2);
            gm_t3mf58gv9kf3n t8 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_5m783ja(t7));
            gm_t3mf58gv9kf3n t9 = t8;
            gm_node wn10 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul_sso7d0d, .env = (void *)&t9, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            {
                gm_b16_8 t13 = gm_l0;
                uint64_t t14 = gm_l1;
                gm_ti1pf1a08scv7 t15;
                gm_f_hash_map_o2mrmv8_s8bq5vr((void *)&t15, (void *)NULL, (&wn10), NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_ll12;
                }
                gm_t0oo5ffpspu9o t16;
                GM_ST(uint32_t, (uint8_t *)&t16 + 36, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t13);
                GM_ST(uint64_t, ((uint8_t *)&t16 + 16), ((uint64_t)0ULL));
                GM_ST(uint64_t, ((uint8_t *)&t16 + 24), t14);
                GM_ST(uint32_t, ((uint8_t *)&t16 + 32), ((uint32_t)0ULL));
                GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t16 + 40), t15);
                F.l4 = t16;
            }
            {
                void * t17 = (void *)((uint8_t *)&F.l4);
                gm_f_parse_document_eh64tmr_s8bq5vr((void *)&F.l3, (void *)NULL, (&wn10), NULL, t17);
                if (gm_unw.kind) {
                    goto gm_ll12;
                }
            }
        }
        goto gm_ls18;
gm_ll12:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
        gm_unw.kind = GM_NONE; goto we11; }
        goto gm_ld4_1;
gm_ls18:;
gm_lb2:;
we11:;
        uint8_t t19 = (uint8_t)!((((uint8_t *)&F.l3))[0] != 0);
        if (t19) {
        } else {
            gm_tso43fu85qq15 t20 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&F.l3) + 8));
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&F.ret + 8), t20);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld4_1;
        }
        {
            gm_ts70rdvc2i1hf t21 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l3) + 8));
            gm_tjt4ka19str13 t22 = GM_LD(gm_tjt4ka19str13, ((uint8_t *)&F.l2));
            GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&gm_l5 + 0), t21);
            GM_ST(gm_tjt4ka19str13, ((uint8_t *)&gm_l5 + 40), t22);
        }
    }
    goto gm_ls23;
gm_ld4_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t25 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_sejdpqv(t25);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls23:;
gm_lb1:;
    {
        gm_t51t7drssbkl6 t26 = GM_LD(gm_t51t7drssbkl6, ((uint8_t *)&gm_l5));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tp1kh09gn6hr5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tp1kh09gn6hr5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tp1kh09gn6hr5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tp1kh09gn6hr5 *)gm_out))[0] = 0;
        GM_ST(gm_t51t7drssbkl6, ((uint8_t *)&(*(gm_tp1kh09gn6hr5 *)gm_out) + 8), t26);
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
inline __attribute__((aligned(4))) void gm_f_parse_document_eh64tmr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_document_eh64tmr F;
    void * gm_l0; /* p */
    void * gm_l1; /* root */
    void * gm_l2; /* current */
    GM_STACK_CHECK(&F, 722u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tshici5s2gpq0 gm_l3;
    gm_t2oi2qsqnlbq4 gm_l4;
    gm_tshici5s2gpq0 gm_l5;
    gm_t2oi2qsqnlbq4 gm_l6;
    gm_t2oi2qsqnlbq4 gm_l7;
    gm_toptd69a3t78f gm_l8;
    {
        void * t5 = gm_l0;
        gm_t9qkh0rsooc8d t6;
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)1ULL));
        gm_f_new_table_meuroic((void *)&gm_l3, (void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t7) {
    } else {
        gm_tso43fu85qq15 t8 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l3) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t8);
        goto gm_fdone;
    }
    void * t9 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
    gm_l1 = t9;
    void * t10 = gm_l1;
    gm_l2 = t10;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    void * t11 = gm_l0;
                    gm_f_skip_blank_evspndh((void *)&gm_l4, t11);
                }
                uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
                if (t12) {
                } else {
                    gm_tso43fu85qq15 t13 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l4) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                    ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t13);
                    goto gm_fdone;
                }
                void * t14 = gm_l0;
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 16));
                void * t16 = gm_l0;
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
                uint8_t t18 = (t15 >= t17);
                if (t18) {
                    goto gm_lb1;
                }
                void * t19 = gm_l0;
                void * t20 = GM_LD(void *, ((uint8_t *)t19));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t19) + 8));
                void * t22 = gm_l0;
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 16));
                if ((uintptr_t)t23 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t23, t21, gm_srcvn94halp7d1n, 106, 12);
                uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t23 * 1));
                uint8_t t25 = ((t24 == ((uint8_t)91ULL)));
                if (t25) {
                    void * t26 = gm_l0;
                    void * t27 = gm_l1;
                    gm_f_header_rio1re1((void *)&gm_l5, (void *)NULL, cx, NULL, t26, t27);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                    if (t28) {
                    } else {
                        gm_tso43fu85qq15 t29 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l5) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t29);
                        goto gm_fdone;
                    }
                    void * t30 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                    gm_l2 = t30;
                } else {
                    void * t31 = gm_l0;
                    void * t32 = gm_l2;
                    gm_f_key_value_p4f5m5l((void *)&gm_l6, (void *)NULL, cx, NULL, t31, t32, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                    if (t33) {
                    } else {
                        gm_tso43fu85qq15 t34 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l6) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t34);
                        goto gm_fdone;
                    }
                }
                {
                    void * t35 = gm_l0;
                    gm_f_end_of_line_lcfas64((void *)&gm_l7, t35);
                }
                uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t36) {
                } else {
                    gm_tso43fu85qq15 t37 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l7) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                    ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t37);
                    goto gm_fdone;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        void * t38 = gm_l1;
        gm_t6gp1u1ti95e1 t39;
        memset(&t39, 0, sizeof t39);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t39 + 8), t38);
        gm_f_freeze_0j3jqrq((void *)&gm_l8, (void *)NULL, cx, NULL, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t40 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t40) {
    } else {
        gm_tso43fu85qq15 t41 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l8) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t41);
        goto gm_fdone;
    }
    {
        gm_ts70rdvc2i1hf t42 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&gm_l8) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 0;
        GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t42);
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
inline __attribute__((aligned(4))) void gm_f_parse_document_eh64tmr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_document_eh64tmr F;
    void * gm_l0; /* p */
    void * gm_l1; /* root */
    void * gm_l2; /* current */
    GM_STACK_CHECK(&F, 722u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tshici5s2gpq0 gm_l3;
    gm_t2oi2qsqnlbq4 gm_l4;
    gm_tshici5s2gpq0 gm_l5;
    gm_t2oi2qsqnlbq4 gm_l6;
    gm_t2oi2qsqnlbq4 gm_l7;
    gm_toptd69a3t78f gm_l8;
    {
        void * t5 = gm_l0;
        gm_t9qkh0rsooc8d t6;
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)1ULL));
        gm_f_new_table_meuroic_s8bq5vr((void *)&gm_l3, (void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t7) {
    } else {
        gm_tso43fu85qq15 t8 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l3) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t8);
        goto gm_fdone;
    }
    void * t9 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
    gm_l1 = t9;
    void * t10 = gm_l1;
    gm_l2 = t10;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    void * t11 = gm_l0;
                    gm_f_skip_blank_evspndh((void *)&gm_l4, t11);
                }
                uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
                if (t12) {
                } else {
                    gm_tso43fu85qq15 t13 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l4) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                    ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t13);
                    goto gm_fdone;
                }
                void * t14 = gm_l0;
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 16));
                void * t16 = gm_l0;
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
                uint8_t t18 = (t15 >= t17);
                if (t18) {
                    goto gm_lb1;
                }
                void * t19 = gm_l0;
                void * t20 = GM_LD(void *, ((uint8_t *)t19));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t19) + 8));
                void * t22 = gm_l0;
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 16));
                if ((uintptr_t)t23 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t23, t21, gm_srcvn94halp7d1n, 106, 12);
                uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t23 * 1));
                uint8_t t25 = ((t24 == ((uint8_t)91ULL)));
                if (t25) {
                    void * t26 = gm_l0;
                    void * t27 = gm_l1;
                    gm_f_header_rio1re1_s8bq5vr((void *)&gm_l5, (void *)NULL, cx, NULL, t26, t27);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                    if (t28) {
                    } else {
                        gm_tso43fu85qq15 t29 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l5) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t29);
                        goto gm_fdone;
                    }
                    void * t30 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                    gm_l2 = t30;
                } else {
                    void * t31 = gm_l0;
                    void * t32 = gm_l2;
                    gm_f_key_value_p4f5m5l_s8bq5vr((void *)&gm_l6, (void *)NULL, cx, NULL, t31, t32, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                    if (t33) {
                    } else {
                        gm_tso43fu85qq15 t34 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l6) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t34);
                        goto gm_fdone;
                    }
                }
                {
                    void * t35 = gm_l0;
                    gm_f_end_of_line_lcfas64((void *)&gm_l7, t35);
                }
                uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t36) {
                } else {
                    gm_tso43fu85qq15 t37 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l7) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                    ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t37);
                    goto gm_fdone;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        void * t38 = gm_l1;
        gm_t6gp1u1ti95e1 t39;
        memset(&t39, 0, sizeof t39);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t39 + 8), t38);
        gm_f_freeze_0j3jqrq_s8bq5vr((void *)&gm_l8, (void *)NULL, cx, NULL, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t40 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t40) {
    } else {
        gm_tso43fu85qq15 t41 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l8) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t41);
        goto gm_fdone;
    }
    {
        gm_ts70rdvc2i1hf t42 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&gm_l8) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 0;
        GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t42);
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
inline __attribute__((aligned(4))) void gm_f_parse_document_eh64tmr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_document_eh64tmr F;
    void * gm_l0; /* p */
    void * gm_l1; /* root */
    void * gm_l2; /* current */
    GM_STACK_CHECK(&F, 722u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tshici5s2gpq0 gm_l3;
    gm_t2oi2qsqnlbq4 gm_l4;
    gm_tshici5s2gpq0 gm_l5;
    gm_t2oi2qsqnlbq4 gm_l6;
    gm_t2oi2qsqnlbq4 gm_l7;
    gm_toptd69a3t78f gm_l8;
    {
        void * t5 = gm_l0;
        gm_t9qkh0rsooc8d t6;
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)1ULL));
        gm_f_new_table_meuroic_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t7) {
    } else {
        gm_tso43fu85qq15 t8 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l3) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t8);
        goto gm_fdone;
    }
    void * t9 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
    gm_l1 = t9;
    void * t10 = gm_l1;
    gm_l2 = t10;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    void * t11 = gm_l0;
                    gm_f_skip_blank_evspndh((void *)&gm_l4, t11);
                }
                uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
                if (t12) {
                } else {
                    gm_tso43fu85qq15 t13 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l4) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                    ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t13);
                    goto gm_fdone;
                }
                void * t14 = gm_l0;
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 16));
                void * t16 = gm_l0;
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
                uint8_t t18 = (t15 >= t17);
                if (t18) {
                    goto gm_lb1;
                }
                void * t19 = gm_l0;
                void * t20 = GM_LD(void *, ((uint8_t *)t19));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t19) + 8));
                void * t22 = gm_l0;
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 16));
                if ((uintptr_t)t23 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t23, t21, gm_srcvn94halp7d1n, 106, 12);
                uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t23 * 1));
                uint8_t t25 = ((t24 == ((uint8_t)91ULL)));
                if (t25) {
                    void * t26 = gm_l0;
                    void * t27 = gm_l1;
                    gm_f_header_rio1re1_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t26, t27);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                    if (t28) {
                    } else {
                        gm_tso43fu85qq15 t29 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l5) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t29);
                        goto gm_fdone;
                    }
                    void * t30 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                    gm_l2 = t30;
                } else {
                    void * t31 = gm_l0;
                    void * t32 = gm_l2;
                    gm_f_key_value_p4f5m5l_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t31, t32, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                    if (t33) {
                    } else {
                        gm_tso43fu85qq15 t34 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l6) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t34);
                        goto gm_fdone;
                    }
                }
                {
                    void * t35 = gm_l0;
                    gm_f_end_of_line_lcfas64((void *)&gm_l7, t35);
                }
                uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t36) {
                } else {
                    gm_tso43fu85qq15 t37 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l7) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
                    ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t37);
                    goto gm_fdone;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        void * t38 = gm_l1;
        gm_t6gp1u1ti95e1 t39;
        memset(&t39, 0, sizeof t39);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t39 + 8), t38);
        gm_f_freeze_0j3jqrq_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t40 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t40) {
    } else {
        gm_tso43fu85qq15 t41 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l8) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 40, 0);
        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t41);
        goto gm_fdone;
    }
    {
        gm_ts70rdvc2i1hf t42 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&gm_l8) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out))[0] = 0;
        GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&(*(gm_toptd69a3t78f *)gm_out) + 8), t42);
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
extern __attribute__((aligned(4))) uint8_t gm_f_peek_rusdqs4(void * a0);
inline __attribute__((aligned(4))) void gm_f_seal_g69cn0o(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_seal_g69cn0o F;
    void * gm_l0; /* t */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    void * gm_l4; /* sub */
    GM_STACK_CHECK(&F, 148u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t9 = gm_l0;
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)3ULL));
    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t9) + 4), t10);
    void * t11 = gm_l0;
    gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t11) + 8));
    gm_l1 = t12;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l2;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t18 = gm_l2;
                {
                    {
                        memmove(((uint8_t *)&F.l3), (((uint8_t *)t16) + (uintptr_t)t18 * 72), 72);
                        {
                            {
                                uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)&F.l3) + 24) + 0));
                                uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
                                if (!t20) {
                                    goto gm_lb7;
                                }
                                void * t21 = GM_LD(void *, ((((uint8_t *)&F.l3) + 24) + 8));
                                gm_l4 = t21;
                                void * t22 = gm_l4;
                                gm_f_seal_g69cn0o(t22);
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 79, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t23 = gm_l2;
            uint64_t t24 = (uint64_t)((uint64_t)t23 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t24;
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
inline __attribute__((aligned(4))) void gm_f_skip_blank_evspndh(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_skip_blank_evspndh F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 107u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2oi2qsqnlbq4 gm_l1;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t5 = gm_l0;
                gm_f_skip_space_m9dkkq7(t5);
                void * t6 = gm_l0;
                gm_f_skip_comment_2l734v3((void *)&gm_l1, t6);
                uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
                if (t7) {
                } else {
                    gm_tso43fu85qq15 t8 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l1) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t8);
                    goto gm_fdone;
                }
                void * t9 = gm_l0;
                uint8_t t10 = gm_f_newline_a5gtrqk(t9);
                uint8_t t11 = (uint8_t)!t10;
                if (t11) {
                    goto gm_lb1;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    memset(&(*(gm_t2oi2qsqnlbq4 *)gm_out), 0, sizeof (*(gm_t2oi2qsqnlbq4 *)gm_out));
    ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), GM_ZERO(gm_b0_1));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t2oi2qsqnlbq4 gm_f_skip_blank_evspndh_c(void * a0) { gm_t2oi2qsqnlbq4 gm_r; gm_f_skip_blank_evspndh(&gm_r, a0); return gm_r; }
__attribute__((aligned(4))) void gm_f_skip_comment_2l734v3(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_skip_comment_2l734v3 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* t */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* c */
    gm_tb31k5l794t7p gm_l4; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 481u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    uint8_t gm_l6;
    gm_tgmjda3f8g6hg gm_l7;
    void * t7 = gm_l0;
    uint8_t t8 = gm_f_peek_rusdqs4(t7);
    uint8_t t9 = (!(t8 == ((uint8_t)35ULL)));
    if (t9) {
        memset(&(*(gm_t2oi2qsqnlbq4 *)gm_out), 0, sizeof (*(gm_t2oi2qsqnlbq4 *)gm_out));
        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)t10));
    gm_l1 = t11;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 16));
    uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)1ULL), &r14);
    if (o15) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 143, 10);
    uint64_t t16 = r14;
    gm_l2 = t16;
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
                uint8_t t24 = gm_l3;
                uint8_t t25 = ((t24 == ((uint8_t)10ULL)));
                if (t25) {
                    goto gm_lb1;
                }
                {
                    {
                        uint8_t t26 = gm_l3;
                        uint8_t t27 = ((t26 == ((uint8_t)13ULL)));
                        if (!t27) {
                            goto gm_lb5;
                        }
                        uint64_t t28 = gm_l2;
                        uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 147, 26);
                        uint64_t t31 = r29;
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint8_t t33 = (t31 < t32);
                        if (!t33) {
                            goto gm_lb5;
                        }
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t36 = gm_l2;
                        uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
                        if (o38) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 147, 46);
                        uint64_t t39 = r37;
                        if ((uintptr_t)t39 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t39, t35, gm_srcvn94halp7d1n, 147, 44);
                        uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t39 * 1));
                        uint8_t t41 = ((t40 == ((uint8_t)10ULL)));
                        if (!t41) {
                            goto gm_lb5;
                        }
                        goto gm_lb1;
                    }
gm_lb5:;
                }
gm_lb4:;
                uint8_t t42 = gm_l3;
                uint8_t t43 = (t42 < ((uint8_t)32ULL));
                if (t43) {
                    uint8_t t44 = gm_l3;
                    uint8_t t45 = (!(t44 == ((uint8_t)9ULL)));
                    gm_l6 = t45;
                } else {
                    gm_l6 = ((uint8_t)0);
                }
                uint8_t t46 = gm_l6;
                if (t46) {
                    gm_l5 = ((uint8_t)1);
                } else {
                    uint8_t t47 = gm_l3;
                    uint8_t t48 = ((t47 == ((uint8_t)127ULL)));
                    gm_l5 = t48;
                }
                uint8_t t49 = gm_l5;
                if (t49) {
                    uint64_t t50 = gm_l2;
                    gm_b16_8 t51;
                    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s727uqd76kmdk));
                    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(30));
                    gm_tso43fu85qq15 t52;
                    gm_f_fail_294e7p8((void *)&t52, t50, t51);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t52);
                    goto gm_fdone;
                }
                uint8_t t53 = gm_l3;
                uint8_t t54 = (t53 >= ((uint8_t)128ULL));
                if (t54) {
                    void * t55 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t57 = gm_l2;
                    uint64_t t58 = ((uintptr_t)t56) - (uintptr_t)t57;
                    gm_b16_8 t59;
                    GM_ST(void *, (uint8_t *)&t59, (void *)(((uint8_t *)t55 + (uintptr_t)t57 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(t58));
                    gm_f_decode_rune_ugbib8e((void *)&gm_l7, t59);
                    uint8_t t60 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
                    if (t60) {
                        gm_tb31k5l794t7p t61 = GM_LD(gm_tb31k5l794t7p, ((uint8_t *)&gm_l7));
                        gm_l4 = t61;
                    } else {
                        uint64_t t62 = gm_l2;
                        gm_b16_8 t63;
                        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_si2irjm45jo31));
                        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(13));
                        gm_tso43fu85qq15 t64;
                        gm_f_fail_294e7p8((void *)&t64, t62, t63);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 1;
                        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), t64);
                        goto gm_fdone;
                    }
                    uint64_t t65 = gm_l2;
                    uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t r67; bool o68 = __builtin_add_overflow(t65, t66, &r67);
                    if (o68) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 151, 13);
                    uint64_t t69 = r67;
                    gm_l2 = t69;
                } else {
                    uint64_t t70 = gm_l2;
                    uint64_t r71; bool o72 = __builtin_add_overflow(t70, ((uint64_t)1ULL), &r71);
                    if (o72) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 153, 13);
                    uint64_t t73 = r71;
                    gm_l2 = t73;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t74 = gm_l0;
    uint64_t t75 = gm_l2;
    GM_ST(uint64_t, (((uint8_t *)t74) + 16), t75);
    memset(&(*(gm_t2oi2qsqnlbq4 *)gm_out), 0, sizeof (*(gm_t2oi2qsqnlbq4 *)gm_out));
    ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2oi2qsqnlbq4 *)gm_out) + 8), GM_ZERO(gm_b0_1));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t2oi2qsqnlbq4 gm_f_skip_comment_2l734v3_c(void * a0) { gm_t2oi2qsqnlbq4 gm_r; gm_f_skip_comment_2l734v3(&gm_r, a0); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_skip_space_m9dkkq7(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_skip_space_m9dkkq7 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 159u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    {
        for (;;) {
            void * t5 = gm_l0;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 16));
            void * t7 = gm_l0;
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
            uint8_t t9 = (t6 < t8);
            if (!t9) {
                goto gm_lb1;
            }
            void * t10 = gm_l0;
            void * t11 = GM_LD(void *, ((uint8_t *)t10));
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t10) + 8));
            void * t13 = gm_l0;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 16));
            if ((uintptr_t)t14 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t14, t12, gm_srcvn94halp7d1n, 136, 35);
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)t14 * 1));
            uint8_t t16 = ((t15 == ((uint8_t)32ULL)));
            if (t16) {
                gm_l1 = ((uint8_t)1);
            } else {
                void * t17 = gm_l0;
                void * t18 = GM_LD(void *, ((uint8_t *)t17));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t17) + 8));
                void * t20 = gm_l0;
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 16));
                if ((uintptr_t)t21 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t21, t19, gm_srcvn94halp7d1n, 136, 59);
                uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t21 * 1));
                uint8_t t23 = ((t22 == ((uint8_t)9ULL)));
                gm_l1 = t23;
            }
            uint8_t t24 = gm_l1;
            if (!t24) {
                goto gm_lb1;
            }
            {
                void * t25 = gm_l0;
                void * t26 = gm_l0;
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t26) + 16));
                uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
                if (o29) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 136, 84);
                uint64_t t30 = r28;
                GM_ST(uint64_t, (((uint8_t *)t25) + 16), t30);
            }
gm_lb3:;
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
__attribute__((aligned(4))) void gm_f_value_onsf7as(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_value_onsf7as F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    gm_b16_8 gm_l2; /* t */
    gm_b16_8 gm_l3; /* rest */
    uint8_t gm_l4; /* c */
    gm_b16_8 gm_l5; /* s */
    gm_b16_8 gm_l6; /* s */
    GM_STACK_CHECK(&F, 2294u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t77v06s6g9b1l gm_l7;
    gm_t77v06s6g9b1l gm_l8;
    gm_t77v06s6g9b1l gm_l9;
    gm_t77v06s6g9b1l gm_l10;
    gm_t1m3ts3v567f7 gm_l11;
    gm_t1m3ts3v567f7 gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_t9805qtonbsag gm_l16;
    gm_tqs5p4n2tq19v gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    gm_t9805qtonbsag gm_l20;
    gm_tqs5p4n2tq19v gm_l21;
    gm_toptd69a3t78f gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    gm_toptd69a3t78f gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    {
        uint64_t t10 = gm_l1;
        void * t11 = gm_l0;
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 24));
        uint8_t t13 = (t10 >= t12);
        if (t13) {
            void * t14 = gm_l0;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 16));
            gm_tso43fu85qq15 t16;
            GM_ST(uint8_t, (uint8_t *)&t16 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t16 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t16 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t16 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t16 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)1ULL));
            GM_ST(uint64_t, ((uint8_t *)&t16 + 8), t15);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
            ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t16);
            goto gm_fdone;
        }
        void * t17 = gm_l0;
        gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)t17));
        gm_l2 = t18;
        void * t19 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 16));
        uint64_t t23 = (uintptr_t)t22;
        uint64_t t24 = (uintptr_t)t20;
        if (t23 > t24 || t24 > (uintptr_t)t20) gm_trap_slice(t23, t24, t20, gm_srcvn94halp7d1n, 321, 13);
        uint64_t t25 = ((uintptr_t)t20) - (uintptr_t)t22;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t19 + (uintptr_t)t22 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_l3 = t26;
        void * t27 = gm_l0;
        uint8_t t28 = gm_f_peek_rusdqs4(t27);
        gm_l4 = t28;
        uint8_t t29 = gm_l4;
        uint8_t t30 = ((t29 == ((uint8_t)34ULL)));
        if (t30) {
            gm_b16_8 t31 = gm_l3;
            gm_b16_8 t32;
            GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s8rm42n03sfss));
            GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(3));
            uint8_t t33 = gm_f_starts_with_6vvt01e(t31, t32);
            if (t33) {
                void * t34 = gm_l0;
                gm_f_multiline_basic_s97emjb((void *)&gm_l7, (void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t35 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t35) {
                } else {
                    gm_tso43fu85qq15 t36 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l7) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t36);
                    goto gm_fdone;
                }
                gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                gm_l5 = t37;
            } else {
                void * t38 = gm_l0;
                gm_f_basic_string_8csbisp((void *)&gm_l8, (void *)NULL, cx, NULL, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                if (t39) {
                } else {
                    gm_tso43fu85qq15 t40 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l8) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t40);
                    goto gm_fdone;
                }
                gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                gm_l5 = t41;
            }
            {
                gm_b16_8 t42 = gm_l5;
                gm_ts70rdvc2i1hf t43;
                GM_ST(uint8_t, (uint8_t *)&t43 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t43 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t43 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t43 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t43 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t43 + 8), t42);
                gm_t6gp1u1ti95e1 t44;
                GM_ST(uint8_t, (uint8_t *)&t44 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t44 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t44 + 8), t43);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t44);
                goto gm_fdone;
            }
        }
        uint8_t t45 = gm_l4;
        uint8_t t46 = ((t45 == ((uint8_t)39ULL)));
        if (t46) {
            gm_b16_8 t47 = gm_l3;
            gm_b16_8 t48;
            GM_ST(void *, (uint8_t *)&t48, (void *)(gm_soakgb2h3g40i));
            GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(3));
            uint8_t t49 = gm_f_starts_with_6vvt01e(t47, t48);
            if (t49) {
                void * t50 = gm_l0;
                gm_f_multiline_literal_3ea80rp((void *)&gm_l9, (void *)NULL, cx, NULL, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t51 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                if (t51) {
                } else {
                    gm_tso43fu85qq15 t52 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l9) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t52);
                    goto gm_fdone;
                }
                gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                gm_l6 = t53;
            } else {
                void * t54 = gm_l0;
                gm_f_literal_string_pmdj6a5((void *)&gm_l10, (void *)NULL, cx, NULL, t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t55 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                if (t55) {
                } else {
                    gm_tso43fu85qq15 t56 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l10) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t56);
                    goto gm_fdone;
                }
                gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                gm_l6 = t57;
            }
            {
                gm_b16_8 t58 = gm_l6;
                gm_ts70rdvc2i1hf t59;
                GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t59 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t59 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t59 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t59 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t59 + 8), t58);
                gm_t6gp1u1ti95e1 t60;
                GM_ST(uint8_t, (uint8_t *)&t60 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t60 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t60 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t60 + 8), t59);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t60);
                goto gm_fdone;
            }
        }
    }
    {
        uint8_t t61 = gm_l4;
        uint8_t t62 = ((t61 == ((uint8_t)91ULL)));
        if (t62) {
            {
                void * t63 = gm_l0;
                uint64_t t64 = gm_l1;
                gm_f_array_47gdgov((void *)&gm_l11, (void *)NULL, cx, NULL, t63, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t65 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
            if (t65) {
            } else {
                gm_tso43fu85qq15 t66 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l11) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t66);
                goto gm_fdone;
            }
            {
                gm_t6gp1u1ti95e1 t67 = GM_LD(gm_t6gp1u1ti95e1, (((uint8_t *)&gm_l11) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t67);
                goto gm_fdone;
            }
        }
        uint8_t t68 = gm_l4;
        uint8_t t69 = ((t68 == ((uint8_t)123ULL)));
        if (t69) {
            {
                void * t70 = gm_l0;
                uint64_t t71 = gm_l1;
                gm_f_inline_table_r26vlcp((void *)&gm_l12, (void *)NULL, cx, NULL, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t72 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
            if (t72) {
            } else {
                gm_tso43fu85qq15 t73 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l12) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t73);
                goto gm_fdone;
            }
            {
                gm_t6gp1u1ti95e1 t74 = GM_LD(gm_t6gp1u1ti95e1, (((uint8_t *)&gm_l12) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t74);
                goto gm_fdone;
            }
        }
        gm_b16_8 t75 = gm_l3;
        gm_b16_8 t76;
        GM_ST(void *, (uint8_t *)&t76, (void *)(gm_sehko5bb96s6p));
        GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(4));
        uint8_t t77 = gm_f_starts_with_6vvt01e(t75, t76);
        if (t77) {
            void * t78 = gm_l0;
            void * t79 = gm_l0;
            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t79) + 16));
            uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)4ULL), &r81);
            if (o82) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 334, 9);
            uint64_t t83 = r81;
            GM_ST(uint64_t, (((uint8_t *)t78) + 16), t83);
            {
                gm_ts70rdvc2i1hf t84;
                memset(&t84, 0, sizeof t84);
                GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)3ULL));
                GM_ST(uint8_t, ((uint8_t *)&t84 + 8), ((uint8_t)1));
                gm_t6gp1u1ti95e1 t85;
                GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t85 + 8), t84);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t85);
                goto gm_fdone;
            }
        }
        gm_b16_8 t86 = gm_l3;
        gm_b16_8 t87;
        GM_ST(void *, (uint8_t *)&t87, (void *)(gm_sogehh8t1m7tn));
        GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(5));
        uint8_t t88 = gm_f_starts_with_6vvt01e(t86, t87);
        if (t88) {
            void * t89 = gm_l0;
            void * t90 = gm_l0;
            uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t90) + 16));
            uint64_t r92; bool o93 = __builtin_add_overflow(t91, ((uint64_t)5ULL), &r92);
            if (o93) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 338, 9);
            uint64_t t94 = r92;
            GM_ST(uint64_t, (((uint8_t *)t89) + 16), t94);
            {
                gm_ts70rdvc2i1hf t95;
                memset(&t95, 0, sizeof t95);
                GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)3ULL));
                GM_ST(uint8_t, ((uint8_t *)&t95 + 8), ((uint8_t)0));
                gm_t6gp1u1ti95e1 t96;
                GM_ST(uint8_t, (uint8_t *)&t96 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t96 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t96 + 8), t95);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t96);
                goto gm_fdone;
            }
        }
        {
            {
                uint8_t t97 = gm_l4;
                uint8_t t98 = gm_f_is_digit_2hoggnj(t97);
                if (!t98) {
                    goto gm_lb2;
                }
                gm_b16_8 t99 = gm_l2;
                void * t100 = gm_l0;
                uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)t100) + 16));
                gm_t9805qtonbsag t102 = gm_f_digits_8uosj0u(t99, t101, ((uint64_t)4ULL));
                gm_l16 = t102;
                {
                    {
                        uint8_t t103 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                        if (t103) {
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
                    gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 341, 32);
                }
gm_lb3:;
                uint8_t t104 = gm_l15;
                if (t104) {
                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    void * t107 = gm_l0;
                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)t107) + 16));
                    uint64_t r109; bool o110 = __builtin_add_overflow(t108, ((uint64_t)4ULL), &r109);
                    if (o110) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 341, 74);
                    uint64_t t111 = r109;
                    uint8_t t112 = (t111 < t106);
                    if (t112) {
                        uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)t111 * 1));
                        gm_tqs5p4n2tq19v t114;
                        GM_ST(uint8_t, ((uint8_t *)&t114), t113);
                        ((uint8_t *)&t114)[1] = 1;
                        gm_l17 = t114;
                    } else {
                        gm_tqs5p4n2tq19v t115;
                        memset(&t115, 0, sizeof t115);
                        gm_l17 = t115;
                    }
                    gm_tqs5p4n2tq19v t116 = gm_l17;
                    gm_tqs5p4n2tq19v t117;
                    GM_ST(uint8_t, ((uint8_t *)&t117), ((uint8_t)45ULL));
                    ((uint8_t *)&t117)[1] = 1;
                    uint8_t t118 = (gm_eqb44cb3cf1n(((uint8_t *)&t116), ((uint8_t *)&t117)));
                    gm_l14 = t118;
                } else {
                    gm_l14 = ((uint8_t)0);
                }
                uint8_t t119 = gm_l14;
                if (t119) {
                    gm_l13 = ((uint8_t)1);
                } else {
                    gm_b16_8 t120 = gm_l2;
                    void * t121 = gm_l0;
                    uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)t121) + 16));
                    gm_t9805qtonbsag t123 = gm_f_digits_8uosj0u(t120, t122, ((uint64_t)2ULL));
                    gm_l20 = t123;
                    {
                        {
                            uint8_t t124 = (uint8_t)((((uint8_t *)&gm_l20))[4] != 0);
                            if (t124) {
                                goto gm_lb7;
                            }
                            gm_l19 = ((uint8_t)0);
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            gm_l19 = ((uint8_t)1);
                            goto gm_lb6;
                        }
gm_lb8:;
                        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 341, 97);
                    }
gm_lb6:;
                    uint8_t t125 = gm_l19;
                    if (t125) {
                        void * t126 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        void * t128 = gm_l0;
                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t128) + 16));
                        uint64_t r130; bool o131 = __builtin_add_overflow(t129, ((uint64_t)2ULL), &r130);
                        if (o131) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 341, 139);
                        uint64_t t132 = r130;
                        uint8_t t133 = (t132 < t127);
                        if (t133) {
                            uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)t132 * 1));
                            gm_tqs5p4n2tq19v t135;
                            GM_ST(uint8_t, ((uint8_t *)&t135), t134);
                            ((uint8_t *)&t135)[1] = 1;
                            gm_l21 = t135;
                        } else {
                            gm_tqs5p4n2tq19v t136;
                            memset(&t136, 0, sizeof t136);
                            gm_l21 = t136;
                        }
                        gm_tqs5p4n2tq19v t137 = gm_l21;
                        gm_tqs5p4n2tq19v t138;
                        GM_ST(uint8_t, ((uint8_t *)&t138), ((uint8_t)58ULL));
                        ((uint8_t *)&t138)[1] = 1;
                        uint8_t t139 = (gm_eqb44cb3cf1n(((uint8_t *)&t137), ((uint8_t *)&t138)));
                        gm_l18 = t139;
                    } else {
                        gm_l18 = ((uint8_t)0);
                    }
                    uint8_t t140 = gm_l18;
                    gm_l13 = t140;
                }
                uint8_t t141 = gm_l13;
                if (!t141) {
                    goto gm_lb2;
                }
                {
                    void * t142 = gm_l0;
                    gm_f_datetime_706mitn((void *)&gm_l22, t142);
                }
                uint8_t t143 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                if (t143) {
                } else {
                    gm_tso43fu85qq15 t144 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l22) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t144);
                    goto gm_fdone;
                }
                {
                    gm_ts70rdvc2i1hf t145 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&gm_l22) + 8));
                    gm_t6gp1u1ti95e1 t146;
                    GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t146 + 8), t145);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                    GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t146);
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        uint8_t t147 = gm_l4;
        uint8_t t148 = gm_f_is_digit_2hoggnj(t147);
        if (t148) {
            gm_l26 = ((uint8_t)1);
        } else {
            uint8_t t149 = gm_l4;
            uint8_t t150 = ((t149 == ((uint8_t)43ULL)));
            gm_l26 = t150;
        }
        uint8_t t151 = gm_l26;
        if (t151) {
            gm_l25 = ((uint8_t)1);
        } else {
            uint8_t t152 = gm_l4;
            uint8_t t153 = ((t152 == ((uint8_t)45ULL)));
            gm_l25 = t153;
        }
        uint8_t t154 = gm_l25;
        if (t154) {
            gm_l24 = ((uint8_t)1);
        } else {
            uint8_t t155 = gm_l4;
            uint8_t t156 = ((t155 == ((uint8_t)105ULL)));
            gm_l24 = t156;
        }
        uint8_t t157 = gm_l24;
        if (t157) {
            gm_l23 = ((uint8_t)1);
        } else {
            uint8_t t158 = gm_l4;
            uint8_t t159 = ((t158 == ((uint8_t)110ULL)));
            gm_l23 = t159;
        }
        uint8_t t160 = gm_l23;
        if (t160) {
            {
                void * t161 = gm_l0;
                gm_f_number_d0grir3((void *)&gm_l27, t161);
            }
            uint8_t t162 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
            if (t162) {
            } else {
                gm_tso43fu85qq15 t163 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l27) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t163);
                goto gm_fdone;
            }
            {
                gm_ts70rdvc2i1hf t164 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&gm_l27) + 8));
                gm_t6gp1u1ti95e1 t165;
                GM_ST(uint8_t, (uint8_t *)&t165 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t165 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t165 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t165 + 8), t164);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t165);
                goto gm_fdone;
            }
        }
        void * t166 = gm_l0;
        uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)t166) + 16));
        uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t169 = (t167 >= t168);
        if (t169) {
            gm_l30 = ((uint8_t)1);
        } else {
            uint8_t t170 = gm_l4;
            uint8_t t171 = ((t170 == ((uint8_t)10ULL)));
            gm_l30 = t171;
        }
        uint8_t t172 = gm_l30;
        if (t172) {
            gm_l29 = ((uint8_t)1);
        } else {
            uint8_t t173 = gm_l4;
            uint8_t t174 = ((t173 == ((uint8_t)13ULL)));
            gm_l29 = t174;
        }
        uint8_t t175 = gm_l29;
        if (t175) {
            gm_l28 = ((uint8_t)1);
        } else {
            uint8_t t176 = gm_l4;
            uint8_t t177 = ((t176 == ((uint8_t)35ULL)));
            gm_l28 = t177;
        }
        uint8_t t178 = gm_l28;
        if (t178) {
            void * t179 = gm_l0;
            uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)t179) + 16));
            gm_b16_8 t181;
            GM_ST(void *, (uint8_t *)&t181, (void *)(gm_sf2ds7mbb8r4c));
            GM_ST(uintptr_t, (uint8_t *)&t181 + 8, (uintptr_t)(16));
            gm_tso43fu85qq15 t182;
            gm_f_fail_294e7p8((void *)&t182, t180, t181);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
            ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t182);
            goto gm_fdone;
        }
    }
    {
        void * t183 = gm_l0;
        uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)t183) + 16));
        gm_b16_8 t185;
        GM_ST(void *, (uint8_t *)&t185, (void *)(gm_sje7f0tutf03b));
        GM_ST(uintptr_t, (uint8_t *)&t185 + 8, (uintptr_t)(17));
        gm_tso43fu85qq15 t186;
        gm_f_fail_294e7p8((void *)&t186, t184, t185);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t186);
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
__attribute__((aligned(4))) void gm_f_value_onsf7as_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_value_onsf7as F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    gm_b16_8 gm_l2; /* t */
    gm_b16_8 gm_l3; /* rest */
    uint8_t gm_l4; /* c */
    gm_b16_8 gm_l5; /* s */
    gm_b16_8 gm_l6; /* s */
    GM_STACK_CHECK(&F, 2294u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t77v06s6g9b1l gm_l7;
    gm_t77v06s6g9b1l gm_l8;
    gm_t77v06s6g9b1l gm_l9;
    gm_t77v06s6g9b1l gm_l10;
    gm_t1m3ts3v567f7 gm_l11;
    gm_t1m3ts3v567f7 gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_t9805qtonbsag gm_l16;
    gm_tqs5p4n2tq19v gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    gm_t9805qtonbsag gm_l20;
    gm_tqs5p4n2tq19v gm_l21;
    gm_toptd69a3t78f gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    gm_toptd69a3t78f gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    {
        uint64_t t10 = gm_l1;
        void * t11 = gm_l0;
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 24));
        uint8_t t13 = (t10 >= t12);
        if (t13) {
            void * t14 = gm_l0;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 16));
            gm_tso43fu85qq15 t16;
            GM_ST(uint8_t, (uint8_t *)&t16 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t16 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t16 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t16 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t16 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)1ULL));
            GM_ST(uint64_t, ((uint8_t *)&t16 + 8), t15);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
            ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t16);
            goto gm_fdone;
        }
        void * t17 = gm_l0;
        gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)t17));
        gm_l2 = t18;
        void * t19 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 16));
        uint64_t t23 = (uintptr_t)t22;
        uint64_t t24 = (uintptr_t)t20;
        if (t23 > t24 || t24 > (uintptr_t)t20) gm_trap_slice(t23, t24, t20, gm_srcvn94halp7d1n, 321, 13);
        uint64_t t25 = ((uintptr_t)t20) - (uintptr_t)t22;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t19 + (uintptr_t)t22 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_l3 = t26;
        void * t27 = gm_l0;
        uint8_t t28 = gm_f_peek_rusdqs4(t27);
        gm_l4 = t28;
        uint8_t t29 = gm_l4;
        uint8_t t30 = ((t29 == ((uint8_t)34ULL)));
        if (t30) {
            gm_b16_8 t31 = gm_l3;
            gm_b16_8 t32;
            GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s8rm42n03sfss));
            GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(3));
            uint8_t t33 = gm_f_starts_with_6vvt01e(t31, t32);
            if (t33) {
                void * t34 = gm_l0;
                gm_f_multiline_basic_s97emjb_s8bq5vr((void *)&gm_l7, (void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t35 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t35) {
                } else {
                    gm_tso43fu85qq15 t36 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l7) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t36);
                    goto gm_fdone;
                }
                gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                gm_l5 = t37;
            } else {
                void * t38 = gm_l0;
                gm_f_basic_string_8csbisp_s8bq5vr((void *)&gm_l8, (void *)NULL, cx, NULL, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                if (t39) {
                } else {
                    gm_tso43fu85qq15 t40 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l8) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t40);
                    goto gm_fdone;
                }
                gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                gm_l5 = t41;
            }
            {
                gm_b16_8 t42 = gm_l5;
                gm_ts70rdvc2i1hf t43;
                GM_ST(uint8_t, (uint8_t *)&t43 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t43 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t43 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t43 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t43 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t43 + 8), t42);
                gm_t6gp1u1ti95e1 t44;
                GM_ST(uint8_t, (uint8_t *)&t44 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t44 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t44 + 8), t43);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t44);
                goto gm_fdone;
            }
        }
        uint8_t t45 = gm_l4;
        uint8_t t46 = ((t45 == ((uint8_t)39ULL)));
        if (t46) {
            gm_b16_8 t47 = gm_l3;
            gm_b16_8 t48;
            GM_ST(void *, (uint8_t *)&t48, (void *)(gm_soakgb2h3g40i));
            GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(3));
            uint8_t t49 = gm_f_starts_with_6vvt01e(t47, t48);
            if (t49) {
                void * t50 = gm_l0;
                gm_f_multiline_literal_3ea80rp_s8bq5vr((void *)&gm_l9, (void *)NULL, cx, NULL, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t51 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                if (t51) {
                } else {
                    gm_tso43fu85qq15 t52 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l9) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t52);
                    goto gm_fdone;
                }
                gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                gm_l6 = t53;
            } else {
                void * t54 = gm_l0;
                gm_f_literal_string_pmdj6a5_s8bq5vr((void *)&gm_l10, (void *)NULL, cx, NULL, t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t55 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                if (t55) {
                } else {
                    gm_tso43fu85qq15 t56 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l10) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t56);
                    goto gm_fdone;
                }
                gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                gm_l6 = t57;
            }
            {
                gm_b16_8 t58 = gm_l6;
                gm_ts70rdvc2i1hf t59;
                GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t59 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t59 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t59 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t59 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t59 + 8), t58);
                gm_t6gp1u1ti95e1 t60;
                GM_ST(uint8_t, (uint8_t *)&t60 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t60 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t60 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t60 + 8), t59);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t60);
                goto gm_fdone;
            }
        }
    }
    {
        uint8_t t61 = gm_l4;
        uint8_t t62 = ((t61 == ((uint8_t)91ULL)));
        if (t62) {
            {
                void * t63 = gm_l0;
                uint64_t t64 = gm_l1;
                gm_f_array_47gdgov_s8bq5vr((void *)&gm_l11, (void *)NULL, cx, NULL, t63, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t65 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
            if (t65) {
            } else {
                gm_tso43fu85qq15 t66 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l11) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t66);
                goto gm_fdone;
            }
            {
                gm_t6gp1u1ti95e1 t67 = GM_LD(gm_t6gp1u1ti95e1, (((uint8_t *)&gm_l11) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t67);
                goto gm_fdone;
            }
        }
        uint8_t t68 = gm_l4;
        uint8_t t69 = ((t68 == ((uint8_t)123ULL)));
        if (t69) {
            {
                void * t70 = gm_l0;
                uint64_t t71 = gm_l1;
                gm_f_inline_table_r26vlcp_s8bq5vr((void *)&gm_l12, (void *)NULL, cx, NULL, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t72 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
            if (t72) {
            } else {
                gm_tso43fu85qq15 t73 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l12) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t73);
                goto gm_fdone;
            }
            {
                gm_t6gp1u1ti95e1 t74 = GM_LD(gm_t6gp1u1ti95e1, (((uint8_t *)&gm_l12) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t74);
                goto gm_fdone;
            }
        }
        gm_b16_8 t75 = gm_l3;
        gm_b16_8 t76;
        GM_ST(void *, (uint8_t *)&t76, (void *)(gm_sehko5bb96s6p));
        GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(4));
        uint8_t t77 = gm_f_starts_with_6vvt01e(t75, t76);
        if (t77) {
            void * t78 = gm_l0;
            void * t79 = gm_l0;
            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t79) + 16));
            uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)4ULL), &r81);
            if (o82) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 334, 9);
            uint64_t t83 = r81;
            GM_ST(uint64_t, (((uint8_t *)t78) + 16), t83);
            {
                gm_ts70rdvc2i1hf t84;
                memset(&t84, 0, sizeof t84);
                GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)3ULL));
                GM_ST(uint8_t, ((uint8_t *)&t84 + 8), ((uint8_t)1));
                gm_t6gp1u1ti95e1 t85;
                GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t85 + 8), t84);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t85);
                goto gm_fdone;
            }
        }
        gm_b16_8 t86 = gm_l3;
        gm_b16_8 t87;
        GM_ST(void *, (uint8_t *)&t87, (void *)(gm_sogehh8t1m7tn));
        GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(5));
        uint8_t t88 = gm_f_starts_with_6vvt01e(t86, t87);
        if (t88) {
            void * t89 = gm_l0;
            void * t90 = gm_l0;
            uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t90) + 16));
            uint64_t r92; bool o93 = __builtin_add_overflow(t91, ((uint64_t)5ULL), &r92);
            if (o93) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 338, 9);
            uint64_t t94 = r92;
            GM_ST(uint64_t, (((uint8_t *)t89) + 16), t94);
            {
                gm_ts70rdvc2i1hf t95;
                memset(&t95, 0, sizeof t95);
                GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)3ULL));
                GM_ST(uint8_t, ((uint8_t *)&t95 + 8), ((uint8_t)0));
                gm_t6gp1u1ti95e1 t96;
                GM_ST(uint8_t, (uint8_t *)&t96 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t96 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t96 + 8), t95);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t96);
                goto gm_fdone;
            }
        }
        {
            {
                uint8_t t97 = gm_l4;
                uint8_t t98 = gm_f_is_digit_2hoggnj(t97);
                if (!t98) {
                    goto gm_lb2;
                }
                gm_b16_8 t99 = gm_l2;
                void * t100 = gm_l0;
                uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)t100) + 16));
                gm_t9805qtonbsag t102 = gm_f_digits_8uosj0u(t99, t101, ((uint64_t)4ULL));
                gm_l16 = t102;
                {
                    {
                        uint8_t t103 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                        if (t103) {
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
                    gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 341, 32);
                }
gm_lb3:;
                uint8_t t104 = gm_l15;
                if (t104) {
                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    void * t107 = gm_l0;
                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)t107) + 16));
                    uint64_t r109; bool o110 = __builtin_add_overflow(t108, ((uint64_t)4ULL), &r109);
                    if (o110) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 341, 74);
                    uint64_t t111 = r109;
                    uint8_t t112 = (t111 < t106);
                    if (t112) {
                        uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)t111 * 1));
                        gm_tqs5p4n2tq19v t114;
                        GM_ST(uint8_t, ((uint8_t *)&t114), t113);
                        ((uint8_t *)&t114)[1] = 1;
                        gm_l17 = t114;
                    } else {
                        gm_tqs5p4n2tq19v t115;
                        memset(&t115, 0, sizeof t115);
                        gm_l17 = t115;
                    }
                    gm_tqs5p4n2tq19v t116 = gm_l17;
                    gm_tqs5p4n2tq19v t117;
                    GM_ST(uint8_t, ((uint8_t *)&t117), ((uint8_t)45ULL));
                    ((uint8_t *)&t117)[1] = 1;
                    uint8_t t118 = (gm_eqb44cb3cf1n(((uint8_t *)&t116), ((uint8_t *)&t117)));
                    gm_l14 = t118;
                } else {
                    gm_l14 = ((uint8_t)0);
                }
                uint8_t t119 = gm_l14;
                if (t119) {
                    gm_l13 = ((uint8_t)1);
                } else {
                    gm_b16_8 t120 = gm_l2;
                    void * t121 = gm_l0;
                    uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)t121) + 16));
                    gm_t9805qtonbsag t123 = gm_f_digits_8uosj0u(t120, t122, ((uint64_t)2ULL));
                    gm_l20 = t123;
                    {
                        {
                            uint8_t t124 = (uint8_t)((((uint8_t *)&gm_l20))[4] != 0);
                            if (t124) {
                                goto gm_lb7;
                            }
                            gm_l19 = ((uint8_t)0);
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            gm_l19 = ((uint8_t)1);
                            goto gm_lb6;
                        }
gm_lb8:;
                        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 341, 97);
                    }
gm_lb6:;
                    uint8_t t125 = gm_l19;
                    if (t125) {
                        void * t126 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        void * t128 = gm_l0;
                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t128) + 16));
                        uint64_t r130; bool o131 = __builtin_add_overflow(t129, ((uint64_t)2ULL), &r130);
                        if (o131) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 341, 139);
                        uint64_t t132 = r130;
                        uint8_t t133 = (t132 < t127);
                        if (t133) {
                            uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)t132 * 1));
                            gm_tqs5p4n2tq19v t135;
                            GM_ST(uint8_t, ((uint8_t *)&t135), t134);
                            ((uint8_t *)&t135)[1] = 1;
                            gm_l21 = t135;
                        } else {
                            gm_tqs5p4n2tq19v t136;
                            memset(&t136, 0, sizeof t136);
                            gm_l21 = t136;
                        }
                        gm_tqs5p4n2tq19v t137 = gm_l21;
                        gm_tqs5p4n2tq19v t138;
                        GM_ST(uint8_t, ((uint8_t *)&t138), ((uint8_t)58ULL));
                        ((uint8_t *)&t138)[1] = 1;
                        uint8_t t139 = (gm_eqb44cb3cf1n(((uint8_t *)&t137), ((uint8_t *)&t138)));
                        gm_l18 = t139;
                    } else {
                        gm_l18 = ((uint8_t)0);
                    }
                    uint8_t t140 = gm_l18;
                    gm_l13 = t140;
                }
                uint8_t t141 = gm_l13;
                if (!t141) {
                    goto gm_lb2;
                }
                {
                    void * t142 = gm_l0;
                    gm_f_datetime_706mitn((void *)&gm_l22, t142);
                }
                uint8_t t143 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                if (t143) {
                } else {
                    gm_tso43fu85qq15 t144 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l22) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t144);
                    goto gm_fdone;
                }
                {
                    gm_ts70rdvc2i1hf t145 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&gm_l22) + 8));
                    gm_t6gp1u1ti95e1 t146;
                    GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t146 + 8), t145);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                    GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t146);
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        uint8_t t147 = gm_l4;
        uint8_t t148 = gm_f_is_digit_2hoggnj(t147);
        if (t148) {
            gm_l26 = ((uint8_t)1);
        } else {
            uint8_t t149 = gm_l4;
            uint8_t t150 = ((t149 == ((uint8_t)43ULL)));
            gm_l26 = t150;
        }
        uint8_t t151 = gm_l26;
        if (t151) {
            gm_l25 = ((uint8_t)1);
        } else {
            uint8_t t152 = gm_l4;
            uint8_t t153 = ((t152 == ((uint8_t)45ULL)));
            gm_l25 = t153;
        }
        uint8_t t154 = gm_l25;
        if (t154) {
            gm_l24 = ((uint8_t)1);
        } else {
            uint8_t t155 = gm_l4;
            uint8_t t156 = ((t155 == ((uint8_t)105ULL)));
            gm_l24 = t156;
        }
        uint8_t t157 = gm_l24;
        if (t157) {
            gm_l23 = ((uint8_t)1);
        } else {
            uint8_t t158 = gm_l4;
            uint8_t t159 = ((t158 == ((uint8_t)110ULL)));
            gm_l23 = t159;
        }
        uint8_t t160 = gm_l23;
        if (t160) {
            {
                void * t161 = gm_l0;
                gm_f_number_d0grir3((void *)&gm_l27, t161);
            }
            uint8_t t162 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
            if (t162) {
            } else {
                gm_tso43fu85qq15 t163 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l27) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t163);
                goto gm_fdone;
            }
            {
                gm_ts70rdvc2i1hf t164 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&gm_l27) + 8));
                gm_t6gp1u1ti95e1 t165;
                GM_ST(uint8_t, (uint8_t *)&t165 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t165 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t165 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t165 + 8), t164);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t165);
                goto gm_fdone;
            }
        }
        void * t166 = gm_l0;
        uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)t166) + 16));
        uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t169 = (t167 >= t168);
        if (t169) {
            gm_l30 = ((uint8_t)1);
        } else {
            uint8_t t170 = gm_l4;
            uint8_t t171 = ((t170 == ((uint8_t)10ULL)));
            gm_l30 = t171;
        }
        uint8_t t172 = gm_l30;
        if (t172) {
            gm_l29 = ((uint8_t)1);
        } else {
            uint8_t t173 = gm_l4;
            uint8_t t174 = ((t173 == ((uint8_t)13ULL)));
            gm_l29 = t174;
        }
        uint8_t t175 = gm_l29;
        if (t175) {
            gm_l28 = ((uint8_t)1);
        } else {
            uint8_t t176 = gm_l4;
            uint8_t t177 = ((t176 == ((uint8_t)35ULL)));
            gm_l28 = t177;
        }
        uint8_t t178 = gm_l28;
        if (t178) {
            void * t179 = gm_l0;
            uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)t179) + 16));
            gm_b16_8 t181;
            GM_ST(void *, (uint8_t *)&t181, (void *)(gm_sf2ds7mbb8r4c));
            GM_ST(uintptr_t, (uint8_t *)&t181 + 8, (uintptr_t)(16));
            gm_tso43fu85qq15 t182;
            gm_f_fail_294e7p8((void *)&t182, t180, t181);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
            ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t182);
            goto gm_fdone;
        }
    }
    {
        void * t183 = gm_l0;
        uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)t183) + 16));
        gm_b16_8 t185;
        GM_ST(void *, (uint8_t *)&t185, (void *)(gm_sje7f0tutf03b));
        GM_ST(uintptr_t, (uint8_t *)&t185 + 8, (uintptr_t)(17));
        gm_tso43fu85qq15 t186;
        gm_f_fail_294e7p8((void *)&t186, t184, t185);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t186);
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
__attribute__((aligned(4))) void gm_f_value_onsf7as_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_value_onsf7as F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    gm_b16_8 gm_l2; /* t */
    gm_b16_8 gm_l3; /* rest */
    uint8_t gm_l4; /* c */
    gm_b16_8 gm_l5; /* s */
    gm_b16_8 gm_l6; /* s */
    GM_STACK_CHECK(&F, 2294u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t77v06s6g9b1l gm_l7;
    gm_t77v06s6g9b1l gm_l8;
    gm_t77v06s6g9b1l gm_l9;
    gm_t77v06s6g9b1l gm_l10;
    gm_t1m3ts3v567f7 gm_l11;
    gm_t1m3ts3v567f7 gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_t9805qtonbsag gm_l16;
    gm_tqs5p4n2tq19v gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    gm_t9805qtonbsag gm_l20;
    gm_tqs5p4n2tq19v gm_l21;
    gm_toptd69a3t78f gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    gm_toptd69a3t78f gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    {
        uint64_t t10 = gm_l1;
        void * t11 = gm_l0;
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 24));
        uint8_t t13 = (t10 >= t12);
        if (t13) {
            void * t14 = gm_l0;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 16));
            gm_tso43fu85qq15 t16;
            GM_ST(uint8_t, (uint8_t *)&t16 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t16 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t16 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t16 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t16 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)1ULL));
            GM_ST(uint64_t, ((uint8_t *)&t16 + 8), t15);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
            ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t16);
            goto gm_fdone;
        }
        void * t17 = gm_l0;
        gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)t17));
        gm_l2 = t18;
        void * t19 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 16));
        uint64_t t23 = (uintptr_t)t22;
        uint64_t t24 = (uintptr_t)t20;
        if (t23 > t24 || t24 > (uintptr_t)t20) gm_trap_slice(t23, t24, t20, gm_srcvn94halp7d1n, 321, 13);
        uint64_t t25 = ((uintptr_t)t20) - (uintptr_t)t22;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t19 + (uintptr_t)t22 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_l3 = t26;
        void * t27 = gm_l0;
        uint8_t t28 = gm_f_peek_rusdqs4(t27);
        gm_l4 = t28;
        uint8_t t29 = gm_l4;
        uint8_t t30 = ((t29 == ((uint8_t)34ULL)));
        if (t30) {
            gm_b16_8 t31 = gm_l3;
            gm_b16_8 t32;
            GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s8rm42n03sfss));
            GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(3));
            uint8_t t33 = gm_f_starts_with_6vvt01e(t31, t32);
            if (t33) {
                void * t34 = gm_l0;
                gm_f_multiline_basic_s97emjb_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t35 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t35) {
                } else {
                    gm_tso43fu85qq15 t36 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l7) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t36);
                    goto gm_fdone;
                }
                gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                gm_l5 = t37;
            } else {
                void * t38 = gm_l0;
                gm_f_basic_string_8csbisp_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                if (t39) {
                } else {
                    gm_tso43fu85qq15 t40 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l8) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t40);
                    goto gm_fdone;
                }
                gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                gm_l5 = t41;
            }
            {
                gm_b16_8 t42 = gm_l5;
                gm_ts70rdvc2i1hf t43;
                GM_ST(uint8_t, (uint8_t *)&t43 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t43 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t43 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t43 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t43 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t43 + 8), t42);
                gm_t6gp1u1ti95e1 t44;
                GM_ST(uint8_t, (uint8_t *)&t44 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t44 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t44 + 8), t43);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t44);
                goto gm_fdone;
            }
        }
        uint8_t t45 = gm_l4;
        uint8_t t46 = ((t45 == ((uint8_t)39ULL)));
        if (t46) {
            gm_b16_8 t47 = gm_l3;
            gm_b16_8 t48;
            GM_ST(void *, (uint8_t *)&t48, (void *)(gm_soakgb2h3g40i));
            GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(3));
            uint8_t t49 = gm_f_starts_with_6vvt01e(t47, t48);
            if (t49) {
                void * t50 = gm_l0;
                gm_f_multiline_literal_3ea80rp_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t51 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                if (t51) {
                } else {
                    gm_tso43fu85qq15 t52 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l9) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t52);
                    goto gm_fdone;
                }
                gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                gm_l6 = t53;
            } else {
                void * t54 = gm_l0;
                gm_f_literal_string_pmdj6a5_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t55 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                if (t55) {
                } else {
                    gm_tso43fu85qq15 t56 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l10) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t56);
                    goto gm_fdone;
                }
                gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                gm_l6 = t57;
            }
            {
                gm_b16_8 t58 = gm_l6;
                gm_ts70rdvc2i1hf t59;
                GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t59 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t59 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t59 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t59 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t59 + 8), t58);
                gm_t6gp1u1ti95e1 t60;
                GM_ST(uint8_t, (uint8_t *)&t60 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t60 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t60 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t60 + 8), t59);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t60);
                goto gm_fdone;
            }
        }
    }
    {
        uint8_t t61 = gm_l4;
        uint8_t t62 = ((t61 == ((uint8_t)91ULL)));
        if (t62) {
            {
                void * t63 = gm_l0;
                uint64_t t64 = gm_l1;
                gm_f_array_47gdgov_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t63, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t65 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
            if (t65) {
            } else {
                gm_tso43fu85qq15 t66 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l11) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t66);
                goto gm_fdone;
            }
            {
                gm_t6gp1u1ti95e1 t67 = GM_LD(gm_t6gp1u1ti95e1, (((uint8_t *)&gm_l11) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t67);
                goto gm_fdone;
            }
        }
        uint8_t t68 = gm_l4;
        uint8_t t69 = ((t68 == ((uint8_t)123ULL)));
        if (t69) {
            {
                void * t70 = gm_l0;
                uint64_t t71 = gm_l1;
                gm_f_inline_table_r26vlcp_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t72 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
            if (t72) {
            } else {
                gm_tso43fu85qq15 t73 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l12) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t73);
                goto gm_fdone;
            }
            {
                gm_t6gp1u1ti95e1 t74 = GM_LD(gm_t6gp1u1ti95e1, (((uint8_t *)&gm_l12) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t74);
                goto gm_fdone;
            }
        }
        gm_b16_8 t75 = gm_l3;
        gm_b16_8 t76;
        GM_ST(void *, (uint8_t *)&t76, (void *)(gm_sehko5bb96s6p));
        GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(4));
        uint8_t t77 = gm_f_starts_with_6vvt01e(t75, t76);
        if (t77) {
            void * t78 = gm_l0;
            void * t79 = gm_l0;
            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t79) + 16));
            uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)4ULL), &r81);
            if (o82) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 334, 9);
            uint64_t t83 = r81;
            GM_ST(uint64_t, (((uint8_t *)t78) + 16), t83);
            {
                gm_ts70rdvc2i1hf t84;
                memset(&t84, 0, sizeof t84);
                GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)3ULL));
                GM_ST(uint8_t, ((uint8_t *)&t84 + 8), ((uint8_t)1));
                gm_t6gp1u1ti95e1 t85;
                GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t85 + 8), t84);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t85);
                goto gm_fdone;
            }
        }
        gm_b16_8 t86 = gm_l3;
        gm_b16_8 t87;
        GM_ST(void *, (uint8_t *)&t87, (void *)(gm_sogehh8t1m7tn));
        GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(5));
        uint8_t t88 = gm_f_starts_with_6vvt01e(t86, t87);
        if (t88) {
            void * t89 = gm_l0;
            void * t90 = gm_l0;
            uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t90) + 16));
            uint64_t r92; bool o93 = __builtin_add_overflow(t91, ((uint64_t)5ULL), &r92);
            if (o93) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 338, 9);
            uint64_t t94 = r92;
            GM_ST(uint64_t, (((uint8_t *)t89) + 16), t94);
            {
                gm_ts70rdvc2i1hf t95;
                memset(&t95, 0, sizeof t95);
                GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)3ULL));
                GM_ST(uint8_t, ((uint8_t *)&t95 + 8), ((uint8_t)0));
                gm_t6gp1u1ti95e1 t96;
                GM_ST(uint8_t, (uint8_t *)&t96 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t96 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t96 + 8), t95);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t96);
                goto gm_fdone;
            }
        }
        {
            {
                uint8_t t97 = gm_l4;
                uint8_t t98 = gm_f_is_digit_2hoggnj(t97);
                if (!t98) {
                    goto gm_lb2;
                }
                gm_b16_8 t99 = gm_l2;
                void * t100 = gm_l0;
                uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)t100) + 16));
                gm_t9805qtonbsag t102 = gm_f_digits_8uosj0u(t99, t101, ((uint64_t)4ULL));
                gm_l16 = t102;
                {
                    {
                        uint8_t t103 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                        if (t103) {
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
                    gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 341, 32);
                }
gm_lb3:;
                uint8_t t104 = gm_l15;
                if (t104) {
                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    void * t107 = gm_l0;
                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)t107) + 16));
                    uint64_t r109; bool o110 = __builtin_add_overflow(t108, ((uint64_t)4ULL), &r109);
                    if (o110) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 341, 74);
                    uint64_t t111 = r109;
                    uint8_t t112 = (t111 < t106);
                    if (t112) {
                        uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)t111 * 1));
                        gm_tqs5p4n2tq19v t114;
                        GM_ST(uint8_t, ((uint8_t *)&t114), t113);
                        ((uint8_t *)&t114)[1] = 1;
                        gm_l17 = t114;
                    } else {
                        gm_tqs5p4n2tq19v t115;
                        memset(&t115, 0, sizeof t115);
                        gm_l17 = t115;
                    }
                    gm_tqs5p4n2tq19v t116 = gm_l17;
                    gm_tqs5p4n2tq19v t117;
                    GM_ST(uint8_t, ((uint8_t *)&t117), ((uint8_t)45ULL));
                    ((uint8_t *)&t117)[1] = 1;
                    uint8_t t118 = (gm_eqb44cb3cf1n(((uint8_t *)&t116), ((uint8_t *)&t117)));
                    gm_l14 = t118;
                } else {
                    gm_l14 = ((uint8_t)0);
                }
                uint8_t t119 = gm_l14;
                if (t119) {
                    gm_l13 = ((uint8_t)1);
                } else {
                    gm_b16_8 t120 = gm_l2;
                    void * t121 = gm_l0;
                    uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)t121) + 16));
                    gm_t9805qtonbsag t123 = gm_f_digits_8uosj0u(t120, t122, ((uint64_t)2ULL));
                    gm_l20 = t123;
                    {
                        {
                            uint8_t t124 = (uint8_t)((((uint8_t *)&gm_l20))[4] != 0);
                            if (t124) {
                                goto gm_lb7;
                            }
                            gm_l19 = ((uint8_t)0);
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            gm_l19 = ((uint8_t)1);
                            goto gm_lb6;
                        }
gm_lb8:;
                        gm_trap("no match arm matched the scrutinee", gm_srcvn94halp7d1n, 341, 97);
                    }
gm_lb6:;
                    uint8_t t125 = gm_l19;
                    if (t125) {
                        void * t126 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        void * t128 = gm_l0;
                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t128) + 16));
                        uint64_t r130; bool o131 = __builtin_add_overflow(t129, ((uint64_t)2ULL), &r130);
                        if (o131) gm_trap("integer overflow in `+`", gm_srcvn94halp7d1n, 341, 139);
                        uint64_t t132 = r130;
                        uint8_t t133 = (t132 < t127);
                        if (t133) {
                            uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)t132 * 1));
                            gm_tqs5p4n2tq19v t135;
                            GM_ST(uint8_t, ((uint8_t *)&t135), t134);
                            ((uint8_t *)&t135)[1] = 1;
                            gm_l21 = t135;
                        } else {
                            gm_tqs5p4n2tq19v t136;
                            memset(&t136, 0, sizeof t136);
                            gm_l21 = t136;
                        }
                        gm_tqs5p4n2tq19v t137 = gm_l21;
                        gm_tqs5p4n2tq19v t138;
                        GM_ST(uint8_t, ((uint8_t *)&t138), ((uint8_t)58ULL));
                        ((uint8_t *)&t138)[1] = 1;
                        uint8_t t139 = (gm_eqb44cb3cf1n(((uint8_t *)&t137), ((uint8_t *)&t138)));
                        gm_l18 = t139;
                    } else {
                        gm_l18 = ((uint8_t)0);
                    }
                    uint8_t t140 = gm_l18;
                    gm_l13 = t140;
                }
                uint8_t t141 = gm_l13;
                if (!t141) {
                    goto gm_lb2;
                }
                {
                    void * t142 = gm_l0;
                    gm_f_datetime_706mitn((void *)&gm_l22, t142);
                }
                uint8_t t143 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                if (t143) {
                } else {
                    gm_tso43fu85qq15 t144 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l22) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                    GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t144);
                    goto gm_fdone;
                }
                {
                    gm_ts70rdvc2i1hf t145 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&gm_l22) + 8));
                    gm_t6gp1u1ti95e1 t146;
                    GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t146 + 8), t145);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                    GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t146);
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        uint8_t t147 = gm_l4;
        uint8_t t148 = gm_f_is_digit_2hoggnj(t147);
        if (t148) {
            gm_l26 = ((uint8_t)1);
        } else {
            uint8_t t149 = gm_l4;
            uint8_t t150 = ((t149 == ((uint8_t)43ULL)));
            gm_l26 = t150;
        }
        uint8_t t151 = gm_l26;
        if (t151) {
            gm_l25 = ((uint8_t)1);
        } else {
            uint8_t t152 = gm_l4;
            uint8_t t153 = ((t152 == ((uint8_t)45ULL)));
            gm_l25 = t153;
        }
        uint8_t t154 = gm_l25;
        if (t154) {
            gm_l24 = ((uint8_t)1);
        } else {
            uint8_t t155 = gm_l4;
            uint8_t t156 = ((t155 == ((uint8_t)105ULL)));
            gm_l24 = t156;
        }
        uint8_t t157 = gm_l24;
        if (t157) {
            gm_l23 = ((uint8_t)1);
        } else {
            uint8_t t158 = gm_l4;
            uint8_t t159 = ((t158 == ((uint8_t)110ULL)));
            gm_l23 = t159;
        }
        uint8_t t160 = gm_l23;
        if (t160) {
            {
                void * t161 = gm_l0;
                gm_f_number_d0grir3((void *)&gm_l27, t161);
            }
            uint8_t t162 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
            if (t162) {
            } else {
                gm_tso43fu85qq15 t163 = GM_LD(gm_tso43fu85qq15, (((uint8_t *)&gm_l27) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
                GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t163);
                goto gm_fdone;
            }
            {
                gm_ts70rdvc2i1hf t164 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&gm_l27) + 8));
                gm_t6gp1u1ti95e1 t165;
                GM_ST(uint8_t, (uint8_t *)&t165 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t165 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t165 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ts70rdvc2i1hf, ((uint8_t *)&t165 + 8), t164);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 0;
                GM_ST(gm_t6gp1u1ti95e1, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t165);
                goto gm_fdone;
            }
        }
        void * t166 = gm_l0;
        uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)t166) + 16));
        uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t169 = (t167 >= t168);
        if (t169) {
            gm_l30 = ((uint8_t)1);
        } else {
            uint8_t t170 = gm_l4;
            uint8_t t171 = ((t170 == ((uint8_t)10ULL)));
            gm_l30 = t171;
        }
        uint8_t t172 = gm_l30;
        if (t172) {
            gm_l29 = ((uint8_t)1);
        } else {
            uint8_t t173 = gm_l4;
            uint8_t t174 = ((t173 == ((uint8_t)13ULL)));
            gm_l29 = t174;
        }
        uint8_t t175 = gm_l29;
        if (t175) {
            gm_l28 = ((uint8_t)1);
        } else {
            uint8_t t176 = gm_l4;
            uint8_t t177 = ((t176 == ((uint8_t)35ULL)));
            gm_l28 = t177;
        }
        uint8_t t178 = gm_l28;
        if (t178) {
            void * t179 = gm_l0;
            uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)t179) + 16));
            gm_b16_8 t181;
            GM_ST(void *, (uint8_t *)&t181, (void *)(gm_sf2ds7mbb8r4c));
            GM_ST(uintptr_t, (uint8_t *)&t181 + 8, (uintptr_t)(16));
            gm_tso43fu85qq15 t182;
            gm_f_fail_294e7p8((void *)&t182, t180, t181);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
            ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
            GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t182);
            goto gm_fdone;
        }
    }
    {
        void * t183 = gm_l0;
        uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)t183) + 16));
        gm_b16_8 t185;
        GM_ST(void *, (uint8_t *)&t185, (void *)(gm_sje7f0tutf03b));
        GM_ST(uintptr_t, (uint8_t *)&t185 + 8, (uintptr_t)(17));
        gm_tso43fu85qq15 t186;
        gm_f_fail_294e7p8((void *)&t186, t184, t185);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 48, 0);
        ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out))[0] = 1;
        GM_ST(gm_tso43fu85qq15, ((uint8_t *)&(*(gm_t1m3ts3v567f7 *)gm_out) + 8), t186);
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
