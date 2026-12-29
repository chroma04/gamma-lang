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
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; uint32_t v1; } f1; } gm_tj2m9dbh1ekv6;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t f2; uint8_t p3[6]; gm_b16_8 f3; void * f4; void * f5; gm_tl874t2atnlh3 f6; uint8_t pe[4]; } gm_t24301fas1b2a;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { void * f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t63o49kghhc9t;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t f2; uint8_t p3[6]; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tf2orqcrphmek;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
_Static_assert(sizeof(gm_tj2m9dbh1ekv6) == 8 && _Alignof(gm_tj2m9dbh1ekv6) == 4 && offsetof(gm_tj2m9dbh1ekv6, f0) == 0 && offsetof(gm_tj2m9dbh1ekv6, f1) == 4, "layout of `IntSuffix`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { gm_b16_8 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tndsf0a4f4lj0;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t24301fas1b2a) == 72 && _Alignof(gm_t24301fas1b2a) == 8 && offsetof(gm_t24301fas1b2a, f0) == 0 && offsetof(gm_t24301fas1b2a, f1) == 16 && offsetof(gm_t24301fas1b2a, f2) == 17 && offsetof(gm_t24301fas1b2a, f3) == 24 && offsetof(gm_t24301fas1b2a, f4) == 40 && offsetof(gm_t24301fas1b2a, f5) == 48 && offsetof(gm_t24301fas1b2a, f6) == 56, "layout of `FieldDecl`");
_Static_assert(sizeof(gm_t63o49kghhc9t) == 24 && _Alignof(gm_t63o49kghhc9t) == 8 && offsetof(gm_t63o49kghhc9t, f0) == 0 && offsetof(gm_t63o49kghhc9t, f1) == 8, "layout of `Spread`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
typedef struct { void * f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t7bjbmukv26e7;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
typedef struct { gm_t08olq97rscn3 f0; gm_b16_8 f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t99vmhfllumbh;
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_b16_8 f0; gm_tv2uf4leil5hq f1; } gm_taiafe1jasg4m;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
typedef struct { gm_tibupt4dmcqai f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; gm_t79rbdv4rafe5 f2; uint8_t f3; uint8_t pe[7]; } gm_tcfiotghd1s5k;
typedef struct { gm_t08olq97rscn3 f0; gm_t79rbdv4rafe5 f1; } gm_tcuumjkg5eni6;
typedef struct { gm_t08olq97rscn3 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tema2sg9jt2g9;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tf2orqcrphmek) == 56 && _Alignof(gm_tf2orqcrphmek) == 8 && offsetof(gm_tf2orqcrphmek, f0) == 0 && offsetof(gm_tf2orqcrphmek, f1) == 16 && offsetof(gm_tf2orqcrphmek, f2) == 17 && offsetof(gm_tf2orqcrphmek, f3) == 24 && offsetof(gm_tf2orqcrphmek, f4) == 32 && offsetof(gm_tf2orqcrphmek, f5) == 40, "layout of `Param`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
typedef struct { uint8_t f0; union { gm_ts6oqppjh0ba3 v0; } f1; } gm_tjsp7bhdn2e8j;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; void * f2; gm_th2lqbo77pvsc f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_tlivgedjs5ps3;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tndsf0a4f4lj0) == 48 && _Alignof(gm_tndsf0a4f4lj0) == 8 && offsetof(gm_tndsf0a4f4lj0, f0) == 0 && offsetof(gm_tndsf0a4f4lj0, f1) == 16 && offsetof(gm_tndsf0a4f4lj0, f2) == 24 && offsetof(gm_tndsf0a4f4lj0, f3) == 32, "layout of `Arm`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tnljbma3s3h16;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tpv68m88f9lcr;
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; } gm_ts686ckv8ehm2;
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_th2lqbo77pvsc v1; } f1; } gm_tvul7d1mdc2eq;
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
typedef struct { gm_t1s75i08qtptd f0; gm_t08olq97rscn3 f1; gm_t79rbdv4rafe5 f2; } gm_t43d6nbdfap6p;
typedef struct { gm_b16_8 f0; gm_tjsp7bhdn2e8j f1; uint8_t p2[5]; void * f2; } gm_t4d1qrgh0vnq1;
typedef struct { gm_tvul7d1mdc2eq f0; uint8_t f1; uint8_t pe[7]; } gm_t4eh5qkgoio6s;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; void * v1; gm_tlcl4u558l6p5 v2; void * v3; void * v4; void * v5; gm_tagc77imt2chm v6; gm_b16_8 v7; } f1; } gm_t672h5ilhuiqu;
typedef struct { gm_t08olq97rscn3 f0; gm_tlivgedjs5ps3 f1; } gm_t70h2c775g4n7;
_Static_assert(sizeof(gm_t7bjbmukv26e7) == 64 && _Alignof(gm_t7bjbmukv26e7) == 8 && offsetof(gm_t7bjbmukv26e7, f0) == 0 && offsetof(gm_t7bjbmukv26e7, f1) == 8 && offsetof(gm_t7bjbmukv26e7, f2) == 24 && offsetof(gm_t7bjbmukv26e7, f3) == 48, "layout of `WhenItems`");
_Static_assert(sizeof(gm_t99vmhfllumbh) == 72 && _Alignof(gm_t99vmhfllumbh) == 8 && offsetof(gm_t99vmhfllumbh, f0) == 0 && offsetof(gm_t99vmhfllumbh, f1) == 32 && offsetof(gm_t99vmhfllumbh, f2) == 48 && offsetof(gm_t99vmhfllumbh, f3) == 56, "layout of `Clause`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_taiafe1jasg4m) == 80 && _Alignof(gm_taiafe1jasg4m) == 8 && offsetof(gm_taiafe1jasg4m, f0) == 0 && offsetof(gm_taiafe1jasg4m, f1) == 16, "layout of `(attrs: []Attribute, binding: Binding)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tcfiotghd1s5k) == 88 && _Alignof(gm_tcfiotghd1s5k) == 8 && offsetof(gm_tcfiotghd1s5k, f0) == 0 && offsetof(gm_tcfiotghd1s5k, f1) == 24 && offsetof(gm_tcfiotghd1s5k, f2) == 40 && offsetof(gm_tcfiotghd1s5k, f3) == 80, "layout of `TestDecl`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tcuumjkg5eni6) == 72 && _Alignof(gm_tcuumjkg5eni6) == 8 && offsetof(gm_tcuumjkg5eni6, f0) == 0 && offsetof(gm_tcuumjkg5eni6, f1) == 32, "layout of `IfBranch`");
_Static_assert(sizeof(gm_tema2sg9jt2g9) == 88 && _Alignof(gm_tema2sg9jt2g9) == 8 && offsetof(gm_tema2sg9jt2g9, f0) == 0 && offsetof(gm_tema2sg9jt2g9, f1) == 32 && offsetof(gm_tema2sg9jt2g9, f2) == 40 && offsetof(gm_tema2sg9jt2g9, f3) == 56 && offsetof(gm_tema2sg9jt2g9, f4) == 64 && offsetof(gm_tema2sg9jt2g9, f5) == 72, "layout of `OpDecl`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t24301fas1b2a v0; gm_t7bjbmukv26e7 v1; } f1; } gm_tfc3oljlofib6;
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tjsp7bhdn2e8j) == 3 && _Alignof(gm_tjsp7bhdn2e8j) == 1 && offsetof(gm_tjsp7bhdn2e8j, f0) == 0 && offsetof(gm_tjsp7bhdn2e8j, f1) == 1, "layout of `AssignOp`");
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tv2uf4leil5hq v0; gm_t7bjbmukv26e7 v1; void * v2; gm_tcfiotghd1s5k v3; void * v4; } f1; } gm_tkoope2qgegd9;
_Static_assert(sizeof(gm_tlivgedjs5ps3) == 72 && _Alignof(gm_tlivgedjs5ps3) == 8 && offsetof(gm_tlivgedjs5ps3, f0) == 0 && offsetof(gm_tlivgedjs5ps3, f1) == 16 && offsetof(gm_tlivgedjs5ps3, f2) == 24 && offsetof(gm_tlivgedjs5ps3, f3) == 32 && offsetof(gm_tlivgedjs5ps3, f4) == 56, "layout of `FnSig`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tnljbma3s3h16 v0; gm_t7bjbmukv26e7 v1; gm_t63o49kghhc9t v2; } f1; } gm_tnc9an6m64suj;
_Static_assert(sizeof(gm_tnljbma3s3h16) == 64 && _Alignof(gm_tnljbma3s3h16) == 8 && offsetof(gm_tnljbma3s3h16, f0) == 0 && offsetof(gm_tnljbma3s3h16, f1) == 32 && offsetof(gm_tnljbma3s3h16, f2) == 40 && offsetof(gm_tnljbma3s3h16, f3) == 48, "layout of `Variant`");
typedef struct { uint64_t f0; gm_tvul7d1mdc2eq f1; } gm_toho9hmgj287v;
_Static_assert(sizeof(gm_tpv68m88f9lcr) == 56 && _Alignof(gm_tpv68m88f9lcr) == 8 && offsetof(gm_tpv68m88f9lcr, f0) == 0 && offsetof(gm_tpv68m88f9lcr, f1) == 32 && offsetof(gm_tpv68m88f9lcr, f2) == 40, "layout of `Constraint`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_ts686ckv8ehm2) == 40 && _Alignof(gm_ts686ckv8ehm2) == 8 && offsetof(gm_ts686ckv8ehm2, f0) == 0 && offsetof(gm_ts686ckv8ehm2, f1) == 32, "layout of `(name: Ident, ty: ^Expr)`");
_Static_assert(sizeof(gm_tvul7d1mdc2eq) == 32 && _Alignof(gm_tvul7d1mdc2eq) == 8 && offsetof(gm_tvul7d1mdc2eq, f0) == 0 && offsetof(gm_tvul7d1mdc2eq, f1) == 8, "layout of `Pick`");
_Static_assert(sizeof(gm_t43d6nbdfap6p) == 112 && _Alignof(gm_t43d6nbdfap6p) == 8 && offsetof(gm_t43d6nbdfap6p, f0) == 0 && offsetof(gm_t43d6nbdfap6p, f1) == 40 && offsetof(gm_t43d6nbdfap6p, f2) == 72, "layout of `WhileStmt`");
_Static_assert(sizeof(gm_t4d1qrgh0vnq1) == 32 && _Alignof(gm_t4d1qrgh0vnq1) == 8 && offsetof(gm_t4d1qrgh0vnq1, f0) == 0 && offsetof(gm_t4d1qrgh0vnq1, f1) == 16 && offsetof(gm_t4d1qrgh0vnq1, f2) == 24, "layout of `(places: []Expr, op: AssignOp, value: ^Expr)`");
_Static_assert(sizeof(gm_t4eh5qkgoio6s) == 40 && _Alignof(gm_t4eh5qkgoio6s) == 8 && offsetof(gm_t4eh5qkgoio6s, f0) == 0 && offsetof(gm_t4eh5qkgoio6s, f1) == 32, "layout of `?Sx`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_t672h5ilhuiqu) == 40 && _Alignof(gm_t672h5ilhuiqu) == 8 && offsetof(gm_t672h5ilhuiqu, f0) == 0 && offsetof(gm_t672h5ilhuiqu, f1) == 8, "layout of `PatternKind`");
_Static_assert(sizeof(gm_t70h2c775g4n7) == 104 && _Alignof(gm_t70h2c775g4n7) == 8 && offsetof(gm_t70h2c775g4n7, f0) == 0 && offsetof(gm_t70h2c775g4n7, f1) == 32, "layout of `(name: Ident, sig: FnSig)`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t672h5ilhuiqu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tchftectkig9o;
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tfc3oljlofib6) == 80 && _Alignof(gm_tfc3oljlofib6) == 8 && offsetof(gm_tfc3oljlofib6, f0) == 0 && offsetof(gm_tfc3oljlofib6, f1) == 8, "layout of `StructMember`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t70h2c775g4n7 v0; gm_ts686ckv8ehm2 v1; } f1; } gm_tg69e9d4krfe7;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tkoope2qgegd9) == 96 && _Alignof(gm_tkoope2qgegd9) == 8 && offsetof(gm_tkoope2qgegd9, f0) == 0 && offsetof(gm_tkoope2qgegd9, f1) == 8, "layout of `ItemKind`");
_Static_assert(sizeof(gm_tnc9an6m64suj) == 72 && _Alignof(gm_tnc9an6m64suj) == 8 && offsetof(gm_tnc9an6m64suj, f0) == 0 && offsetof(gm_tnc9an6m64suj, f1) == 8, "layout of `UnionMember`");
_Static_assert(sizeof(gm_toho9hmgj287v) == 40 && _Alignof(gm_toho9hmgj287v) == 8 && offsetof(gm_toho9hmgj287v, f0) == 0 && offsetof(gm_toho9hmgj287v, f1) == 8, "layout of `(usize, Sx)`");
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; gm_th2lqbo77pvsc f2; gm_b16_8 f3; gm_t9qkh0rsooc8d f4; uint8_t p5[7]; gm_tkoope2qgegd9 f5; } gm_tvpnktv5fo8nl;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { gm_b16_8 f0; gm_tg69e9d4krfe7 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t7rh4gj19r55v;
typedef struct { gm_t1s75i08qtptd f0; gm_tchftectkig9o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tadebv0hfcfqk;
_Static_assert(sizeof(gm_tchftectkig9o) == 64 && _Alignof(gm_tchftectkig9o) == 8 && offsetof(gm_tchftectkig9o, f0) == 0 && offsetof(gm_tchftectkig9o, f1) == 8 && offsetof(gm_tchftectkig9o, f2) == 48, "layout of `Pattern`");
typedef struct { gm_tchftectkig9o f0; void * f1; } gm_tcjm0mtpapvvu;
typedef struct { gm_tchftectkig9o f0; void * f1; void * f2; } gm_te9h6095edflt;
_Static_assert(sizeof(gm_tg69e9d4krfe7) == 112 && _Alignof(gm_tg69e9d4krfe7) == 8 && offsetof(gm_tg69e9d4krfe7, f0) == 0 && offsetof(gm_tg69e9d4krfe7, f1) == 8, "layout of `ForeignMemberKind`");
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_tchftectkig9o f0; void * f1; gm_t9qkh0rsooc8d f2; uint8_t p3[7]; void * f3; } gm_tjq46te6nlq77;
_Static_assert(sizeof(gm_tvpnktv5fo8nl) == 160 && _Alignof(gm_tvpnktv5fo8nl) == 8 && offsetof(gm_tvpnktv5fo8nl, f0) == 0 && offsetof(gm_tvpnktv5fo8nl, f1) == 4 && offsetof(gm_tvpnktv5fo8nl, f2) == 16 && offsetof(gm_tvpnktv5fo8nl, f3) == 40 && offsetof(gm_tvpnktv5fo8nl, f4) == 56 && offsetof(gm_tvpnktv5fo8nl, f5) == 64, "layout of `Item`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { gm_t1s75i08qtptd f0; gm_t5si4verbkncp f1; uint8_t f2; uint8_t pe[7]; } gm_t73fjcitlc1g0;
_Static_assert(sizeof(gm_t7rh4gj19r55v) == 144 && _Alignof(gm_t7rh4gj19r55v) == 8 && offsetof(gm_t7rh4gj19r55v, f0) == 0 && offsetof(gm_t7rh4gj19r55v, f1) == 16 && offsetof(gm_t7rh4gj19r55v, f2) == 128, "layout of `ForeignMember`");
typedef struct { uint64_t f0; gm_t5si4verbkncp f1; } gm_ta74l48cll4ro;
_Static_assert(sizeof(gm_tadebv0hfcfqk) == 120 && _Alignof(gm_tadebv0hfcfqk) == 8 && offsetof(gm_tadebv0hfcfqk, f0) == 0 && offsetof(gm_tadebv0hfcfqk, f1) == 40 && offsetof(gm_tadebv0hfcfqk, f2) == 104, "layout of `PatArg`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_taiafe1jasg4m v0; gm_t4d1qrgh0vnq1 v1; void * v2; gm_tgtub0v94d5u5 v3; void * v4; gm_t43d6nbdfap6p v5; gm_tjq46te6nlq77 v6; gm_te9h6095edflt v7; gm_t79rbdv4rafe5 v8; } f1; } gm_tafvjh6cpln4f;
_Static_assert(sizeof(gm_tcjm0mtpapvvu) == 72 && _Alignof(gm_tcjm0mtpapvvu) == 8 && offsetof(gm_tcjm0mtpapvvu, f0) == 0 && offsetof(gm_tcjm0mtpapvvu, f1) == 64, "layout of `(pat: Pattern, value: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcjm0mtpapvvu v0; void * v1; } f1; } gm_tdbtfpmsagqs6;
_Static_assert(sizeof(gm_te9h6095edflt) == 80 && _Alignof(gm_te9h6095edflt) == 8 && offsetof(gm_te9h6095edflt, f0) == 0 && offsetof(gm_te9h6095edflt, f1) == 64 && offsetof(gm_te9h6095edflt, f2) == 72, "layout of `(pat: Pattern, value: ^Expr, fallback: ^Expr)`");
_Static_assert(sizeof(gm_tjq46te6nlq77) == 88 && _Alignof(gm_tjq46te6nlq77) == 8 && offsetof(gm_tjq46te6nlq77, f0) == 0 && offsetof(gm_tjq46te6nlq77, f1) == 64 && offsetof(gm_tjq46te6nlq77, f2) == 72 && offsetof(gm_tjq46te6nlq77, f3) == 80, "layout of `PatBinding`");
typedef struct { gm_t08olq97rscn3 f0; gm_t5si4verbkncp f1; } gm_tjtk8h3nu7tan;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tafvjh6cpln4f f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t3u9fpb8pe342;
_Static_assert(sizeof(gm_t73fjcitlc1g0) == 144 && _Alignof(gm_t73fjcitlc1g0) == 8 && offsetof(gm_t73fjcitlc1g0, f0) == 0 && offsetof(gm_t73fjcitlc1g0, f1) == 40 && offsetof(gm_t73fjcitlc1g0, f2) == 136, "layout of `TupleElem`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tjtk8h3nu7tan v1; gm_t5si4verbkncp v2; } f1; } gm_t7gks08e82ne4;
_Static_assert(sizeof(gm_ta74l48cll4ro) == 104 && _Alignof(gm_ta74l48cll4ro) == 8 && offsetof(gm_ta74l48cll4ro, f0) == 0 && offsetof(gm_ta74l48cll4ro, f1) == 8, "layout of `(usize, Expr)`");
_Static_assert(sizeof(gm_tafvjh6cpln4f) == 120 && _Alignof(gm_tafvjh6cpln4f) == 8 && offsetof(gm_tafvjh6cpln4f, f0) == 0 && offsetof(gm_tafvjh6cpln4f, f1) == 8, "layout of `StmtKind`");
_Static_assert(sizeof(gm_tdbtfpmsagqs6) == 80 && _Alignof(gm_tdbtfpmsagqs6) == 8 && offsetof(gm_tdbtfpmsagqs6, f0) == 0 && offsetof(gm_tdbtfpmsagqs6, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tjtk8h3nu7tan) == 128 && _Alignof(gm_tjtk8h3nu7tan) == 8 && offsetof(gm_tjtk8h3nu7tan, f0) == 0 && offsetof(gm_tjtk8h3nu7tan, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_t3u9fpb8pe342) == 144 && _Alignof(gm_t3u9fpb8pe342) == 8 && offsetof(gm_t3u9fpb8pe342, f0) == 0 && offsetof(gm_t3u9fpb8pe342, f1) == 8 && offsetof(gm_t3u9fpb8pe342, f2) == 128, "layout of `Stmt`");
_Static_assert(sizeof(gm_t7gks08e82ne4) == 136 && _Alignof(gm_t7gks08e82ne4) == 8 && offsetof(gm_t7gks08e82ne4, f0) == 0 && offsetof(gm_t7gks08e82ne4, f1) == 8, "layout of `ArgKind`");
typedef struct { gm_t7gks08e82ne4 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tghiimnea794m;
_Static_assert(sizeof(gm_tghiimnea794m) == 152 && _Alignof(gm_tghiimnea794m) == 8 && offsetof(gm_tghiimnea794m, f0) == 0 && offsetof(gm_tghiimnea794m, f1) == 136, "layout of `Arg`");
struct gm_fr_assign_op_name_8crhefq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_atom_of_bytes_dj32elq {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_binop_name_1d6k17q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_bits_lr3of4i {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint64_t ret;
};
struct gm_fr_bnode_hu9fd4q {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* rest */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_const_type_o8v21gi {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* v */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_dump_arg_9iv8pdv {
    gm_frame h;
    gm_t5si4verbkncp l1; /* e */
    gm_t5si4verbkncp l3; /* e */
    gm_t5si4verbkncp l4; /* e */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_arm_8jsad7u {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* pats */
    gm_tchftectkig9o l4; /* p */
    gm_trqfvmjtt4sij l5; /* v */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_attr_qdd7k06 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_trqfvmjtt4sij l3; /* xs */
    gm_t5si4verbkncp l6; /* e */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_binding_b27qkdk {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_trqfvmjtt4sij l2; /* ns */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_block_5utjqg0 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_t3u9fpb8pe342 l4; /* s */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_clause_kje51q9 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* params */
    gm_trqfvmjtt4sij l5; /* v */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_cond_cu0s815 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tdbtfpmsagqs6 l4; /* part */
    gm_tchftectkig9o l5; /* pat */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_constraints_68aa75n {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tpv68m88f9lcr l4; /* c */
    gm_t4eh5qkgoio6s ret;
};
struct gm_fr_dump_effect_lit_4vqnm1n {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tema2sg9jt2g9 l5; /* op */
    gm_trqfvmjtt4sij l7; /* ov */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_effects_4fqcm0g {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_t5si4verbkncp l4; /* e */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_expr_l3bbdps {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_trqfvmjtt4sij l7; /* text */
    gm_t73fjcitlc1g0 l18; /* t */
    gm_tjmgfr376jbv2 l24; /* x */
    gm_tghiimnea794m l35; /* a */
    gm_t99vmhfllumbh l68; /* c */
    gm_t7rh4gj19r55v l73; /* m */
    gm_tndsf0a4f4lj0 l78; /* a */
    gm_trqfvmjtt4sij l81; /* hs */
    gm_t5si4verbkncp l85; /* h */
    gm_trqfvmjtt4sij l87; /* es */
    gm_t5si4verbkncp l90; /* x */
    gm_trqfvmjtt4sij l94; /* ps */
    gm_tchftectkig9o l97; /* p */
    gm_t79rbdv4rafe5 l98; /* b */
    gm_tchr52g0ema53 l100; /* b */
    gm_tet9guhev5r4u l106; /* i */
    gm_trqfvmjtt4sij l108; /* items */
    gm_tghiimnea794m l111; /* a */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_file_cno3fos {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* items */
    gm_tvpnktv5fo8nl l5; /* item */
    gm_b0_1 ret;
};
struct gm_fr_dump_fn_lit_tchlprc {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* tail */
    gm_t79rbdv4rafe5 l3; /* b */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_fn_sig_4ip3qer {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* tail */
    gm_trqfvmjtt4sij l3; /* v */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_foreign_member_vrht12f {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tlivgedjs5ps3 l3; /* sig */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_handler_decl_htmrmsf {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_t99vmhfllumbh l6; /* c */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_if_3qo5nul {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tcuumjkg5eni6 l4; /* b */
    gm_trqfvmjtt4sij l5; /* bv */
    gm_t79rbdv4rafe5 l6; /* b */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_item_bs3lq5m {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tv2uf4leil5hq l4; /* b */
    gm_t7bjbmukv26e7 l5; /* w */
    gm_tcfiotghd1s5k l7; /* t */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_items_atcioo9 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* v */
    gm_tvpnktv5fo8nl l5; /* item */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_param_kr39os0 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* ns */
    gm_trqfvmjtt4sij l5; /* v */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_params_vfgaabj {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tf2orqcrphmek l4; /* p */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_pat_arg_ai8l7kq {
    gm_frame h;
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_pattern_q6u5c24 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_trqfvmjtt4sij l12; /* items */
    gm_tadebv0hfcfqk l15; /* a */
    gm_tadebv0hfcfqk l19; /* a */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_stmt_tfqg5dm {
    gm_frame h;
    gm_tv2uf4leil5hq l2; /* binding */
    gm_trqfvmjtt4sij l3; /* v */
    gm_trqfvmjtt4sij l7; /* ps */
    gm_t5si4verbkncp l10; /* p */
    gm_trqfvmjtt4sij l11; /* v */
    gm_t43d6nbdfap6p l16; /* w */
    gm_trqfvmjtt4sij l17; /* v */
    gm_tjq46te6nlq77 l19; /* b */
    gm_trqfvmjtt4sij l20; /* v */
    gm_tchftectkig9o l22; /* pat */
    gm_trqfvmjtt4sij l25; /* v */
    gm_t79rbdv4rafe5 l26; /* b */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_struct_lit_n9dqlnm {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tfc3oljlofib6 l6; /* m */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_struct_member_q034tdn {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_t24301fas1b2a l2; /* f */
    gm_trqfvmjtt4sij l4; /* ns */
    gm_t7bjbmukv26e7 l9; /* w */
    gm_trqfvmjtt4sij l10; /* th */
    gm_tfc3oljlofib6 l13; /* x */
    gm_trqfvmjtt4sij l15; /* el */
    gm_tfc3oljlofib6 l18; /* x */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_tuple_elem_bul8rgi {
    gm_frame h;
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_union_lit_leu6qp2 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tnc9an6m64suj l7; /* m */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_union_member_4lopa45 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tnljbma3s3h16 l2; /* var */
    gm_t7bjbmukv26e7 l6; /* w */
    gm_trqfvmjtt4sij l7; /* th */
    gm_tnc9an6m64suj l10; /* x */
    gm_trqfvmjtt4sij l12; /* el */
    gm_tnc9an6m64suj l15; /* x */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_when_items_16tgm3i {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_dump_when_stmt_hdq14ev {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* v */
    gm_t79rbdv4rafe5 l2; /* b */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_empty_slice_bjhhdfn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_i72a9oi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fits_mco2o3v {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_flat_hstd39j {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_float_suffix_7g3bh9c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_32n178h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c0h6o29 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ii9pvls {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s4n90cc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_ident_sx_kd0v352 {
    gm_frame h;
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_is_integer_ab2ohk2 {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    uint8_t ret;
};
struct gm_fr_list_ccsq5cl {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_make_list_cicccjr {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* rest */
    gm_trqfvmjtt4sij l3; /* items */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_node1_gpsjtpc {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* rest */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_node2_b4qpqat {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* rest */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_node_dm1r8dn {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* rest */
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_push_attrs_a5l439c {
    gm_frame h;
    gm_tkacitepg5fk0 l4; /* a */
    gm_b0_1 ret;
};
struct gm_fr_push_mjiecfq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_q1n4vfn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_render_7k3fqtk {
    gm_frame h;
    gm_trqfvmjtt4sij l13; /* text */
    gm_b0_1 ret;
};
struct gm_fr_str_lit_a2k13t3 {
    gm_frame h;
    gm_tvul7d1mdc2eq ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_unop_name_j99tcv9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_visibility_u2ipb12 {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_write_decimal_ke367ab {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_b0_1 ret;
};
struct gm_fr_write_v26t591 {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    gm_b0_1 ret;
};
__attribute__((aligned(4))) gm_b16_8 gm_f_assign_op_name_8crhefq(void *env, gm_node *cx, gm_node *inst, gm_tjsp7bhdn2e8j a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_assign_op_name_8crhefq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tjsp7bhdn2e8j a0);
inline __attribute__((aligned(4))) void gm_f_atom_of_bytes_dj32elq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_atom_of_bytes_dj32elq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_binop_name_1d6k17q(gm_ts6oqppjh0ba3 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_binop_text_0ljfc0r(gm_ts6oqppjh0ba3 a0);
__attribute__((aligned(4))) uint64_t gm_f_bit_len_d9k8v6t(const void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0);
inline __attribute__((aligned(4))) void gm_f_bnode_hu9fd4q(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_bnode_hu9fd4q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) uint64_t gm_f_char_count_76unqru(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_const_type_o8v21gi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_const_type_o8v21gi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_dump_arg_9iv8pdv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_arg_9iv8pdv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_arm_8jsad7u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_arm_8jsad7u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_attr_qdd7k06(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_attr_qdd7k06_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_binding_b27qkdk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_binding_b27qkdk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_block_5utjqg0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_block_5utjqg0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_clause_kje51q9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_clause_kje51q9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_cond_cu0s815(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_cond_cu0s815_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_constraints_68aa75n(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dump_constraints_68aa75n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dump_effect_lit_4vqnm1n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_effect_lit_4vqnm1n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_effects_4fqcm0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dump_effects_4fqcm0g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dump_expr_l3bbdps(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_expr_l3bbdps_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_dump_file_cno3fos(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_dump_file_cno3fos_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_dump_fn_lit_tchlprc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_fn_lit_tchlprc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_fn_sig_4ip3qer(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_dump_fn_sig_4ip3qer_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_dump_foreign_member_vrht12f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_foreign_member_vrht12f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_handler_decl_htmrmsf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_handler_decl_htmrmsf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_if_3qo5nul(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_if_3qo5nul_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_item_bs3lq5m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_item_bs3lq5m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_items_atcioo9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_dump_items_atcioo9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_dump_param_kr39os0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_param_kr39os0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_params_vfgaabj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dump_params_vfgaabj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dump_pat_arg_ai8l7kq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_pat_arg_ai8l7kq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_pattern_q6u5c24(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_pattern_q6u5c24_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_stmt_tfqg5dm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_stmt_tfqg5dm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_struct_lit_n9dqlnm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_struct_lit_n9dqlnm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_struct_member_q034tdn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_struct_member_q034tdn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_tuple_elem_bul8rgi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_tuple_elem_bul8rgi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_union_lit_leu6qp2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_union_lit_leu6qp2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_union_member_4lopa45(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_union_member_4lopa45_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_when_items_16tgm3i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_when_items_16tgm3i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_when_stmt_hdq14ev(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_dump_when_stmt_hdq14ev_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_bjhhdfn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_escape_bytes_25mo226(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_escape_bytes_25mo226_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_i72a9oi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_i72a9oi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_fits_mco2o3v(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_flat_hstd39j(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_flat_hstd39j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_float_suffix_7g3bh9c(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0h6o29(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0h6o29_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ii9pvls(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ii9pvls_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s4n90cc(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s4n90cc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) void gm_f_ident_sx_kd0v352(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_tvul7d1mdc2eq gm_f_ident_sx_kd0v352_c(gm_t08olq97rscn3 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_ab2ohk2(const void * a0);
inline __attribute__((aligned(4))) void gm_f_list_ccsq5cl(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ccsq5cl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_make_list_cicccjr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_make_list_cicccjr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, uint8_t a2);
inline __attribute__((aligned(4))) void gm_f_node1_gpsjtpc(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_node1_gpsjtpc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) void gm_f_node2_b4qpqat(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_node2_b4qpqat_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, const void * a2);
inline __attribute__((aligned(4))) void gm_f_node_dm1r8dn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_node_dm1r8dn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_attrs_a5l439c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_attrs_a5l439c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mjiecfq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mjiecfq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q1n4vfn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q1n4vfn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_7k3fqtk(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_7k3fqtk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_str_lit_a2k13t3(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_str_lit_a2k13t3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_unop_name_j99tcv9(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) void gm_f_visibility_u2ipb12(void *gm_out, gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_visibility_u2ipb12_c(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_v26t591(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_v26t591_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
extern const uint8_t gm_s0gu0jo9fq1ca[11];
extern const uint8_t gm_s0i3i86nphpsh[6];
extern const uint8_t gm_s0jho24omhfui[7];
extern const uint8_t gm_s0l81imssm78p[7];
extern const uint8_t gm_s0mm4r75od12l[7];
extern const uint8_t gm_s11b339fv56g1[13];
extern const uint8_t gm_s167ok8osvuve[11];
extern const uint8_t gm_s19ndlkgdtviu[6];
extern const uint8_t gm_s1jboc8lkvac0[6];
extern const uint8_t gm_s1k3lfare8sei[4];
extern const uint8_t gm_s1m38bo3naic1[8];
extern const uint8_t gm_s20t5qopq8n9u[5];
extern const uint8_t gm_s252dj7ek002d[8];
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_s277jq8ulrihr[7];
extern const uint8_t gm_s283bs8hsleb3[9];
extern const uint8_t gm_s2f5ea3l0ep8h[9];
extern const uint8_t gm_s3bakerohlr2a[3];
extern const uint8_t gm_s3brj349ts8fs[9];
extern const uint8_t gm_s3ia9jm7npe6t[10];
extern const uint8_t gm_s3r7cg0hbrkdg[17];
extern const uint8_t gm_s3s50a53ci7rk[7];
extern const uint8_t gm_s3t7gv740qicd[10];
extern const uint8_t gm_s420tm9ua7ggg[4];
extern const uint8_t gm_s4cess8gum6i7[6];
extern const uint8_t gm_s4dis7c905evg[10];
extern const uint8_t gm_s4fd35uidvgkn[4];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s579fb7l5l6df[3];
extern const uint8_t gm_s5dbqnns2epkg[6];
extern const uint8_t gm_s5qkai093c1q0[6];
extern const uint8_t gm_s5rv6umk4akl0[6];
extern const uint8_t gm_s66uvortgrtsg[4];
extern const uint8_t gm_s688e8m4pgcda[6];
extern const uint8_t gm_s6groq37ram3h[6];
extern const uint8_t gm_s6pilvbjelm5p[4];
extern const uint8_t gm_s76ud0alkjfse[4];
extern const uint8_t gm_s79a8ngj68lbf[5];
extern const uint8_t gm_s79s3h98matgr[6];
extern const uint8_t gm_s7dkbj8tvt9e3[7];
extern const uint8_t gm_s7ntlu0vonte9[12];
extern const uint8_t gm_s7oshd2r65q05[8];
extern const uint8_t gm_s7s32h358ordg[6];
extern const uint8_t gm_s80ddhqa1o9i9[7];
extern const uint8_t gm_s8aj3oag1l1u0[14];
extern const uint8_t gm_s8av3ru5o85v4[6];
extern const uint8_t gm_s8e72gdumihb1[7];
extern const uint8_t gm_s8m5q4i8uoe5j[6];
extern const uint8_t gm_s8p1h96ji9kh0[6];
extern const uint8_t gm_s8rsdirj4dmun[4];
extern const uint8_t gm_s929lennfd3g6[5];
extern const uint8_t gm_s9es2tos1bhfp[5];
extern const uint8_t gm_s9r64t1166q1f[5];
extern const uint8_t gm_sa26g0ksgdkma[10];
extern const uint8_t gm_samlp70hmirme[3];
extern const uint8_t gm_saufuk3rs2i2m[15];
extern const uint8_t gm_sb88rajuutaep[4];
extern const uint8_t gm_sbiv3c5qa6ipi[6];
extern const uint8_t gm_sc49g68j2cekh[7];
extern const uint8_t gm_scc8p0a9eachg[4];
extern const uint8_t gm_scqusp7lgvp02[4];
extern const uint8_t gm_scvhpklutvpjg[4];
extern const uint8_t gm_sd4qrpv3lpilp[4];
extern const uint8_t gm_sd9regb2pbgv1[8];
extern const uint8_t gm_sdl8mgtvebfcs[3];
extern const uint8_t gm_se31bb9e7icn2[11];
extern const uint8_t gm_seb76g152eseg[4];
extern const uint8_t gm_sehko5bb96s6p[5];
extern const uint8_t gm_ser8ip7vtbv6c[9];
extern const uint8_t gm_ses9qtp6kdd22[8];
extern const uint8_t gm_sf3ii7gekd9ll[13];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfkmkcagsnqnb[7];
extern const uint8_t gm_sg1h22ve4uqmq[4];
extern const uint8_t gm_sg3kpa3h16no3[7];
extern const uint8_t gm_sgbumttiou4de[8];
extern const uint8_t gm_sgf1euukkdve3[14];
extern const uint8_t gm_sgmcjv273u32m[11];
extern const uint8_t gm_sgs4qi36v3o5v[8];
extern const uint8_t gm_sh0j2ggs1vvoa[2];
extern const uint8_t gm_sh4e4kqha06b3[7];
extern const uint8_t gm_sh4niqnmh73co[6];
extern const uint8_t gm_shhr1hlq1ethc[4];
extern const uint8_t gm_shmknkannurll[5];
extern const uint8_t gm_shnig5tqtdedi[4];
extern const uint8_t gm_shofa8pdml9fb[13];
extern const uint8_t gm_shs3nem6t7u8g[4];
extern const uint8_t gm_sic5vsema0r36[8];
extern const uint8_t gm_sj0a5a8ppusus[9];
extern const uint8_t gm_sjjc564tiep5s[13];
extern const uint8_t gm_sjkj5g78lejrj[4];
extern const uint8_t gm_sjnl36ocas0o1[11];
extern const uint8_t gm_sjqs7q3ostqbm[4];
extern const uint8_t gm_sk5s72mtujop8[5];
extern const uint8_t gm_sk83con0mdsfe[6];
extern const uint8_t gm_skissj10nclhr[6];
extern const uint8_t gm_sl4ns6hobicht[6];
extern const uint8_t gm_sl55obh2ok05j[4];
extern const uint8_t gm_sl5jkfh6104lp[5];
extern const uint8_t gm_sl9nvct67or45[3];
extern const uint8_t gm_sllcm1pqagh28[6];
extern const uint8_t gm_sltau19rt9o73[8];
extern const uint8_t gm_sm56lhobvb6g5[6];
extern const uint8_t gm_sm8obe455p2d9[3];
extern const uint8_t gm_sm8si2u0a1u17[5];
extern const uint8_t gm_sm9e81djuncnu[4];
extern const uint8_t gm_sm9i8cvoma5i7[8];
extern const uint8_t gm_smedhknhdrf46[11];
extern const uint8_t gm_smglbbtmdmip2[6];
extern const uint8_t gm_smimi08sfrg0n[5];
extern const uint8_t gm_smu48daue2qai[6];
extern const uint8_t gm_sn581p3lbgrjg[9];
extern const uint8_t gm_sn6sqlran7h3r[7];
extern const uint8_t gm_snas2pfnujj1i[15];
extern const uint8_t gm_snftglmif3ta2[11];
extern const uint8_t gm_snjfcgsh0d3ob[12];
extern const uint8_t gm_so0ilvhoi1hom[5];
extern const uint8_t gm_so8qnkabacf8o[5];
extern const uint8_t gm_sobcm12sogdng[5];
extern const uint8_t gm_sofbtko7t8taa[5];
extern const uint8_t gm_sogehh8t1m7tn[6];
extern const uint8_t gm_soi4hbchhjloe[4];
extern const uint8_t gm_spbv5h8c0ukao[5];
extern const uint8_t gm_spj9t9b8lqlpp[8];
extern const uint8_t gm_spl4qnmq2arsc[13];
extern const uint8_t gm_sqbhgmmp8kn4m[3];
extern const uint8_t gm_sqflguscq1uc5[6];
extern const uint8_t gm_sqpev88g6capg[9];
extern const uint8_t gm_sqqajgod2bb4o[4];
extern const uint8_t gm_sqrfl54mgc34i[8];
extern const uint8_t gm_squ5nrnqo0b0l[6];
extern const uint8_t gm_squedv51820an[5];
extern const uint8_t gm_sr31o7m0aohvd[9];
extern const uint8_t gm_sr899mamktpvo[7];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srck6bk8q21r07v[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srfagufvviad7[6];
extern const uint8_t gm_srj7urnaf6a1u[9];
extern const uint8_t gm_srltb43nuabaq[5];
extern const uint8_t gm_srq9bjb7d7qo7[15];
extern const uint8_t gm_srri8c6al1v1g[5];
extern const uint8_t gm_ss496b65r9omj[6];
extern const uint8_t gm_ssbg0bg772d67[5];
extern const uint8_t gm_sskduiq2hlj37[3];
extern const uint8_t gm_ssqg2h6hrn099[9];
extern const uint8_t gm_stugmrojdno85[6];
extern const uint8_t gm_su137hja0ebcd[6];
extern const uint8_t gm_suctgno4l10a5[9];
extern const uint8_t gm_sugq7dl55ocon[7];
extern const uint8_t gm_sukutl224cgkm[8];
extern const uint8_t gm_sup2jn5hml593[6];
extern const uint8_t gm_sv0fbf330lmcd[8];
extern const uint8_t gm_svqdrhms9i231[7];
extern const uint8_t gm_svvuql4te1jp4[9];
extern const gm_tmpl gm_tpl3melp777ubs8;
extern const gm_tmpl gm_tpli0tmonaamd45;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplr35nagqnpmad;
inline __attribute__((aligned(4))) void gm_f_atom_of_bytes_dj32elq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_atom_of_bytes_dj32elq F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    gm_b16_8 t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t5 = gm_f_escape_bytes_25mo226((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t7);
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
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits_lr3of4i F;
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_bit_len_d9k8v6t(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    uint64_t t3 = (uint64_t)t2;
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_bnode_hu9fd4q(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_bnode_hu9fd4q F;
    gm_b16_8 gm_l0; /* head */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_b16_8 t2 = gm_l0;
    gm_trqfvmjtt4sij t3 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
    gm_f_make_list_cicccjr((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t2, &t3, ((uint8_t)1));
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
inline __attribute__((aligned(4))) void gm_f_bnode_hu9fd4q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_bnode_hu9fd4q F;
    gm_b16_8 gm_l0; /* head */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_b16_8 t2 = gm_l0;
    gm_trqfvmjtt4sij t3 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
    gm_f_make_list_cicccjr_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t2, &t3, ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_bjhhdfn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_bjhhdfn F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_i72a9oi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_i72a9oi F;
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
        gm_b0_1 t16 = gm_f_regrow_q1n4vfn((void *)NULL, cx, NULL, t13, t14, t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_i72a9oi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_i72a9oi F;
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
        gm_b0_1 t16 = gm_f_regrow_q1n4vfn_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_32n178h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_32n178h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0h6o29(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_c0h6o29 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scqusp7lgvp02));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplr35nagqnpmad), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0h6o29_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_c0h6o29 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scqusp7lgvp02));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplr35nagqnpmad), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ii9pvls(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ii9pvls F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl55obh2ok05j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3melp777ubs8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ii9pvls_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ii9pvls F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl55obh2ok05j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3melp777ubs8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s4n90cc(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_s4n90cc F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd4qrpv3lpilp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli0tmonaamd45), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s4n90cc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_s4n90cc F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd4qrpv3lpilp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli0tmonaamd45), t3);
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
inline __attribute__((aligned(4))) void gm_f_ident_sx_kd0v352(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ident_sx_kd0v352 F;
    gm_t08olq97rscn3 gm_l0; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = GM_LD(gm_b16_8, ((uint8_t *)a0));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)0ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t2);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_ab2ohk2(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_integer_ab2ohk2 F;
    GM_STACK_CHECK_SHALLOW(&F, 11u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)));
    uint8_t t3 = ((t2 == ((uint64_t)1ULL)));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_ccsq5cl(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ccsq5cl F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_bjhhdfn();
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
inline __attribute__((aligned(4))) void gm_f_list_ccsq5cl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ccsq5cl F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_bjhhdfn();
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
inline __attribute__((aligned(4))) void gm_f_node1_gpsjtpc(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_node1_gpsjtpc F;
    gm_b16_8 gm_l0; /* head */
    gm_tvul7d1mdc2eq gm_l1; /* x */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ccsq5cl((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t3, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t5 = gm_l0;
        gm_trqfvmjtt4sij t6 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t5, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_node1_gpsjtpc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_node1_gpsjtpc F;
    gm_b16_8 gm_l0; /* head */
    gm_tvul7d1mdc2eq gm_l1; /* x */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t5 = gm_l0;
        gm_trqfvmjtt4sij t6 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_node_dm1r8dn_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t5, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_node_dm1r8dn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_node_dm1r8dn F;
    gm_b16_8 gm_l0; /* head */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_b16_8 t2 = gm_l0;
    gm_trqfvmjtt4sij t3 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
    gm_f_make_list_cicccjr((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t2, &t3, ((uint8_t)0));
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
inline __attribute__((aligned(4))) void gm_f_node_dm1r8dn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_node_dm1r8dn F;
    gm_b16_8 gm_l0; /* head */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_b16_8 t2 = gm_l0;
    gm_trqfvmjtt4sij t3 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
    gm_f_make_list_cicccjr_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t2, &t3, ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mjiecfq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_mjiecfq F;
    void * gm_l0; /* l */
    gm_tvul7d1mdc2eq gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_bjhhdfn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_q1n4vfn((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mjiecfq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_mjiecfq F;
    void * gm_l0; /* l */
    gm_tvul7d1mdc2eq gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_bjhhdfn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_q1n4vfn_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q1n4vfn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_q1n4vfn F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q1n4vfn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_q1n4vfn F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_decimal_8bshn5b F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t6 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_decimal_8bshn5b F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t6 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_decimal_ke367ab F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    void * t2 = gm_l1;
    gm_b0_1 t3 = gm_f_write_oagjfvs((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t2, ((uint32_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_decimal_ke367ab F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    void * t2 = gm_l1;
    gm_b0_1 t3 = gm_f_write_oagjfvs_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t2, ((uint32_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_v26t591(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_v26t591 F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 33u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        void * t2 = gm_l1;
        gm_b0_1 t3 = gm_f_write_decimal_ke367ab((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)), t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint8_t t4 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
        if (t4) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    void * t5 = gm_l1;
    gm_b0_1 t6 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t5, ((uint8_t)47ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t7 = gm_l1;
        gm_b0_1 t8 = gm_f_write_decimal_ke367ab((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l0) + 48)), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_v26t591_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_v26t591 F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 33u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        void * t2 = gm_l1;
        gm_b0_1 t3 = gm_f_write_decimal_ke367ab_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)), t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint8_t t4 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
        if (t4) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    void * t5 = gm_l1;
    gm_b0_1 t6 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t5, ((uint8_t)47ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t7 = gm_l1;
        gm_b0_1 t8 = gm_f_write_decimal_ke367ab_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l0) + 48)), t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_assign_op_name_8crhefq(void *env, gm_node *cx, gm_node *inst, gm_tjsp7bhdn2e8j a0) {
    struct gm_fr_assign_op_name_8crhefq F;
    gm_tjsp7bhdn2e8j gm_l0; /* op */
    gm_ts6oqppjh0ba3 gm_l1; /* b */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l2;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7;
            GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sh0j2ggs1vvoa));
            GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(1));
            gm_l2 = t7;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)1ULL));
            if (!t9) {
                goto gm_lb3;
            }
            gm_ts6oqppjh0ba3 t10 = GM_LD(gm_ts6oqppjh0ba3, (((uint8_t *)&gm_l0) + 1));
            gm_l1 = t10;
            gm_ts6oqppjh0ba3 t11 = gm_l1;
            gm_b16_8 t12 = gm_f_binop_text_0ljfc0r(t11);
            gm_tnpifv20irnph t13;
            GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
            gm_b16_8 t14 = gm_f_format_ii9pvls((void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
            gm_l2 = t15;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 171, 61);
    }
gm_lb1:;
    gm_b16_8 t16 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_assign_op_name_8crhefq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tjsp7bhdn2e8j a0) {
    struct gm_fr_assign_op_name_8crhefq F;
    gm_tjsp7bhdn2e8j gm_l0; /* op */
    gm_ts6oqppjh0ba3 gm_l1; /* b */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l2;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7;
            GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sh0j2ggs1vvoa));
            GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(1));
            gm_l2 = t7;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)1ULL));
            if (!t9) {
                goto gm_lb3;
            }
            gm_ts6oqppjh0ba3 t10 = GM_LD(gm_ts6oqppjh0ba3, (((uint8_t *)&gm_l0) + 1));
            gm_l1 = t10;
            gm_ts6oqppjh0ba3 t11 = gm_l1;
            gm_b16_8 t12 = gm_f_binop_text_0ljfc0r(t11);
            gm_tnpifv20irnph t13;
            GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
            gm_b16_8 t14 = gm_f_format_ii9pvls_sso7d0d((void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
            gm_l2 = t15;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 171, 61);
    }
gm_lb1:;
    gm_b16_8 t16 = gm_l2;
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
extern __attribute__((aligned(4))) void gm_f_atom_of_bytes_dj32elq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_atom_of_bytes_dj32elq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_atom_of_bytes_dj32elq F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    gm_b16_8 t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t5 = gm_f_escape_bytes_25mo226_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_binop_name_1d6k17q(gm_ts6oqppjh0ba3 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_binop_name_1d6k17q F;
    gm_ts6oqppjh0ba3 gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)13ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_s3s50a53ci7rk));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(6));
            gm_l1 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)15ULL));
            if (!t10) {
                goto gm_lb3;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sh4e4kqha06b3));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(6));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_ts6oqppjh0ba3 t12 = gm_l0;
            gm_b16_8 t13 = gm_f_binop_text_0ljfc0r(t12);
            gm_l1 = t13;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 156, 42);
    }
gm_lb1:;
    gm_b16_8 t14 = gm_l1;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_bnode_hu9fd4q(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_bnode_hu9fd4q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_const_type_o8v21gi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2) {
    struct gm_fr_const_type_o8v21gi F;
    gm_b16_8 gm_l0; /* head */
    uint8_t gm_l1; /* is_const */
    void * gm_l2; /* inner */
    GM_STACK_CHECK(&F, 226u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ccsq5cl((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    uint8_t t3 = gm_l1;
    if (t3) {
        void * t4 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_stugmrojdno85));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(5));
        gm_tvul7d1mdc2eq t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 8), t5);
        gm_b0_1 t7 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t4, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t8 = (void *)((uint8_t *)&F.l3);
        void * t9 = gm_l2;
        gm_tvul7d1mdc2eq t10;
        gm_f_dump_expr_l3bbdps((void *)&t10, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t11 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t8, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t12 = gm_l0;
        gm_trqfvmjtt4sij t13 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t12, &t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_const_type_o8v21gi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2) {
    struct gm_fr_const_type_o8v21gi F;
    gm_b16_8 gm_l0; /* head */
    uint8_t gm_l1; /* is_const */
    void * gm_l2; /* inner */
    GM_STACK_CHECK(&F, 226u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    uint8_t t3 = gm_l1;
    if (t3) {
        void * t4 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_stugmrojdno85));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(5));
        gm_tvul7d1mdc2eq t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 8), t5);
        gm_b0_1 t7 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t4, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t8 = (void *)((uint8_t *)&F.l3);
        void * t9 = gm_l2;
        gm_tvul7d1mdc2eq t10;
        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t10, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t11 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t8, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t12 = gm_l0;
        gm_trqfvmjtt4sij t13 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_f_node_dm1r8dn_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t12, &t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_arg_9iv8pdv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_arg_9iv8pdv F;
    void * gm_l0; /* a */
    gm_t08olq97rscn3 gm_l2; /* n */
    GM_STACK_CHECK(&F, 238u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l5;
    void * t6 = gm_l0;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)t6) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l1), (((uint8_t *)t6) + 8), 96);
            }
            {
                void * t9 = (void *)((uint8_t *)&F.l1);
                gm_f_dump_expr_l3bbdps((void *)&gm_l5, (void *)NULL, cx, NULL, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t6) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)1ULL));
            if (!t11) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l2), (((uint8_t *)t6) + 8), 32);
            }
            {
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)t6) + 8) + 32), 96);
            }
            {
                gm_b16_8 t12;
                GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s19ndlkgdtviu));
                GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t13;
                gm_f_ident_sx_kd0v352((void *)&t13, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)));
                void * t14 = (void *)((uint8_t *)&F.l3);
                gm_tvul7d1mdc2eq t15;
                gm_f_dump_expr_l3bbdps((void *)&t15, (void *)NULL, cx, NULL, t14);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node2_b4qpqat((void *)&gm_l5, (void *)NULL, cx, NULL, t12, &t13, &t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t6) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)2ULL));
            if (!t17) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&F.l4), (((uint8_t *)t6) + 8), 96);
            }
            {
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s80ddhqa1o9i9));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(6));
                void * t19 = (void *)((uint8_t *)&F.l4);
                gm_tvul7d1mdc2eq t20;
                gm_f_dump_expr_l3bbdps((void *)&t20, (void *)NULL, cx, NULL, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&gm_l5, (void *)NULL, cx, NULL, t18, &t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 519, 52);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l5), 32);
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
inline __attribute__((aligned(4))) void gm_f_dump_arg_9iv8pdv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_arg_9iv8pdv F;
    void * gm_l0; /* a */
    gm_t08olq97rscn3 gm_l2; /* n */
    GM_STACK_CHECK(&F, 238u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l5;
    void * t6 = gm_l0;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)t6) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l1), (((uint8_t *)t6) + 8), 96);
            }
            {
                void * t9 = (void *)((uint8_t *)&F.l1);
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t6) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)1ULL));
            if (!t11) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l2), (((uint8_t *)t6) + 8), 32);
            }
            {
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)t6) + 8) + 32), 96);
            }
            {
                gm_b16_8 t12;
                GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s19ndlkgdtviu));
                GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t13;
                gm_f_ident_sx_kd0v352((void *)&t13, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)));
                void * t14 = (void *)((uint8_t *)&F.l3);
                gm_tvul7d1mdc2eq t15;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t15, (void *)NULL, cx, NULL, t14);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node2_b4qpqat_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t12, &t13, &t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t6) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)2ULL));
            if (!t17) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&F.l4), (((uint8_t *)t6) + 8), 96);
            }
            {
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s80ddhqa1o9i9));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(6));
                void * t19 = (void *)((uint8_t *)&F.l4);
                gm_tvul7d1mdc2eq t20;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t20, (void *)NULL, cx, NULL, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t18, &t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 519, 52);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l5), 32);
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
inline __attribute__((aligned(4))) void gm_f_dump_arm_8jsad7u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_arm_8jsad7u F;
    void * gm_l0; /* a */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    void * gm_l6; /* g */
    GM_STACK_CHECK(&F, 530u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ccsq5cl((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t9;
    }
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)t10));
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t15) + (uintptr_t)t17 * 64), 64);
                        }
                        {
                            void * t18 = (void *)((uint8_t *)&F.l1);
                            void * t19 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t20;
                            gm_f_dump_pattern_q6u5c24((void *)&t20, (void *)NULL, cx, NULL, t19);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t21 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t18, &t20);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 543, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l3;
            uint64_t t23 = (uint64_t)((uint64_t)t22 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t23;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t24;
        gm_f_list_ccsq5cl((void *)&t24, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t24;
    }
    {
        void * t25 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_so0ilvhoi1hom));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(4));
        gm_tvul7d1mdc2eq t27;
        gm_f_node_dm1r8dn((void *)&t27, (void *)NULL, cx, NULL, t26, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t28 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t25, &t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t29 = gm_l0;
            uint8_t t30 = (uint8_t)(GM_LD(void *, (((uint8_t *)t29) + 16)) != 0);
            if (!t30) {
                goto gm_lb7;
            }
            void * t31 = GM_LD(void *, (((uint8_t *)t29) + 16));
            gm_l6 = t31;
            {
                void * t32 = (void *)((uint8_t *)&F.l5);
                gm_b16_8 t33;
                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_sqflguscq1uc5));
                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(5));
                void * t34 = gm_l6;
                gm_tvul7d1mdc2eq t35;
                gm_f_dump_expr_l3bbdps((void *)&t35, (void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t36;
                gm_f_node1_gpsjtpc((void *)&t36, (void *)NULL, cx, NULL, t33, &t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t37 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t32, &t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        void * t38 = (void *)((uint8_t *)&F.l5);
        void * t39 = gm_l0;
        void * t40 = GM_LD(void *, (((uint8_t *)t39) + 24));
        gm_tvul7d1mdc2eq t41;
        gm_f_dump_expr_l3bbdps((void *)&t41, (void *)NULL, cx, NULL, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t42 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t38, &t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t43;
        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s76ud0alkjfse));
        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(3));
        gm_trqfvmjtt4sij t44 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t43, &t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_arm_8jsad7u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_arm_8jsad7u F;
    void * gm_l0; /* a */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    void * gm_l6; /* g */
    GM_STACK_CHECK(&F, 530u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t9;
    }
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)t10));
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t15) + (uintptr_t)t17 * 64), 64);
                        }
                        {
                            void * t18 = (void *)((uint8_t *)&F.l1);
                            void * t19 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t20;
                            gm_f_dump_pattern_q6u5c24_sso7d0d((void *)&t20, (void *)NULL, cx, NULL, t19);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t21 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t18, &t20);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 543, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l3;
            uint64_t t23 = (uint64_t)((uint64_t)t22 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t23;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t24;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t24, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t24;
    }
    {
        void * t25 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_so0ilvhoi1hom));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(4));
        gm_tvul7d1mdc2eq t27;
        gm_f_node_dm1r8dn_sso7d0d((void *)&t27, (void *)NULL, cx, NULL, t26, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t28 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t25, &t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t29 = gm_l0;
            uint8_t t30 = (uint8_t)(GM_LD(void *, (((uint8_t *)t29) + 16)) != 0);
            if (!t30) {
                goto gm_lb7;
            }
            void * t31 = GM_LD(void *, (((uint8_t *)t29) + 16));
            gm_l6 = t31;
            {
                void * t32 = (void *)((uint8_t *)&F.l5);
                gm_b16_8 t33;
                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_sqflguscq1uc5));
                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(5));
                void * t34 = gm_l6;
                gm_tvul7d1mdc2eq t35;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t35, (void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t36;
                gm_f_node1_gpsjtpc_sso7d0d((void *)&t36, (void *)NULL, cx, NULL, t33, &t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t37 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t32, &t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        void * t38 = (void *)((uint8_t *)&F.l5);
        void * t39 = gm_l0;
        void * t40 = GM_LD(void *, (((uint8_t *)t39) + 24));
        gm_tvul7d1mdc2eq t41;
        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t41, (void *)NULL, cx, NULL, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t42 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t38, &t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t43;
        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s76ud0alkjfse));
        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(3));
        gm_trqfvmjtt4sij t44 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_f_node_dm1r8dn_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t43, &t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_attr_qdd7k06(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_attr_qdd7k06 F;
    void * gm_l0; /* a */
    gm_b16_8 gm_l2; /* args */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 434u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ccsq5cl((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t9;
    }
    {
        void * t10 = (void *)((uint8_t *)&F.l1);
        void * t11 = gm_l0;
        gm_tvul7d1mdc2eq t12;
        gm_f_ident_sx_kd0v352((void *)&t12, &(*(gm_t08olq97rscn3 *)((uint8_t *)t11)));
        gm_b0_1 t13 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t10, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t14 = gm_l0;
            uint8_t t15 = (uint8_t)(((((uint8_t *)t14) + 32))[16] != 0);
            if (!t15) {
                goto gm_lb2;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 32));
            gm_l2 = t16;
            {
                gm_trqfvmjtt4sij t17;
                gm_f_list_ccsq5cl((void *)&t17, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t17;
            }
            gm_b16_8 t18 = gm_l2;
            gm_l4 = t18;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t19 = gm_l5;
                    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t21 = (t19 < t20);
                    if (!t21) {
                        goto gm_lb3;
                    }
                    {
                        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t24 = gm_l5;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l6), (((uint8_t *)t22) + (uintptr_t)t24 * 96), 96);
                                }
                                {
                                    void * t25 = (void *)((uint8_t *)&F.l3);
                                    void * t26 = (void *)((uint8_t *)&F.l6);
                                    gm_tvul7d1mdc2eq t27;
                                    gm_f_dump_expr_l3bbdps((void *)&t27, (void *)NULL, cx, NULL, t26);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t28 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t25, &t27);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 181, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t29 = gm_l5;
                    uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t30;
                }
            }
gm_lb3:;
            {
                void * t31 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s20t5qopq8n9u));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(4));
                gm_tvul7d1mdc2eq t33;
                gm_f_node_dm1r8dn((void *)&t33, (void *)NULL, cx, NULL, t32, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l3)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t34 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t31, &t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_so8qnkabacf8o));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(4));
        gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t35, &t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_attr_qdd7k06_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_attr_qdd7k06 F;
    void * gm_l0; /* a */
    gm_b16_8 gm_l2; /* args */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 434u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t9;
    }
    {
        void * t10 = (void *)((uint8_t *)&F.l1);
        void * t11 = gm_l0;
        gm_tvul7d1mdc2eq t12;
        gm_f_ident_sx_kd0v352((void *)&t12, &(*(gm_t08olq97rscn3 *)((uint8_t *)t11)));
        gm_b0_1 t13 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t10, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t14 = gm_l0;
            uint8_t t15 = (uint8_t)(((((uint8_t *)t14) + 32))[16] != 0);
            if (!t15) {
                goto gm_lb2;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 32));
            gm_l2 = t16;
            {
                gm_trqfvmjtt4sij t17;
                gm_f_list_ccsq5cl_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t17;
            }
            gm_b16_8 t18 = gm_l2;
            gm_l4 = t18;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t19 = gm_l5;
                    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t21 = (t19 < t20);
                    if (!t21) {
                        goto gm_lb3;
                    }
                    {
                        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t24 = gm_l5;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l6), (((uint8_t *)t22) + (uintptr_t)t24 * 96), 96);
                                }
                                {
                                    void * t25 = (void *)((uint8_t *)&F.l3);
                                    void * t26 = (void *)((uint8_t *)&F.l6);
                                    gm_tvul7d1mdc2eq t27;
                                    gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t27, (void *)NULL, cx, NULL, t26);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t28 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t25, &t27);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 181, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t29 = gm_l5;
                    uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t30;
                }
            }
gm_lb3:;
            {
                void * t31 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s20t5qopq8n9u));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(4));
                gm_tvul7d1mdc2eq t33;
                gm_f_node_dm1r8dn_sso7d0d((void *)&t33, (void *)NULL, cx, NULL, t32, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l3)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t34 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t31, &t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_so8qnkabacf8o));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(4));
        gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t35, &t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_binding_b27qkdk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_binding_b27qkdk F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_t08olq97rscn3 gm_l5; /* n */
    void * gm_l6; /* t */
    GM_STACK_CHECK(&F, 751u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l7;
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ccsq5cl((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t9;
    }
    {
        void * t10 = (void *)((uint8_t *)&F.l1);
        void * t11 = gm_l0;
        gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t11) + 32));
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&t12) + 0));
        uint8_t t14 = (uint8_t)((t13 == ((uint8_t)0ULL)));
        gm_t9qkh0rsooc8d t15;
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)0ULL));
        if (t14) {
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_stugmrojdno85));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(5));
            gm_l7 = t16;
        } else {
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_soi4hbchhjloe));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(3));
            gm_l7 = t17;
        }
        gm_b16_8 t18 = gm_l7;
        gm_tvul7d1mdc2eq t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t19 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 8), t18);
        gm_b0_1 t20 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t10, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
    uint8_t t23 = ((t22 == ((uint64_t)1ULL)));
    if (t23) {
        void * t24 = (void *)((uint8_t *)&F.l1);
        void * t25 = gm_l0;
        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 8));
        uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t27, gm_srck6bk8q21r07v, 261, 25);
        gm_tvul7d1mdc2eq t28;
        gm_f_ident_sx_kd0v352((void *)&t28, &(*(gm_t08olq97rscn3 *)(((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 32)));
        gm_b0_1 t29 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t24, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        {
            gm_trqfvmjtt4sij t30;
            gm_f_list_ccsq5cl((void *)&t30, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l2 = t30;
        }
        void * t31 = gm_l0;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 8));
        gm_l3 = t32;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t33 = gm_l4;
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t35 = (t33 < t34);
                if (!t35) {
                    goto gm_lb1;
                }
                {
                    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t38 = gm_l4;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l5), (((uint8_t *)t36) + (uintptr_t)t38 * 32), 32);
                            }
                            {
                                void * t39 = (void *)((uint8_t *)&F.l2);
                                gm_tvul7d1mdc2eq t40;
                                gm_f_ident_sx_kd0v352((void *)&t40, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l5)));
                                gm_b0_1 t41 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t39, &t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 264, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t42 = gm_l4;
                uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t43;
            }
        }
gm_lb1:;
        {
            void * t44 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t45;
            GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sm56lhobvb6g5));
            GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(5));
            gm_tvul7d1mdc2eq t46;
            gm_f_node_dm1r8dn((void *)&t46, (void *)NULL, cx, NULL, t45, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t47 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t44, &t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        {
            void * t48 = gm_l0;
            uint8_t t49 = (uint8_t)(GM_LD(void *, (((uint8_t *)t48) + 24)) != 0);
            if (!t49) {
                goto gm_lb7;
            }
            void * t50 = GM_LD(void *, (((uint8_t *)t48) + 24));
            gm_l6 = t50;
            {
                void * t51 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t52;
                GM_ST(void *, (uint8_t *)&t52, (void *)(gm_sqbhgmmp8kn4m));
                GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(2));
                void * t53 = gm_l6;
                gm_tvul7d1mdc2eq t54;
                gm_f_dump_expr_l3bbdps((void *)&t54, (void *)NULL, cx, NULL, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t55;
                gm_f_node1_gpsjtpc((void *)&t55, (void *)NULL, cx, NULL, t52, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t56 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t51, &t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        void * t57 = (void *)((uint8_t *)&F.l1);
        void * t58 = gm_l0;
        void * t59 = GM_LD(void *, (((uint8_t *)t58) + 40));
        gm_tvul7d1mdc2eq t60;
        gm_f_dump_expr_l3bbdps((void *)&t60, (void *)NULL, cx, NULL, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t61 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t57, &t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t62;
        GM_ST(void *, (uint8_t *)&t62, (void *)(gm_s1m38bo3naic1));
        GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(7));
        gm_trqfvmjtt4sij t63 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t62, &t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_binding_b27qkdk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_binding_b27qkdk F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_t08olq97rscn3 gm_l5; /* n */
    void * gm_l6; /* t */
    GM_STACK_CHECK(&F, 751u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l7;
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t9;
    }
    {
        void * t10 = (void *)((uint8_t *)&F.l1);
        void * t11 = gm_l0;
        gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t11) + 32));
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&t12) + 0));
        uint8_t t14 = (uint8_t)((t13 == ((uint8_t)0ULL)));
        gm_t9qkh0rsooc8d t15;
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)0ULL));
        if (t14) {
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_stugmrojdno85));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(5));
            gm_l7 = t16;
        } else {
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_soi4hbchhjloe));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(3));
            gm_l7 = t17;
        }
        gm_b16_8 t18 = gm_l7;
        gm_tvul7d1mdc2eq t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t19 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 8), t18);
        gm_b0_1 t20 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t10, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 8) + 8));
    uint8_t t23 = ((t22 == ((uint64_t)1ULL)));
    if (t23) {
        void * t24 = (void *)((uint8_t *)&F.l1);
        void * t25 = gm_l0;
        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 8));
        uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t27, gm_srck6bk8q21r07v, 261, 25);
        gm_tvul7d1mdc2eq t28;
        gm_f_ident_sx_kd0v352((void *)&t28, &(*(gm_t08olq97rscn3 *)(((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 32)));
        gm_b0_1 t29 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t24, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        {
            gm_trqfvmjtt4sij t30;
            gm_f_list_ccsq5cl_sso7d0d((void *)&t30, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l2 = t30;
        }
        void * t31 = gm_l0;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 8));
        gm_l3 = t32;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t33 = gm_l4;
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t35 = (t33 < t34);
                if (!t35) {
                    goto gm_lb1;
                }
                {
                    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t38 = gm_l4;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l5), (((uint8_t *)t36) + (uintptr_t)t38 * 32), 32);
                            }
                            {
                                void * t39 = (void *)((uint8_t *)&F.l2);
                                gm_tvul7d1mdc2eq t40;
                                gm_f_ident_sx_kd0v352((void *)&t40, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l5)));
                                gm_b0_1 t41 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t39, &t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 264, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t42 = gm_l4;
                uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t43;
            }
        }
gm_lb1:;
        {
            void * t44 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t45;
            GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sm56lhobvb6g5));
            GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(5));
            gm_tvul7d1mdc2eq t46;
            gm_f_node_dm1r8dn_sso7d0d((void *)&t46, (void *)NULL, cx, NULL, t45, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t47 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t44, &t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        {
            void * t48 = gm_l0;
            uint8_t t49 = (uint8_t)(GM_LD(void *, (((uint8_t *)t48) + 24)) != 0);
            if (!t49) {
                goto gm_lb7;
            }
            void * t50 = GM_LD(void *, (((uint8_t *)t48) + 24));
            gm_l6 = t50;
            {
                void * t51 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t52;
                GM_ST(void *, (uint8_t *)&t52, (void *)(gm_sqbhgmmp8kn4m));
                GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(2));
                void * t53 = gm_l6;
                gm_tvul7d1mdc2eq t54;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t54, (void *)NULL, cx, NULL, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t55;
                gm_f_node1_gpsjtpc_sso7d0d((void *)&t55, (void *)NULL, cx, NULL, t52, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t56 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t51, &t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        void * t57 = (void *)((uint8_t *)&F.l1);
        void * t58 = gm_l0;
        void * t59 = GM_LD(void *, (((uint8_t *)t58) + 40));
        gm_tvul7d1mdc2eq t60;
        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t60, (void *)NULL, cx, NULL, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t61 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t57, &t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t62;
        GM_ST(void *, (uint8_t *)&t62, (void *)(gm_s1m38bo3naic1));
        GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(7));
        gm_trqfvmjtt4sij t63 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t62, &t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_block_5utjqg0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_block_5utjqg0 F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    void * t8 = gm_l0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 8));
    gm_l2 = t9;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t13) + (uintptr_t)t15 * 144), 144);
                        }
                        {
                            void * t16 = (void *)((uint8_t *)&F.l1);
                            void * t17 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t18;
                            gm_f_dump_stmt_tfqg5dm((void *)&t18, (void *)NULL, cx, NULL, t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t19 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t16, &t18);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 274, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l3;
            uint64_t t21 = (uint64_t)((uint64_t)t20 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t21;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_s688e8m4pgcda));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(5));
        gm_trqfvmjtt4sij t23 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t22, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_block_5utjqg0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_block_5utjqg0 F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    void * t8 = gm_l0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 8));
    gm_l2 = t9;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t13) + (uintptr_t)t15 * 144), 144);
                        }
                        {
                            void * t16 = (void *)((uint8_t *)&F.l1);
                            void * t17 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t18;
                            gm_f_dump_stmt_tfqg5dm_sso7d0d((void *)&t18, (void *)NULL, cx, NULL, t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t19 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t16, &t18);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 274, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l3;
            uint64_t t21 = (uint64_t)((uint64_t)t20 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t21;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_s688e8m4pgcda));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(5));
        gm_trqfvmjtt4sij t23 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t22, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_clause_kje51q9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_clause_kje51q9 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_t08olq97rscn3 gm_l4; /* p */
    GM_STACK_CHECK(&F, 481u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    void * t8 = gm_l0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 32));
    gm_l2 = t9;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)t13) + (uintptr_t)t15 * 32), 32);
                        }
                        {
                            void * t16 = (void *)((uint8_t *)&F.l1);
                            gm_tvul7d1mdc2eq t17;
                            gm_f_ident_sx_kd0v352((void *)&t17, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l4)));
                            gm_b0_1 t18 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t16, &t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 241, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t20;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t21;
        gm_f_list_ccsq5cl((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t21;
    }
    {
        void * t22 = (void *)((uint8_t *)&F.l5);
        void * t23 = gm_l0;
        gm_tvul7d1mdc2eq t24;
        gm_f_ident_sx_kd0v352((void *)&t24, &(*(gm_t08olq97rscn3 *)((uint8_t *)t23)));
        gm_b0_1 t25 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t22, &t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t26 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sfkmkcagsnqnb));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(6));
        gm_tvul7d1mdc2eq t28;
        gm_f_node_dm1r8dn((void *)&t28, (void *)NULL, cx, NULL, t27, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t29 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t26, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t30 = (void *)((uint8_t *)&F.l5);
        void * t31 = gm_l0;
        void * t32 = GM_LD(void *, (((uint8_t *)t31) + 48));
        gm_tvul7d1mdc2eq t33;
        gm_f_dump_expr_l3bbdps((void *)&t33, (void *)NULL, cx, NULL, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t34 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t30, &t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_s7dkbj8tvt9e3));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(6));
        gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t35, &t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_clause_kje51q9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_clause_kje51q9 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_t08olq97rscn3 gm_l4; /* p */
    GM_STACK_CHECK(&F, 481u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    void * t8 = gm_l0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 32));
    gm_l2 = t9;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)t13) + (uintptr_t)t15 * 32), 32);
                        }
                        {
                            void * t16 = (void *)((uint8_t *)&F.l1);
                            gm_tvul7d1mdc2eq t17;
                            gm_f_ident_sx_kd0v352((void *)&t17, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l4)));
                            gm_b0_1 t18 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t16, &t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 241, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t20;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t21;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t21;
    }
    {
        void * t22 = (void *)((uint8_t *)&F.l5);
        void * t23 = gm_l0;
        gm_tvul7d1mdc2eq t24;
        gm_f_ident_sx_kd0v352((void *)&t24, &(*(gm_t08olq97rscn3 *)((uint8_t *)t23)));
        gm_b0_1 t25 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t22, &t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t26 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sfkmkcagsnqnb));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(6));
        gm_tvul7d1mdc2eq t28;
        gm_f_node_dm1r8dn_sso7d0d((void *)&t28, (void *)NULL, cx, NULL, t27, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t29 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t26, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t30 = (void *)((uint8_t *)&F.l5);
        void * t31 = gm_l0;
        void * t32 = GM_LD(void *, (((uint8_t *)t31) + 48));
        gm_tvul7d1mdc2eq t33;
        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t33, (void *)NULL, cx, NULL, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t34 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t30, &t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_s7dkbj8tvt9e3));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(6));
        gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_f_bnode_hu9fd4q_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t35, &t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_cond_cu0s815(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_cond_cu0s815 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    void * gm_l6; /* value */
    void * gm_l7; /* e */
    GM_STACK_CHECK(&F, 389u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l8;
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_ccsq5cl((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t10;
    }
    void * t11 = gm_l0;
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)t11));
    gm_l2 = t12;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t18 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t16) + (uintptr_t)t18 * 80), 80);
                        }
                        {
                            void * t19 = (void *)((uint8_t *)&F.l1);
                            {
                                {
                                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
                                    if (!t21) {
                                        goto gm_lb7;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l5), (((uint8_t *)&F.l4) + 8), 64);
                                    }
                                    void * t22 = GM_LD(void *, ((((uint8_t *)&F.l4) + 8) + 64));
                                    gm_l6 = t22;
                                    {
                                        gm_b16_8 t23;
                                        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_shmknkannurll));
                                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(4));
                                        void * t24 = (void *)((uint8_t *)&F.l5);
                                        gm_tvul7d1mdc2eq t25;
                                        gm_f_dump_pattern_q6u5c24((void *)&t25, (void *)NULL, cx, NULL, t24);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t26 = gm_l6;
                                        gm_tvul7d1mdc2eq t27;
                                        gm_f_dump_expr_l3bbdps((void *)&t27, (void *)NULL, cx, NULL, t26);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_f_node2_b4qpqat((void *)&gm_l8, (void *)NULL, cx, NULL, t23, &t25, &t27);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                                    if (!t29) {
                                        goto gm_lb8;
                                    }
                                    void * t30 = GM_LD(void *, (((uint8_t *)&F.l4) + 8));
                                    gm_l7 = t30;
                                    void * t31 = gm_l7;
                                    gm_f_dump_expr_l3bbdps((void *)&gm_l8, (void *)NULL, cx, NULL, t31);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 338, 16);
                            }
gm_lb6:;
                            gm_b0_1 t32 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t19, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 337, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l3;
            uint64_t t34 = (uint64_t)((uint64_t)t33 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t34;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sobcm12sogdng));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(4));
        gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t35, &t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_cond_cu0s815_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_cond_cu0s815 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    void * gm_l6; /* value */
    void * gm_l7; /* e */
    GM_STACK_CHECK(&F, 389u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l8;
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t10;
    }
    void * t11 = gm_l0;
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)t11));
    gm_l2 = t12;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t18 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t16) + (uintptr_t)t18 * 80), 80);
                        }
                        {
                            void * t19 = (void *)((uint8_t *)&F.l1);
                            {
                                {
                                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
                                    if (!t21) {
                                        goto gm_lb7;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l5), (((uint8_t *)&F.l4) + 8), 64);
                                    }
                                    void * t22 = GM_LD(void *, ((((uint8_t *)&F.l4) + 8) + 64));
                                    gm_l6 = t22;
                                    {
                                        gm_b16_8 t23;
                                        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_shmknkannurll));
                                        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(4));
                                        void * t24 = (void *)((uint8_t *)&F.l5);
                                        gm_tvul7d1mdc2eq t25;
                                        gm_f_dump_pattern_q6u5c24_sso7d0d((void *)&t25, (void *)NULL, cx, NULL, t24);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t26 = gm_l6;
                                        gm_tvul7d1mdc2eq t27;
                                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t27, (void *)NULL, cx, NULL, t26);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_f_node2_b4qpqat_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t23, &t25, &t27);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                                    if (!t29) {
                                        goto gm_lb8;
                                    }
                                    void * t30 = GM_LD(void *, (((uint8_t *)&F.l4) + 8));
                                    gm_l7 = t30;
                                    void * t31 = gm_l7;
                                    gm_f_dump_expr_l3bbdps_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t31);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 338, 16);
                            }
gm_lb6:;
                            gm_b0_1 t32 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t19, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 337, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l3;
            uint64_t t34 = (uint64_t)((uint64_t)t33 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t34;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sobcm12sogdng));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(4));
        gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t35, &t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_constraints_68aa75n(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dump_constraints_68aa75n F;
    gm_b16_8 gm_l0; /* cs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        memset(&(*(gm_t4eh5qkgoio6s *)gm_out), 0, sizeof (*(gm_t4eh5qkgoio6s *)gm_out));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ccsq5cl((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t9;
    }
    gm_b16_8 t10 = gm_l0;
    gm_l2 = t10;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l3;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t16 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t14) + (uintptr_t)t16 * 56), 56);
                        }
                        {
                            void * t17 = (void *)((uint8_t *)&F.l1);
                            gm_b16_8 t18;
                            GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sjnl36ocas0o1));
                            GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(10));
                            gm_tvul7d1mdc2eq t19;
                            gm_f_ident_sx_kd0v352((void *)&t19, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l4)));
                            void * t20 = GM_LD(void *, (((uint8_t *)&F.l4) + 32));
                            gm_tvul7d1mdc2eq t21;
                            gm_f_dump_expr_l3bbdps((void *)&t21, (void *)NULL, cx, NULL, t20);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tvul7d1mdc2eq t22;
                            gm_f_node2_b4qpqat((void *)&t22, (void *)NULL, cx, NULL, t18, &t19, &t21);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t23 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t17, &t22);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 584, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l3;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t25;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_smglbbtmdmip2));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(5));
        gm_tvul7d1mdc2eq t27;
        gm_f_node_dm1r8dn((void *)&t27, (void *)NULL, cx, NULL, t26, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out) + 36, 0);
        GM_ST(gm_tvul7d1mdc2eq, ((uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out)), t27);
        ((uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out))[32] = 1;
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
inline __attribute__((aligned(4))) void gm_f_dump_constraints_68aa75n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dump_constraints_68aa75n F;
    gm_b16_8 gm_l0; /* cs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        memset(&(*(gm_t4eh5qkgoio6s *)gm_out), 0, sizeof (*(gm_t4eh5qkgoio6s *)gm_out));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t9;
    }
    gm_b16_8 t10 = gm_l0;
    gm_l2 = t10;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l3;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t16 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t14) + (uintptr_t)t16 * 56), 56);
                        }
                        {
                            void * t17 = (void *)((uint8_t *)&F.l1);
                            gm_b16_8 t18;
                            GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sjnl36ocas0o1));
                            GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(10));
                            gm_tvul7d1mdc2eq t19;
                            gm_f_ident_sx_kd0v352((void *)&t19, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l4)));
                            void * t20 = GM_LD(void *, (((uint8_t *)&F.l4) + 32));
                            gm_tvul7d1mdc2eq t21;
                            gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t21, (void *)NULL, cx, NULL, t20);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tvul7d1mdc2eq t22;
                            gm_f_node2_b4qpqat_sso7d0d((void *)&t22, (void *)NULL, cx, NULL, t18, &t19, &t21);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t23 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t17, &t22);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 584, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l3;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t25;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_smglbbtmdmip2));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(5));
        gm_tvul7d1mdc2eq t27;
        gm_f_node_dm1r8dn_sso7d0d((void *)&t27, (void *)NULL, cx, NULL, t26, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out) + 36, 0);
        GM_ST(gm_tvul7d1mdc2eq, ((uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out)), t27);
        ((uint8_t *)&(*(gm_t4eh5qkgoio6s *)gm_out))[32] = 1;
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
__attribute__((aligned(4))) void gm_f_dump_effect_lit_4vqnm1n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_effect_lit_4vqnm1n F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l2; /* p */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* kind */
    void * gm_l8; /* r */
    void * gm_l9; /* d */
    GM_STACK_CHECK(&F, 882u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_ccsq5cl((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t17;
    }
    {
        {
            void * t18 = gm_l0;
            uint8_t t19 = (uint8_t)((((uint8_t *)t18))[16] != 0);
            if (!t19) {
                goto gm_lb2;
            }
            gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)t18));
            gm_l2 = t20;
            void * t21 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t22 = gm_l2;
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_tvul7d1mdc2eq t24;
            gm_f_dump_params_vfgaabj((void *)&t24, (void *)NULL, cx, NULL, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t25 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t21, &t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t26 = gm_l0;
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t26) + 24));
    gm_l3 = t27;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t28 = gm_l4;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb3;
            }
            {
                void * t31 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t33 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t31) + (uintptr_t)t33 * 88), 88);
                        }
                        {
                            {
                                uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 32) + 0));
                                uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                                if (!t35) {
                                    goto gm_lb9;
                                }
                                gm_b16_8 t36;
                                GM_ST(void *, (uint8_t *)&t36, (void *)(gm_s579fb7l5l6df));
                                GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(2));
                                gm_l6 = t36;
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 32) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)1ULL));
                                if (!t38) {
                                    goto gm_lb10;
                                }
                                gm_b16_8 t39;
                                GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sb88rajuutaep));
                                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(3));
                                gm_l6 = t39;
                                goto gm_lb8;
                            }
gm_lb10:;
                            {
                                uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 32) + 0));
                                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)2ULL));
                                if (!t41) {
                                    goto gm_lb11;
                                }
                                gm_b16_8 t42;
                                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_s66uvortgrtsg));
                                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(3));
                                gm_l6 = t42;
                                goto gm_lb8;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 673, 17);
                        }
gm_lb8:;
                        {
                            gm_trqfvmjtt4sij t43;
                            gm_f_list_ccsq5cl((void *)&t43, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l7 = t43;
                        }
                        {
                            void * t44 = (void *)((uint8_t *)&F.l7);
                            gm_tvul7d1mdc2eq t45;
                            gm_f_ident_sx_kd0v352((void *)&t45, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l5)));
                            gm_b0_1 t46 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t44, &t45);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t47 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t48 = gm_l6;
                            gm_tvul7d1mdc2eq t49;
                            GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t49 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t49 + 8), t48);
                            gm_b0_1 t50 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t47, &t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t51 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
                            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
                            gm_tvul7d1mdc2eq t54;
                            gm_f_dump_params_vfgaabj((void *)&t54, (void *)NULL, cx, NULL, t53);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t55 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t51, &t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t56 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 56)) != 0);
                                if (!t56) {
                                    goto gm_lb13;
                                }
                                void * t57 = GM_LD(void *, (((uint8_t *)&F.l5) + 56));
                                gm_l8 = t57;
                                {
                                    void * t58 = (void *)((uint8_t *)&F.l7);
                                    gm_b16_8 t59;
                                    GM_ST(void *, (uint8_t *)&t59, (void *)(gm_s1k3lfare8sei));
                                    GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(3));
                                    void * t60 = gm_l8;
                                    gm_tvul7d1mdc2eq t61;
                                    gm_f_dump_expr_l3bbdps((void *)&t61, (void *)NULL, cx, NULL, t60);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tvul7d1mdc2eq t62;
                                    gm_f_node1_gpsjtpc((void *)&t62, (void *)NULL, cx, NULL, t59, &t61);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t63 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t58, &t62);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb12;
                            }
gm_lb13:;
                        }
gm_lb12:;
                        {
                            {
                                uint8_t t64 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 64)) != 0);
                                if (!t64) {
                                    goto gm_lb15;
                                }
                                void * t65 = GM_LD(void *, (((uint8_t *)&F.l5) + 64));
                                gm_l9 = t65;
                                {
                                    void * t66 = (void *)((uint8_t *)&F.l7);
                                    gm_b16_8 t67;
                                    GM_ST(void *, (uint8_t *)&t67, (void *)(gm_ses9qtp6kdd22));
                                    GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(7));
                                    void * t68 = gm_l9;
                                    gm_tvul7d1mdc2eq t69;
                                    gm_f_dump_expr_l3bbdps((void *)&t69, (void *)NULL, cx, NULL, t68);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tvul7d1mdc2eq t70;
                                    gm_f_node1_gpsjtpc((void *)&t70, (void *)NULL, cx, NULL, t67, &t69);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t71 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t66, &t70);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                        }
gm_lb14:;
                        {
                            void * t72 = (void *)((uint8_t *)&F.l1);
                            gm_b16_8 t73;
                            GM_ST(void *, (uint8_t *)&t73, (void *)(gm_sskduiq2hlj37));
                            GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(2));
                            gm_tvul7d1mdc2eq t74;
                            gm_f_node_dm1r8dn((void *)&t74, (void *)NULL, cx, NULL, t73, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l7)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t75 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t72, &t74);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 672, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t76 = gm_l4;
            uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t77;
        }
    }
gm_lb3:;
    {
        gm_b16_8 t78;
        GM_ST(void *, (uint8_t *)&t78, (void *)(gm_svqdrhms9i231));
        GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(6));
        gm_trqfvmjtt4sij t79 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t78, &t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) void gm_f_dump_effect_lit_4vqnm1n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_effect_lit_4vqnm1n F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l2; /* p */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* kind */
    void * gm_l8; /* r */
    void * gm_l9; /* d */
    GM_STACK_CHECK(&F, 882u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t17;
    }
    {
        {
            void * t18 = gm_l0;
            uint8_t t19 = (uint8_t)((((uint8_t *)t18))[16] != 0);
            if (!t19) {
                goto gm_lb2;
            }
            gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)t18));
            gm_l2 = t20;
            void * t21 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t22 = gm_l2;
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_tvul7d1mdc2eq t24;
            gm_f_dump_params_vfgaabj_sso7d0d((void *)&t24, (void *)NULL, cx, NULL, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t25 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t21, &t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t26 = gm_l0;
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t26) + 24));
    gm_l3 = t27;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t28 = gm_l4;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb3;
            }
            {
                void * t31 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t33 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t31) + (uintptr_t)t33 * 88), 88);
                        }
                        {
                            {
                                uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 32) + 0));
                                uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                                if (!t35) {
                                    goto gm_lb9;
                                }
                                gm_b16_8 t36;
                                GM_ST(void *, (uint8_t *)&t36, (void *)(gm_s579fb7l5l6df));
                                GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(2));
                                gm_l6 = t36;
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 32) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)1ULL));
                                if (!t38) {
                                    goto gm_lb10;
                                }
                                gm_b16_8 t39;
                                GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sb88rajuutaep));
                                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(3));
                                gm_l6 = t39;
                                goto gm_lb8;
                            }
gm_lb10:;
                            {
                                uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 32) + 0));
                                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)2ULL));
                                if (!t41) {
                                    goto gm_lb11;
                                }
                                gm_b16_8 t42;
                                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_s66uvortgrtsg));
                                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(3));
                                gm_l6 = t42;
                                goto gm_lb8;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 673, 17);
                        }
gm_lb8:;
                        {
                            gm_trqfvmjtt4sij t43;
                            gm_f_list_ccsq5cl_sso7d0d((void *)&t43, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l7 = t43;
                        }
                        {
                            void * t44 = (void *)((uint8_t *)&F.l7);
                            gm_tvul7d1mdc2eq t45;
                            gm_f_ident_sx_kd0v352((void *)&t45, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l5)));
                            gm_b0_1 t46 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t44, &t45);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t47 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t48 = gm_l6;
                            gm_tvul7d1mdc2eq t49;
                            GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t49 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t49 + 8), t48);
                            gm_b0_1 t50 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t47, &t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t51 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
                            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
                            gm_tvul7d1mdc2eq t54;
                            gm_f_dump_params_vfgaabj_sso7d0d((void *)&t54, (void *)NULL, cx, NULL, t53);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t55 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t51, &t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t56 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 56)) != 0);
                                if (!t56) {
                                    goto gm_lb13;
                                }
                                void * t57 = GM_LD(void *, (((uint8_t *)&F.l5) + 56));
                                gm_l8 = t57;
                                {
                                    void * t58 = (void *)((uint8_t *)&F.l7);
                                    gm_b16_8 t59;
                                    GM_ST(void *, (uint8_t *)&t59, (void *)(gm_s1k3lfare8sei));
                                    GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(3));
                                    void * t60 = gm_l8;
                                    gm_tvul7d1mdc2eq t61;
                                    gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t61, (void *)NULL, cx, NULL, t60);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tvul7d1mdc2eq t62;
                                    gm_f_node1_gpsjtpc_sso7d0d((void *)&t62, (void *)NULL, cx, NULL, t59, &t61);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t63 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t58, &t62);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb12;
                            }
gm_lb13:;
                        }
gm_lb12:;
                        {
                            {
                                uint8_t t64 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l5) + 64)) != 0);
                                if (!t64) {
                                    goto gm_lb15;
                                }
                                void * t65 = GM_LD(void *, (((uint8_t *)&F.l5) + 64));
                                gm_l9 = t65;
                                {
                                    void * t66 = (void *)((uint8_t *)&F.l7);
                                    gm_b16_8 t67;
                                    GM_ST(void *, (uint8_t *)&t67, (void *)(gm_ses9qtp6kdd22));
                                    GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(7));
                                    void * t68 = gm_l9;
                                    gm_tvul7d1mdc2eq t69;
                                    gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t69, (void *)NULL, cx, NULL, t68);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tvul7d1mdc2eq t70;
                                    gm_f_node1_gpsjtpc_sso7d0d((void *)&t70, (void *)NULL, cx, NULL, t67, &t69);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t71 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t66, &t70);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                        }
gm_lb14:;
                        {
                            void * t72 = (void *)((uint8_t *)&F.l1);
                            gm_b16_8 t73;
                            GM_ST(void *, (uint8_t *)&t73, (void *)(gm_sskduiq2hlj37));
                            GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(2));
                            gm_tvul7d1mdc2eq t74;
                            gm_f_node_dm1r8dn_sso7d0d((void *)&t74, (void *)NULL, cx, NULL, t73, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l7)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t75 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t72, &t74);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 672, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t76 = gm_l4;
            uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t77;
        }
    }
gm_lb3:;
    {
        gm_b16_8 t78;
        GM_ST(void *, (uint8_t *)&t78, (void *)(gm_svqdrhms9i231));
        GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(6));
        gm_trqfvmjtt4sij t79 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t78, &t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_effects_4fqcm0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dump_effects_4fqcm0g F;
    gm_b16_8 gm_l0; /* effects */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    gm_b16_8 t8 = gm_l0;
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
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t12) + (uintptr_t)t14 * 96), 96);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l1);
                            void * t16 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t17;
                            gm_f_dump_expr_l3bbdps((void *)&t17, (void *)NULL, cx, NULL, t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t18 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t15, &t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 251, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t20;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sgbumttiou4de));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(7));
        gm_trqfvmjtt4sij t22 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t21, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_effects_4fqcm0g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dump_effects_4fqcm0g F;
    gm_b16_8 gm_l0; /* effects */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    gm_b16_8 t8 = gm_l0;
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
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t12) + (uintptr_t)t14 * 96), 96);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l1);
                            void * t16 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t17;
                            gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t17, (void *)NULL, cx, NULL, t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t18 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t15, &t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 251, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t20;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sgbumttiou4de));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(7));
        gm_trqfvmjtt4sij t22 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t21, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) void gm_f_dump_expr_l3bbdps(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_expr_l3bbdps F;
    void * gm_l0; /* e */
    void * gm_l2; /* l */
    gm_tj2m9dbh1ekv6 gm_l3; /* s */
    uint32_t gm_l4; /* n */
    uint32_t gm_l5; /* n */
    void * gm_l6; /* l */
    gm_t9qkh0rsooc8d gm_l8; /* s */
    gm_tibupt4dmcqai gm_l9; /* s */
    uint8_t gm_l10; /* b */
    gm_t08olq97rscn3 gm_l11; /* id */
    gm_t08olq97rscn3 gm_l12; /* id */
    void * gm_l13; /* x */
    void * gm_l14; /* x */
    gm_b16_8 gm_l15; /* elems */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l19; /* op */
    void * gm_l20; /* operand */
    gm_ts6oqppjh0ba3 gm_l21; /* op */
    void * gm_l22; /* lhs */
    void * gm_l23; /* rhs */
    gm_t08olq97rscn3 gm_l25; /* c */
    void * gm_l26; /* x */
    void * gm_l27; /* lhs */
    void * gm_l28; /* rhs */
    void * gm_l29; /* x */
    void * gm_l30; /* callee */
    gm_b16_8 gm_l31; /* args */
    uint8_t gm_l32; /* trailing_comma */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    void * gm_l36; /* base */
    void * gm_l37; /* index */
    gm_tao63pk3r18v5 gm_l38; /* x */
    void * gm_l39; /* lo */
    void * gm_l40; /* hi */
    void * gm_l41; /* base */
    gm_t08olq97rscn3 gm_l42; /* n */
    void * gm_l43; /* base */
    uint32_t gm_l44; /* index */
    void * gm_l45; /* x */
    uint8_t gm_l46; /* is_const */
    void * gm_l47; /* inner */
    uint8_t gm_l48; /* is_const */
    void * gm_l49; /* inner */
    uint8_t gm_l50; /* is_const */
    void * gm_l51; /* inner */
    gm_t3mf58gv9kf3n gm_l52; /* a */
    gm_tvul7d1mdc2eq gm_l53; /* length */
    void * gm_l54; /* l */
    void * gm_l55; /* err */
    void * gm_l56; /* ok */
    void * gm_l57; /* sig */
    void * gm_l58; /* x */
    void * gm_l59; /* s */
    void * gm_l60; /* u */
    void * gm_l61; /* eff */
    gm_b16_8 gm_l62; /* attrs */
    void * gm_l63; /* inner */
    void * gm_l64; /* f */
    void * gm_l65; /* h */
    gm_b16_8 gm_l66; /* <tmp> */
    uint64_t gm_l67; /* <tmp> */
    gm_tibupt4dmcqai gm_l69; /* s */
    void * gm_l70; /* f */
    gm_b16_8 gm_l71; /* <tmp> */
    uint64_t gm_l72; /* <tmp> */
    void * gm_l74; /* i */
    void * gm_l75; /* m */
    gm_b16_8 gm_l76; /* <tmp> */
    uint64_t gm_l77; /* <tmp> */
    void * gm_l79; /* w */
    gm_t08olq97rscn3 gm_l80; /* l */
    gm_b16_8 gm_l82; /* <tmp> */
    uint64_t gm_l83; /* <tmp> */
    uint64_t gm_l84; /* i */
    gm_b16_8 gm_l86; /* set */
    gm_b16_8 gm_l88; /* <tmp> */
    uint64_t gm_l89; /* <tmp> */
    void * gm_l91; /* x */
    void * gm_l92; /* f */
    gm_t08olq97rscn3 gm_l93; /* l */
    gm_b16_8 gm_l95; /* <tmp> */
    uint64_t gm_l96; /* <tmp> */
    void * gm_l99; /* x */
    gm_t08olq97rscn3 gm_l101; /* l */
    void * gm_l102; /* x */
    gm_t08olq97rscn3 gm_l103; /* l */
    gm_t3mf58gv9kf3n gm_l104; /* r */
    void * gm_l105; /* x */
    gm_b16_8 gm_l107; /* xs */
    gm_b16_8 gm_l109; /* <tmp> */
    uint64_t gm_l110; /* <tmp> */
    GM_STACK_CHECK(&F, 8561u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l112;
    gm_b16_8 gm_l113;
    gm_b16_8 gm_l114;
    gm_b16_8 gm_l115;
    gm_ta74l48cll4ro gm_l116;
    {
        gm_trqfvmjtt4sij t133;
        gm_f_list_ccsq5cl((void *)&t133, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t133;
        void * t134 = gm_l0;
        {
            {
                {
                    uint8_t t135 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t136 = (uint8_t)(t135 == ((uint8_t)0ULL));
                    if (!t136) {
                        goto gm_lb2;
                    }
                    void * t137 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l2 = t137;
                    {
                        void * t138 = (void *)((uint8_t *)&F.l1);
                        void * t139 = gm_l2;
                        gm_b16_8 t140 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)t139)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t141 = GM_LD(gm_b16_8, ((uint8_t *)&t140));
                        gm_tvul7d1mdc2eq t142;
                        GM_ST(uint8_t, (uint8_t *)&t142 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t142 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t142 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t142 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t142 + 8), t141);
                        gm_b0_1 t143 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t138, &t142);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            void * t144 = gm_l2;
                            uint8_t t145 = (uint8_t)(((((uint8_t *)t144) + 48))[8] != 0);
                            if (!t145) {
                                goto gm_lb4;
                            }
                            gm_tj2m9dbh1ekv6 t146 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t144) + 48));
                            gm_l3 = t146;
                            void * t147 = (void *)((uint8_t *)&F.l1);
                            {
                                {
                                    uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)0ULL));
                                    if (!t149) {
                                        goto gm_lb6;
                                    }
                                    uint32_t t150 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
                                    gm_l4 = t150;
                                    uint32_t t151 = gm_l4;
                                    gm_t88rcucg1b7uk t152;
                                    GM_ST(uint32_t, ((uint8_t *)&t152 + 0), t151);
                                    gm_b16_8 t153 = gm_f_format_s4n90cc((void *)NULL, cx, NULL, t152);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&t153));
                                    gm_l113 = t154;
                                    goto gm_lb5;
                                }
gm_lb6:;
                                {
                                    uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t156 = (uint8_t)(t155 == ((uint8_t)1ULL));
                                    if (!t156) {
                                        goto gm_lb7;
                                    }
                                    uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
                                    gm_l5 = t157;
                                    uint32_t t158 = gm_l5;
                                    gm_t88rcucg1b7uk t159;
                                    GM_ST(uint32_t, ((uint8_t *)&t159 + 0), t158);
                                    gm_b16_8 t160 = gm_f_format_c0h6o29((void *)NULL, cx, NULL, t159);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
                                    gm_l113 = t161;
                                    goto gm_lb5;
                                }
gm_lb7:;
                                {
                                    uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t163 = (uint8_t)(t162 == ((uint8_t)2ULL));
                                    if (!t163) {
                                        goto gm_lb8;
                                    }
                                    gm_b16_8 t164;
                                    GM_ST(void *, (uint8_t *)&t164, (void *)(gm_s6groq37ram3h));
                                    GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(5));
                                    gm_l113 = t164;
                                    goto gm_lb5;
                                }
gm_lb8:;
                                {
                                    uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t166 = (uint8_t)(t165 == ((uint8_t)3ULL));
                                    if (!t166) {
                                        goto gm_lb9;
                                    }
                                    gm_b16_8 t167;
                                    GM_ST(void *, (uint8_t *)&t167, (void *)(gm_s0i3i86nphpsh));
                                    GM_ST(uintptr_t, (uint8_t *)&t167 + 8, (uintptr_t)(5));
                                    gm_l113 = t167;
                                    goto gm_lb5;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 354, 30);
                            }
gm_lb5:;
                            gm_b16_8 t168 = gm_l113;
                            gm_tvul7d1mdc2eq t169;
                            GM_ST(uint8_t, (uint8_t *)&t169 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t169 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t169 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t169 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t169 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t169 + 8), t168);
                            gm_b0_1 t170 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t147, &t169);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    void * t171 = gm_l2;
                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)t171) + 60));
                    if (t172) {
                        gm_b16_8 t173;
                        GM_ST(void *, (uint8_t *)&t173, (void *)(gm_ssbg0bg772d67));
                        GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(4));
                        gm_l114 = t173;
                    } else {
                        gm_b16_8 t174;
                        GM_ST(void *, (uint8_t *)&t174, (void *)(gm_sjkj5g78lejrj));
                        GM_ST(uintptr_t, (uint8_t *)&t174 + 8, (uintptr_t)(3));
                        gm_l114 = t174;
                    }
                    {
                        gm_b16_8 t175 = gm_l114;
                        gm_trqfvmjtt4sij t176 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t175, &t176);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t177 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)1ULL));
                    if (!t178) {
                        goto gm_lb10;
                    }
                    void * t179 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l6 = t179;
                    {
                        gm_trqfvmjtt4sij t180;
                        gm_f_list_uvfu1k1((void *)&t180, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l7 = t180;
                    }
                    {
                        void * t181 = gm_l6;
                        void * t182 = (void *)((uint8_t *)&F.l7);
                        gm_b0_1 t183 = gm_f_write_v26t591((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)t181)), t182);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t184 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                        gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&t185));
                        gm_tvul7d1mdc2eq t187;
                        GM_ST(uint8_t, (uint8_t *)&t187 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t187 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t187 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t187 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t187 + 8), t186);
                        gm_b0_1 t188 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t184, &t187);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            void * t189 = gm_l6;
                            uint8_t t190 = (uint8_t)(((((uint8_t *)t189) + 96))[1] != 0);
                            if (!t190) {
                                goto gm_lb12;
                            }
                            gm_t9qkh0rsooc8d t191 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t189) + 96));
                            gm_l8 = t191;
                            void * t192 = (void *)((uint8_t *)&F.l1);
                            gm_t9qkh0rsooc8d t193 = gm_l8;
                            gm_b16_8 t194 = gm_f_float_suffix_7g3bh9c(t193);
                            gm_tvul7d1mdc2eq t195;
                            GM_ST(uint8_t, (uint8_t *)&t195 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t195 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t195 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t195 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t195 + 8), t194);
                            gm_b0_1 t196 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t192, &t195);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                    }
gm_lb11:;
                    {
                        gm_b16_8 t197;
                        GM_ST(void *, (uint8_t *)&t197, (void *)(gm_s4cess8gum6i7));
                        GM_ST(uintptr_t, (uint8_t *)&t197 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t198 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t197, &t198);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t199 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)2ULL));
                    if (!t200) {
                        goto gm_lb13;
                    }
                    {
                        memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t134) + 8) + 8), 24);
                    }
                    {
                        gm_tibupt4dmcqai t201 = GM_LD(gm_tibupt4dmcqai, ((uint8_t *)&gm_l9));
                        gm_f_str_lit_a2k13t3((void *)&gm_l112, (void *)NULL, cx, NULL, &t201);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t202 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t203 = (uint8_t)(t202 == ((uint8_t)3ULL));
                    if (!t203) {
                        goto gm_lb14;
                    }
                    uint8_t t204 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 8));
                    gm_l10 = t204;
                    {
                        gm_b16_8 t205;
                        GM_ST(void *, (uint8_t *)&t205, (void *)(gm_s929lennfd3g6));
                        GM_ST(uintptr_t, (uint8_t *)&t205 + 8, (uintptr_t)(4));
                        uint8_t t206 = gm_l10;
                        if (t206) {
                            gm_b16_8 t207;
                            GM_ST(void *, (uint8_t *)&t207, (void *)(gm_sehko5bb96s6p));
                            GM_ST(uintptr_t, (uint8_t *)&t207 + 8, (uintptr_t)(4));
                            gm_l115 = t207;
                        } else {
                            gm_b16_8 t208;
                            GM_ST(void *, (uint8_t *)&t208, (void *)(gm_sogehh8t1m7tn));
                            GM_ST(uintptr_t, (uint8_t *)&t208 + 8, (uintptr_t)(5));
                            gm_l115 = t208;
                        }
                        gm_b16_8 t209 = gm_l115;
                        gm_tvul7d1mdc2eq t210;
                        GM_ST(uint8_t, (uint8_t *)&t210 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t210 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t210 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t210 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t210 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 8), t209);
                        gm_f_node1_gpsjtpc((void *)&gm_l112, (void *)NULL, cx, NULL, t205, &t210);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t211 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t212 = (uint8_t)(t211 == ((uint8_t)4ULL));
                    if (!t212) {
                        goto gm_lb15;
                    }
                    gm_b16_8 t213;
                    GM_ST(void *, (uint8_t *)&t213, (void *)(gm_squedv51820an));
                    GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(4));
                    GM_ST(uint8_t, (uint8_t *)&gm_l112 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l112 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l112 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l112 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l112 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l112 + 8), t213);
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t214 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t215 = (uint8_t)(t214 == ((uint8_t)5ULL));
                    if (!t215) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t216;
                    GM_ST(void *, (uint8_t *)&t216, (void *)(gm_sr899mamktpvo));
                    GM_ST(uintptr_t, (uint8_t *)&t216 + 8, (uintptr_t)(6));
                    GM_ST(uint8_t, (uint8_t *)&gm_l112 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l112 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l112 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l112 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l112 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l112 + 8), t216);
                    goto gm_lb1;
                }
gm_lb16:;
                {
                    uint8_t t217 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)6ULL));
                    if (!t218) {
                        goto gm_lb17;
                    }
                    {
                        memmove(((uint8_t *)&gm_l11), ((((uint8_t *)t134) + 8) + 8), 32);
                    }
                    {
                        gm_b16_8 t219;
                        GM_ST(void *, (uint8_t *)&t219, (void *)(gm_sup2jn5hml593));
                        GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(5));
                        gm_tvul7d1mdc2eq t220;
                        gm_f_ident_sx_kd0v352((void *)&t220, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l11)));
                        gm_f_node1_gpsjtpc((void *)&gm_l112, (void *)NULL, cx, NULL, t219, &t220);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb17:;
                {
                    uint8_t t221 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t222 = (uint8_t)(t221 == ((uint8_t)7ULL));
                    if (!t222) {
                        goto gm_lb18;
                    }
                    gm_b16_8 t223;
                    GM_ST(void *, (uint8_t *)&t223, (void *)(gm_snftglmif3ta2));
                    GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(10));
                    GM_ST(uint8_t, (uint8_t *)&gm_l112 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l112 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l112 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l112 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l112 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l112 + 8), t223);
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t224 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t225 = (uint8_t)(t224 == ((uint8_t)8ULL));
                    if (!t225) {
                        goto gm_lb19;
                    }
                    {
                        memmove(((uint8_t *)&gm_l12), ((((uint8_t *)t134) + 8) + 8), 32);
                    }
                    {
                        gm_b16_8 t226;
                        GM_ST(void *, (uint8_t *)&t226, (void *)(gm_sg1h22ve4uqmq));
                        GM_ST(uintptr_t, (uint8_t *)&t226 + 8, (uintptr_t)(3));
                        gm_tvul7d1mdc2eq t227;
                        gm_f_ident_sx_kd0v352((void *)&t227, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l12)));
                        gm_f_node1_gpsjtpc((void *)&gm_l112, (void *)NULL, cx, NULL, t226, &t227);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb19:;
                {
                    uint8_t t228 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t229 = (uint8_t)(t228 == ((uint8_t)9ULL));
                    if (!t229) {
                        goto gm_lb20;
                    }
                    void * t230 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l13 = t230;
                    {
                        gm_b16_8 t231;
                        GM_ST(void *, (uint8_t *)&t231, (void *)(gm_s7s32h358ordg));
                        GM_ST(uintptr_t, (uint8_t *)&t231 + 8, (uintptr_t)(5));
                        void * t232 = gm_l13;
                        gm_tvul7d1mdc2eq t233;
                        gm_f_dump_expr_l3bbdps((void *)&t233, (void *)NULL, cx, NULL, t232);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&gm_l112, (void *)NULL, cx, NULL, t231, &t233);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    uint8_t t234 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t235 = (uint8_t)(t234 == ((uint8_t)11ULL));
                    if (!t235) {
                        goto gm_lb21;
                    }
                    void * t236 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l14 = t236;
                    {
                        gm_b16_8 t237;
                        GM_ST(void *, (uint8_t *)&t237, (void *)(gm_s2f5ea3l0ep8h));
                        GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(8));
                        void * t238 = gm_l14;
                        gm_tvul7d1mdc2eq t239;
                        gm_f_dump_expr_l3bbdps((void *)&t239, (void *)NULL, cx, NULL, t238);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&gm_l112, (void *)NULL, cx, NULL, t237, &t239);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb21:;
                {
                    uint8_t t240 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t241 = (uint8_t)(t240 == ((uint8_t)10ULL));
                    if (!t241) {
                        goto gm_lb22;
                    }
                    gm_b16_8 t242 = GM_LD(gm_b16_8, ((((uint8_t *)t134) + 8) + 8));
                    gm_l15 = t242;
                    gm_b16_8 t243 = gm_l15;
                    gm_l16 = t243;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t244 = gm_l17;
                            uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t246 = (t244 < t245);
                            if (!t246) {
                                goto gm_lb23;
                            }
                            {
                                void * t247 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t249 = gm_l17;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l18), (((uint8_t *)t247) + (uintptr_t)t249 * 144), 144);
                                        }
                                        {
                                            void * t250 = (void *)((uint8_t *)&F.l1);
                                            void * t251 = (void *)((uint8_t *)&F.l18);
                                            gm_tvul7d1mdc2eq t252;
                                            gm_f_dump_tuple_elem_bul8rgi((void *)&t252, (void *)NULL, cx, NULL, t251);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t253 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t250, &t252);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb26;
                                    }
gm_lb27:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 380, 13);
                                }
gm_lb26:;
                            }
gm_lb25:;
                            uint64_t t254 = gm_l17;
                            uint64_t t255 = (uint64_t)((uint64_t)t254 + (uint64_t)((uint64_t)1ULL));
                            gm_l17 = t255;
                        }
                    }
gm_lb23:;
                    {
                        gm_b16_8 t256;
                        GM_ST(void *, (uint8_t *)&t256, (void *)(gm_sk83con0mdsfe));
                        GM_ST(uintptr_t, (uint8_t *)&t256 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t257 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t256, &t257);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb22:;
            }
            {
                {
                    uint8_t t258 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)12ULL));
                    if (!t259) {
                        goto gm_lb28;
                    }
                    gm_t9qkh0rsooc8d t260 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t134) + 8) + 8));
                    gm_l19 = t260;
                    void * t261 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l20 = t261;
                    {
                        gm_b16_8 t262;
                        GM_ST(void *, (uint8_t *)&t262, (void *)(gm_sbiv3c5qa6ipi));
                        GM_ST(uintptr_t, (uint8_t *)&t262 + 8, (uintptr_t)(5));
                        gm_t9qkh0rsooc8d t263 = gm_l19;
                        gm_b16_8 t264 = gm_f_unop_name_j99tcv9(t263);
                        void * t265 = gm_l20;
                        gm_tvul7d1mdc2eq t266;
                        GM_ST(uint8_t, (uint8_t *)&t266 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t266 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t266 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t266 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t266 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t266 + 8), t264);
                        gm_tvul7d1mdc2eq t267;
                        gm_f_dump_expr_l3bbdps((void *)&t267, (void *)NULL, cx, NULL, t265);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat((void *)&gm_l112, (void *)NULL, cx, NULL, t262, &t266, &t267);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    uint8_t t268 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t269 = (uint8_t)(t268 == ((uint8_t)13ULL));
                    if (!t269) {
                        goto gm_lb29;
                    }
                    gm_ts6oqppjh0ba3 t270 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t134) + 8) + 8));
                    gm_l21 = t270;
                    void * t271 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l22 = t271;
                    void * t272 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 16));
                    gm_l23 = t272;
                    {
                        void * t273 = (void *)((uint8_t *)&F.l1);
                        gm_ts6oqppjh0ba3 t274 = gm_l21;
                        gm_b16_8 t275 = gm_f_binop_name_1d6k17q(t274);
                        gm_tvul7d1mdc2eq t276;
                        GM_ST(uint8_t, (uint8_t *)&t276 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t276 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t276 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t276 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t276 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t276 + 8), t275);
                        gm_b0_1 t277 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t273, &t276);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t278 = (void *)((uint8_t *)&F.l1);
                        void * t279 = gm_l22;
                        gm_tvul7d1mdc2eq t280;
                        gm_f_dump_expr_l3bbdps((void *)&t280, (void *)NULL, cx, NULL, t279);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t281 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t278, &t280);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t282 = (void *)((uint8_t *)&F.l1);
                        void * t283 = gm_l23;
                        gm_tvul7d1mdc2eq t284;
                        gm_f_dump_expr_l3bbdps((void *)&t284, (void *)NULL, cx, NULL, t283);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t285 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t282, &t284);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t286;
                        GM_ST(void *, (uint8_t *)&t286, (void *)(gm_s8e72gdumihb1));
                        GM_ST(uintptr_t, (uint8_t *)&t286 + 8, (uintptr_t)(6));
                        gm_trqfvmjtt4sij t287 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t286, &t287);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb29:;
                {
                    uint8_t t288 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t289 = (uint8_t)(t288 == ((uint8_t)14ULL));
                    if (!t289) {
                        goto gm_lb30;
                    }
                    {
                        memmove(((uint8_t *)&F.l24), ((((uint8_t *)t134) + 8) + 8), 64);
                    }
                    {
                        void * t290 = (void *)((uint8_t *)&F.l1);
                        void * t291 = GM_LD(void *, ((uint8_t *)&F.l24));
                        gm_tvul7d1mdc2eq t292;
                        gm_f_dump_expr_l3bbdps((void *)&t292, (void *)NULL, cx, NULL, t291);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t293 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t290, &t292);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t294 = (uint8_t)(((((uint8_t *)&F.l24) + 8))[32] != 0);
                            if (!t294) {
                                goto gm_lb32;
                            }
                            {
                                memmove(((uint8_t *)&gm_l25), (((uint8_t *)&F.l24) + 8), 32);
                            }
                            {
                                void * t295 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t296;
                                GM_ST(void *, (uint8_t *)&t296, (void *)(gm_sqrfl54mgc34i));
                                GM_ST(uintptr_t, (uint8_t *)&t296 + 8, (uintptr_t)(7));
                                gm_tvul7d1mdc2eq t297;
                                gm_f_ident_sx_kd0v352((void *)&t297, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l25)));
                                gm_tvul7d1mdc2eq t298;
                                gm_f_node1_gpsjtpc((void *)&t298, (void *)NULL, cx, NULL, t296, &t297);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t299 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t295, &t298);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb31;
                        }
gm_lb32:;
                    }
gm_lb31:;
                    {
                        void * t300 = (void *)((uint8_t *)&F.l1);
                        void * t301 = GM_LD(void *, (((uint8_t *)&F.l24) + 48));
                        gm_tvul7d1mdc2eq t302;
                        gm_f_dump_expr_l3bbdps((void *)&t302, (void *)NULL, cx, NULL, t301);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t303 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t300, &t302);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t304;
                        GM_ST(void *, (uint8_t *)&t304, (void *)(gm_s9es2tos1bhfp));
                        GM_ST(uintptr_t, (uint8_t *)&t304 + 8, (uintptr_t)(4));
                        gm_trqfvmjtt4sij t305 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t304, &t305);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb30:;
            }
            {
                {
                    uint8_t t306 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t307 = (uint8_t)(t306 == ((uint8_t)15ULL));
                    if (!t307) {
                        goto gm_lb33;
                    }
                    void * t308 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l26 = t308;
                    {
                        gm_b16_8 t309;
                        GM_ST(void *, (uint8_t *)&t309, (void *)(gm_s0mm4r75od12l));
                        GM_ST(uintptr_t, (uint8_t *)&t309 + 8, (uintptr_t)(6));
                        void * t310 = gm_l26;
                        gm_tvul7d1mdc2eq t311;
                        gm_f_dump_expr_l3bbdps((void *)&t311, (void *)NULL, cx, NULL, t310);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&gm_l112, (void *)NULL, cx, NULL, t309, &t311);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb33:;
                {
                    uint8_t t312 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t313 = (uint8_t)(t312 == ((uint8_t)16ULL));
                    if (!t313) {
                        goto gm_lb34;
                    }
                    void * t314 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l27 = t314;
                    void * t315 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l28 = t315;
                    {
                        gm_b16_8 t316;
                        GM_ST(void *, (uint8_t *)&t316, (void *)(gm_s79a8ngj68lbf));
                        GM_ST(uintptr_t, (uint8_t *)&t316 + 8, (uintptr_t)(4));
                        void * t317 = gm_l27;
                        gm_tvul7d1mdc2eq t318;
                        gm_f_dump_expr_l3bbdps((void *)&t318, (void *)NULL, cx, NULL, t317);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t319 = gm_l28;
                        gm_tvul7d1mdc2eq t320;
                        gm_f_dump_expr_l3bbdps((void *)&t320, (void *)NULL, cx, NULL, t319);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat((void *)&gm_l112, (void *)NULL, cx, NULL, t316, &t318, &t320);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb34:;
                {
                    uint8_t t321 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t322 = (uint8_t)(t321 == ((uint8_t)17ULL));
                    if (!t322) {
                        goto gm_lb35;
                    }
                    void * t323 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l29 = t323;
                    {
                        gm_b16_8 t324;
                        GM_ST(void *, (uint8_t *)&t324, (void *)(gm_sh4niqnmh73co));
                        GM_ST(uintptr_t, (uint8_t *)&t324 + 8, (uintptr_t)(5));
                        void * t325 = gm_l29;
                        gm_tvul7d1mdc2eq t326;
                        gm_f_dump_expr_l3bbdps((void *)&t326, (void *)NULL, cx, NULL, t325);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&gm_l112, (void *)NULL, cx, NULL, t324, &t326);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb35:;
                {
                    uint8_t t327 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t328 = (uint8_t)(t327 == ((uint8_t)18ULL));
                    if (!t328) {
                        goto gm_lb36;
                    }
                    void * t329 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l30 = t329;
                    gm_b16_8 t330 = GM_LD(gm_b16_8, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l31 = t330;
                    uint8_t t331 = GM_LD(uint8_t, (((((uint8_t *)t134) + 8) + 8) + 24));
                    gm_l32 = t331;
                    {
                        void * t332 = (void *)((uint8_t *)&F.l1);
                        void * t333 = gm_l30;
                        gm_tvul7d1mdc2eq t334;
                        gm_f_dump_expr_l3bbdps((void *)&t334, (void *)NULL, cx, NULL, t333);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t335 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t332, &t334);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t336 = gm_l31;
                    gm_l33 = t336;
                    gm_l34 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t337 = gm_l34;
                            uint64_t t338 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                            uint8_t t339 = (t337 < t338);
                            if (!t339) {
                                goto gm_lb37;
                            }
                            {
                                void * t340 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                uint64_t t341 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                uint64_t t342 = gm_l34;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l35), (((uint8_t *)t340) + (uintptr_t)t342 * 152), 152);
                                        }
                                        {
                                            void * t343 = (void *)((uint8_t *)&F.l1);
                                            void * t344 = (void *)((uint8_t *)&F.l35);
                                            gm_tvul7d1mdc2eq t345;
                                            gm_f_dump_arg_9iv8pdv((void *)&t345, (void *)NULL, cx, NULL, t344);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t346 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t343, &t345);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb40;
                                    }
gm_lb41:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 401, 13);
                                }
gm_lb40:;
                            }
gm_lb39:;
                            uint64_t t347 = gm_l34;
                            uint64_t t348 = (uint64_t)((uint64_t)t347 + (uint64_t)((uint64_t)1ULL));
                            gm_l34 = t348;
                        }
                    }
gm_lb37:;
                    uint8_t t349 = gm_l32;
                    if (t349) {
                        void * t350 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t351;
                        GM_ST(void *, (uint8_t *)&t351, (void *)(gm_srq9bjb7d7qo7));
                        GM_ST(uintptr_t, (uint8_t *)&t351 + 8, (uintptr_t)(14));
                        gm_tvul7d1mdc2eq t352;
                        GM_ST(uint8_t, (uint8_t *)&t352 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t352 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t352 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t352 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t352 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t352 + 8), t351);
                        gm_b0_1 t353 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t350, &t352);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t354;
                        GM_ST(void *, (uint8_t *)&t354, (void *)(gm_spbv5h8c0ukao));
                        GM_ST(uintptr_t, (uint8_t *)&t354 + 8, (uintptr_t)(4));
                        gm_trqfvmjtt4sij t355 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t354, &t355);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb36:;
            }
            {
                {
                    uint8_t t356 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t357 = (uint8_t)(t356 == ((uint8_t)19ULL));
                    if (!t357) {
                        goto gm_lb42;
                    }
                    void * t358 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l36 = t358;
                    void * t359 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l37 = t359;
                    {
                        gm_b16_8 t360;
                        GM_ST(void *, (uint8_t *)&t360, (void *)(gm_s5dbqnns2epkg));
                        GM_ST(uintptr_t, (uint8_t *)&t360 + 8, (uintptr_t)(5));
                        void * t361 = gm_l36;
                        gm_tvul7d1mdc2eq t362;
                        gm_f_dump_expr_l3bbdps((void *)&t362, (void *)NULL, cx, NULL, t361);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t363 = gm_l37;
                        gm_tvul7d1mdc2eq t364;
                        gm_f_dump_expr_l3bbdps((void *)&t364, (void *)NULL, cx, NULL, t363);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat((void *)&gm_l112, (void *)NULL, cx, NULL, t360, &t362, &t364);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb42:;
                {
                    uint8_t t365 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t366 = (uint8_t)(t365 == ((uint8_t)20ULL));
                    if (!t366) {
                        goto gm_lb43;
                    }
                    {
                        memmove(((uint8_t *)&gm_l38), ((((uint8_t *)t134) + 8) + 8), 32);
                    }
                    {
                        void * t367 = (void *)((uint8_t *)&F.l1);
                        void * t368 = GM_LD(void *, ((uint8_t *)&gm_l38));
                        gm_tvul7d1mdc2eq t369;
                        gm_f_dump_expr_l3bbdps((void *)&t369, (void *)NULL, cx, NULL, t368);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t370 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t367, &t369);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t371 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l38) + 8)) != 0);
                            if (!t371) {
                                goto gm_lb45;
                            }
                            void * t372 = GM_LD(void *, (((uint8_t *)&gm_l38) + 8));
                            gm_l39 = t372;
                            {
                                void * t373 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t374;
                                GM_ST(void *, (uint8_t *)&t374, (void *)(gm_s3bakerohlr2a));
                                GM_ST(uintptr_t, (uint8_t *)&t374 + 8, (uintptr_t)(2));
                                void * t375 = gm_l39;
                                gm_tvul7d1mdc2eq t376;
                                gm_f_dump_expr_l3bbdps((void *)&t376, (void *)NULL, cx, NULL, t375);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tvul7d1mdc2eq t377;
                                gm_f_node1_gpsjtpc((void *)&t377, (void *)NULL, cx, NULL, t374, &t376);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t378 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t373, &t377);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb44;
                        }
gm_lb45:;
                    }
gm_lb44:;
                    {
                        {
                            uint8_t t379 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l38) + 16)) != 0);
                            if (!t379) {
                                goto gm_lb47;
                            }
                            void * t380 = GM_LD(void *, (((uint8_t *)&gm_l38) + 16));
                            gm_l40 = t380;
                            {
                                void * t381 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t382;
                                GM_ST(void *, (uint8_t *)&t382, (void *)(gm_samlp70hmirme));
                                GM_ST(uintptr_t, (uint8_t *)&t382 + 8, (uintptr_t)(2));
                                void * t383 = gm_l40;
                                gm_tvul7d1mdc2eq t384;
                                gm_f_dump_expr_l3bbdps((void *)&t384, (void *)NULL, cx, NULL, t383);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tvul7d1mdc2eq t385;
                                gm_f_node1_gpsjtpc((void *)&t385, (void *)NULL, cx, NULL, t382, &t384);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t386 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t381, &t385);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb46;
                        }
gm_lb47:;
                    }
gm_lb46:;
                    uint8_t t387 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 24));
                    if (t387) {
                        void * t388 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t389;
                        GM_ST(void *, (uint8_t *)&t389, (void *)(gm_s3ia9jm7npe6t));
                        GM_ST(uintptr_t, (uint8_t *)&t389 + 8, (uintptr_t)(9));
                        gm_tvul7d1mdc2eq t390;
                        GM_ST(uint8_t, (uint8_t *)&t390 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t390 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t390 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t390 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t390 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t390 + 8), t389);
                        gm_b0_1 t391 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t388, &t390);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t392;
                        GM_ST(void *, (uint8_t *)&t392, (void *)(gm_ss496b65r9omj));
                        GM_ST(uintptr_t, (uint8_t *)&t392 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t393 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t392, &t393);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb43:;
            }
            {
                {
                    uint8_t t394 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t395 = (uint8_t)(t394 == ((uint8_t)21ULL));
                    if (!t395) {
                        goto gm_lb48;
                    }
                    void * t396 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l41 = t396;
                    {
                        memmove(((uint8_t *)&gm_l42), (((((uint8_t *)t134) + 8) + 8) + 8), 32);
                    }
                    {
                        gm_b16_8 t397;
                        GM_ST(void *, (uint8_t *)&t397, (void *)(gm_s1jboc8lkvac0));
                        GM_ST(uintptr_t, (uint8_t *)&t397 + 8, (uintptr_t)(5));
                        void * t398 = gm_l41;
                        gm_tvul7d1mdc2eq t399;
                        gm_f_dump_expr_l3bbdps((void *)&t399, (void *)NULL, cx, NULL, t398);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t400;
                        gm_f_ident_sx_kd0v352((void *)&t400, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l42)));
                        gm_f_node2_b4qpqat((void *)&gm_l112, (void *)NULL, cx, NULL, t397, &t399, &t400);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb48:;
                {
                    uint8_t t401 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t402 = (uint8_t)(t401 == ((uint8_t)22ULL));
                    if (!t402) {
                        goto gm_lb49;
                    }
                    void * t403 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l43 = t403;
                    uint32_t t404 = GM_LD(uint32_t, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l44 = t404;
                    {
                        gm_b16_8 t405;
                        GM_ST(void *, (uint8_t *)&t405, (void *)(gm_s7ntlu0vonte9));
                        GM_ST(uintptr_t, (uint8_t *)&t405 + 8, (uintptr_t)(11));
                        void * t406 = gm_l43;
                        gm_tvul7d1mdc2eq t407;
                        gm_f_dump_expr_l3bbdps((void *)&t407, (void *)NULL, cx, NULL, t406);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t408 = gm_l44;
                        gm_t88rcucg1b7uk t409;
                        GM_ST(uint32_t, ((uint8_t *)&t409 + 0), t408);
                        gm_b16_8 t410 = gm_f_format_32n178h((void *)NULL, cx, NULL, t409);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)&t410));
                        gm_tvul7d1mdc2eq t412;
                        GM_ST(uint8_t, (uint8_t *)&t412 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t412 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t412 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t412 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t412 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t412 + 8), t411);
                        gm_f_node2_b4qpqat((void *)&gm_l112, (void *)NULL, cx, NULL, t405, &t407, &t412);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb49:;
                {
                    uint8_t t413 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t414 = (uint8_t)(t413 == ((uint8_t)23ULL));
                    if (!t414) {
                        goto gm_lb50;
                    }
                    void * t415 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l45 = t415;
                    {
                        gm_b16_8 t416;
                        GM_ST(void *, (uint8_t *)&t416, (void *)(gm_s8aj3oag1l1u0));
                        GM_ST(uintptr_t, (uint8_t *)&t416 + 8, (uintptr_t)(13));
                        void * t417 = gm_l45;
                        gm_tvul7d1mdc2eq t418;
                        gm_f_dump_expr_l3bbdps((void *)&t418, (void *)NULL, cx, NULL, t417);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&gm_l112, (void *)NULL, cx, NULL, t416, &t418);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb50:;
                {
                    uint8_t t419 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t420 = (uint8_t)(t419 == ((uint8_t)24ULL));
                    if (!t420) {
                        goto gm_lb51;
                    }
                    uint8_t t421 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 8));
                    gm_l46 = t421;
                    void * t422 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l47 = t422;
                    gm_b16_8 t423;
                    GM_ST(void *, (uint8_t *)&t423, (void *)(gm_svvuql4te1jp4));
                    GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(8));
                    uint8_t t424 = gm_l46;
                    void * t425 = gm_l47;
                    gm_f_const_type_o8v21gi((void *)&gm_l112, (void *)NULL, cx, NULL, t423, t424, t425);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    uint8_t t426 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t427 = (uint8_t)(t426 == ((uint8_t)25ULL));
                    if (!t427) {
                        goto gm_lb52;
                    }
                    uint8_t t428 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 8));
                    gm_l48 = t428;
                    void * t429 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l49 = t429;
                    gm_b16_8 t430;
                    GM_ST(void *, (uint8_t *)&t430, (void *)(gm_s0gu0jo9fq1ca));
                    GM_ST(uintptr_t, (uint8_t *)&t430 + 8, (uintptr_t)(10));
                    uint8_t t431 = gm_l48;
                    void * t432 = gm_l49;
                    gm_f_const_type_o8v21gi((void *)&gm_l112, (void *)NULL, cx, NULL, t430, t431, t432);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb52:;
            }
            {
                {
                    uint8_t t433 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t434 = (uint8_t)(t433 == ((uint8_t)26ULL));
                    if (!t434) {
                        goto gm_lb53;
                    }
                    uint8_t t435 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 8));
                    gm_l50 = t435;
                    void * t436 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l51 = t436;
                    gm_b16_8 t437;
                    GM_ST(void *, (uint8_t *)&t437, (void *)(gm_sgf1euukkdve3));
                    GM_ST(uintptr_t, (uint8_t *)&t437 + 8, (uintptr_t)(13));
                    uint8_t t438 = gm_l50;
                    void * t439 = gm_l51;
                    gm_f_const_type_o8v21gi((void *)&gm_l112, (void *)NULL, cx, NULL, t437, t438, t439);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    uint8_t t440 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t441 = (uint8_t)(t440 == ((uint8_t)27ULL));
                    if (!t441) {
                        goto gm_lb54;
                    }
                    gm_t3mf58gv9kf3n t442 = GM_LD(gm_t3mf58gv9kf3n, ((((uint8_t *)t134) + 8) + 8));
                    gm_l52 = t442;
                    {
                        gm_b16_8 t443;
                        GM_ST(void *, (uint8_t *)&t443, (void *)(gm_sfdbfrv46lihd));
                        GM_ST(uintptr_t, (uint8_t *)&t443 + 8, (uintptr_t)(1));
                        GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l53 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l53 + 8), t443);
                    }
                    {
                        {
                            uint8_t t444 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l52)) != 0);
                            if (!t444) {
                                goto gm_lb56;
                            }
                            void * t445 = GM_LD(void *, ((uint8_t *)&gm_l52));
                            gm_l54 = t445;
                            void * t446 = gm_l54;
                            gm_f_dump_expr_l3bbdps((void *)&gm_l53, (void *)NULL, cx, NULL, t446);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb55;
                        }
gm_lb56:;
                    }
gm_lb55:;
                    {
                        gm_b16_8 t447;
                        GM_ST(void *, (uint8_t *)&t447, (void *)(gm_smedhknhdrf46));
                        GM_ST(uintptr_t, (uint8_t *)&t447 + 8, (uintptr_t)(10));
                        void * t448 = GM_LD(void *, (((uint8_t *)&gm_l52) + 8));
                        gm_tvul7d1mdc2eq t449 = GM_LD(gm_tvul7d1mdc2eq, ((uint8_t *)&gm_l53));
                        gm_tvul7d1mdc2eq t450;
                        gm_f_dump_expr_l3bbdps((void *)&t450, (void *)NULL, cx, NULL, t448);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat((void *)&gm_l112, (void *)NULL, cx, NULL, t447, &t449, &t450);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb54:;
                {
                    uint8_t t451 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t452 = (uint8_t)(t451 == ((uint8_t)28ULL));
                    if (!t452) {
                        goto gm_lb57;
                    }
                    void * t453 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l55 = t453;
                    void * t454 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l56 = t454;
                    {
                        gm_b16_8 t455;
                        GM_ST(void *, (uint8_t *)&t455, (void *)(gm_s3r7cg0hbrkdg));
                        GM_ST(uintptr_t, (uint8_t *)&t455 + 8, (uintptr_t)(16));
                        void * t456 = gm_l55;
                        gm_tvul7d1mdc2eq t457;
                        gm_f_dump_expr_l3bbdps((void *)&t457, (void *)NULL, cx, NULL, t456);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t458 = gm_l56;
                        gm_tvul7d1mdc2eq t459;
                        gm_f_dump_expr_l3bbdps((void *)&t459, (void *)NULL, cx, NULL, t458);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat((void *)&gm_l112, (void *)NULL, cx, NULL, t455, &t457, &t459);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb57:;
                {
                    uint8_t t460 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t461 = (uint8_t)(t460 == ((uint8_t)29ULL));
                    if (!t461) {
                        goto gm_lb58;
                    }
                    void * t462 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l57 = t462;
                    {
                        gm_b16_8 t463;
                        GM_ST(void *, (uint8_t *)&t463, (void *)(gm_s252dj7ek002d));
                        GM_ST(uintptr_t, (uint8_t *)&t463 + 8, (uintptr_t)(7));
                        void * t464 = gm_l57;
                        gm_trqfvmjtt4sij t465;
                        gm_f_list_ccsq5cl((void *)&t465, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_dump_fn_sig_4ip3qer((void *)&gm_l112, (void *)NULL, cx, NULL, t463, t464, &t465);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb58:;
            }
            {
                {
                    uint8_t t466 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t467 = (uint8_t)(t466 == ((uint8_t)30ULL));
                    if (!t467) {
                        goto gm_lb59;
                    }
                    void * t468 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l58 = t468;
                    {
                        gm_b16_8 t469;
                        GM_ST(void *, (uint8_t *)&t469, (void *)(gm_sa26g0ksgdkma));
                        GM_ST(uintptr_t, (uint8_t *)&t469 + 8, (uintptr_t)(9));
                        void * t470 = gm_l58;
                        gm_tvul7d1mdc2eq t471;
                        gm_f_dump_expr_l3bbdps((void *)&t471, (void *)NULL, cx, NULL, t470);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&gm_l112, (void *)NULL, cx, NULL, t469, &t471);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb59:;
                {
                    uint8_t t472 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t473 = (uint8_t)(t472 == ((uint8_t)31ULL));
                    if (!t473) {
                        goto gm_lb60;
                    }
                    void * t474 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l59 = t474;
                    void * t475 = gm_l59;
                    gm_f_dump_struct_lit_n9dqlnm((void *)&gm_l112, (void *)NULL, cx, NULL, t475);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb60:;
                {
                    uint8_t t476 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t477 = (uint8_t)(t476 == ((uint8_t)32ULL));
                    if (!t477) {
                        goto gm_lb61;
                    }
                    void * t478 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l60 = t478;
                    void * t479 = gm_l60;
                    gm_f_dump_union_lit_leu6qp2((void *)&gm_l112, (void *)NULL, cx, NULL, t479);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb61:;
                {
                    uint8_t t480 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t481 = (uint8_t)(t480 == ((uint8_t)33ULL));
                    if (!t481) {
                        goto gm_lb62;
                    }
                    void * t482 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l61 = t482;
                    void * t483 = gm_l61;
                    gm_f_dump_effect_lit_4vqnm1n((void *)&gm_l112, (void *)NULL, cx, NULL, t483);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb62:;
                {
                    uint8_t t484 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t485 = (uint8_t)(t484 == ((uint8_t)34ULL));
                    if (!t485) {
                        goto gm_lb63;
                    }
                    gm_b16_8 t486 = GM_LD(gm_b16_8, ((((uint8_t *)t134) + 8) + 8));
                    gm_l62 = t486;
                    void * t487 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 16));
                    gm_l63 = t487;
                    void * t488 = (void *)((uint8_t *)&F.l1);
                    gm_b16_8 t489 = gm_l62;
                    gm_b16_8 t490 = GM_LD(gm_b16_8, ((uint8_t *)&t489));
                    gm_b0_1 t491 = gm_f_push_attrs_a5l439c((void *)NULL, cx, NULL, t488, t490);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t492 = (void *)((uint8_t *)&F.l1);
                        void * t493 = gm_l63;
                        gm_tvul7d1mdc2eq t494;
                        gm_f_dump_expr_l3bbdps((void *)&t494, (void *)NULL, cx, NULL, t493);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t495 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t492, &t494);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t496;
                        GM_ST(void *, (uint8_t *)&t496, (void *)(gm_s167ok8osvuve));
                        GM_ST(uintptr_t, (uint8_t *)&t496 + 8, (uintptr_t)(10));
                        gm_trqfvmjtt4sij t497 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t496, &t497);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb63:;
                {
                    uint8_t t498 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t499 = (uint8_t)(t498 == ((uint8_t)35ULL));
                    if (!t499) {
                        goto gm_lb64;
                    }
                    void * t500 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l64 = t500;
                    void * t501 = gm_l64;
                    gm_f_dump_fn_lit_tchlprc((void *)&gm_l112, (void *)NULL, cx, NULL, t501);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb64:;
            }
            {
                {
                    uint8_t t502 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t503 = (uint8_t)(t502 == ((uint8_t)36ULL));
                    if (!t503) {
                        goto gm_lb65;
                    }
                    void * t504 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l65 = t504;
                    {
                        void * t505 = (void *)((uint8_t *)&F.l1);
                        void * t506 = gm_l65;
                        void * t507 = GM_LD(void *, ((uint8_t *)t506));
                        gm_tvul7d1mdc2eq t508;
                        gm_f_dump_expr_l3bbdps((void *)&t508, (void *)NULL, cx, NULL, t507);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t509 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t505, &t508);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t510 = gm_l65;
                    gm_b16_8 t511 = GM_LD(gm_b16_8, (((uint8_t *)t510) + 8));
                    gm_l66 = t511;
                    gm_l67 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t512 = gm_l67;
                            uint64_t t513 = GM_LD(uint64_t, (((uint8_t *)&gm_l66) + 8));
                            uint8_t t514 = (t512 < t513);
                            if (!t514) {
                                goto gm_lb66;
                            }
                            {
                                void * t515 = GM_LD(void *, ((uint8_t *)&gm_l66));
                                uint64_t t516 = GM_LD(uint64_t, (((uint8_t *)&gm_l66) + 8));
                                uint64_t t517 = gm_l67;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l68), (((uint8_t *)t515) + (uintptr_t)t517 * 72), 72);
                                        }
                                        {
                                            void * t518 = (void *)((uint8_t *)&F.l1);
                                            void * t519 = (void *)((uint8_t *)&F.l68);
                                            gm_tvul7d1mdc2eq t520;
                                            gm_f_dump_clause_kje51q9((void *)&t520, (void *)NULL, cx, NULL, t519);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t521 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t518, &t520);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb69;
                                    }
gm_lb70:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 438, 13);
                                }
gm_lb69:;
                            }
gm_lb68:;
                            uint64_t t522 = gm_l67;
                            uint64_t t523 = (uint64_t)((uint64_t)t522 + (uint64_t)((uint64_t)1ULL));
                            gm_l67 = t523;
                        }
                    }
gm_lb66:;
                    {
                        gm_b16_8 t524;
                        GM_ST(void *, (uint8_t *)&t524, (void *)(gm_sic5vsema0r36));
                        GM_ST(uintptr_t, (uint8_t *)&t524 + 8, (uintptr_t)(7));
                        gm_trqfvmjtt4sij t525 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_bnode_hu9fd4q((void *)&gm_l112, (void *)NULL, cx, NULL, t524, &t525);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb65:;
                {
                    uint8_t t526 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t527 = (uint8_t)(t526 == ((uint8_t)37ULL));
                    if (!t527) {
                        goto gm_lb71;
                    }
                    {
                        memmove(((uint8_t *)&gm_l69), ((((uint8_t *)t134) + 8) + 8), 24);
                    }
                    {
                        gm_b16_8 t528;
                        GM_ST(void *, (uint8_t *)&t528, (void *)(gm_sg3kpa3h16no3));
                        GM_ST(uintptr_t, (uint8_t *)&t528 + 8, (uintptr_t)(6));
                        gm_tvul7d1mdc2eq t529;
                        gm_f_str_lit_a2k13t3((void *)&t529, (void *)NULL, cx, NULL, &(*(gm_tibupt4dmcqai *)((uint8_t *)&gm_l69)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&gm_l112, (void *)NULL, cx, NULL, t528, &t529);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb71:;
                {
                    uint8_t t530 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t531 = (uint8_t)(t530 == ((uint8_t)38ULL));
                    if (!t531) {
                        goto gm_lb72;
                    }
                    void * t532 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l70 = t532;
                    {
                        void * t533 = (void *)((uint8_t *)&F.l1);
                        void * t534 = gm_l70;
                        gm_tvul7d1mdc2eq t535;
                        gm_f_str_lit_a2k13t3((void *)&t535, (void *)NULL, cx, NULL, &(*(gm_tibupt4dmcqai *)((uint8_t *)t534)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t536 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t533, &t535);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t537 = gm_l70;
                    gm_b16_8 t538 = GM_LD(gm_b16_8, (((uint8_t *)t537) + 24));
                    gm_l71 = t538;
                    gm_l72 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t539 = gm_l72;
                            uint64_t t540 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                            uint8_t t541 = (t539 < t540);
                            if (!t541) {
                                goto gm_lb73;
                            }
                            {
                                void * t542 = GM_LD(void *, ((uint8_t *)&gm_l71));
                                uint64_t t543 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                                uint64_t t544 = gm_l72;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l73), (((uint8_t *)t542) + (uintptr_t)t544 * 144), 144);
                                        }
                                        {
                                            void * t545 = (void *)((uint8_t *)&F.l1);
                                            void * t546 = (void *)((uint8_t *)&F.l73);
                                            gm_tvul7d1mdc2eq t547;
                                            gm_f_dump_foreign_member_vrht12f((void *)&t547, (void *)NULL, cx, NULL, t546);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t548 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t545, &t547);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb76;
                                    }
gm_lb77:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 444, 13);
                                }
gm_lb76:;
                            }
gm_lb75:;
                            uint64_t t549 = gm_l72;
                            uint64_t t550 = (uint64_t)((uint64_t)t549 + (uint64_t)((uint64_t)1ULL));
                            gm_l72 = t550;
                        }
                    }
gm_lb73:;
                    {
                        gm_b16_8 t551;
                        GM_ST(void *, (uint8_t *)&t551, (void *)(gm_sv0fbf330lmcd));
                        GM_ST(uintptr_t, (uint8_t *)&t551 + 8, (uintptr_t)(7));
                        gm_trqfvmjtt4sij t552 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_bnode_hu9fd4q((void *)&gm_l112, (void *)NULL, cx, NULL, t551, &t552);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb72:;
            }
            {
                {
                    uint8_t t553 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t554 = (uint8_t)(t553 == ((uint8_t)39ULL));
                    if (!t554) {
                        goto gm_lb78;
                    }
                    void * t555 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l74 = t555;
                    void * t556 = gm_l74;
                    gm_f_dump_if_3qo5nul((void *)&gm_l112, (void *)NULL, cx, NULL, t556);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb78:;
                {
                    uint8_t t557 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t558 = (uint8_t)(t557 == ((uint8_t)40ULL));
                    if (!t558) {
                        goto gm_lb79;
                    }
                    void * t559 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l75 = t559;
                    {
                        void * t560 = (void *)((uint8_t *)&F.l1);
                        void * t561 = gm_l75;
                        void * t562 = GM_LD(void *, ((uint8_t *)t561));
                        gm_tvul7d1mdc2eq t563;
                        gm_f_dump_expr_l3bbdps((void *)&t563, (void *)NULL, cx, NULL, t562);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t564 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t560, &t563);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t565 = gm_l75;
                    gm_b16_8 t566 = GM_LD(gm_b16_8, (((uint8_t *)t565) + 8));
                    gm_l76 = t566;
                    gm_l77 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t567 = gm_l77;
                            uint64_t t568 = GM_LD(uint64_t, (((uint8_t *)&gm_l76) + 8));
                            uint8_t t569 = (t567 < t568);
                            if (!t569) {
                                goto gm_lb80;
                            }
                            {
                                void * t570 = GM_LD(void *, ((uint8_t *)&gm_l76));
                                uint64_t t571 = GM_LD(uint64_t, (((uint8_t *)&gm_l76) + 8));
                                uint64_t t572 = gm_l77;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l78), (((uint8_t *)t570) + (uintptr_t)t572 * 48), 48);
                                        }
                                        {
                                            void * t573 = (void *)((uint8_t *)&F.l1);
                                            void * t574 = (void *)((uint8_t *)&F.l78);
                                            gm_tvul7d1mdc2eq t575;
                                            gm_f_dump_arm_8jsad7u((void *)&t575, (void *)NULL, cx, NULL, t574);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t576 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t573, &t575);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb83;
                                    }
gm_lb84:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 450, 13);
                                }
gm_lb83:;
                            }
gm_lb82:;
                            uint64_t t577 = gm_l77;
                            uint64_t t578 = (uint64_t)((uint64_t)t577 + (uint64_t)((uint64_t)1ULL));
                            gm_l77 = t578;
                        }
                    }
gm_lb80:;
                    {
                        gm_b16_8 t579;
                        GM_ST(void *, (uint8_t *)&t579, (void *)(gm_s8m5q4i8uoe5j));
                        GM_ST(uintptr_t, (uint8_t *)&t579 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t580 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_bnode_hu9fd4q((void *)&gm_l112, (void *)NULL, cx, NULL, t579, &t580);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb79:;
                {
                    uint8_t t581 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t582 = (uint8_t)(t581 == ((uint8_t)41ULL));
                    if (!t582) {
                        goto gm_lb85;
                    }
                    void * t583 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l79 = t583;
                    {
                        {
                            {
                                void * t584 = gm_l79;
                                uint8_t t585 = (uint8_t)((((uint8_t *)t584))[32] != 0);
                                if (!t585) {
                                    goto gm_lb87;
                                }
                                memmove(((uint8_t *)&gm_l80), ((uint8_t *)t584), 32);
                            }
                            {
                                void * t586 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t587;
                                GM_ST(void *, (uint8_t *)&t587, (void *)(gm_su137hja0ebcd));
                                GM_ST(uintptr_t, (uint8_t *)&t587 + 8, (uintptr_t)(5));
                                gm_tvul7d1mdc2eq t588;
                                gm_f_ident_sx_kd0v352((void *)&t588, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l80)));
                                gm_tvul7d1mdc2eq t589;
                                gm_f_node1_gpsjtpc((void *)&t589, (void *)NULL, cx, NULL, t587, &t588);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t590 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t586, &t589);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb86;
                        }
gm_lb87:;
                    }
gm_lb86:;
                    {
                        gm_trqfvmjtt4sij t591;
                        gm_f_list_ccsq5cl((void *)&t591, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l81 = t591;
                    }
                    void * t592 = gm_l79;
                    gm_b16_8 t593 = GM_LD(gm_b16_8, (((uint8_t *)t592) + 40));
                    gm_b16_8 t594 = GM_LD(gm_b16_8, ((uint8_t *)&t593));
                    gm_l82 = t594;
                    gm_l83 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t595 = gm_l83;
                            uint64_t t596 = GM_LD(uint64_t, (((uint8_t *)&gm_l82) + 8));
                            uint8_t t597 = (t595 < t596);
                            if (!t597) {
                                goto gm_lb88;
                            }
                            {
                                {
                                    uint64_t t598 = gm_l83;
                                    void * t599 = GM_LD(void *, ((uint8_t *)&gm_l82));
                                    uint64_t t600 = GM_LD(uint64_t, (((uint8_t *)&gm_l82) + 8));
                                    uint64_t t601 = gm_l83;
                                    gm_t5si4verbkncp t602 = GM_LD(gm_t5si4verbkncp, (((uint8_t *)t599) + (uintptr_t)t601 * 96));
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l116 + 0), t598);
                                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&gm_l116 + 8), t602);
                                }
                                {
                                    {
                                        uint64_t t603 = GM_LD(uint64_t, ((uint8_t *)&gm_l116));
                                        gm_l84 = t603;
                                        {
                                            memmove(((uint8_t *)&F.l85), (((uint8_t *)&gm_l116) + 8), 96);
                                        }
                                        {
                                            {
                                                uint64_t t604 = gm_l84;
                                                void * t605 = gm_l79;
                                                uint64_t t606 = GM_LD(uint64_t, ((((uint8_t *)t605) + 56) + 8));
                                                uint8_t t607 = (t604 < t606);
                                                if (!t607) {
                                                    goto gm_lb94;
                                                }
                                                void * t608 = gm_l79;
                                                void * t609 = GM_LD(void *, (((uint8_t *)t608) + 56));
                                                uint64_t t610 = GM_LD(uint64_t, ((((uint8_t *)t608) + 56) + 8));
                                                uint64_t t611 = gm_l84;
                                                if ((uintptr_t)t611 >= (uintptr_t)(t610)) gm_trap_index((uintptr_t)t611, t610, gm_srck6bk8q21r07v, 457, 50);
                                                uint8_t t612 = (uint8_t)(((((uint8_t *)t609) + (uintptr_t)t611 * 24))[16] != 0);
                                                if (!t612) {
                                                    goto gm_lb94;
                                                }
                                                gm_b16_8 t613 = GM_LD(gm_b16_8, (((uint8_t *)t609) + (uintptr_t)t611 * 24));
                                                gm_l86 = t613;
                                                {
                                                    gm_trqfvmjtt4sij t614;
                                                    gm_f_list_ccsq5cl((void *)&t614, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l87 = t614;
                                                }
                                                gm_b16_8 t615 = gm_l86;
                                                gm_l88 = t615;
                                                gm_l89 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t616 = gm_l89;
                                                        uint64_t t617 = GM_LD(uint64_t, (((uint8_t *)&gm_l88) + 8));
                                                        uint8_t t618 = (t616 < t617);
                                                        if (!t618) {
                                                            goto gm_lb95;
                                                        }
                                                        {
                                                            void * t619 = GM_LD(void *, ((uint8_t *)&gm_l88));
                                                            uint64_t t620 = GM_LD(uint64_t, (((uint8_t *)&gm_l88) + 8));
                                                            uint64_t t621 = gm_l89;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&F.l90), (((uint8_t *)t619) + (uintptr_t)t621 * 96), 96);
                                                                    }
                                                                    {
                                                                        void * t622 = (void *)((uint8_t *)&F.l87);
                                                                        void * t623 = (void *)((uint8_t *)&F.l90);
                                                                        gm_tvul7d1mdc2eq t624;
                                                                        gm_f_dump_expr_l3bbdps((void *)&t624, (void *)NULL, cx, NULL, t623);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_b0_1 t625 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t622, &t624);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    goto gm_lb98;
                                                                }
gm_lb99:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 459, 21);
                                                            }
gm_lb98:;
                                                        }
gm_lb97:;
                                                        uint64_t t626 = gm_l89;
                                                        uint64_t t627 = (uint64_t)((uint64_t)t626 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l89 = t627;
                                                    }
                                                }
gm_lb95:;
                                                {
                                                    void * t628 = (void *)((uint8_t *)&F.l81);
                                                    gm_b16_8 t629;
                                                    GM_ST(void *, (uint8_t *)&t629, (void *)(gm_sj0a5a8ppusus));
                                                    GM_ST(uintptr_t, (uint8_t *)&t629 + 8, (uintptr_t)(8));
                                                    gm_tvul7d1mdc2eq t630;
                                                    gm_f_node_dm1r8dn((void *)&t630, (void *)NULL, cx, NULL, t629, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l87)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t631 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t628, &t630);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb93;
                                            }
gm_lb94:;
                                        }
gm_lb93:;
                                        {
                                            void * t632 = (void *)((uint8_t *)&F.l81);
                                            void * t633 = (void *)((uint8_t *)&F.l85);
                                            gm_tvul7d1mdc2eq t634;
                                            gm_f_dump_expr_l3bbdps((void *)&t634, (void *)NULL, cx, NULL, t633);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t635 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t632, &t634);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb91;
                                    }
gm_lb92:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 456, 13);
                                }
gm_lb91:;
                            }
gm_lb90:;
                            uint64_t t636 = gm_l83;
                            uint64_t t637 = (uint64_t)((uint64_t)t636 + (uint64_t)((uint64_t)1ULL));
                            gm_l83 = t637;
                        }
                    }
gm_lb88:;
                    {
                        void * t638 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t639;
                        GM_ST(void *, (uint8_t *)&t639, (void *)(gm_srj7urnaf6a1u));
                        GM_ST(uintptr_t, (uint8_t *)&t639 + 8, (uintptr_t)(8));
                        gm_tvul7d1mdc2eq t640;
                        gm_f_node_dm1r8dn((void *)&t640, (void *)NULL, cx, NULL, t639, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l81)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t641 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t638, &t640);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            void * t642 = gm_l79;
                            uint8_t t643 = (uint8_t)(GM_LD(void *, (((uint8_t *)t642) + 72)) != 0);
                            if (!t643) {
                                goto gm_lb101;
                            }
                            void * t644 = GM_LD(void *, (((uint8_t *)t642) + 72));
                            gm_l91 = t644;
                            {
                                void * t645 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t646;
                                GM_ST(void *, (uint8_t *)&t646, (void *)(gm_sdl8mgtvebfcs));
                                GM_ST(uintptr_t, (uint8_t *)&t646 + 8, (uintptr_t)(2));
                                void * t647 = gm_l91;
                                gm_tvul7d1mdc2eq t648;
                                gm_f_dump_expr_l3bbdps((void *)&t648, (void *)NULL, cx, NULL, t647);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tvul7d1mdc2eq t649;
                                gm_f_node1_gpsjtpc((void *)&t649, (void *)NULL, cx, NULL, t646, &t648);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t650 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t645, &t649);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb100;
                        }
gm_lb101:;
                    }
gm_lb100:;
                    {
                        void * t651 = (void *)((uint8_t *)&F.l1);
                        void * t652 = gm_l79;
                        void * t653 = (void *)(((uint8_t *)t652) + 80);
                        gm_tvul7d1mdc2eq t654;
                        gm_f_dump_block_5utjqg0((void *)&t654, (void *)NULL, cx, NULL, t653);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t655 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t651, &t654);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t656;
                        GM_ST(void *, (uint8_t *)&t656, (void *)(gm_srri8c6al1v1g));
                        GM_ST(uintptr_t, (uint8_t *)&t656 + 8, (uintptr_t)(4));
                        gm_trqfvmjtt4sij t657 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t656, &t657);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb85:;
            }
            {
                {
                    uint8_t t658 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t659 = (uint8_t)(t658 == ((uint8_t)42ULL));
                    if (!t659) {
                        goto gm_lb102;
                    }
                    void * t660 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l92 = t660;
                    {
                        {
                            {
                                void * t661 = gm_l92;
                                uint8_t t662 = (uint8_t)((((uint8_t *)t661))[32] != 0);
                                if (!t662) {
                                    goto gm_lb104;
                                }
                                memmove(((uint8_t *)&gm_l93), ((uint8_t *)t661), 32);
                            }
                            {
                                void * t663 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t664;
                                GM_ST(void *, (uint8_t *)&t664, (void *)(gm_su137hja0ebcd));
                                GM_ST(uintptr_t, (uint8_t *)&t664 + 8, (uintptr_t)(5));
                                gm_tvul7d1mdc2eq t665;
                                gm_f_ident_sx_kd0v352((void *)&t665, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l93)));
                                gm_tvul7d1mdc2eq t666;
                                gm_f_node1_gpsjtpc((void *)&t666, (void *)NULL, cx, NULL, t664, &t665);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t667 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t663, &t666);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb103;
                        }
gm_lb104:;
                    }
gm_lb103:;
                    {
                        gm_trqfvmjtt4sij t668;
                        gm_f_list_ccsq5cl((void *)&t668, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l94 = t668;
                    }
                    void * t669 = gm_l92;
                    gm_b16_8 t670 = GM_LD(gm_b16_8, (((uint8_t *)t669) + 40));
                    gm_l95 = t670;
                    gm_l96 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t671 = gm_l96;
                            uint64_t t672 = GM_LD(uint64_t, (((uint8_t *)&gm_l95) + 8));
                            uint8_t t673 = (t671 < t672);
                            if (!t673) {
                                goto gm_lb105;
                            }
                            {
                                void * t674 = GM_LD(void *, ((uint8_t *)&gm_l95));
                                uint64_t t675 = GM_LD(uint64_t, (((uint8_t *)&gm_l95) + 8));
                                uint64_t t676 = gm_l96;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l97), (((uint8_t *)t674) + (uintptr_t)t676 * 64), 64);
                                        }
                                        {
                                            void * t677 = (void *)((uint8_t *)&F.l94);
                                            void * t678 = (void *)((uint8_t *)&F.l97);
                                            gm_tvul7d1mdc2eq t679;
                                            gm_f_dump_pattern_q6u5c24((void *)&t679, (void *)NULL, cx, NULL, t678);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t680 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t677, &t679);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb108;
                                    }
gm_lb109:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 472, 13);
                                }
gm_lb108:;
                            }
gm_lb107:;
                            uint64_t t681 = gm_l96;
                            uint64_t t682 = (uint64_t)((uint64_t)t681 + (uint64_t)((uint64_t)1ULL));
                            gm_l96 = t682;
                        }
                    }
gm_lb105:;
                    {
                        void * t683 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t684;
                        GM_ST(void *, (uint8_t *)&t684, (void *)(gm_so0ilvhoi1hom));
                        GM_ST(uintptr_t, (uint8_t *)&t684 + 8, (uintptr_t)(4));
                        gm_tvul7d1mdc2eq t685;
                        gm_f_node_dm1r8dn((void *)&t685, (void *)NULL, cx, NULL, t684, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l94)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t686 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t683, &t685);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t687 = (void *)((uint8_t *)&F.l1);
                        void * t688 = gm_l92;
                        void * t689 = GM_LD(void *, (((uint8_t *)t688) + 56));
                        gm_tvul7d1mdc2eq t690;
                        gm_f_dump_expr_l3bbdps((void *)&t690, (void *)NULL, cx, NULL, t689);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t691 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t687, &t690);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t692 = (void *)((uint8_t *)&F.l1);
                        void * t693 = gm_l92;
                        void * t694 = (void *)(((uint8_t *)t693) + 64);
                        gm_tvul7d1mdc2eq t695;
                        gm_f_dump_block_5utjqg0((void *)&t695, (void *)NULL, cx, NULL, t694);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t696 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t692, &t695);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t697;
                        GM_ST(void *, (uint8_t *)&t697, (void *)(gm_scc8p0a9eachg));
                        GM_ST(uintptr_t, (uint8_t *)&t697 + 8, (uintptr_t)(3));
                        gm_trqfvmjtt4sij t698 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t697, &t698);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb102:;
            }
            {
                {
                    uint8_t t699 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t700 = (uint8_t)(t699 == ((uint8_t)43ULL));
                    if (!t700) {
                        goto gm_lb110;
                    }
                    {
                        memmove(((uint8_t *)&F.l98), ((((uint8_t *)t134) + 8) + 8), 40);
                    }
                    {
                        void * t701 = (void *)((uint8_t *)&F.l98);
                        gm_f_dump_block_5utjqg0((void *)&gm_l112, (void *)NULL, cx, NULL, t701);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb110:;
                {
                    uint8_t t702 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t703 = (uint8_t)(t702 == ((uint8_t)44ULL));
                    if (!t703) {
                        goto gm_lb111;
                    }
                    uint8_t t704 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t134) + 8) + 8)) != 0);
                    if (t704) {
                        goto gm_lb111;
                    }
                    {
                        gm_b16_8 t705;
                        GM_ST(void *, (uint8_t *)&t705, (void *)(gm_s277jq8ulrihr));
                        GM_ST(uintptr_t, (uint8_t *)&t705 + 8, (uintptr_t)(6));
                        gm_trqfvmjtt4sij t706 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t705, &t706);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb111:;
                {
                    uint8_t t707 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t708 = (uint8_t)(t707 == ((uint8_t)44ULL));
                    if (!t708) {
                        goto gm_lb112;
                    }
                    uint8_t t709 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t134) + 8) + 8)) != 0);
                    if (!t709) {
                        goto gm_lb112;
                    }
                    void * t710 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l99 = t710;
                    {
                        gm_b16_8 t711;
                        GM_ST(void *, (uint8_t *)&t711, (void *)(gm_s277jq8ulrihr));
                        GM_ST(uintptr_t, (uint8_t *)&t711 + 8, (uintptr_t)(6));
                        void * t712 = gm_l99;
                        gm_tvul7d1mdc2eq t713;
                        gm_f_dump_expr_l3bbdps((void *)&t713, (void *)NULL, cx, NULL, t712);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&gm_l112, (void *)NULL, cx, NULL, t711, &t713);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb112:;
                {
                    uint8_t t714 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t715 = (uint8_t)(t714 == ((uint8_t)45ULL));
                    if (!t715) {
                        goto gm_lb113;
                    }
                    {
                        memmove(((uint8_t *)&F.l100), ((((uint8_t *)t134) + 8) + 8), 48);
                    }
                    {
                        {
                            uint8_t t716 = (uint8_t)((((uint8_t *)&F.l100))[32] != 0);
                            if (!t716) {
                                goto gm_lb115;
                            }
                            {
                                memmove(((uint8_t *)&gm_l101), ((uint8_t *)&F.l100), 32);
                            }
                            {
                                void * t717 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t718;
                                GM_ST(void *, (uint8_t *)&t718, (void *)(gm_su137hja0ebcd));
                                GM_ST(uintptr_t, (uint8_t *)&t718 + 8, (uintptr_t)(5));
                                gm_tvul7d1mdc2eq t719;
                                gm_f_ident_sx_kd0v352((void *)&t719, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l101)));
                                gm_tvul7d1mdc2eq t720;
                                gm_f_node1_gpsjtpc((void *)&t720, (void *)NULL, cx, NULL, t718, &t719);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t721 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t717, &t720);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb114;
                        }
gm_lb115:;
                    }
gm_lb114:;
                    {
                        {
                            uint8_t t722 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l100) + 40)) != 0);
                            if (!t722) {
                                goto gm_lb117;
                            }
                            void * t723 = GM_LD(void *, (((uint8_t *)&F.l100) + 40));
                            gm_l102 = t723;
                            void * t724 = (void *)((uint8_t *)&F.l1);
                            void * t725 = gm_l102;
                            gm_tvul7d1mdc2eq t726;
                            gm_f_dump_expr_l3bbdps((void *)&t726, (void *)NULL, cx, NULL, t725);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t727 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t724, &t726);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb116;
                        }
gm_lb117:;
                    }
gm_lb116:;
                    {
                        gm_b16_8 t728;
                        GM_ST(void *, (uint8_t *)&t728, (void *)(gm_s8av3ru5o85v4));
                        GM_ST(uintptr_t, (uint8_t *)&t728 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t729 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t728, &t729);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb113:;
            }
            {
                {
                    uint8_t t730 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t731 = (uint8_t)(t730 == ((uint8_t)46ULL));
                    if (!t731) {
                        goto gm_lb118;
                    }
                    uint8_t t732 = (uint8_t)((((((uint8_t *)t134) + 8) + 8))[32] != 0);
                    if (t732) {
                        goto gm_lb118;
                    }
                    {
                        gm_b16_8 t733;
                        GM_ST(void *, (uint8_t *)&t733, (void *)(gm_sr31o7m0aohvd));
                        GM_ST(uintptr_t, (uint8_t *)&t733 + 8, (uintptr_t)(8));
                        gm_trqfvmjtt4sij t734 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t733, &t734);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb118:;
                {
                    uint8_t t735 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t736 = (uint8_t)(t735 == ((uint8_t)46ULL));
                    if (!t736) {
                        goto gm_lb119;
                    }
                    uint8_t t737 = (uint8_t)((((((uint8_t *)t134) + 8) + 8))[32] != 0);
                    if (!t737) {
                        goto gm_lb119;
                    }
                    {
                        memmove(((uint8_t *)&gm_l103), ((((uint8_t *)t134) + 8) + 8), 32);
                    }
                    {
                        gm_b16_8 t738;
                        GM_ST(void *, (uint8_t *)&t738, (void *)(gm_sr31o7m0aohvd));
                        GM_ST(uintptr_t, (uint8_t *)&t738 + 8, (uintptr_t)(8));
                        gm_b16_8 t739;
                        GM_ST(void *, (uint8_t *)&t739, (void *)(gm_su137hja0ebcd));
                        GM_ST(uintptr_t, (uint8_t *)&t739 + 8, (uintptr_t)(5));
                        gm_tvul7d1mdc2eq t740;
                        gm_f_ident_sx_kd0v352((void *)&t740, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l103)));
                        gm_tvul7d1mdc2eq t741;
                        gm_f_node1_gpsjtpc((void *)&t741, (void *)NULL, cx, NULL, t739, &t740);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc((void *)&gm_l112, (void *)NULL, cx, NULL, t738, &t741);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb119:;
                {
                    uint8_t t742 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t743 = (uint8_t)(t742 == ((uint8_t)47ULL));
                    if (!t743) {
                        goto gm_lb120;
                    }
                    gm_t3mf58gv9kf3n t744 = GM_LD(gm_t3mf58gv9kf3n, ((((uint8_t *)t134) + 8) + 8));
                    gm_l104 = t744;
                    {
                        void * t745 = (void *)((uint8_t *)&F.l1);
                        void * t746 = GM_LD(void *, ((uint8_t *)&gm_l104));
                        gm_tvul7d1mdc2eq t747;
                        gm_f_dump_expr_l3bbdps((void *)&t747, (void *)NULL, cx, NULL, t746);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t748 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t745, &t747);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t749 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l104) + 8)) != 0);
                            if (!t749) {
                                goto gm_lb122;
                            }
                            void * t750 = GM_LD(void *, (((uint8_t *)&gm_l104) + 8));
                            gm_l105 = t750;
                            void * t751 = (void *)((uint8_t *)&F.l1);
                            void * t752 = gm_l105;
                            gm_tvul7d1mdc2eq t753;
                            gm_f_dump_expr_l3bbdps((void *)&t753, (void *)NULL, cx, NULL, t752);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t754 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t751, &t753);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb121;
                        }
gm_lb122:;
                    }
gm_lb121:;
                    {
                        gm_b16_8 t755;
                        GM_ST(void *, (uint8_t *)&t755, (void *)(gm_sn6sqlran7h3r));
                        GM_ST(uintptr_t, (uint8_t *)&t755 + 8, (uintptr_t)(6));
                        gm_trqfvmjtt4sij t756 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t755, &t756);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb120:;
                {
                    uint8_t t757 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t758 = (uint8_t)(t757 == ((uint8_t)48ULL));
                    if (!t758) {
                        goto gm_lb123;
                    }
                    {
                        memmove(((uint8_t *)&F.l106), ((((uint8_t *)t134) + 8) + 8), 56);
                    }
                    {
                        void * t759 = (void *)((uint8_t *)&F.l1);
                        gm_tvul7d1mdc2eq t760;
                        gm_f_ident_sx_kd0v352((void *)&t760, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l106)));
                        gm_b0_1 t761 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t759, &t760);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t762 = (uint8_t)(((((uint8_t *)&F.l106) + 32))[16] != 0);
                            if (!t762) {
                                goto gm_lb125;
                            }
                            gm_b16_8 t763 = GM_LD(gm_b16_8, (((uint8_t *)&F.l106) + 32));
                            gm_l107 = t763;
                            {
                                gm_trqfvmjtt4sij t764;
                                gm_f_list_ccsq5cl((void *)&t764, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l108 = t764;
                            }
                            gm_b16_8 t765 = gm_l107;
                            gm_l109 = t765;
                            gm_l110 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t766 = gm_l110;
                                    uint64_t t767 = GM_LD(uint64_t, (((uint8_t *)&gm_l109) + 8));
                                    uint8_t t768 = (t766 < t767);
                                    if (!t768) {
                                        goto gm_lb126;
                                    }
                                    {
                                        void * t769 = GM_LD(void *, ((uint8_t *)&gm_l109));
                                        uint64_t t770 = GM_LD(uint64_t, (((uint8_t *)&gm_l109) + 8));
                                        uint64_t t771 = gm_l110;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l111), (((uint8_t *)t769) + (uintptr_t)t771 * 152), 152);
                                                }
                                                {
                                                    void * t772 = (void *)((uint8_t *)&F.l108);
                                                    void * t773 = (void *)((uint8_t *)&F.l111);
                                                    gm_tvul7d1mdc2eq t774;
                                                    gm_f_dump_arg_9iv8pdv((void *)&t774, (void *)NULL, cx, NULL, t773);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t775 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t772, &t774);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb129;
                                            }
gm_lb130:;
                                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 497, 17);
                                        }
gm_lb129:;
                                    }
gm_lb128:;
                                    uint64_t t776 = gm_l110;
                                    uint64_t t777 = (uint64_t)((uint64_t)t776 + (uint64_t)((uint64_t)1ULL));
                                    gm_l110 = t777;
                                }
                            }
gm_lb126:;
                            {
                                void * t778 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t779;
                                GM_ST(void *, (uint8_t *)&t779, (void *)(gm_s20t5qopq8n9u));
                                GM_ST(uintptr_t, (uint8_t *)&t779 + 8, (uintptr_t)(4));
                                gm_tvul7d1mdc2eq t780;
                                gm_f_node_dm1r8dn((void *)&t780, (void *)NULL, cx, NULL, t779, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l108)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t781 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t778, &t780);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb124;
                        }
gm_lb125:;
                    }
gm_lb124:;
                    {
                        gm_b16_8 t782;
                        GM_ST(void *, (uint8_t *)&t782, (void *)(gm_s3t7gv740qicd));
                        GM_ST(uintptr_t, (uint8_t *)&t782 + 8, (uintptr_t)(9));
                        gm_trqfvmjtt4sij t783 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn((void *)&gm_l112, (void *)NULL, cx, NULL, t782, &t783);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb123:;
            }
            {
                {
                    uint8_t t784 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t785 = (uint8_t)(t784 == ((uint8_t)49ULL));
                    if (!t785) {
                        goto gm_lb131;
                    }
                    gm_b16_8 t786;
                    GM_ST(void *, (uint8_t *)&t786, (void *)(gm_s79s3h98matgr));
                    GM_ST(uintptr_t, (uint8_t *)&t786 + 8, (uintptr_t)(5));
                    GM_ST(uint8_t, (uint8_t *)&gm_l112 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l112 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l112 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l112 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l112 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l112 + 8), t786);
                    goto gm_lb1;
                }
gm_lb131:;
                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 350, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l112), 32);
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
__attribute__((aligned(4))) void gm_f_dump_expr_l3bbdps_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_expr_l3bbdps F;
    void * gm_l0; /* e */
    void * gm_l2; /* l */
    gm_tj2m9dbh1ekv6 gm_l3; /* s */
    uint32_t gm_l4; /* n */
    uint32_t gm_l5; /* n */
    void * gm_l6; /* l */
    gm_t9qkh0rsooc8d gm_l8; /* s */
    gm_tibupt4dmcqai gm_l9; /* s */
    uint8_t gm_l10; /* b */
    gm_t08olq97rscn3 gm_l11; /* id */
    gm_t08olq97rscn3 gm_l12; /* id */
    void * gm_l13; /* x */
    void * gm_l14; /* x */
    gm_b16_8 gm_l15; /* elems */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l19; /* op */
    void * gm_l20; /* operand */
    gm_ts6oqppjh0ba3 gm_l21; /* op */
    void * gm_l22; /* lhs */
    void * gm_l23; /* rhs */
    gm_t08olq97rscn3 gm_l25; /* c */
    void * gm_l26; /* x */
    void * gm_l27; /* lhs */
    void * gm_l28; /* rhs */
    void * gm_l29; /* x */
    void * gm_l30; /* callee */
    gm_b16_8 gm_l31; /* args */
    uint8_t gm_l32; /* trailing_comma */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    void * gm_l36; /* base */
    void * gm_l37; /* index */
    gm_tao63pk3r18v5 gm_l38; /* x */
    void * gm_l39; /* lo */
    void * gm_l40; /* hi */
    void * gm_l41; /* base */
    gm_t08olq97rscn3 gm_l42; /* n */
    void * gm_l43; /* base */
    uint32_t gm_l44; /* index */
    void * gm_l45; /* x */
    uint8_t gm_l46; /* is_const */
    void * gm_l47; /* inner */
    uint8_t gm_l48; /* is_const */
    void * gm_l49; /* inner */
    uint8_t gm_l50; /* is_const */
    void * gm_l51; /* inner */
    gm_t3mf58gv9kf3n gm_l52; /* a */
    gm_tvul7d1mdc2eq gm_l53; /* length */
    void * gm_l54; /* l */
    void * gm_l55; /* err */
    void * gm_l56; /* ok */
    void * gm_l57; /* sig */
    void * gm_l58; /* x */
    void * gm_l59; /* s */
    void * gm_l60; /* u */
    void * gm_l61; /* eff */
    gm_b16_8 gm_l62; /* attrs */
    void * gm_l63; /* inner */
    void * gm_l64; /* f */
    void * gm_l65; /* h */
    gm_b16_8 gm_l66; /* <tmp> */
    uint64_t gm_l67; /* <tmp> */
    gm_tibupt4dmcqai gm_l69; /* s */
    void * gm_l70; /* f */
    gm_b16_8 gm_l71; /* <tmp> */
    uint64_t gm_l72; /* <tmp> */
    void * gm_l74; /* i */
    void * gm_l75; /* m */
    gm_b16_8 gm_l76; /* <tmp> */
    uint64_t gm_l77; /* <tmp> */
    void * gm_l79; /* w */
    gm_t08olq97rscn3 gm_l80; /* l */
    gm_b16_8 gm_l82; /* <tmp> */
    uint64_t gm_l83; /* <tmp> */
    uint64_t gm_l84; /* i */
    gm_b16_8 gm_l86; /* set */
    gm_b16_8 gm_l88; /* <tmp> */
    uint64_t gm_l89; /* <tmp> */
    void * gm_l91; /* x */
    void * gm_l92; /* f */
    gm_t08olq97rscn3 gm_l93; /* l */
    gm_b16_8 gm_l95; /* <tmp> */
    uint64_t gm_l96; /* <tmp> */
    void * gm_l99; /* x */
    gm_t08olq97rscn3 gm_l101; /* l */
    void * gm_l102; /* x */
    gm_t08olq97rscn3 gm_l103; /* l */
    gm_t3mf58gv9kf3n gm_l104; /* r */
    void * gm_l105; /* x */
    gm_b16_8 gm_l107; /* xs */
    gm_b16_8 gm_l109; /* <tmp> */
    uint64_t gm_l110; /* <tmp> */
    GM_STACK_CHECK(&F, 8561u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l112;
    gm_b16_8 gm_l113;
    gm_b16_8 gm_l114;
    gm_b16_8 gm_l115;
    gm_ta74l48cll4ro gm_l116;
    {
        gm_trqfvmjtt4sij t133;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t133, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t133;
        void * t134 = gm_l0;
        {
            {
                {
                    uint8_t t135 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t136 = (uint8_t)(t135 == ((uint8_t)0ULL));
                    if (!t136) {
                        goto gm_lb2;
                    }
                    void * t137 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l2 = t137;
                    {
                        void * t138 = (void *)((uint8_t *)&F.l1);
                        void * t139 = gm_l2;
                        gm_b16_8 t140 = gm_f_to_decimal_8bshn5b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)t139)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t141 = GM_LD(gm_b16_8, ((uint8_t *)&t140));
                        gm_tvul7d1mdc2eq t142;
                        GM_ST(uint8_t, (uint8_t *)&t142 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t142 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t142 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t142 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t142 + 8), t141);
                        gm_b0_1 t143 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t138, &t142);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            void * t144 = gm_l2;
                            uint8_t t145 = (uint8_t)(((((uint8_t *)t144) + 48))[8] != 0);
                            if (!t145) {
                                goto gm_lb4;
                            }
                            gm_tj2m9dbh1ekv6 t146 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t144) + 48));
                            gm_l3 = t146;
                            void * t147 = (void *)((uint8_t *)&F.l1);
                            {
                                {
                                    uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)0ULL));
                                    if (!t149) {
                                        goto gm_lb6;
                                    }
                                    uint32_t t150 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
                                    gm_l4 = t150;
                                    uint32_t t151 = gm_l4;
                                    gm_t88rcucg1b7uk t152;
                                    GM_ST(uint32_t, ((uint8_t *)&t152 + 0), t151);
                                    gm_b16_8 t153 = gm_f_format_s4n90cc_sso7d0d((void *)NULL, cx, NULL, t152);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&t153));
                                    gm_l113 = t154;
                                    goto gm_lb5;
                                }
gm_lb6:;
                                {
                                    uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t156 = (uint8_t)(t155 == ((uint8_t)1ULL));
                                    if (!t156) {
                                        goto gm_lb7;
                                    }
                                    uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
                                    gm_l5 = t157;
                                    uint32_t t158 = gm_l5;
                                    gm_t88rcucg1b7uk t159;
                                    GM_ST(uint32_t, ((uint8_t *)&t159 + 0), t158);
                                    gm_b16_8 t160 = gm_f_format_c0h6o29_sso7d0d((void *)NULL, cx, NULL, t159);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
                                    gm_l113 = t161;
                                    goto gm_lb5;
                                }
gm_lb7:;
                                {
                                    uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t163 = (uint8_t)(t162 == ((uint8_t)2ULL));
                                    if (!t163) {
                                        goto gm_lb8;
                                    }
                                    gm_b16_8 t164;
                                    GM_ST(void *, (uint8_t *)&t164, (void *)(gm_s6groq37ram3h));
                                    GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(5));
                                    gm_l113 = t164;
                                    goto gm_lb5;
                                }
gm_lb8:;
                                {
                                    uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t166 = (uint8_t)(t165 == ((uint8_t)3ULL));
                                    if (!t166) {
                                        goto gm_lb9;
                                    }
                                    gm_b16_8 t167;
                                    GM_ST(void *, (uint8_t *)&t167, (void *)(gm_s0i3i86nphpsh));
                                    GM_ST(uintptr_t, (uint8_t *)&t167 + 8, (uintptr_t)(5));
                                    gm_l113 = t167;
                                    goto gm_lb5;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 354, 30);
                            }
gm_lb5:;
                            gm_b16_8 t168 = gm_l113;
                            gm_tvul7d1mdc2eq t169;
                            GM_ST(uint8_t, (uint8_t *)&t169 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t169 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t169 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t169 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t169 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t169 + 8), t168);
                            gm_b0_1 t170 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t147, &t169);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    void * t171 = gm_l2;
                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)t171) + 60));
                    if (t172) {
                        gm_b16_8 t173;
                        GM_ST(void *, (uint8_t *)&t173, (void *)(gm_ssbg0bg772d67));
                        GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(4));
                        gm_l114 = t173;
                    } else {
                        gm_b16_8 t174;
                        GM_ST(void *, (uint8_t *)&t174, (void *)(gm_sjkj5g78lejrj));
                        GM_ST(uintptr_t, (uint8_t *)&t174 + 8, (uintptr_t)(3));
                        gm_l114 = t174;
                    }
                    {
                        gm_b16_8 t175 = gm_l114;
                        gm_trqfvmjtt4sij t176 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t175, &t176);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t177 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)1ULL));
                    if (!t178) {
                        goto gm_lb10;
                    }
                    void * t179 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l6 = t179;
                    {
                        gm_trqfvmjtt4sij t180;
                        gm_f_list_uvfu1k1_sso7d0d((void *)&t180, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l7 = t180;
                    }
                    {
                        void * t181 = gm_l6;
                        void * t182 = (void *)((uint8_t *)&F.l7);
                        gm_b0_1 t183 = gm_f_write_v26t591_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)t181)), t182);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t184 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                        gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&t185));
                        gm_tvul7d1mdc2eq t187;
                        GM_ST(uint8_t, (uint8_t *)&t187 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t187 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t187 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t187 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t187 + 8), t186);
                        gm_b0_1 t188 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t184, &t187);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            void * t189 = gm_l6;
                            uint8_t t190 = (uint8_t)(((((uint8_t *)t189) + 96))[1] != 0);
                            if (!t190) {
                                goto gm_lb12;
                            }
                            gm_t9qkh0rsooc8d t191 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t189) + 96));
                            gm_l8 = t191;
                            void * t192 = (void *)((uint8_t *)&F.l1);
                            gm_t9qkh0rsooc8d t193 = gm_l8;
                            gm_b16_8 t194 = gm_f_float_suffix_7g3bh9c(t193);
                            gm_tvul7d1mdc2eq t195;
                            GM_ST(uint8_t, (uint8_t *)&t195 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t195 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t195 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t195 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t195 + 8), t194);
                            gm_b0_1 t196 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t192, &t195);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                    }
gm_lb11:;
                    {
                        gm_b16_8 t197;
                        GM_ST(void *, (uint8_t *)&t197, (void *)(gm_s4cess8gum6i7));
                        GM_ST(uintptr_t, (uint8_t *)&t197 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t198 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t197, &t198);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t199 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)2ULL));
                    if (!t200) {
                        goto gm_lb13;
                    }
                    {
                        memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t134) + 8) + 8), 24);
                    }
                    {
                        gm_tibupt4dmcqai t201 = GM_LD(gm_tibupt4dmcqai, ((uint8_t *)&gm_l9));
                        gm_f_str_lit_a2k13t3_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, &t201);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t202 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t203 = (uint8_t)(t202 == ((uint8_t)3ULL));
                    if (!t203) {
                        goto gm_lb14;
                    }
                    uint8_t t204 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 8));
                    gm_l10 = t204;
                    {
                        gm_b16_8 t205;
                        GM_ST(void *, (uint8_t *)&t205, (void *)(gm_s929lennfd3g6));
                        GM_ST(uintptr_t, (uint8_t *)&t205 + 8, (uintptr_t)(4));
                        uint8_t t206 = gm_l10;
                        if (t206) {
                            gm_b16_8 t207;
                            GM_ST(void *, (uint8_t *)&t207, (void *)(gm_sehko5bb96s6p));
                            GM_ST(uintptr_t, (uint8_t *)&t207 + 8, (uintptr_t)(4));
                            gm_l115 = t207;
                        } else {
                            gm_b16_8 t208;
                            GM_ST(void *, (uint8_t *)&t208, (void *)(gm_sogehh8t1m7tn));
                            GM_ST(uintptr_t, (uint8_t *)&t208 + 8, (uintptr_t)(5));
                            gm_l115 = t208;
                        }
                        gm_b16_8 t209 = gm_l115;
                        gm_tvul7d1mdc2eq t210;
                        GM_ST(uint8_t, (uint8_t *)&t210 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t210 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t210 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t210 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t210 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 8), t209);
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t205, &t210);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t211 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t212 = (uint8_t)(t211 == ((uint8_t)4ULL));
                    if (!t212) {
                        goto gm_lb15;
                    }
                    gm_b16_8 t213;
                    GM_ST(void *, (uint8_t *)&t213, (void *)(gm_squedv51820an));
                    GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(4));
                    GM_ST(uint8_t, (uint8_t *)&gm_l112 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l112 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l112 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l112 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l112 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l112 + 8), t213);
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t214 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t215 = (uint8_t)(t214 == ((uint8_t)5ULL));
                    if (!t215) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t216;
                    GM_ST(void *, (uint8_t *)&t216, (void *)(gm_sr899mamktpvo));
                    GM_ST(uintptr_t, (uint8_t *)&t216 + 8, (uintptr_t)(6));
                    GM_ST(uint8_t, (uint8_t *)&gm_l112 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l112 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l112 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l112 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l112 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l112 + 8), t216);
                    goto gm_lb1;
                }
gm_lb16:;
                {
                    uint8_t t217 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)6ULL));
                    if (!t218) {
                        goto gm_lb17;
                    }
                    {
                        memmove(((uint8_t *)&gm_l11), ((((uint8_t *)t134) + 8) + 8), 32);
                    }
                    {
                        gm_b16_8 t219;
                        GM_ST(void *, (uint8_t *)&t219, (void *)(gm_sup2jn5hml593));
                        GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(5));
                        gm_tvul7d1mdc2eq t220;
                        gm_f_ident_sx_kd0v352((void *)&t220, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l11)));
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t219, &t220);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb17:;
                {
                    uint8_t t221 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t222 = (uint8_t)(t221 == ((uint8_t)7ULL));
                    if (!t222) {
                        goto gm_lb18;
                    }
                    gm_b16_8 t223;
                    GM_ST(void *, (uint8_t *)&t223, (void *)(gm_snftglmif3ta2));
                    GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(10));
                    GM_ST(uint8_t, (uint8_t *)&gm_l112 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l112 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l112 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l112 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l112 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l112 + 8), t223);
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t224 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t225 = (uint8_t)(t224 == ((uint8_t)8ULL));
                    if (!t225) {
                        goto gm_lb19;
                    }
                    {
                        memmove(((uint8_t *)&gm_l12), ((((uint8_t *)t134) + 8) + 8), 32);
                    }
                    {
                        gm_b16_8 t226;
                        GM_ST(void *, (uint8_t *)&t226, (void *)(gm_sg1h22ve4uqmq));
                        GM_ST(uintptr_t, (uint8_t *)&t226 + 8, (uintptr_t)(3));
                        gm_tvul7d1mdc2eq t227;
                        gm_f_ident_sx_kd0v352((void *)&t227, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l12)));
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t226, &t227);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb19:;
                {
                    uint8_t t228 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t229 = (uint8_t)(t228 == ((uint8_t)9ULL));
                    if (!t229) {
                        goto gm_lb20;
                    }
                    void * t230 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l13 = t230;
                    {
                        gm_b16_8 t231;
                        GM_ST(void *, (uint8_t *)&t231, (void *)(gm_s7s32h358ordg));
                        GM_ST(uintptr_t, (uint8_t *)&t231 + 8, (uintptr_t)(5));
                        void * t232 = gm_l13;
                        gm_tvul7d1mdc2eq t233;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t233, (void *)NULL, cx, NULL, t232);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t231, &t233);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    uint8_t t234 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t235 = (uint8_t)(t234 == ((uint8_t)11ULL));
                    if (!t235) {
                        goto gm_lb21;
                    }
                    void * t236 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l14 = t236;
                    {
                        gm_b16_8 t237;
                        GM_ST(void *, (uint8_t *)&t237, (void *)(gm_s2f5ea3l0ep8h));
                        GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(8));
                        void * t238 = gm_l14;
                        gm_tvul7d1mdc2eq t239;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t239, (void *)NULL, cx, NULL, t238);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t237, &t239);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb21:;
                {
                    uint8_t t240 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t241 = (uint8_t)(t240 == ((uint8_t)10ULL));
                    if (!t241) {
                        goto gm_lb22;
                    }
                    gm_b16_8 t242 = GM_LD(gm_b16_8, ((((uint8_t *)t134) + 8) + 8));
                    gm_l15 = t242;
                    gm_b16_8 t243 = gm_l15;
                    gm_l16 = t243;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t244 = gm_l17;
                            uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t246 = (t244 < t245);
                            if (!t246) {
                                goto gm_lb23;
                            }
                            {
                                void * t247 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t249 = gm_l17;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l18), (((uint8_t *)t247) + (uintptr_t)t249 * 144), 144);
                                        }
                                        {
                                            void * t250 = (void *)((uint8_t *)&F.l1);
                                            void * t251 = (void *)((uint8_t *)&F.l18);
                                            gm_tvul7d1mdc2eq t252;
                                            gm_f_dump_tuple_elem_bul8rgi_sso7d0d((void *)&t252, (void *)NULL, cx, NULL, t251);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t253 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t250, &t252);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb26;
                                    }
gm_lb27:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 380, 13);
                                }
gm_lb26:;
                            }
gm_lb25:;
                            uint64_t t254 = gm_l17;
                            uint64_t t255 = (uint64_t)((uint64_t)t254 + (uint64_t)((uint64_t)1ULL));
                            gm_l17 = t255;
                        }
                    }
gm_lb23:;
                    {
                        gm_b16_8 t256;
                        GM_ST(void *, (uint8_t *)&t256, (void *)(gm_sk83con0mdsfe));
                        GM_ST(uintptr_t, (uint8_t *)&t256 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t257 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t256, &t257);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb22:;
            }
            {
                {
                    uint8_t t258 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)12ULL));
                    if (!t259) {
                        goto gm_lb28;
                    }
                    gm_t9qkh0rsooc8d t260 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t134) + 8) + 8));
                    gm_l19 = t260;
                    void * t261 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l20 = t261;
                    {
                        gm_b16_8 t262;
                        GM_ST(void *, (uint8_t *)&t262, (void *)(gm_sbiv3c5qa6ipi));
                        GM_ST(uintptr_t, (uint8_t *)&t262 + 8, (uintptr_t)(5));
                        gm_t9qkh0rsooc8d t263 = gm_l19;
                        gm_b16_8 t264 = gm_f_unop_name_j99tcv9(t263);
                        void * t265 = gm_l20;
                        gm_tvul7d1mdc2eq t266;
                        GM_ST(uint8_t, (uint8_t *)&t266 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t266 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t266 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t266 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t266 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t266 + 8), t264);
                        gm_tvul7d1mdc2eq t267;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t267, (void *)NULL, cx, NULL, t265);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t262, &t266, &t267);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    uint8_t t268 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t269 = (uint8_t)(t268 == ((uint8_t)13ULL));
                    if (!t269) {
                        goto gm_lb29;
                    }
                    gm_ts6oqppjh0ba3 t270 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t134) + 8) + 8));
                    gm_l21 = t270;
                    void * t271 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l22 = t271;
                    void * t272 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 16));
                    gm_l23 = t272;
                    {
                        void * t273 = (void *)((uint8_t *)&F.l1);
                        gm_ts6oqppjh0ba3 t274 = gm_l21;
                        gm_b16_8 t275 = gm_f_binop_name_1d6k17q(t274);
                        gm_tvul7d1mdc2eq t276;
                        GM_ST(uint8_t, (uint8_t *)&t276 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t276 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t276 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t276 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t276 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t276 + 8), t275);
                        gm_b0_1 t277 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t273, &t276);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t278 = (void *)((uint8_t *)&F.l1);
                        void * t279 = gm_l22;
                        gm_tvul7d1mdc2eq t280;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t280, (void *)NULL, cx, NULL, t279);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t281 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t278, &t280);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t282 = (void *)((uint8_t *)&F.l1);
                        void * t283 = gm_l23;
                        gm_tvul7d1mdc2eq t284;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t284, (void *)NULL, cx, NULL, t283);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t285 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t282, &t284);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t286;
                        GM_ST(void *, (uint8_t *)&t286, (void *)(gm_s8e72gdumihb1));
                        GM_ST(uintptr_t, (uint8_t *)&t286 + 8, (uintptr_t)(6));
                        gm_trqfvmjtt4sij t287 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t286, &t287);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb29:;
                {
                    uint8_t t288 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t289 = (uint8_t)(t288 == ((uint8_t)14ULL));
                    if (!t289) {
                        goto gm_lb30;
                    }
                    {
                        memmove(((uint8_t *)&F.l24), ((((uint8_t *)t134) + 8) + 8), 64);
                    }
                    {
                        void * t290 = (void *)((uint8_t *)&F.l1);
                        void * t291 = GM_LD(void *, ((uint8_t *)&F.l24));
                        gm_tvul7d1mdc2eq t292;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t292, (void *)NULL, cx, NULL, t291);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t293 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t290, &t292);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t294 = (uint8_t)(((((uint8_t *)&F.l24) + 8))[32] != 0);
                            if (!t294) {
                                goto gm_lb32;
                            }
                            {
                                memmove(((uint8_t *)&gm_l25), (((uint8_t *)&F.l24) + 8), 32);
                            }
                            {
                                void * t295 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t296;
                                GM_ST(void *, (uint8_t *)&t296, (void *)(gm_sqrfl54mgc34i));
                                GM_ST(uintptr_t, (uint8_t *)&t296 + 8, (uintptr_t)(7));
                                gm_tvul7d1mdc2eq t297;
                                gm_f_ident_sx_kd0v352((void *)&t297, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l25)));
                                gm_tvul7d1mdc2eq t298;
                                gm_f_node1_gpsjtpc_sso7d0d((void *)&t298, (void *)NULL, cx, NULL, t296, &t297);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t299 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t295, &t298);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb31;
                        }
gm_lb32:;
                    }
gm_lb31:;
                    {
                        void * t300 = (void *)((uint8_t *)&F.l1);
                        void * t301 = GM_LD(void *, (((uint8_t *)&F.l24) + 48));
                        gm_tvul7d1mdc2eq t302;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t302, (void *)NULL, cx, NULL, t301);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t303 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t300, &t302);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t304;
                        GM_ST(void *, (uint8_t *)&t304, (void *)(gm_s9es2tos1bhfp));
                        GM_ST(uintptr_t, (uint8_t *)&t304 + 8, (uintptr_t)(4));
                        gm_trqfvmjtt4sij t305 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t304, &t305);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb30:;
            }
            {
                {
                    uint8_t t306 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t307 = (uint8_t)(t306 == ((uint8_t)15ULL));
                    if (!t307) {
                        goto gm_lb33;
                    }
                    void * t308 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l26 = t308;
                    {
                        gm_b16_8 t309;
                        GM_ST(void *, (uint8_t *)&t309, (void *)(gm_s0mm4r75od12l));
                        GM_ST(uintptr_t, (uint8_t *)&t309 + 8, (uintptr_t)(6));
                        void * t310 = gm_l26;
                        gm_tvul7d1mdc2eq t311;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t311, (void *)NULL, cx, NULL, t310);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t309, &t311);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb33:;
                {
                    uint8_t t312 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t313 = (uint8_t)(t312 == ((uint8_t)16ULL));
                    if (!t313) {
                        goto gm_lb34;
                    }
                    void * t314 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l27 = t314;
                    void * t315 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l28 = t315;
                    {
                        gm_b16_8 t316;
                        GM_ST(void *, (uint8_t *)&t316, (void *)(gm_s79a8ngj68lbf));
                        GM_ST(uintptr_t, (uint8_t *)&t316 + 8, (uintptr_t)(4));
                        void * t317 = gm_l27;
                        gm_tvul7d1mdc2eq t318;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t318, (void *)NULL, cx, NULL, t317);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t319 = gm_l28;
                        gm_tvul7d1mdc2eq t320;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t320, (void *)NULL, cx, NULL, t319);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t316, &t318, &t320);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb34:;
                {
                    uint8_t t321 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t322 = (uint8_t)(t321 == ((uint8_t)17ULL));
                    if (!t322) {
                        goto gm_lb35;
                    }
                    void * t323 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l29 = t323;
                    {
                        gm_b16_8 t324;
                        GM_ST(void *, (uint8_t *)&t324, (void *)(gm_sh4niqnmh73co));
                        GM_ST(uintptr_t, (uint8_t *)&t324 + 8, (uintptr_t)(5));
                        void * t325 = gm_l29;
                        gm_tvul7d1mdc2eq t326;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t326, (void *)NULL, cx, NULL, t325);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t324, &t326);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb35:;
                {
                    uint8_t t327 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t328 = (uint8_t)(t327 == ((uint8_t)18ULL));
                    if (!t328) {
                        goto gm_lb36;
                    }
                    void * t329 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l30 = t329;
                    gm_b16_8 t330 = GM_LD(gm_b16_8, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l31 = t330;
                    uint8_t t331 = GM_LD(uint8_t, (((((uint8_t *)t134) + 8) + 8) + 24));
                    gm_l32 = t331;
                    {
                        void * t332 = (void *)((uint8_t *)&F.l1);
                        void * t333 = gm_l30;
                        gm_tvul7d1mdc2eq t334;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t334, (void *)NULL, cx, NULL, t333);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t335 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t332, &t334);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t336 = gm_l31;
                    gm_l33 = t336;
                    gm_l34 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t337 = gm_l34;
                            uint64_t t338 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                            uint8_t t339 = (t337 < t338);
                            if (!t339) {
                                goto gm_lb37;
                            }
                            {
                                void * t340 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                uint64_t t341 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                uint64_t t342 = gm_l34;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l35), (((uint8_t *)t340) + (uintptr_t)t342 * 152), 152);
                                        }
                                        {
                                            void * t343 = (void *)((uint8_t *)&F.l1);
                                            void * t344 = (void *)((uint8_t *)&F.l35);
                                            gm_tvul7d1mdc2eq t345;
                                            gm_f_dump_arg_9iv8pdv_sso7d0d((void *)&t345, (void *)NULL, cx, NULL, t344);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t346 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t343, &t345);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb40;
                                    }
gm_lb41:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 401, 13);
                                }
gm_lb40:;
                            }
gm_lb39:;
                            uint64_t t347 = gm_l34;
                            uint64_t t348 = (uint64_t)((uint64_t)t347 + (uint64_t)((uint64_t)1ULL));
                            gm_l34 = t348;
                        }
                    }
gm_lb37:;
                    uint8_t t349 = gm_l32;
                    if (t349) {
                        void * t350 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t351;
                        GM_ST(void *, (uint8_t *)&t351, (void *)(gm_srq9bjb7d7qo7));
                        GM_ST(uintptr_t, (uint8_t *)&t351 + 8, (uintptr_t)(14));
                        gm_tvul7d1mdc2eq t352;
                        GM_ST(uint8_t, (uint8_t *)&t352 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t352 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t352 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t352 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t352 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t352 + 8), t351);
                        gm_b0_1 t353 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t350, &t352);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t354;
                        GM_ST(void *, (uint8_t *)&t354, (void *)(gm_spbv5h8c0ukao));
                        GM_ST(uintptr_t, (uint8_t *)&t354 + 8, (uintptr_t)(4));
                        gm_trqfvmjtt4sij t355 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t354, &t355);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb36:;
            }
            {
                {
                    uint8_t t356 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t357 = (uint8_t)(t356 == ((uint8_t)19ULL));
                    if (!t357) {
                        goto gm_lb42;
                    }
                    void * t358 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l36 = t358;
                    void * t359 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l37 = t359;
                    {
                        gm_b16_8 t360;
                        GM_ST(void *, (uint8_t *)&t360, (void *)(gm_s5dbqnns2epkg));
                        GM_ST(uintptr_t, (uint8_t *)&t360 + 8, (uintptr_t)(5));
                        void * t361 = gm_l36;
                        gm_tvul7d1mdc2eq t362;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t362, (void *)NULL, cx, NULL, t361);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t363 = gm_l37;
                        gm_tvul7d1mdc2eq t364;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t364, (void *)NULL, cx, NULL, t363);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t360, &t362, &t364);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb42:;
                {
                    uint8_t t365 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t366 = (uint8_t)(t365 == ((uint8_t)20ULL));
                    if (!t366) {
                        goto gm_lb43;
                    }
                    {
                        memmove(((uint8_t *)&gm_l38), ((((uint8_t *)t134) + 8) + 8), 32);
                    }
                    {
                        void * t367 = (void *)((uint8_t *)&F.l1);
                        void * t368 = GM_LD(void *, ((uint8_t *)&gm_l38));
                        gm_tvul7d1mdc2eq t369;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t369, (void *)NULL, cx, NULL, t368);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t370 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t367, &t369);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t371 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l38) + 8)) != 0);
                            if (!t371) {
                                goto gm_lb45;
                            }
                            void * t372 = GM_LD(void *, (((uint8_t *)&gm_l38) + 8));
                            gm_l39 = t372;
                            {
                                void * t373 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t374;
                                GM_ST(void *, (uint8_t *)&t374, (void *)(gm_s3bakerohlr2a));
                                GM_ST(uintptr_t, (uint8_t *)&t374 + 8, (uintptr_t)(2));
                                void * t375 = gm_l39;
                                gm_tvul7d1mdc2eq t376;
                                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t376, (void *)NULL, cx, NULL, t375);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tvul7d1mdc2eq t377;
                                gm_f_node1_gpsjtpc_sso7d0d((void *)&t377, (void *)NULL, cx, NULL, t374, &t376);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t378 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t373, &t377);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb44;
                        }
gm_lb45:;
                    }
gm_lb44:;
                    {
                        {
                            uint8_t t379 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l38) + 16)) != 0);
                            if (!t379) {
                                goto gm_lb47;
                            }
                            void * t380 = GM_LD(void *, (((uint8_t *)&gm_l38) + 16));
                            gm_l40 = t380;
                            {
                                void * t381 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t382;
                                GM_ST(void *, (uint8_t *)&t382, (void *)(gm_samlp70hmirme));
                                GM_ST(uintptr_t, (uint8_t *)&t382 + 8, (uintptr_t)(2));
                                void * t383 = gm_l40;
                                gm_tvul7d1mdc2eq t384;
                                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t384, (void *)NULL, cx, NULL, t383);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tvul7d1mdc2eq t385;
                                gm_f_node1_gpsjtpc_sso7d0d((void *)&t385, (void *)NULL, cx, NULL, t382, &t384);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t386 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t381, &t385);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb46;
                        }
gm_lb47:;
                    }
gm_lb46:;
                    uint8_t t387 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 24));
                    if (t387) {
                        void * t388 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t389;
                        GM_ST(void *, (uint8_t *)&t389, (void *)(gm_s3ia9jm7npe6t));
                        GM_ST(uintptr_t, (uint8_t *)&t389 + 8, (uintptr_t)(9));
                        gm_tvul7d1mdc2eq t390;
                        GM_ST(uint8_t, (uint8_t *)&t390 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t390 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t390 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t390 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t390 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t390 + 8), t389);
                        gm_b0_1 t391 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t388, &t390);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t392;
                        GM_ST(void *, (uint8_t *)&t392, (void *)(gm_ss496b65r9omj));
                        GM_ST(uintptr_t, (uint8_t *)&t392 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t393 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t392, &t393);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb43:;
            }
            {
                {
                    uint8_t t394 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t395 = (uint8_t)(t394 == ((uint8_t)21ULL));
                    if (!t395) {
                        goto gm_lb48;
                    }
                    void * t396 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l41 = t396;
                    {
                        memmove(((uint8_t *)&gm_l42), (((((uint8_t *)t134) + 8) + 8) + 8), 32);
                    }
                    {
                        gm_b16_8 t397;
                        GM_ST(void *, (uint8_t *)&t397, (void *)(gm_s1jboc8lkvac0));
                        GM_ST(uintptr_t, (uint8_t *)&t397 + 8, (uintptr_t)(5));
                        void * t398 = gm_l41;
                        gm_tvul7d1mdc2eq t399;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t399, (void *)NULL, cx, NULL, t398);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t400;
                        gm_f_ident_sx_kd0v352((void *)&t400, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l42)));
                        gm_f_node2_b4qpqat_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t397, &t399, &t400);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb48:;
                {
                    uint8_t t401 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t402 = (uint8_t)(t401 == ((uint8_t)22ULL));
                    if (!t402) {
                        goto gm_lb49;
                    }
                    void * t403 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l43 = t403;
                    uint32_t t404 = GM_LD(uint32_t, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l44 = t404;
                    {
                        gm_b16_8 t405;
                        GM_ST(void *, (uint8_t *)&t405, (void *)(gm_s7ntlu0vonte9));
                        GM_ST(uintptr_t, (uint8_t *)&t405 + 8, (uintptr_t)(11));
                        void * t406 = gm_l43;
                        gm_tvul7d1mdc2eq t407;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t407, (void *)NULL, cx, NULL, t406);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t408 = gm_l44;
                        gm_t88rcucg1b7uk t409;
                        GM_ST(uint32_t, ((uint8_t *)&t409 + 0), t408);
                        gm_b16_8 t410 = gm_f_format_32n178h_sso7d0d((void *)NULL, cx, NULL, t409);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)&t410));
                        gm_tvul7d1mdc2eq t412;
                        GM_ST(uint8_t, (uint8_t *)&t412 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t412 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t412 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t412 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t412 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t412 + 8), t411);
                        gm_f_node2_b4qpqat_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t405, &t407, &t412);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb49:;
                {
                    uint8_t t413 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t414 = (uint8_t)(t413 == ((uint8_t)23ULL));
                    if (!t414) {
                        goto gm_lb50;
                    }
                    void * t415 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l45 = t415;
                    {
                        gm_b16_8 t416;
                        GM_ST(void *, (uint8_t *)&t416, (void *)(gm_s8aj3oag1l1u0));
                        GM_ST(uintptr_t, (uint8_t *)&t416 + 8, (uintptr_t)(13));
                        void * t417 = gm_l45;
                        gm_tvul7d1mdc2eq t418;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t418, (void *)NULL, cx, NULL, t417);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t416, &t418);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb50:;
                {
                    uint8_t t419 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t420 = (uint8_t)(t419 == ((uint8_t)24ULL));
                    if (!t420) {
                        goto gm_lb51;
                    }
                    uint8_t t421 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 8));
                    gm_l46 = t421;
                    void * t422 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l47 = t422;
                    gm_b16_8 t423;
                    GM_ST(void *, (uint8_t *)&t423, (void *)(gm_svvuql4te1jp4));
                    GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(8));
                    uint8_t t424 = gm_l46;
                    void * t425 = gm_l47;
                    gm_f_const_type_o8v21gi_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t423, t424, t425);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    uint8_t t426 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t427 = (uint8_t)(t426 == ((uint8_t)25ULL));
                    if (!t427) {
                        goto gm_lb52;
                    }
                    uint8_t t428 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 8));
                    gm_l48 = t428;
                    void * t429 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l49 = t429;
                    gm_b16_8 t430;
                    GM_ST(void *, (uint8_t *)&t430, (void *)(gm_s0gu0jo9fq1ca));
                    GM_ST(uintptr_t, (uint8_t *)&t430 + 8, (uintptr_t)(10));
                    uint8_t t431 = gm_l48;
                    void * t432 = gm_l49;
                    gm_f_const_type_o8v21gi_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t430, t431, t432);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb52:;
            }
            {
                {
                    uint8_t t433 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t434 = (uint8_t)(t433 == ((uint8_t)26ULL));
                    if (!t434) {
                        goto gm_lb53;
                    }
                    uint8_t t435 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 8));
                    gm_l50 = t435;
                    void * t436 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l51 = t436;
                    gm_b16_8 t437;
                    GM_ST(void *, (uint8_t *)&t437, (void *)(gm_sgf1euukkdve3));
                    GM_ST(uintptr_t, (uint8_t *)&t437 + 8, (uintptr_t)(13));
                    uint8_t t438 = gm_l50;
                    void * t439 = gm_l51;
                    gm_f_const_type_o8v21gi_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t437, t438, t439);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    uint8_t t440 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t441 = (uint8_t)(t440 == ((uint8_t)27ULL));
                    if (!t441) {
                        goto gm_lb54;
                    }
                    gm_t3mf58gv9kf3n t442 = GM_LD(gm_t3mf58gv9kf3n, ((((uint8_t *)t134) + 8) + 8));
                    gm_l52 = t442;
                    {
                        gm_b16_8 t443;
                        GM_ST(void *, (uint8_t *)&t443, (void *)(gm_sfdbfrv46lihd));
                        GM_ST(uintptr_t, (uint8_t *)&t443 + 8, (uintptr_t)(1));
                        GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l53 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l53 + 8), t443);
                    }
                    {
                        {
                            uint8_t t444 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l52)) != 0);
                            if (!t444) {
                                goto gm_lb56;
                            }
                            void * t445 = GM_LD(void *, ((uint8_t *)&gm_l52));
                            gm_l54 = t445;
                            void * t446 = gm_l54;
                            gm_f_dump_expr_l3bbdps_sso7d0d((void *)&gm_l53, (void *)NULL, cx, NULL, t446);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb55;
                        }
gm_lb56:;
                    }
gm_lb55:;
                    {
                        gm_b16_8 t447;
                        GM_ST(void *, (uint8_t *)&t447, (void *)(gm_smedhknhdrf46));
                        GM_ST(uintptr_t, (uint8_t *)&t447 + 8, (uintptr_t)(10));
                        void * t448 = GM_LD(void *, (((uint8_t *)&gm_l52) + 8));
                        gm_tvul7d1mdc2eq t449 = GM_LD(gm_tvul7d1mdc2eq, ((uint8_t *)&gm_l53));
                        gm_tvul7d1mdc2eq t450;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t450, (void *)NULL, cx, NULL, t448);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t447, &t449, &t450);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb54:;
                {
                    uint8_t t451 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t452 = (uint8_t)(t451 == ((uint8_t)28ULL));
                    if (!t452) {
                        goto gm_lb57;
                    }
                    void * t453 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l55 = t453;
                    void * t454 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 8));
                    gm_l56 = t454;
                    {
                        gm_b16_8 t455;
                        GM_ST(void *, (uint8_t *)&t455, (void *)(gm_s3r7cg0hbrkdg));
                        GM_ST(uintptr_t, (uint8_t *)&t455 + 8, (uintptr_t)(16));
                        void * t456 = gm_l55;
                        gm_tvul7d1mdc2eq t457;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t457, (void *)NULL, cx, NULL, t456);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t458 = gm_l56;
                        gm_tvul7d1mdc2eq t459;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t459, (void *)NULL, cx, NULL, t458);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node2_b4qpqat_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t455, &t457, &t459);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb57:;
                {
                    uint8_t t460 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t461 = (uint8_t)(t460 == ((uint8_t)29ULL));
                    if (!t461) {
                        goto gm_lb58;
                    }
                    void * t462 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l57 = t462;
                    {
                        gm_b16_8 t463;
                        GM_ST(void *, (uint8_t *)&t463, (void *)(gm_s252dj7ek002d));
                        GM_ST(uintptr_t, (uint8_t *)&t463 + 8, (uintptr_t)(7));
                        void * t464 = gm_l57;
                        gm_trqfvmjtt4sij t465;
                        gm_f_list_ccsq5cl_sso7d0d((void *)&t465, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_dump_fn_sig_4ip3qer_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t463, t464, &t465);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb58:;
            }
            {
                {
                    uint8_t t466 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t467 = (uint8_t)(t466 == ((uint8_t)30ULL));
                    if (!t467) {
                        goto gm_lb59;
                    }
                    void * t468 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l58 = t468;
                    {
                        gm_b16_8 t469;
                        GM_ST(void *, (uint8_t *)&t469, (void *)(gm_sa26g0ksgdkma));
                        GM_ST(uintptr_t, (uint8_t *)&t469 + 8, (uintptr_t)(9));
                        void * t470 = gm_l58;
                        gm_tvul7d1mdc2eq t471;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t471, (void *)NULL, cx, NULL, t470);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t469, &t471);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb59:;
                {
                    uint8_t t472 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t473 = (uint8_t)(t472 == ((uint8_t)31ULL));
                    if (!t473) {
                        goto gm_lb60;
                    }
                    void * t474 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l59 = t474;
                    void * t475 = gm_l59;
                    gm_f_dump_struct_lit_n9dqlnm_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t475);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb60:;
                {
                    uint8_t t476 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t477 = (uint8_t)(t476 == ((uint8_t)32ULL));
                    if (!t477) {
                        goto gm_lb61;
                    }
                    void * t478 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l60 = t478;
                    void * t479 = gm_l60;
                    gm_f_dump_union_lit_leu6qp2_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t479);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb61:;
                {
                    uint8_t t480 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t481 = (uint8_t)(t480 == ((uint8_t)33ULL));
                    if (!t481) {
                        goto gm_lb62;
                    }
                    void * t482 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l61 = t482;
                    void * t483 = gm_l61;
                    gm_f_dump_effect_lit_4vqnm1n_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t483);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb62:;
                {
                    uint8_t t484 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t485 = (uint8_t)(t484 == ((uint8_t)34ULL));
                    if (!t485) {
                        goto gm_lb63;
                    }
                    gm_b16_8 t486 = GM_LD(gm_b16_8, ((((uint8_t *)t134) + 8) + 8));
                    gm_l62 = t486;
                    void * t487 = GM_LD(void *, (((((uint8_t *)t134) + 8) + 8) + 16));
                    gm_l63 = t487;
                    void * t488 = (void *)((uint8_t *)&F.l1);
                    gm_b16_8 t489 = gm_l62;
                    gm_b16_8 t490 = GM_LD(gm_b16_8, ((uint8_t *)&t489));
                    gm_b0_1 t491 = gm_f_push_attrs_a5l439c_sso7d0d((void *)NULL, cx, NULL, t488, t490);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t492 = (void *)((uint8_t *)&F.l1);
                        void * t493 = gm_l63;
                        gm_tvul7d1mdc2eq t494;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t494, (void *)NULL, cx, NULL, t493);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t495 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t492, &t494);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t496;
                        GM_ST(void *, (uint8_t *)&t496, (void *)(gm_s167ok8osvuve));
                        GM_ST(uintptr_t, (uint8_t *)&t496 + 8, (uintptr_t)(10));
                        gm_trqfvmjtt4sij t497 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t496, &t497);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb63:;
                {
                    uint8_t t498 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t499 = (uint8_t)(t498 == ((uint8_t)35ULL));
                    if (!t499) {
                        goto gm_lb64;
                    }
                    void * t500 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l64 = t500;
                    void * t501 = gm_l64;
                    gm_f_dump_fn_lit_tchlprc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t501);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb64:;
            }
            {
                {
                    uint8_t t502 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t503 = (uint8_t)(t502 == ((uint8_t)36ULL));
                    if (!t503) {
                        goto gm_lb65;
                    }
                    void * t504 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l65 = t504;
                    {
                        void * t505 = (void *)((uint8_t *)&F.l1);
                        void * t506 = gm_l65;
                        void * t507 = GM_LD(void *, ((uint8_t *)t506));
                        gm_tvul7d1mdc2eq t508;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t508, (void *)NULL, cx, NULL, t507);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t509 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t505, &t508);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t510 = gm_l65;
                    gm_b16_8 t511 = GM_LD(gm_b16_8, (((uint8_t *)t510) + 8));
                    gm_l66 = t511;
                    gm_l67 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t512 = gm_l67;
                            uint64_t t513 = GM_LD(uint64_t, (((uint8_t *)&gm_l66) + 8));
                            uint8_t t514 = (t512 < t513);
                            if (!t514) {
                                goto gm_lb66;
                            }
                            {
                                void * t515 = GM_LD(void *, ((uint8_t *)&gm_l66));
                                uint64_t t516 = GM_LD(uint64_t, (((uint8_t *)&gm_l66) + 8));
                                uint64_t t517 = gm_l67;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l68), (((uint8_t *)t515) + (uintptr_t)t517 * 72), 72);
                                        }
                                        {
                                            void * t518 = (void *)((uint8_t *)&F.l1);
                                            void * t519 = (void *)((uint8_t *)&F.l68);
                                            gm_tvul7d1mdc2eq t520;
                                            gm_f_dump_clause_kje51q9_sso7d0d((void *)&t520, (void *)NULL, cx, NULL, t519);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t521 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t518, &t520);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb69;
                                    }
gm_lb70:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 438, 13);
                                }
gm_lb69:;
                            }
gm_lb68:;
                            uint64_t t522 = gm_l67;
                            uint64_t t523 = (uint64_t)((uint64_t)t522 + (uint64_t)((uint64_t)1ULL));
                            gm_l67 = t523;
                        }
                    }
gm_lb66:;
                    {
                        gm_b16_8 t524;
                        GM_ST(void *, (uint8_t *)&t524, (void *)(gm_sic5vsema0r36));
                        GM_ST(uintptr_t, (uint8_t *)&t524 + 8, (uintptr_t)(7));
                        gm_trqfvmjtt4sij t525 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_bnode_hu9fd4q_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t524, &t525);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb65:;
                {
                    uint8_t t526 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t527 = (uint8_t)(t526 == ((uint8_t)37ULL));
                    if (!t527) {
                        goto gm_lb71;
                    }
                    {
                        memmove(((uint8_t *)&gm_l69), ((((uint8_t *)t134) + 8) + 8), 24);
                    }
                    {
                        gm_b16_8 t528;
                        GM_ST(void *, (uint8_t *)&t528, (void *)(gm_sg3kpa3h16no3));
                        GM_ST(uintptr_t, (uint8_t *)&t528 + 8, (uintptr_t)(6));
                        gm_tvul7d1mdc2eq t529;
                        gm_f_str_lit_a2k13t3_sso7d0d((void *)&t529, (void *)NULL, cx, NULL, &(*(gm_tibupt4dmcqai *)((uint8_t *)&gm_l69)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t528, &t529);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb71:;
                {
                    uint8_t t530 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t531 = (uint8_t)(t530 == ((uint8_t)38ULL));
                    if (!t531) {
                        goto gm_lb72;
                    }
                    void * t532 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l70 = t532;
                    {
                        void * t533 = (void *)((uint8_t *)&F.l1);
                        void * t534 = gm_l70;
                        gm_tvul7d1mdc2eq t535;
                        gm_f_str_lit_a2k13t3_sso7d0d((void *)&t535, (void *)NULL, cx, NULL, &(*(gm_tibupt4dmcqai *)((uint8_t *)t534)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t536 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t533, &t535);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t537 = gm_l70;
                    gm_b16_8 t538 = GM_LD(gm_b16_8, (((uint8_t *)t537) + 24));
                    gm_l71 = t538;
                    gm_l72 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t539 = gm_l72;
                            uint64_t t540 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                            uint8_t t541 = (t539 < t540);
                            if (!t541) {
                                goto gm_lb73;
                            }
                            {
                                void * t542 = GM_LD(void *, ((uint8_t *)&gm_l71));
                                uint64_t t543 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                                uint64_t t544 = gm_l72;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l73), (((uint8_t *)t542) + (uintptr_t)t544 * 144), 144);
                                        }
                                        {
                                            void * t545 = (void *)((uint8_t *)&F.l1);
                                            void * t546 = (void *)((uint8_t *)&F.l73);
                                            gm_tvul7d1mdc2eq t547;
                                            gm_f_dump_foreign_member_vrht12f_sso7d0d((void *)&t547, (void *)NULL, cx, NULL, t546);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t548 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t545, &t547);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb76;
                                    }
gm_lb77:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 444, 13);
                                }
gm_lb76:;
                            }
gm_lb75:;
                            uint64_t t549 = gm_l72;
                            uint64_t t550 = (uint64_t)((uint64_t)t549 + (uint64_t)((uint64_t)1ULL));
                            gm_l72 = t550;
                        }
                    }
gm_lb73:;
                    {
                        gm_b16_8 t551;
                        GM_ST(void *, (uint8_t *)&t551, (void *)(gm_sv0fbf330lmcd));
                        GM_ST(uintptr_t, (uint8_t *)&t551 + 8, (uintptr_t)(7));
                        gm_trqfvmjtt4sij t552 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_bnode_hu9fd4q_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t551, &t552);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb72:;
            }
            {
                {
                    uint8_t t553 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t554 = (uint8_t)(t553 == ((uint8_t)39ULL));
                    if (!t554) {
                        goto gm_lb78;
                    }
                    void * t555 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l74 = t555;
                    void * t556 = gm_l74;
                    gm_f_dump_if_3qo5nul_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t556);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb78:;
                {
                    uint8_t t557 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t558 = (uint8_t)(t557 == ((uint8_t)40ULL));
                    if (!t558) {
                        goto gm_lb79;
                    }
                    void * t559 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l75 = t559;
                    {
                        void * t560 = (void *)((uint8_t *)&F.l1);
                        void * t561 = gm_l75;
                        void * t562 = GM_LD(void *, ((uint8_t *)t561));
                        gm_tvul7d1mdc2eq t563;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t563, (void *)NULL, cx, NULL, t562);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t564 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t560, &t563);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t565 = gm_l75;
                    gm_b16_8 t566 = GM_LD(gm_b16_8, (((uint8_t *)t565) + 8));
                    gm_l76 = t566;
                    gm_l77 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t567 = gm_l77;
                            uint64_t t568 = GM_LD(uint64_t, (((uint8_t *)&gm_l76) + 8));
                            uint8_t t569 = (t567 < t568);
                            if (!t569) {
                                goto gm_lb80;
                            }
                            {
                                void * t570 = GM_LD(void *, ((uint8_t *)&gm_l76));
                                uint64_t t571 = GM_LD(uint64_t, (((uint8_t *)&gm_l76) + 8));
                                uint64_t t572 = gm_l77;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l78), (((uint8_t *)t570) + (uintptr_t)t572 * 48), 48);
                                        }
                                        {
                                            void * t573 = (void *)((uint8_t *)&F.l1);
                                            void * t574 = (void *)((uint8_t *)&F.l78);
                                            gm_tvul7d1mdc2eq t575;
                                            gm_f_dump_arm_8jsad7u_sso7d0d((void *)&t575, (void *)NULL, cx, NULL, t574);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t576 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t573, &t575);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb83;
                                    }
gm_lb84:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 450, 13);
                                }
gm_lb83:;
                            }
gm_lb82:;
                            uint64_t t577 = gm_l77;
                            uint64_t t578 = (uint64_t)((uint64_t)t577 + (uint64_t)((uint64_t)1ULL));
                            gm_l77 = t578;
                        }
                    }
gm_lb80:;
                    {
                        gm_b16_8 t579;
                        GM_ST(void *, (uint8_t *)&t579, (void *)(gm_s8m5q4i8uoe5j));
                        GM_ST(uintptr_t, (uint8_t *)&t579 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t580 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_bnode_hu9fd4q_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t579, &t580);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb79:;
                {
                    uint8_t t581 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t582 = (uint8_t)(t581 == ((uint8_t)41ULL));
                    if (!t582) {
                        goto gm_lb85;
                    }
                    void * t583 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l79 = t583;
                    {
                        {
                            {
                                void * t584 = gm_l79;
                                uint8_t t585 = (uint8_t)((((uint8_t *)t584))[32] != 0);
                                if (!t585) {
                                    goto gm_lb87;
                                }
                                memmove(((uint8_t *)&gm_l80), ((uint8_t *)t584), 32);
                            }
                            {
                                void * t586 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t587;
                                GM_ST(void *, (uint8_t *)&t587, (void *)(gm_su137hja0ebcd));
                                GM_ST(uintptr_t, (uint8_t *)&t587 + 8, (uintptr_t)(5));
                                gm_tvul7d1mdc2eq t588;
                                gm_f_ident_sx_kd0v352((void *)&t588, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l80)));
                                gm_tvul7d1mdc2eq t589;
                                gm_f_node1_gpsjtpc_sso7d0d((void *)&t589, (void *)NULL, cx, NULL, t587, &t588);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t590 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t586, &t589);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb86;
                        }
gm_lb87:;
                    }
gm_lb86:;
                    {
                        gm_trqfvmjtt4sij t591;
                        gm_f_list_ccsq5cl_sso7d0d((void *)&t591, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l81 = t591;
                    }
                    void * t592 = gm_l79;
                    gm_b16_8 t593 = GM_LD(gm_b16_8, (((uint8_t *)t592) + 40));
                    gm_b16_8 t594 = GM_LD(gm_b16_8, ((uint8_t *)&t593));
                    gm_l82 = t594;
                    gm_l83 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t595 = gm_l83;
                            uint64_t t596 = GM_LD(uint64_t, (((uint8_t *)&gm_l82) + 8));
                            uint8_t t597 = (t595 < t596);
                            if (!t597) {
                                goto gm_lb88;
                            }
                            {
                                {
                                    uint64_t t598 = gm_l83;
                                    void * t599 = GM_LD(void *, ((uint8_t *)&gm_l82));
                                    uint64_t t600 = GM_LD(uint64_t, (((uint8_t *)&gm_l82) + 8));
                                    uint64_t t601 = gm_l83;
                                    gm_t5si4verbkncp t602 = GM_LD(gm_t5si4verbkncp, (((uint8_t *)t599) + (uintptr_t)t601 * 96));
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l116 + 0), t598);
                                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&gm_l116 + 8), t602);
                                }
                                {
                                    {
                                        uint64_t t603 = GM_LD(uint64_t, ((uint8_t *)&gm_l116));
                                        gm_l84 = t603;
                                        {
                                            memmove(((uint8_t *)&F.l85), (((uint8_t *)&gm_l116) + 8), 96);
                                        }
                                        {
                                            {
                                                uint64_t t604 = gm_l84;
                                                void * t605 = gm_l79;
                                                uint64_t t606 = GM_LD(uint64_t, ((((uint8_t *)t605) + 56) + 8));
                                                uint8_t t607 = (t604 < t606);
                                                if (!t607) {
                                                    goto gm_lb94;
                                                }
                                                void * t608 = gm_l79;
                                                void * t609 = GM_LD(void *, (((uint8_t *)t608) + 56));
                                                uint64_t t610 = GM_LD(uint64_t, ((((uint8_t *)t608) + 56) + 8));
                                                uint64_t t611 = gm_l84;
                                                if ((uintptr_t)t611 >= (uintptr_t)(t610)) gm_trap_index((uintptr_t)t611, t610, gm_srck6bk8q21r07v, 457, 50);
                                                uint8_t t612 = (uint8_t)(((((uint8_t *)t609) + (uintptr_t)t611 * 24))[16] != 0);
                                                if (!t612) {
                                                    goto gm_lb94;
                                                }
                                                gm_b16_8 t613 = GM_LD(gm_b16_8, (((uint8_t *)t609) + (uintptr_t)t611 * 24));
                                                gm_l86 = t613;
                                                {
                                                    gm_trqfvmjtt4sij t614;
                                                    gm_f_list_ccsq5cl_sso7d0d((void *)&t614, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l87 = t614;
                                                }
                                                gm_b16_8 t615 = gm_l86;
                                                gm_l88 = t615;
                                                gm_l89 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t616 = gm_l89;
                                                        uint64_t t617 = GM_LD(uint64_t, (((uint8_t *)&gm_l88) + 8));
                                                        uint8_t t618 = (t616 < t617);
                                                        if (!t618) {
                                                            goto gm_lb95;
                                                        }
                                                        {
                                                            void * t619 = GM_LD(void *, ((uint8_t *)&gm_l88));
                                                            uint64_t t620 = GM_LD(uint64_t, (((uint8_t *)&gm_l88) + 8));
                                                            uint64_t t621 = gm_l89;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&F.l90), (((uint8_t *)t619) + (uintptr_t)t621 * 96), 96);
                                                                    }
                                                                    {
                                                                        void * t622 = (void *)((uint8_t *)&F.l87);
                                                                        void * t623 = (void *)((uint8_t *)&F.l90);
                                                                        gm_tvul7d1mdc2eq t624;
                                                                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t624, (void *)NULL, cx, NULL, t623);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_b0_1 t625 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t622, &t624);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                    }
                                                                    goto gm_lb98;
                                                                }
gm_lb99:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 459, 21);
                                                            }
gm_lb98:;
                                                        }
gm_lb97:;
                                                        uint64_t t626 = gm_l89;
                                                        uint64_t t627 = (uint64_t)((uint64_t)t626 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l89 = t627;
                                                    }
                                                }
gm_lb95:;
                                                {
                                                    void * t628 = (void *)((uint8_t *)&F.l81);
                                                    gm_b16_8 t629;
                                                    GM_ST(void *, (uint8_t *)&t629, (void *)(gm_sj0a5a8ppusus));
                                                    GM_ST(uintptr_t, (uint8_t *)&t629 + 8, (uintptr_t)(8));
                                                    gm_tvul7d1mdc2eq t630;
                                                    gm_f_node_dm1r8dn_sso7d0d((void *)&t630, (void *)NULL, cx, NULL, t629, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l87)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t631 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t628, &t630);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb93;
                                            }
gm_lb94:;
                                        }
gm_lb93:;
                                        {
                                            void * t632 = (void *)((uint8_t *)&F.l81);
                                            void * t633 = (void *)((uint8_t *)&F.l85);
                                            gm_tvul7d1mdc2eq t634;
                                            gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t634, (void *)NULL, cx, NULL, t633);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t635 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t632, &t634);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb91;
                                    }
gm_lb92:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 456, 13);
                                }
gm_lb91:;
                            }
gm_lb90:;
                            uint64_t t636 = gm_l83;
                            uint64_t t637 = (uint64_t)((uint64_t)t636 + (uint64_t)((uint64_t)1ULL));
                            gm_l83 = t637;
                        }
                    }
gm_lb88:;
                    {
                        void * t638 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t639;
                        GM_ST(void *, (uint8_t *)&t639, (void *)(gm_srj7urnaf6a1u));
                        GM_ST(uintptr_t, (uint8_t *)&t639 + 8, (uintptr_t)(8));
                        gm_tvul7d1mdc2eq t640;
                        gm_f_node_dm1r8dn_sso7d0d((void *)&t640, (void *)NULL, cx, NULL, t639, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l81)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t641 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t638, &t640);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            void * t642 = gm_l79;
                            uint8_t t643 = (uint8_t)(GM_LD(void *, (((uint8_t *)t642) + 72)) != 0);
                            if (!t643) {
                                goto gm_lb101;
                            }
                            void * t644 = GM_LD(void *, (((uint8_t *)t642) + 72));
                            gm_l91 = t644;
                            {
                                void * t645 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t646;
                                GM_ST(void *, (uint8_t *)&t646, (void *)(gm_sdl8mgtvebfcs));
                                GM_ST(uintptr_t, (uint8_t *)&t646 + 8, (uintptr_t)(2));
                                void * t647 = gm_l91;
                                gm_tvul7d1mdc2eq t648;
                                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t648, (void *)NULL, cx, NULL, t647);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tvul7d1mdc2eq t649;
                                gm_f_node1_gpsjtpc_sso7d0d((void *)&t649, (void *)NULL, cx, NULL, t646, &t648);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t650 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t645, &t649);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb100;
                        }
gm_lb101:;
                    }
gm_lb100:;
                    {
                        void * t651 = (void *)((uint8_t *)&F.l1);
                        void * t652 = gm_l79;
                        void * t653 = (void *)(((uint8_t *)t652) + 80);
                        gm_tvul7d1mdc2eq t654;
                        gm_f_dump_block_5utjqg0_sso7d0d((void *)&t654, (void *)NULL, cx, NULL, t653);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t655 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t651, &t654);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t656;
                        GM_ST(void *, (uint8_t *)&t656, (void *)(gm_srri8c6al1v1g));
                        GM_ST(uintptr_t, (uint8_t *)&t656 + 8, (uintptr_t)(4));
                        gm_trqfvmjtt4sij t657 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t656, &t657);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb85:;
            }
            {
                {
                    uint8_t t658 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t659 = (uint8_t)(t658 == ((uint8_t)42ULL));
                    if (!t659) {
                        goto gm_lb102;
                    }
                    void * t660 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l92 = t660;
                    {
                        {
                            {
                                void * t661 = gm_l92;
                                uint8_t t662 = (uint8_t)((((uint8_t *)t661))[32] != 0);
                                if (!t662) {
                                    goto gm_lb104;
                                }
                                memmove(((uint8_t *)&gm_l93), ((uint8_t *)t661), 32);
                            }
                            {
                                void * t663 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t664;
                                GM_ST(void *, (uint8_t *)&t664, (void *)(gm_su137hja0ebcd));
                                GM_ST(uintptr_t, (uint8_t *)&t664 + 8, (uintptr_t)(5));
                                gm_tvul7d1mdc2eq t665;
                                gm_f_ident_sx_kd0v352((void *)&t665, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l93)));
                                gm_tvul7d1mdc2eq t666;
                                gm_f_node1_gpsjtpc_sso7d0d((void *)&t666, (void *)NULL, cx, NULL, t664, &t665);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t667 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t663, &t666);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb103;
                        }
gm_lb104:;
                    }
gm_lb103:;
                    {
                        gm_trqfvmjtt4sij t668;
                        gm_f_list_ccsq5cl_sso7d0d((void *)&t668, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l94 = t668;
                    }
                    void * t669 = gm_l92;
                    gm_b16_8 t670 = GM_LD(gm_b16_8, (((uint8_t *)t669) + 40));
                    gm_l95 = t670;
                    gm_l96 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t671 = gm_l96;
                            uint64_t t672 = GM_LD(uint64_t, (((uint8_t *)&gm_l95) + 8));
                            uint8_t t673 = (t671 < t672);
                            if (!t673) {
                                goto gm_lb105;
                            }
                            {
                                void * t674 = GM_LD(void *, ((uint8_t *)&gm_l95));
                                uint64_t t675 = GM_LD(uint64_t, (((uint8_t *)&gm_l95) + 8));
                                uint64_t t676 = gm_l96;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l97), (((uint8_t *)t674) + (uintptr_t)t676 * 64), 64);
                                        }
                                        {
                                            void * t677 = (void *)((uint8_t *)&F.l94);
                                            void * t678 = (void *)((uint8_t *)&F.l97);
                                            gm_tvul7d1mdc2eq t679;
                                            gm_f_dump_pattern_q6u5c24_sso7d0d((void *)&t679, (void *)NULL, cx, NULL, t678);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t680 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t677, &t679);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb108;
                                    }
gm_lb109:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 472, 13);
                                }
gm_lb108:;
                            }
gm_lb107:;
                            uint64_t t681 = gm_l96;
                            uint64_t t682 = (uint64_t)((uint64_t)t681 + (uint64_t)((uint64_t)1ULL));
                            gm_l96 = t682;
                        }
                    }
gm_lb105:;
                    {
                        void * t683 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t684;
                        GM_ST(void *, (uint8_t *)&t684, (void *)(gm_so0ilvhoi1hom));
                        GM_ST(uintptr_t, (uint8_t *)&t684 + 8, (uintptr_t)(4));
                        gm_tvul7d1mdc2eq t685;
                        gm_f_node_dm1r8dn_sso7d0d((void *)&t685, (void *)NULL, cx, NULL, t684, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l94)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t686 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t683, &t685);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t687 = (void *)((uint8_t *)&F.l1);
                        void * t688 = gm_l92;
                        void * t689 = GM_LD(void *, (((uint8_t *)t688) + 56));
                        gm_tvul7d1mdc2eq t690;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t690, (void *)NULL, cx, NULL, t689);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t691 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t687, &t690);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t692 = (void *)((uint8_t *)&F.l1);
                        void * t693 = gm_l92;
                        void * t694 = (void *)(((uint8_t *)t693) + 64);
                        gm_tvul7d1mdc2eq t695;
                        gm_f_dump_block_5utjqg0_sso7d0d((void *)&t695, (void *)NULL, cx, NULL, t694);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t696 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t692, &t695);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t697;
                        GM_ST(void *, (uint8_t *)&t697, (void *)(gm_scc8p0a9eachg));
                        GM_ST(uintptr_t, (uint8_t *)&t697 + 8, (uintptr_t)(3));
                        gm_trqfvmjtt4sij t698 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t697, &t698);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb102:;
            }
            {
                {
                    uint8_t t699 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t700 = (uint8_t)(t699 == ((uint8_t)43ULL));
                    if (!t700) {
                        goto gm_lb110;
                    }
                    {
                        memmove(((uint8_t *)&F.l98), ((((uint8_t *)t134) + 8) + 8), 40);
                    }
                    {
                        void * t701 = (void *)((uint8_t *)&F.l98);
                        gm_f_dump_block_5utjqg0_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t701);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb110:;
                {
                    uint8_t t702 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t703 = (uint8_t)(t702 == ((uint8_t)44ULL));
                    if (!t703) {
                        goto gm_lb111;
                    }
                    uint8_t t704 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t134) + 8) + 8)) != 0);
                    if (t704) {
                        goto gm_lb111;
                    }
                    {
                        gm_b16_8 t705;
                        GM_ST(void *, (uint8_t *)&t705, (void *)(gm_s277jq8ulrihr));
                        GM_ST(uintptr_t, (uint8_t *)&t705 + 8, (uintptr_t)(6));
                        gm_trqfvmjtt4sij t706 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t705, &t706);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb111:;
                {
                    uint8_t t707 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t708 = (uint8_t)(t707 == ((uint8_t)44ULL));
                    if (!t708) {
                        goto gm_lb112;
                    }
                    uint8_t t709 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t134) + 8) + 8)) != 0);
                    if (!t709) {
                        goto gm_lb112;
                    }
                    void * t710 = GM_LD(void *, ((((uint8_t *)t134) + 8) + 8));
                    gm_l99 = t710;
                    {
                        gm_b16_8 t711;
                        GM_ST(void *, (uint8_t *)&t711, (void *)(gm_s277jq8ulrihr));
                        GM_ST(uintptr_t, (uint8_t *)&t711 + 8, (uintptr_t)(6));
                        void * t712 = gm_l99;
                        gm_tvul7d1mdc2eq t713;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t713, (void *)NULL, cx, NULL, t712);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t711, &t713);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb112:;
                {
                    uint8_t t714 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t715 = (uint8_t)(t714 == ((uint8_t)45ULL));
                    if (!t715) {
                        goto gm_lb113;
                    }
                    {
                        memmove(((uint8_t *)&F.l100), ((((uint8_t *)t134) + 8) + 8), 48);
                    }
                    {
                        {
                            uint8_t t716 = (uint8_t)((((uint8_t *)&F.l100))[32] != 0);
                            if (!t716) {
                                goto gm_lb115;
                            }
                            {
                                memmove(((uint8_t *)&gm_l101), ((uint8_t *)&F.l100), 32);
                            }
                            {
                                void * t717 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t718;
                                GM_ST(void *, (uint8_t *)&t718, (void *)(gm_su137hja0ebcd));
                                GM_ST(uintptr_t, (uint8_t *)&t718 + 8, (uintptr_t)(5));
                                gm_tvul7d1mdc2eq t719;
                                gm_f_ident_sx_kd0v352((void *)&t719, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l101)));
                                gm_tvul7d1mdc2eq t720;
                                gm_f_node1_gpsjtpc_sso7d0d((void *)&t720, (void *)NULL, cx, NULL, t718, &t719);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t721 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t717, &t720);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb114;
                        }
gm_lb115:;
                    }
gm_lb114:;
                    {
                        {
                            uint8_t t722 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l100) + 40)) != 0);
                            if (!t722) {
                                goto gm_lb117;
                            }
                            void * t723 = GM_LD(void *, (((uint8_t *)&F.l100) + 40));
                            gm_l102 = t723;
                            void * t724 = (void *)((uint8_t *)&F.l1);
                            void * t725 = gm_l102;
                            gm_tvul7d1mdc2eq t726;
                            gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t726, (void *)NULL, cx, NULL, t725);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t727 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t724, &t726);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb116;
                        }
gm_lb117:;
                    }
gm_lb116:;
                    {
                        gm_b16_8 t728;
                        GM_ST(void *, (uint8_t *)&t728, (void *)(gm_s8av3ru5o85v4));
                        GM_ST(uintptr_t, (uint8_t *)&t728 + 8, (uintptr_t)(5));
                        gm_trqfvmjtt4sij t729 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t728, &t729);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb113:;
            }
            {
                {
                    uint8_t t730 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t731 = (uint8_t)(t730 == ((uint8_t)46ULL));
                    if (!t731) {
                        goto gm_lb118;
                    }
                    uint8_t t732 = (uint8_t)((((((uint8_t *)t134) + 8) + 8))[32] != 0);
                    if (t732) {
                        goto gm_lb118;
                    }
                    {
                        gm_b16_8 t733;
                        GM_ST(void *, (uint8_t *)&t733, (void *)(gm_sr31o7m0aohvd));
                        GM_ST(uintptr_t, (uint8_t *)&t733 + 8, (uintptr_t)(8));
                        gm_trqfvmjtt4sij t734 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t733, &t734);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb118:;
                {
                    uint8_t t735 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t736 = (uint8_t)(t735 == ((uint8_t)46ULL));
                    if (!t736) {
                        goto gm_lb119;
                    }
                    uint8_t t737 = (uint8_t)((((((uint8_t *)t134) + 8) + 8))[32] != 0);
                    if (!t737) {
                        goto gm_lb119;
                    }
                    {
                        memmove(((uint8_t *)&gm_l103), ((((uint8_t *)t134) + 8) + 8), 32);
                    }
                    {
                        gm_b16_8 t738;
                        GM_ST(void *, (uint8_t *)&t738, (void *)(gm_sr31o7m0aohvd));
                        GM_ST(uintptr_t, (uint8_t *)&t738 + 8, (uintptr_t)(8));
                        gm_b16_8 t739;
                        GM_ST(void *, (uint8_t *)&t739, (void *)(gm_su137hja0ebcd));
                        GM_ST(uintptr_t, (uint8_t *)&t739 + 8, (uintptr_t)(5));
                        gm_tvul7d1mdc2eq t740;
                        gm_f_ident_sx_kd0v352((void *)&t740, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l103)));
                        gm_tvul7d1mdc2eq t741;
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&t741, (void *)NULL, cx, NULL, t739, &t740);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t738, &t741);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb119:;
                {
                    uint8_t t742 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t743 = (uint8_t)(t742 == ((uint8_t)47ULL));
                    if (!t743) {
                        goto gm_lb120;
                    }
                    gm_t3mf58gv9kf3n t744 = GM_LD(gm_t3mf58gv9kf3n, ((((uint8_t *)t134) + 8) + 8));
                    gm_l104 = t744;
                    {
                        void * t745 = (void *)((uint8_t *)&F.l1);
                        void * t746 = GM_LD(void *, ((uint8_t *)&gm_l104));
                        gm_tvul7d1mdc2eq t747;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t747, (void *)NULL, cx, NULL, t746);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t748 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t745, &t747);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t749 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l104) + 8)) != 0);
                            if (!t749) {
                                goto gm_lb122;
                            }
                            void * t750 = GM_LD(void *, (((uint8_t *)&gm_l104) + 8));
                            gm_l105 = t750;
                            void * t751 = (void *)((uint8_t *)&F.l1);
                            void * t752 = gm_l105;
                            gm_tvul7d1mdc2eq t753;
                            gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t753, (void *)NULL, cx, NULL, t752);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t754 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t751, &t753);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb121;
                        }
gm_lb122:;
                    }
gm_lb121:;
                    {
                        gm_b16_8 t755;
                        GM_ST(void *, (uint8_t *)&t755, (void *)(gm_sn6sqlran7h3r));
                        GM_ST(uintptr_t, (uint8_t *)&t755 + 8, (uintptr_t)(6));
                        gm_trqfvmjtt4sij t756 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t755, &t756);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb120:;
                {
                    uint8_t t757 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t758 = (uint8_t)(t757 == ((uint8_t)48ULL));
                    if (!t758) {
                        goto gm_lb123;
                    }
                    {
                        memmove(((uint8_t *)&F.l106), ((((uint8_t *)t134) + 8) + 8), 56);
                    }
                    {
                        void * t759 = (void *)((uint8_t *)&F.l1);
                        gm_tvul7d1mdc2eq t760;
                        gm_f_ident_sx_kd0v352((void *)&t760, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l106)));
                        gm_b0_1 t761 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t759, &t760);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t762 = (uint8_t)(((((uint8_t *)&F.l106) + 32))[16] != 0);
                            if (!t762) {
                                goto gm_lb125;
                            }
                            gm_b16_8 t763 = GM_LD(gm_b16_8, (((uint8_t *)&F.l106) + 32));
                            gm_l107 = t763;
                            {
                                gm_trqfvmjtt4sij t764;
                                gm_f_list_ccsq5cl_sso7d0d((void *)&t764, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l108 = t764;
                            }
                            gm_b16_8 t765 = gm_l107;
                            gm_l109 = t765;
                            gm_l110 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t766 = gm_l110;
                                    uint64_t t767 = GM_LD(uint64_t, (((uint8_t *)&gm_l109) + 8));
                                    uint8_t t768 = (t766 < t767);
                                    if (!t768) {
                                        goto gm_lb126;
                                    }
                                    {
                                        void * t769 = GM_LD(void *, ((uint8_t *)&gm_l109));
                                        uint64_t t770 = GM_LD(uint64_t, (((uint8_t *)&gm_l109) + 8));
                                        uint64_t t771 = gm_l110;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l111), (((uint8_t *)t769) + (uintptr_t)t771 * 152), 152);
                                                }
                                                {
                                                    void * t772 = (void *)((uint8_t *)&F.l108);
                                                    void * t773 = (void *)((uint8_t *)&F.l111);
                                                    gm_tvul7d1mdc2eq t774;
                                                    gm_f_dump_arg_9iv8pdv_sso7d0d((void *)&t774, (void *)NULL, cx, NULL, t773);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t775 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t772, &t774);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb129;
                                            }
gm_lb130:;
                                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 497, 17);
                                        }
gm_lb129:;
                                    }
gm_lb128:;
                                    uint64_t t776 = gm_l110;
                                    uint64_t t777 = (uint64_t)((uint64_t)t776 + (uint64_t)((uint64_t)1ULL));
                                    gm_l110 = t777;
                                }
                            }
gm_lb126:;
                            {
                                void * t778 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t779;
                                GM_ST(void *, (uint8_t *)&t779, (void *)(gm_s20t5qopq8n9u));
                                GM_ST(uintptr_t, (uint8_t *)&t779 + 8, (uintptr_t)(4));
                                gm_tvul7d1mdc2eq t780;
                                gm_f_node_dm1r8dn_sso7d0d((void *)&t780, (void *)NULL, cx, NULL, t779, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l108)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t781 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t778, &t780);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb124;
                        }
gm_lb125:;
                    }
gm_lb124:;
                    {
                        gm_b16_8 t782;
                        GM_ST(void *, (uint8_t *)&t782, (void *)(gm_s3t7gv740qicd));
                        GM_ST(uintptr_t, (uint8_t *)&t782 + 8, (uintptr_t)(9));
                        gm_trqfvmjtt4sij t783 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                        gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l112, (void *)NULL, cx, NULL, t782, &t783);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb123:;
            }
            {
                {
                    uint8_t t784 = GM_LD(uint8_t, ((((uint8_t *)t134) + 8) + 0));
                    uint8_t t785 = (uint8_t)(t784 == ((uint8_t)49ULL));
                    if (!t785) {
                        goto gm_lb131;
                    }
                    gm_b16_8 t786;
                    GM_ST(void *, (uint8_t *)&t786, (void *)(gm_s79s3h98matgr));
                    GM_ST(uintptr_t, (uint8_t *)&t786 + 8, (uintptr_t)(5));
                    GM_ST(uint8_t, (uint8_t *)&gm_l112 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l112 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l112 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l112 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l112 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l112 + 8), t786);
                    goto gm_lb1;
                }
gm_lb131:;
                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 350, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l112), 32);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_dump_file_cno3fos(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_dump_file_cno3fos F;
    void * gm_l0; /* f */
    void * gm_l1; /* out */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 313u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tvul7d1mdc2eq gm_l6;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    void * t8 = gm_l0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)t8));
    gm_l3 = t9;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l4;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t15 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t13) + (uintptr_t)t15 * 160), 160);
                        }
                        {
                            void * t16 = (void *)((uint8_t *)&F.l2);
                            void * t17 = (void *)((uint8_t *)&F.l5);
                            gm_tvul7d1mdc2eq t18;
                            gm_f_dump_item_bs3lq5m((void *)&t18, (void *)NULL, cx, NULL, t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t19 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t16, &t18);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 19, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l4;
            uint64_t t21 = (uint64_t)((uint64_t)t20 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t21;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sl5jkfh6104lp));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(4));
        gm_tvul7d1mdc2eq t23;
        gm_f_bnode_hu9fd4q((void *)&t23, (void *)NULL, cx, NULL, t22, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t23;
    }
    void * t24 = (void *)((uint8_t *)&gm_l6);
    void * t25 = gm_l1;
    gm_b0_1 t26 = gm_f_render_7k3fqtk((void *)NULL, cx, NULL, t24, ((int64_t)0LL), t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t27 = gm_l1;
    gm_b0_1 t28 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t27, ((uint8_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_dump_file_cno3fos_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_dump_file_cno3fos F;
    void * gm_l0; /* f */
    void * gm_l1; /* out */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 313u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tvul7d1mdc2eq gm_l6;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    void * t8 = gm_l0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)t8));
    gm_l3 = t9;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l4;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t15 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t13) + (uintptr_t)t15 * 160), 160);
                        }
                        {
                            void * t16 = (void *)((uint8_t *)&F.l2);
                            void * t17 = (void *)((uint8_t *)&F.l5);
                            gm_tvul7d1mdc2eq t18;
                            gm_f_dump_item_bs3lq5m_sso7d0d((void *)&t18, (void *)NULL, cx, NULL, t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t19 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t16, &t18);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 19, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l4;
            uint64_t t21 = (uint64_t)((uint64_t)t20 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t21;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sl5jkfh6104lp));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(4));
        gm_tvul7d1mdc2eq t23;
        gm_f_bnode_hu9fd4q_sso7d0d((void *)&t23, (void *)NULL, cx, NULL, t22, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t23;
    }
    void * t24 = (void *)((uint8_t *)&gm_l6);
    void * t25 = gm_l1;
    gm_b0_1 t26 = gm_f_render_7k3fqtk_sso7d0d((void *)NULL, cx, NULL, t24, ((int64_t)0LL), t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t27 = gm_l1;
    gm_b0_1 t28 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t27, ((uint8_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_dump_fn_lit_tchlprc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_fn_lit_tchlprc F;
    void * gm_l0; /* f */
    gm_tvul7d1mdc2eq gm_l2; /* w */
    void * gm_l4; /* e */
    GM_STACK_CHECK(&F, 373u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4eh5qkgoio6s gm_l5;
    gm_tvul7d1mdc2eq gm_l6;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    {
        {
            {
                void * t8 = gm_l0;
                gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 72));
                gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
                gm_f_dump_constraints_68aa75n((void *)&gm_l5, (void *)NULL, cx, NULL, t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l5))[32] != 0);
            if (!t11) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l5), 32);
            }
            {
                void * t12 = (void *)((uint8_t *)&F.l1);
                gm_b0_1 t13 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t12, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l2)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t14 = (void *)((uint8_t *)&F.l1);
        void * t15 = gm_l0;
        {
            {
                uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 88) + 0));
                uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
                if (!t17) {
                    goto gm_lb4;
                }
                {
                    memmove(((uint8_t *)&F.l3), ((((uint8_t *)t15) + 88) + 8), 40);
                }
                {
                    void * t18 = (void *)((uint8_t *)&F.l3);
                    gm_f_dump_block_5utjqg0((void *)&gm_l6, (void *)NULL, cx, NULL, t18);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb3;
            }
gm_lb4:;
            {
                uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t15) + 88) + 0));
                uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
                if (!t20) {
                    goto gm_lb5;
                }
                void * t21 = GM_LD(void *, ((((uint8_t *)t15) + 88) + 8));
                gm_l4 = t21;
                {
                    gm_b16_8 t22;
                    GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sm8obe455p2d9));
                    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(2));
                    void * t23 = gm_l4;
                    gm_tvul7d1mdc2eq t24;
                    gm_f_dump_expr_l3bbdps((void *)&t24, (void *)NULL, cx, NULL, t23);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_node1_gpsjtpc((void *)&gm_l6, (void *)NULL, cx, NULL, t22, &t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb3;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 591, 15);
        }
gm_lb3:;
        gm_b0_1 t25 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t14, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_s579fb7l5l6df));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(2));
        void * t27 = gm_l0;
        void * t28 = (void *)((uint8_t *)t27);
        gm_trqfvmjtt4sij t29 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_dump_fn_sig_4ip3qer((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t26, t28, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_fn_lit_tchlprc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_fn_lit_tchlprc F;
    void * gm_l0; /* f */
    gm_tvul7d1mdc2eq gm_l2; /* w */
    void * gm_l4; /* e */
    GM_STACK_CHECK(&F, 373u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4eh5qkgoio6s gm_l5;
    gm_tvul7d1mdc2eq gm_l6;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    {
        {
            {
                void * t8 = gm_l0;
                gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 72));
                gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
                gm_f_dump_constraints_68aa75n_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l5))[32] != 0);
            if (!t11) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l5), 32);
            }
            {
                void * t12 = (void *)((uint8_t *)&F.l1);
                gm_b0_1 t13 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t12, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l2)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t14 = (void *)((uint8_t *)&F.l1);
        void * t15 = gm_l0;
        {
            {
                uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 88) + 0));
                uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
                if (!t17) {
                    goto gm_lb4;
                }
                {
                    memmove(((uint8_t *)&F.l3), ((((uint8_t *)t15) + 88) + 8), 40);
                }
                {
                    void * t18 = (void *)((uint8_t *)&F.l3);
                    gm_f_dump_block_5utjqg0_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t18);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb3;
            }
gm_lb4:;
            {
                uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t15) + 88) + 0));
                uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
                if (!t20) {
                    goto gm_lb5;
                }
                void * t21 = GM_LD(void *, ((((uint8_t *)t15) + 88) + 8));
                gm_l4 = t21;
                {
                    gm_b16_8 t22;
                    GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sm8obe455p2d9));
                    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(2));
                    void * t23 = gm_l4;
                    gm_tvul7d1mdc2eq t24;
                    gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t24, (void *)NULL, cx, NULL, t23);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t22, &t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb3;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 591, 15);
        }
gm_lb3:;
        gm_b0_1 t25 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t14, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_s579fb7l5l6df));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(2));
        void * t27 = gm_l0;
        void * t28 = (void *)((uint8_t *)t27);
        gm_trqfvmjtt4sij t29 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_dump_fn_sig_4ip3qer_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t26, t28, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_fn_sig_4ip3qer(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, const void * a2) {
    struct gm_fr_dump_fn_sig_4ip3qer F;
    gm_b16_8 gm_l0; /* head */
    void * gm_l1; /* sig */
    void * gm_l4; /* r */
    gm_b16_8 gm_l5; /* e */
    GM_STACK_CHECK(&F, 539u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        gm_trqfvmjtt4sij t6;
        gm_f_list_ccsq5cl((void *)&t6, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t6;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l3);
        void * t8 = gm_l1;
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)t8));
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tvul7d1mdc2eq t11;
        gm_f_dump_params_vfgaabj((void *)&t11, (void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t12 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t7, &t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t13 = gm_l1;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + 16));
    if (t14) {
        void * t15 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sqpev88g6capg));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(8));
        gm_tvul7d1mdc2eq t17;
        GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t17 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 8), t16);
        gm_b0_1 t18 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t15, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t19 = gm_l1;
            uint8_t t20 = (uint8_t)(GM_LD(void *, (((uint8_t *)t19) + 24)) != 0);
            if (!t20) {
                goto gm_lb2;
            }
            void * t21 = GM_LD(void *, (((uint8_t *)t19) + 24));
            gm_l4 = t21;
            {
                void * t22 = (void *)((uint8_t *)&F.l3);
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s1k3lfare8sei));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(3));
                void * t24 = gm_l4;
                gm_tvul7d1mdc2eq t25;
                gm_f_dump_expr_l3bbdps((void *)&t25, (void *)NULL, cx, NULL, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t26;
                gm_f_node1_gpsjtpc((void *)&t26, (void *)NULL, cx, NULL, t23, &t25);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t27 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t22, &t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t28 = gm_l1;
            uint8_t t29 = (uint8_t)(((((uint8_t *)t28) + 32))[16] != 0);
            if (!t29) {
                goto gm_lb4;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 32));
            gm_l5 = t30;
            void * t31 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t32 = gm_l5;
            gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
            gm_tvul7d1mdc2eq t34;
            gm_f_dump_effects_4fqcm0g((void *)&t34, (void *)NULL, cx, NULL, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t35 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t31, &t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t36 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
    gm_b0_1 t39 = gm_f_extend_i72a9oi((void *)NULL, cx, NULL, t36, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t40 = gm_l0;
        gm_trqfvmjtt4sij t41 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t40, &t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_fn_sig_4ip3qer_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, const void * a2) {
    struct gm_fr_dump_fn_sig_4ip3qer F;
    gm_b16_8 gm_l0; /* head */
    void * gm_l1; /* sig */
    void * gm_l4; /* r */
    gm_b16_8 gm_l5; /* e */
    GM_STACK_CHECK(&F, 539u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    {
        gm_trqfvmjtt4sij t6;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t6, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t6;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l3);
        void * t8 = gm_l1;
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)t8));
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tvul7d1mdc2eq t11;
        gm_f_dump_params_vfgaabj_sso7d0d((void *)&t11, (void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t12 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t7, &t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t13 = gm_l1;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + 16));
    if (t14) {
        void * t15 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sqpev88g6capg));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(8));
        gm_tvul7d1mdc2eq t17;
        GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t17 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 8), t16);
        gm_b0_1 t18 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t15, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t19 = gm_l1;
            uint8_t t20 = (uint8_t)(GM_LD(void *, (((uint8_t *)t19) + 24)) != 0);
            if (!t20) {
                goto gm_lb2;
            }
            void * t21 = GM_LD(void *, (((uint8_t *)t19) + 24));
            gm_l4 = t21;
            {
                void * t22 = (void *)((uint8_t *)&F.l3);
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s1k3lfare8sei));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(3));
                void * t24 = gm_l4;
                gm_tvul7d1mdc2eq t25;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t25, (void *)NULL, cx, NULL, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t26;
                gm_f_node1_gpsjtpc_sso7d0d((void *)&t26, (void *)NULL, cx, NULL, t23, &t25);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t27 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t22, &t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t28 = gm_l1;
            uint8_t t29 = (uint8_t)(((((uint8_t *)t28) + 32))[16] != 0);
            if (!t29) {
                goto gm_lb4;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 32));
            gm_l5 = t30;
            void * t31 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t32 = gm_l5;
            gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
            gm_tvul7d1mdc2eq t34;
            gm_f_dump_effects_4fqcm0g_sso7d0d((void *)&t34, (void *)NULL, cx, NULL, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t35 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t31, &t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t36 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
    gm_b0_1 t39 = gm_f_extend_i72a9oi_sso7d0d((void *)NULL, cx, NULL, t36, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t40 = gm_l0;
        gm_trqfvmjtt4sij t41 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_f_node_dm1r8dn_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t40, &t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_foreign_member_vrht12f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_foreign_member_vrht12f F;
    void * gm_l0; /* m */
    gm_t08olq97rscn3 gm_l2; /* n */
    gm_t08olq97rscn3 gm_l4; /* n */
    void * gm_l5; /* ty */
    GM_STACK_CHECK(&F, 564u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l6;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_ccsq5cl((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t5;
    }
    void * t6 = (void *)((uint8_t *)&F.l1);
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    gm_b0_1 t10 = gm_f_push_attrs_a5l439c((void *)NULL, cx, NULL, t6, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l0;
    {
        {
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t11) + 16) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)0ULL));
            if (!t13) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t11) + 16) + 8), 32);
            }
            {
                memmove(((uint8_t *)&F.l3), (((((uint8_t *)t11) + 16) + 8) + 32), 72);
            }
            {
                void * t14 = (void *)((uint8_t *)&F.l1);
                gm_tvul7d1mdc2eq t15;
                gm_f_ident_sx_kd0v352((void *)&t15, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)));
                gm_b0_1 t16 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t14, &t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t17 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s252dj7ek002d));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(7));
                void * t19 = (void *)((uint8_t *)&F.l3);
                gm_trqfvmjtt4sij t20;
                gm_f_list_ccsq5cl((void *)&t20, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t21;
                gm_f_dump_fn_sig_4ip3qer((void *)&t21, (void *)NULL, cx, NULL, t18, t19, &t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t22 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t17, &t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_se31bb9e7icn2));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(10));
                gm_trqfvmjtt4sij t24 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&gm_l6, (void *)NULL, cx, NULL, t23, &t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t11) + 16) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)1ULL));
            if (!t26) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l4), ((((uint8_t *)t11) + 16) + 8), 32);
            }
            void * t27 = GM_LD(void *, (((((uint8_t *)t11) + 16) + 8) + 32));
            gm_l5 = t27;
            {
                void * t28 = (void *)((uint8_t *)&F.l1);
                gm_tvul7d1mdc2eq t29;
                gm_f_ident_sx_kd0v352((void *)&t29, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l4)));
                gm_b0_1 t30 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t28, &t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t31 = (void *)((uint8_t *)&F.l1);
                void * t32 = gm_l5;
                gm_tvul7d1mdc2eq t33;
                gm_f_dump_expr_l3bbdps((void *)&t33, (void *)NULL, cx, NULL, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t34 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t31, &t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t35;
                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_saufuk3rs2i2m));
                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(14));
                gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&gm_l6, (void *)NULL, cx, NULL, t35, &t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 692, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l6), 32);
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
inline __attribute__((aligned(4))) void gm_f_dump_foreign_member_vrht12f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_foreign_member_vrht12f F;
    void * gm_l0; /* m */
    gm_t08olq97rscn3 gm_l2; /* n */
    gm_t08olq97rscn3 gm_l4; /* n */
    void * gm_l5; /* ty */
    GM_STACK_CHECK(&F, 564u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l6;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t5;
    }
    void * t6 = (void *)((uint8_t *)&F.l1);
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    gm_b0_1 t10 = gm_f_push_attrs_a5l439c_sso7d0d((void *)NULL, cx, NULL, t6, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l0;
    {
        {
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t11) + 16) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)0ULL));
            if (!t13) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t11) + 16) + 8), 32);
            }
            {
                memmove(((uint8_t *)&F.l3), (((((uint8_t *)t11) + 16) + 8) + 32), 72);
            }
            {
                void * t14 = (void *)((uint8_t *)&F.l1);
                gm_tvul7d1mdc2eq t15;
                gm_f_ident_sx_kd0v352((void *)&t15, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)));
                gm_b0_1 t16 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t14, &t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t17 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s252dj7ek002d));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(7));
                void * t19 = (void *)((uint8_t *)&F.l3);
                gm_trqfvmjtt4sij t20;
                gm_f_list_ccsq5cl_sso7d0d((void *)&t20, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t21;
                gm_f_dump_fn_sig_4ip3qer_sso7d0d((void *)&t21, (void *)NULL, cx, NULL, t18, t19, &t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t22 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t17, &t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_se31bb9e7icn2));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(10));
                gm_trqfvmjtt4sij t24 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t23, &t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t11) + 16) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)1ULL));
            if (!t26) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l4), ((((uint8_t *)t11) + 16) + 8), 32);
            }
            void * t27 = GM_LD(void *, (((((uint8_t *)t11) + 16) + 8) + 32));
            gm_l5 = t27;
            {
                void * t28 = (void *)((uint8_t *)&F.l1);
                gm_tvul7d1mdc2eq t29;
                gm_f_ident_sx_kd0v352((void *)&t29, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l4)));
                gm_b0_1 t30 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t28, &t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t31 = (void *)((uint8_t *)&F.l1);
                void * t32 = gm_l5;
                gm_tvul7d1mdc2eq t33;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t33, (void *)NULL, cx, NULL, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t34 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t31, &t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t35;
                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_saufuk3rs2i2m));
                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(14));
                gm_trqfvmjtt4sij t36 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t35, &t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 692, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l6), 32);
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
inline __attribute__((aligned(4))) void gm_f_dump_handler_decl_htmrmsf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_handler_decl_htmrmsf F;
    void * gm_l0; /* h */
    gm_b16_8 gm_l2; /* p */
    gm_b16_8 gm_l3; /* e */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 643u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_ccsq5cl((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t11;
    }
    {
        {
            void * t12 = gm_l0;
            uint8_t t13 = (uint8_t)((((uint8_t *)t12))[16] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t12));
            gm_l2 = t14;
            void * t15 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t16 = gm_l2;
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_tvul7d1mdc2eq t18;
            gm_f_dump_params_vfgaabj((void *)&t18, (void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t19 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t15, &t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t20 = (void *)((uint8_t *)&F.l1);
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 24));
        gm_tvul7d1mdc2eq t23;
        gm_f_dump_expr_l3bbdps((void *)&t23, (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t24 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t20, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t25 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_scc8p0a9eachg));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(3));
        void * t27 = gm_l0;
        void * t28 = GM_LD(void *, (((uint8_t *)t27) + 32));
        gm_tvul7d1mdc2eq t29;
        gm_f_dump_expr_l3bbdps((void *)&t29, (void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tvul7d1mdc2eq t30;
        gm_f_node1_gpsjtpc((void *)&t30, (void *)NULL, cx, NULL, t26, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t31 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t25, &t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t32 = gm_l0;
            uint8_t t33 = (uint8_t)(((((uint8_t *)t32) + 40))[16] != 0);
            if (!t33) {
                goto gm_lb4;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 40));
            gm_l3 = t34;
            void * t35 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t36 = gm_l3;
            gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
            gm_tvul7d1mdc2eq t38;
            gm_f_dump_effects_4fqcm0g((void *)&t38, (void *)NULL, cx, NULL, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t39 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t35, &t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t40 = gm_l0;
    gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)t40) + 64));
    gm_l4 = t41;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t42 = gm_l5;
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t44 = (t42 < t43);
            if (!t44) {
                goto gm_lb5;
            }
            {
                void * t45 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t47 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t45) + (uintptr_t)t47 * 72), 72);
                        }
                        {
                            void * t48 = (void *)((uint8_t *)&F.l1);
                            void * t49 = (void *)((uint8_t *)&F.l6);
                            gm_tvul7d1mdc2eq t50;
                            gm_f_dump_clause_kje51q9((void *)&t50, (void *)NULL, cx, NULL, t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t51 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t48, &t50);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 235, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t52 = gm_l5;
            uint64_t t53 = (uint64_t)((uint64_t)t52 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t53;
        }
    }
gm_lb5:;
    {
        gm_b16_8 t54;
        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_sf3ii7gekd9ll));
        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(12));
        gm_trqfvmjtt4sij t55 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t54, &t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_handler_decl_htmrmsf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_handler_decl_htmrmsf F;
    void * gm_l0; /* h */
    gm_b16_8 gm_l2; /* p */
    gm_b16_8 gm_l3; /* e */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 643u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t11;
    }
    {
        {
            void * t12 = gm_l0;
            uint8_t t13 = (uint8_t)((((uint8_t *)t12))[16] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t12));
            gm_l2 = t14;
            void * t15 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t16 = gm_l2;
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_tvul7d1mdc2eq t18;
            gm_f_dump_params_vfgaabj_sso7d0d((void *)&t18, (void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t19 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t15, &t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t20 = (void *)((uint8_t *)&F.l1);
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 24));
        gm_tvul7d1mdc2eq t23;
        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t23, (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t24 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t20, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t25 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_scc8p0a9eachg));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(3));
        void * t27 = gm_l0;
        void * t28 = GM_LD(void *, (((uint8_t *)t27) + 32));
        gm_tvul7d1mdc2eq t29;
        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t29, (void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tvul7d1mdc2eq t30;
        gm_f_node1_gpsjtpc_sso7d0d((void *)&t30, (void *)NULL, cx, NULL, t26, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t31 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t25, &t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t32 = gm_l0;
            uint8_t t33 = (uint8_t)(((((uint8_t *)t32) + 40))[16] != 0);
            if (!t33) {
                goto gm_lb4;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)t32) + 40));
            gm_l3 = t34;
            void * t35 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t36 = gm_l3;
            gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
            gm_tvul7d1mdc2eq t38;
            gm_f_dump_effects_4fqcm0g_sso7d0d((void *)&t38, (void *)NULL, cx, NULL, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t39 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t35, &t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t40 = gm_l0;
    gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)t40) + 64));
    gm_l4 = t41;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t42 = gm_l5;
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t44 = (t42 < t43);
            if (!t44) {
                goto gm_lb5;
            }
            {
                void * t45 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t47 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t45) + (uintptr_t)t47 * 72), 72);
                        }
                        {
                            void * t48 = (void *)((uint8_t *)&F.l1);
                            void * t49 = (void *)((uint8_t *)&F.l6);
                            gm_tvul7d1mdc2eq t50;
                            gm_f_dump_clause_kje51q9_sso7d0d((void *)&t50, (void *)NULL, cx, NULL, t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t51 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t48, &t50);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 235, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t52 = gm_l5;
            uint64_t t53 = (uint64_t)((uint64_t)t52 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t53;
        }
    }
gm_lb5:;
    {
        gm_b16_8 t54;
        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_sf3ii7gekd9ll));
        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(12));
        gm_trqfvmjtt4sij t55 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t54, &t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_if_3qo5nul(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_if_3qo5nul F;
    void * gm_l0; /* i */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_t08olq97rscn3 gm_l7; /* n */
    void * gm_l8; /* body */
    GM_STACK_CHECK(&F, 688u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_ccsq5cl((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t11;
    }
    void * t12 = gm_l0;
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
    gm_l2 = t13;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l3;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t19 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t17) + (uintptr_t)t19 * 72), 72);
                        }
                        {
                            gm_trqfvmjtt4sij t20;
                            gm_f_list_ccsq5cl((void *)&t20, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l5 = t20;
                        }
                        {
                            void * t21 = (void *)((uint8_t *)&F.l5);
                            void * t22 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t23;
                            gm_f_dump_cond_cu0s815((void *)&t23, (void *)NULL, cx, NULL, t22);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t24 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t21, &t23);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t25 = (void *)((uint8_t *)&F.l5);
                            void * t26 = (void *)(((uint8_t *)&F.l4) + 32);
                            gm_tvul7d1mdc2eq t27;
                            gm_f_dump_block_5utjqg0((void *)&t27, (void *)NULL, cx, NULL, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t28 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t25, &t27);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t29 = (void *)((uint8_t *)&F.l1);
                            gm_b16_8 t30;
                            GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s0jho24omhfui));
                            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(6));
                            gm_tvul7d1mdc2eq t31;
                            gm_f_bnode_hu9fd4q((void *)&t31, (void *)NULL, cx, NULL, t30, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t32 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t29, &t31);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 527, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l3;
            uint64_t t34 = (uint64_t)((uint64_t)t33 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t34;
        }
    }
gm_lb1:;
    void * t35 = gm_l0;
    {
        {
            uint8_t t36 = (uint8_t)(((((uint8_t *)t35) + 16))[48] != 0);
            if (t36) {
                goto gm_lb7;
            }
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t37 = (uint8_t)(((((uint8_t *)t35) + 16))[48] != 0);
            if (!t37) {
                goto gm_lb8;
            }
            uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t35) + 16) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)0ULL));
            if (!t39) {
                goto gm_lb8;
            }
            {
                memmove(((uint8_t *)&F.l6), ((((uint8_t *)t35) + 16) + 8), 40);
            }
            {
                void * t40 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s9es2tos1bhfp));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(4));
                void * t42 = (void *)((uint8_t *)&F.l6);
                gm_tvul7d1mdc2eq t43;
                gm_f_dump_block_5utjqg0((void *)&t43, (void *)NULL, cx, NULL, t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t44;
                gm_f_node1_gpsjtpc((void *)&t44, (void *)NULL, cx, NULL, t41, &t43);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t45 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t40, &t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb8:;
        {
            uint8_t t46 = (uint8_t)(((((uint8_t *)t35) + 16))[48] != 0);
            if (!t46) {
                goto gm_lb9;
            }
            uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)t35) + 16) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)1ULL));
            if (!t48) {
                goto gm_lb9;
            }
            {
                memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t35) + 16) + 8), 32);
            }
            void * t49 = GM_LD(void *, (((((uint8_t *)t35) + 16) + 8) + 32));
            gm_l8 = t49;
            {
                void * t50 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t51;
                GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sjjc564tiep5s));
                GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(12));
                gm_tvul7d1mdc2eq t52;
                gm_f_ident_sx_kd0v352((void *)&t52, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l7)));
                void * t53 = gm_l8;
                gm_tvul7d1mdc2eq t54;
                gm_f_dump_expr_l3bbdps((void *)&t54, (void *)NULL, cx, NULL, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t55;
                gm_f_node2_b4qpqat((void *)&t55, (void *)NULL, cx, NULL, t51, &t52, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t56 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t50, &t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 533, 5);
    }
gm_lb6:;
    {
        gm_b16_8 t57;
        GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sl9nvct67or45));
        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(2));
        gm_trqfvmjtt4sij t58 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t57, &t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_if_3qo5nul_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_if_3qo5nul F;
    void * gm_l0; /* i */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_t08olq97rscn3 gm_l7; /* n */
    void * gm_l8; /* body */
    GM_STACK_CHECK(&F, 688u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t11;
    }
    void * t12 = gm_l0;
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
    gm_l2 = t13;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l3;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t19 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t17) + (uintptr_t)t19 * 72), 72);
                        }
                        {
                            gm_trqfvmjtt4sij t20;
                            gm_f_list_ccsq5cl_sso7d0d((void *)&t20, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l5 = t20;
                        }
                        {
                            void * t21 = (void *)((uint8_t *)&F.l5);
                            void * t22 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t23;
                            gm_f_dump_cond_cu0s815_sso7d0d((void *)&t23, (void *)NULL, cx, NULL, t22);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t24 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t21, &t23);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t25 = (void *)((uint8_t *)&F.l5);
                            void * t26 = (void *)(((uint8_t *)&F.l4) + 32);
                            gm_tvul7d1mdc2eq t27;
                            gm_f_dump_block_5utjqg0_sso7d0d((void *)&t27, (void *)NULL, cx, NULL, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t28 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t25, &t27);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t29 = (void *)((uint8_t *)&F.l1);
                            gm_b16_8 t30;
                            GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s0jho24omhfui));
                            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(6));
                            gm_tvul7d1mdc2eq t31;
                            gm_f_bnode_hu9fd4q_sso7d0d((void *)&t31, (void *)NULL, cx, NULL, t30, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t32 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t29, &t31);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 527, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l3;
            uint64_t t34 = (uint64_t)((uint64_t)t33 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t34;
        }
    }
gm_lb1:;
    void * t35 = gm_l0;
    {
        {
            uint8_t t36 = (uint8_t)(((((uint8_t *)t35) + 16))[48] != 0);
            if (t36) {
                goto gm_lb7;
            }
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t37 = (uint8_t)(((((uint8_t *)t35) + 16))[48] != 0);
            if (!t37) {
                goto gm_lb8;
            }
            uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t35) + 16) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)0ULL));
            if (!t39) {
                goto gm_lb8;
            }
            {
                memmove(((uint8_t *)&F.l6), ((((uint8_t *)t35) + 16) + 8), 40);
            }
            {
                void * t40 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s9es2tos1bhfp));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(4));
                void * t42 = (void *)((uint8_t *)&F.l6);
                gm_tvul7d1mdc2eq t43;
                gm_f_dump_block_5utjqg0_sso7d0d((void *)&t43, (void *)NULL, cx, NULL, t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t44;
                gm_f_node1_gpsjtpc_sso7d0d((void *)&t44, (void *)NULL, cx, NULL, t41, &t43);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t45 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t40, &t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb8:;
        {
            uint8_t t46 = (uint8_t)(((((uint8_t *)t35) + 16))[48] != 0);
            if (!t46) {
                goto gm_lb9;
            }
            uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)t35) + 16) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)1ULL));
            if (!t48) {
                goto gm_lb9;
            }
            {
                memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t35) + 16) + 8), 32);
            }
            void * t49 = GM_LD(void *, (((((uint8_t *)t35) + 16) + 8) + 32));
            gm_l8 = t49;
            {
                void * t50 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t51;
                GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sjjc564tiep5s));
                GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(12));
                gm_tvul7d1mdc2eq t52;
                gm_f_ident_sx_kd0v352((void *)&t52, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l7)));
                void * t53 = gm_l8;
                gm_tvul7d1mdc2eq t54;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t54, (void *)NULL, cx, NULL, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t55;
                gm_f_node2_b4qpqat_sso7d0d((void *)&t55, (void *)NULL, cx, NULL, t51, &t52, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t56 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t50, &t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 533, 5);
    }
gm_lb6:;
    {
        gm_b16_8 t57;
        GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sl9nvct67or45));
        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(2));
        gm_trqfvmjtt4sij t58 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t57, &t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_item_bs3lq5m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_item_bs3lq5m F;
    void * gm_l0; /* item */
    gm_b16_8 gm_l2; /* vis */
    gm_b16_8 gm_l3; /* doc */
    void * gm_l6; /* h */
    void * gm_l8; /* e */
    GM_STACK_CHECK(&F, 726u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l9;
    gm_tvul7d1mdc2eq gm_l10;
    gm_b16_8 gm_l11;
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_ccsq5cl((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t12;
    }
    {
        {
            {
                void * t13 = gm_l0;
                gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t13) + 56));
                gm_f_visibility_u2ipb12((void *)&gm_l9, t14);
            }
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
            if (!t15) {
                goto gm_lb2;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
            gm_l2 = t16;
            {
                void * t17 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t18 = gm_l2;
                gm_tvul7d1mdc2eq t19;
                GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t19 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t19 + 8), t18);
                gm_b0_1 t20 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t17, &t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t21 = gm_l0;
            uint8_t t22 = (uint8_t)(((((uint8_t *)t21) + 16))[16] != 0);
            if (!t22) {
                goto gm_lb4;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 16));
            gm_l3 = t23;
            {
                void * t24 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t25;
                GM_ST(void *, (uint8_t *)&t25, (void *)(gm_s8rsdirj4dmun));
                GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(3));
                gm_b16_8 t26 = gm_l3;
                gm_tvul7d1mdc2eq t27;
                gm_f_atom_of_bytes_dj32elq((void *)&t27, (void *)NULL, cx, NULL, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t28;
                gm_f_node1_gpsjtpc((void *)&t28, (void *)NULL, cx, NULL, t25, &t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t29 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t24, &t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t30 = (void *)((uint8_t *)&F.l1);
    void * t31 = gm_l0;
    gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 40));
    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
    gm_b0_1 t34 = gm_f_push_attrs_a5l439c((void *)NULL, cx, NULL, t30, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t35 = (void *)((uint8_t *)&F.l1);
        void * t36 = gm_l0;
        {
            {
                uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)0ULL));
                if (!t38) {
                    goto gm_lb6;
                }
                {
                    memmove(((uint8_t *)&F.l4), ((((uint8_t *)t36) + 64) + 8), 64);
                }
                {
                    void * t39 = (void *)((uint8_t *)&F.l4);
                    gm_f_dump_binding_b27qkdk((void *)&gm_l10, (void *)NULL, cx, NULL, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb5;
            }
gm_lb6:;
            {
                uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
                if (!t41) {
                    goto gm_lb7;
                }
                {
                    memmove(((uint8_t *)&F.l5), ((((uint8_t *)t36) + 64) + 8), 64);
                }
                {
                    void * t42 = (void *)((uint8_t *)&F.l5);
                    gm_f_dump_when_items_16tgm3i((void *)&gm_l10, (void *)NULL, cx, NULL, t42);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb5;
            }
gm_lb7:;
            {
                uint8_t t43 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)2ULL));
                if (!t44) {
                    goto gm_lb8;
                }
                void * t45 = GM_LD(void *, ((((uint8_t *)t36) + 64) + 8));
                gm_l6 = t45;
                void * t46 = gm_l6;
                gm_f_dump_handler_decl_htmrmsf((void *)&gm_l10, (void *)NULL, cx, NULL, t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb5;
            }
gm_lb8:;
            {
                uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t48 = (uint8_t)(t47 == ((uint8_t)3ULL));
                if (!t48) {
                    goto gm_lb9;
                }
                {
                    memmove(((uint8_t *)&F.l7), ((((uint8_t *)t36) + 64) + 8), 88);
                }
                uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 80));
                if (t49) {
                    gm_b16_8 t50;
                    GM_ST(void *, (uint8_t *)&t50, (void *)(gm_srfagufvviad7));
                    GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(5));
                    gm_l11 = t50;
                } else {
                    gm_b16_8 t51;
                    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s9r64t1166q1f));
                    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(4));
                    gm_l11 = t51;
                }
                {
                    gm_b16_8 t52 = gm_l11;
                    gm_tvul7d1mdc2eq t53;
                    gm_f_str_lit_a2k13t3((void *)&t53, (void *)NULL, cx, NULL, &(*(gm_tibupt4dmcqai *)((uint8_t *)&F.l7)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t54 = (void *)(((uint8_t *)&F.l7) + 40);
                    gm_tvul7d1mdc2eq t55;
                    gm_f_dump_block_5utjqg0((void *)&t55, (void *)NULL, cx, NULL, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_node2_b4qpqat((void *)&gm_l10, (void *)NULL, cx, NULL, t52, &t53, &t55);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb5;
            }
gm_lb9:;
            {
                uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)4ULL));
                if (!t57) {
                    goto gm_lb10;
                }
                void * t58 = GM_LD(void *, ((((uint8_t *)t36) + 64) + 8));
                gm_l8 = t58;
                {
                    gm_b16_8 t59;
                    GM_ST(void *, (uint8_t *)&t59, (void *)(gm_snas2pfnujj1i));
                    GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(14));
                    void * t60 = gm_l8;
                    gm_tvul7d1mdc2eq t61;
                    gm_f_dump_expr_l3bbdps((void *)&t61, (void *)NULL, cx, NULL, t60);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_node1_gpsjtpc((void *)&gm_l10, (void *)NULL, cx, NULL, t59, &t61);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb5;
            }
gm_lb10:;
            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 205, 12);
        }
gm_lb5:;
        gm_b0_1 t62 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t35, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l10)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t63;
        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_srltb43nuabaq));
        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(4));
        gm_trqfvmjtt4sij t64 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t63, &t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_item_bs3lq5m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_item_bs3lq5m F;
    void * gm_l0; /* item */
    gm_b16_8 gm_l2; /* vis */
    gm_b16_8 gm_l3; /* doc */
    void * gm_l6; /* h */
    void * gm_l8; /* e */
    GM_STACK_CHECK(&F, 726u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l9;
    gm_tvul7d1mdc2eq gm_l10;
    gm_b16_8 gm_l11;
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t12;
    }
    {
        {
            {
                void * t13 = gm_l0;
                gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t13) + 56));
                gm_f_visibility_u2ipb12((void *)&gm_l9, t14);
            }
            uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
            if (!t15) {
                goto gm_lb2;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
            gm_l2 = t16;
            {
                void * t17 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t18 = gm_l2;
                gm_tvul7d1mdc2eq t19;
                GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t19 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t19 + 8), t18);
                gm_b0_1 t20 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t17, &t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t21 = gm_l0;
            uint8_t t22 = (uint8_t)(((((uint8_t *)t21) + 16))[16] != 0);
            if (!t22) {
                goto gm_lb4;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 16));
            gm_l3 = t23;
            {
                void * t24 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t25;
                GM_ST(void *, (uint8_t *)&t25, (void *)(gm_s8rsdirj4dmun));
                GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(3));
                gm_b16_8 t26 = gm_l3;
                gm_tvul7d1mdc2eq t27;
                gm_f_atom_of_bytes_dj32elq_sso7d0d((void *)&t27, (void *)NULL, cx, NULL, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t28;
                gm_f_node1_gpsjtpc_sso7d0d((void *)&t28, (void *)NULL, cx, NULL, t25, &t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t29 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t24, &t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t30 = (void *)((uint8_t *)&F.l1);
    void * t31 = gm_l0;
    gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 40));
    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
    gm_b0_1 t34 = gm_f_push_attrs_a5l439c_sso7d0d((void *)NULL, cx, NULL, t30, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t35 = (void *)((uint8_t *)&F.l1);
        void * t36 = gm_l0;
        {
            {
                uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)0ULL));
                if (!t38) {
                    goto gm_lb6;
                }
                {
                    memmove(((uint8_t *)&F.l4), ((((uint8_t *)t36) + 64) + 8), 64);
                }
                {
                    void * t39 = (void *)((uint8_t *)&F.l4);
                    gm_f_dump_binding_b27qkdk_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb5;
            }
gm_lb6:;
            {
                uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
                if (!t41) {
                    goto gm_lb7;
                }
                {
                    memmove(((uint8_t *)&F.l5), ((((uint8_t *)t36) + 64) + 8), 64);
                }
                {
                    void * t42 = (void *)((uint8_t *)&F.l5);
                    gm_f_dump_when_items_16tgm3i_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t42);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb5;
            }
gm_lb7:;
            {
                uint8_t t43 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)2ULL));
                if (!t44) {
                    goto gm_lb8;
                }
                void * t45 = GM_LD(void *, ((((uint8_t *)t36) + 64) + 8));
                gm_l6 = t45;
                void * t46 = gm_l6;
                gm_f_dump_handler_decl_htmrmsf_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb5;
            }
gm_lb8:;
            {
                uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t48 = (uint8_t)(t47 == ((uint8_t)3ULL));
                if (!t48) {
                    goto gm_lb9;
                }
                {
                    memmove(((uint8_t *)&F.l7), ((((uint8_t *)t36) + 64) + 8), 88);
                }
                uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 80));
                if (t49) {
                    gm_b16_8 t50;
                    GM_ST(void *, (uint8_t *)&t50, (void *)(gm_srfagufvviad7));
                    GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(5));
                    gm_l11 = t50;
                } else {
                    gm_b16_8 t51;
                    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s9r64t1166q1f));
                    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(4));
                    gm_l11 = t51;
                }
                {
                    gm_b16_8 t52 = gm_l11;
                    gm_tvul7d1mdc2eq t53;
                    gm_f_str_lit_a2k13t3_sso7d0d((void *)&t53, (void *)NULL, cx, NULL, &(*(gm_tibupt4dmcqai *)((uint8_t *)&F.l7)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t54 = (void *)(((uint8_t *)&F.l7) + 40);
                    gm_tvul7d1mdc2eq t55;
                    gm_f_dump_block_5utjqg0_sso7d0d((void *)&t55, (void *)NULL, cx, NULL, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_node2_b4qpqat_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t52, &t53, &t55);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb5;
            }
gm_lb9:;
            {
                uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t36) + 64) + 0));
                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)4ULL));
                if (!t57) {
                    goto gm_lb10;
                }
                void * t58 = GM_LD(void *, ((((uint8_t *)t36) + 64) + 8));
                gm_l8 = t58;
                {
                    gm_b16_8 t59;
                    GM_ST(void *, (uint8_t *)&t59, (void *)(gm_snas2pfnujj1i));
                    GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(14));
                    void * t60 = gm_l8;
                    gm_tvul7d1mdc2eq t61;
                    gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t61, (void *)NULL, cx, NULL, t60);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t59, &t61);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb5;
            }
gm_lb10:;
            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 205, 12);
        }
gm_lb5:;
        gm_b0_1 t62 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t35, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l10)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t63;
        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_srltb43nuabaq));
        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(4));
        gm_trqfvmjtt4sij t64 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t63, &t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_items_atcioo9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_dump_items_atcioo9 F;
    gm_b16_8 gm_l0; /* label */
    gm_b16_8 gm_l1; /* items */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 273u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    gm_b16_8 t8 = gm_l1;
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
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t12) + (uintptr_t)t14 * 160), 160);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l2);
                            void * t16 = (void *)((uint8_t *)&F.l5);
                            gm_tvul7d1mdc2eq t17;
                            gm_f_dump_item_bs3lq5m((void *)&t17, (void *)NULL, cx, NULL, t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t18 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t15, &t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 217, 5);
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
    {
        gm_b16_8 t21 = gm_l0;
        gm_trqfvmjtt4sij t22 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t21, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_items_atcioo9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_dump_items_atcioo9 F;
    gm_b16_8 gm_l0; /* label */
    gm_b16_8 gm_l1; /* items */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 273u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    gm_b16_8 t8 = gm_l1;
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
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t12) + (uintptr_t)t14 * 160), 160);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l2);
                            void * t16 = (void *)((uint8_t *)&F.l5);
                            gm_tvul7d1mdc2eq t17;
                            gm_f_dump_item_bs3lq5m_sso7d0d((void *)&t17, (void *)NULL, cx, NULL, t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t18 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t15, &t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 217, 5);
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
    {
        gm_b16_8 t21 = gm_l0;
        gm_trqfvmjtt4sij t22 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_bnode_hu9fd4q_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t21, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_param_kr39os0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_param_kr39os0 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_t08olq97rscn3 gm_l4; /* n */
    void * gm_l6; /* t */
    void * gm_l7; /* d */
    GM_STACK_CHECK(&F, 749u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_ccsq5cl((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t11;
    }
    void * t12 = gm_l0;
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
    gm_l2 = t13;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l3;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t19 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)t17) + (uintptr_t)t19 * 32), 32);
                        }
                        {
                            void * t20 = (void *)((uint8_t *)&F.l1);
                            gm_tvul7d1mdc2eq t21;
                            gm_f_ident_sx_kd0v352((void *)&t21, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l4)));
                            gm_b0_1 t22 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t20, &t21);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 555, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t23 = gm_l3;
            uint64_t t24 = (uint64_t)((uint64_t)t23 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t24;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t25;
        gm_f_list_ccsq5cl((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t25;
    }
    {
        void * t26 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sm56lhobvb6g5));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(5));
        gm_tvul7d1mdc2eq t28;
        gm_f_node_dm1r8dn((void *)&t28, (void *)NULL, cx, NULL, t27, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t29 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t26, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t30 = gm_l0;
    uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)t30) + 16));
    if (t31) {
        void * t32 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t33;
        GM_ST(void *, (uint8_t *)&t33, (void *)(gm_ssqg2h6hrn099));
        GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(8));
        gm_tvul7d1mdc2eq t34;
        GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t34 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 8), t33);
        gm_b0_1 t35 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t32, &t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t36 = gm_l0;
    uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)t36) + 17));
    if (t37) {
        void * t38 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sm8si2u0a1u17));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(4));
        gm_tvul7d1mdc2eq t40;
        GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t40 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t40 + 8), t39);
        gm_b0_1 t41 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t38, &t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t42 = gm_l0;
            uint8_t t43 = (uint8_t)(GM_LD(void *, (((uint8_t *)t42) + 24)) != 0);
            if (!t43) {
                goto gm_lb7;
            }
            void * t44 = GM_LD(void *, (((uint8_t *)t42) + 24));
            gm_l6 = t44;
            {
                void * t45 = (void *)((uint8_t *)&F.l5);
                gm_b16_8 t46;
                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_sqbhgmmp8kn4m));
                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(2));
                void * t47 = gm_l6;
                gm_tvul7d1mdc2eq t48;
                gm_f_dump_expr_l3bbdps((void *)&t48, (void *)NULL, cx, NULL, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t49;
                gm_f_node1_gpsjtpc((void *)&t49, (void *)NULL, cx, NULL, t46, &t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t50 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t45, &t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        {
            void * t51 = gm_l0;
            uint8_t t52 = (uint8_t)(GM_LD(void *, (((uint8_t *)t51) + 32)) != 0);
            if (!t52) {
                goto gm_lb9;
            }
            void * t53 = GM_LD(void *, (((uint8_t *)t51) + 32));
            gm_l7 = t53;
            {
                void * t54 = (void *)((uint8_t *)&F.l5);
                gm_b16_8 t55;
                GM_ST(void *, (uint8_t *)&t55, (void *)(gm_ses9qtp6kdd22));
                GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(7));
                void * t56 = gm_l7;
                gm_tvul7d1mdc2eq t57;
                gm_f_dump_expr_l3bbdps((void *)&t57, (void *)NULL, cx, NULL, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t58;
                gm_f_node1_gpsjtpc((void *)&t58, (void *)NULL, cx, NULL, t55, &t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t59 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t54, &t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        gm_b16_8 t60;
        GM_ST(void *, (uint8_t *)&t60, (void *)(gm_skissj10nclhr));
        GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(5));
        gm_trqfvmjtt4sij t61 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t60, &t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_param_kr39os0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_param_kr39os0 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_t08olq97rscn3 gm_l4; /* n */
    void * gm_l6; /* t */
    void * gm_l7; /* d */
    GM_STACK_CHECK(&F, 749u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t11;
    }
    void * t12 = gm_l0;
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
    gm_l2 = t13;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l3;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t19 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)t17) + (uintptr_t)t19 * 32), 32);
                        }
                        {
                            void * t20 = (void *)((uint8_t *)&F.l1);
                            gm_tvul7d1mdc2eq t21;
                            gm_f_ident_sx_kd0v352((void *)&t21, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l4)));
                            gm_b0_1 t22 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t20, &t21);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 555, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t23 = gm_l3;
            uint64_t t24 = (uint64_t)((uint64_t)t23 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t24;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t25;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t25;
    }
    {
        void * t26 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sm56lhobvb6g5));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(5));
        gm_tvul7d1mdc2eq t28;
        gm_f_node_dm1r8dn_sso7d0d((void *)&t28, (void *)NULL, cx, NULL, t27, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t29 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t26, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t30 = gm_l0;
    uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)t30) + 16));
    if (t31) {
        void * t32 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t33;
        GM_ST(void *, (uint8_t *)&t33, (void *)(gm_ssqg2h6hrn099));
        GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(8));
        gm_tvul7d1mdc2eq t34;
        GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t34 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 8), t33);
        gm_b0_1 t35 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t32, &t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t36 = gm_l0;
    uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)t36) + 17));
    if (t37) {
        void * t38 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sm8si2u0a1u17));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(4));
        gm_tvul7d1mdc2eq t40;
        GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t40 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t40 + 8), t39);
        gm_b0_1 t41 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t38, &t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t42 = gm_l0;
            uint8_t t43 = (uint8_t)(GM_LD(void *, (((uint8_t *)t42) + 24)) != 0);
            if (!t43) {
                goto gm_lb7;
            }
            void * t44 = GM_LD(void *, (((uint8_t *)t42) + 24));
            gm_l6 = t44;
            {
                void * t45 = (void *)((uint8_t *)&F.l5);
                gm_b16_8 t46;
                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_sqbhgmmp8kn4m));
                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(2));
                void * t47 = gm_l6;
                gm_tvul7d1mdc2eq t48;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t48, (void *)NULL, cx, NULL, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t49;
                gm_f_node1_gpsjtpc_sso7d0d((void *)&t49, (void *)NULL, cx, NULL, t46, &t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t50 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t45, &t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        {
            void * t51 = gm_l0;
            uint8_t t52 = (uint8_t)(GM_LD(void *, (((uint8_t *)t51) + 32)) != 0);
            if (!t52) {
                goto gm_lb9;
            }
            void * t53 = GM_LD(void *, (((uint8_t *)t51) + 32));
            gm_l7 = t53;
            {
                void * t54 = (void *)((uint8_t *)&F.l5);
                gm_b16_8 t55;
                GM_ST(void *, (uint8_t *)&t55, (void *)(gm_ses9qtp6kdd22));
                GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(7));
                void * t56 = gm_l7;
                gm_tvul7d1mdc2eq t57;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t57, (void *)NULL, cx, NULL, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t58;
                gm_f_node1_gpsjtpc_sso7d0d((void *)&t58, (void *)NULL, cx, NULL, t55, &t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t59 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t54, &t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        gm_b16_8 t60;
        GM_ST(void *, (uint8_t *)&t60, (void *)(gm_skissj10nclhr));
        GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(5));
        gm_trqfvmjtt4sij t61 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_f_node_dm1r8dn_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t60, &t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_params_vfgaabj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dump_params_vfgaabj F;
    gm_b16_8 gm_l0; /* params */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    gm_b16_8 t8 = gm_l0;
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
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t12) + (uintptr_t)t14 * 56), 56);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l1);
                            void * t16 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t17;
                            gm_f_dump_param_kr39os0((void *)&t17, (void *)NULL, cx, NULL, t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t18 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t15, &t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 567, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t20;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sfkmkcagsnqnb));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(6));
        gm_trqfvmjtt4sij t22 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t21, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_params_vfgaabj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dump_params_vfgaabj F;
    gm_b16_8 gm_l0; /* params */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    gm_b16_8 t8 = gm_l0;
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
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t12) + (uintptr_t)t14 * 56), 56);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l1);
                            void * t16 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t17;
                            gm_f_dump_param_kr39os0_sso7d0d((void *)&t17, (void *)NULL, cx, NULL, t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t18 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t15, &t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 567, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t20;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sfkmkcagsnqnb));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(6));
        gm_trqfvmjtt4sij t22 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t21, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_pat_arg_ai8l7kq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_pat_arg_ai8l7kq F;
    void * gm_l0; /* a */
    gm_t08olq97rscn3 gm_l1; /* n */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            {
                void * t4 = gm_l0;
                uint8_t t5 = (uint8_t)((((uint8_t *)t4))[32] != 0);
                if (!t5) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)t4), 32);
            }
            {
                gm_b16_8 t6;
                GM_ST(void *, (uint8_t *)&t6, (void *)(gm_s19ndlkgdtviu));
                GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t7;
                gm_f_ident_sx_kd0v352((void *)&t7, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l1)));
                void * t8 = gm_l0;
                void * t9 = (void *)(((uint8_t *)t8) + 40);
                gm_tvul7d1mdc2eq t10;
                gm_f_dump_pattern_q6u5c24((void *)&t10, (void *)NULL, cx, NULL, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node2_b4qpqat((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t6, &t7, &t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 40);
    gm_f_dump_pattern_q6u5c24((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t12);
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
inline __attribute__((aligned(4))) void gm_f_dump_pat_arg_ai8l7kq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_pat_arg_ai8l7kq F;
    void * gm_l0; /* a */
    gm_t08olq97rscn3 gm_l1; /* n */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            {
                void * t4 = gm_l0;
                uint8_t t5 = (uint8_t)((((uint8_t *)t4))[32] != 0);
                if (!t5) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)t4), 32);
            }
            {
                gm_b16_8 t6;
                GM_ST(void *, (uint8_t *)&t6, (void *)(gm_s19ndlkgdtviu));
                GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t7;
                gm_f_ident_sx_kd0v352((void *)&t7, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l1)));
                void * t8 = gm_l0;
                void * t9 = (void *)(((uint8_t *)t8) + 40);
                gm_tvul7d1mdc2eq t10;
                gm_f_dump_pattern_q6u5c24_sso7d0d((void *)&t10, (void *)NULL, cx, NULL, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node2_b4qpqat_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t6, &t7, &t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 40);
    gm_f_dump_pattern_q6u5c24_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t12);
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
__attribute__((aligned(4))) void gm_f_dump_pattern_q6u5c24(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_pattern_q6u5c24 F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* id */
    void * gm_l3; /* e */
    void * gm_l4; /* lo */
    void * gm_l5; /* hi */
    uint8_t gm_l6; /* inclusive */
    void * gm_l7; /* inner */
    void * gm_l8; /* inner */
    void * gm_l9; /* inner */
    gm_tagc77imt2chm gm_l10; /* pp */
    gm_b16_8 gm_l11; /* xs */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_b16_8 gm_l16; /* args */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    GM_STACK_CHECK(&F, 1394u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l20;
    {
        gm_trqfvmjtt4sij t25;
        gm_f_list_ccsq5cl((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t25;
    }
    void * t26 = gm_l0;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
            if (!t28) {
                goto gm_lb2;
            }
            gm_b16_8 t29;
            GM_ST(void *, (uint8_t *)&t29, (void *)(gm_s3brj349ts8fs));
            GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(8));
            GM_ST(uint8_t, (uint8_t *)&gm_l20 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l20 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l20 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l20 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l20 + 0), ((uint8_t)0ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l20 + 8), t29);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)1ULL));
            if (!t31) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t26) + 8) + 8), 32);
            }
            {
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_shmknkannurll));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(4));
                gm_tvul7d1mdc2eq t33;
                gm_f_ident_sx_kd0v352((void *)&t33, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)));
                gm_f_node1_gpsjtpc((void *)&gm_l20, (void *)NULL, cx, NULL, t32, &t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)2ULL));
            if (!t35) {
                goto gm_lb4;
            }
            void * t36 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l3 = t36;
            {
                gm_b16_8 t37;
                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_shs3nem6t7u8g));
                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
                void * t38 = gm_l3;
                gm_tvul7d1mdc2eq t39;
                gm_f_dump_expr_l3bbdps((void *)&t39, (void *)NULL, cx, NULL, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&gm_l20, (void *)NULL, cx, NULL, t37, &t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)3ULL));
            if (!t41) {
                goto gm_lb5;
            }
            gm_b16_8 t42;
            GM_ST(void *, (uint8_t *)&t42, (void *)(gm_suctgno4l10a5));
            GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(8));
            GM_ST(uint8_t, (uint8_t *)&gm_l20 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l20 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l20 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l20 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l20 + 0), ((uint8_t)0ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l20 + 8), t42);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t43 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)4ULL));
            if (!t44) {
                goto gm_lb6;
            }
            void * t45 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l4 = t45;
            void * t46 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 8));
            gm_l5 = t46;
            uint8_t t47 = GM_LD(uint8_t, (((((uint8_t *)t26) + 8) + 8) + 16));
            gm_l6 = t47;
            {
                void * t48 = (void *)((uint8_t *)&F.l1);
                void * t49 = gm_l4;
                gm_tvul7d1mdc2eq t50;
                gm_f_dump_expr_l3bbdps((void *)&t50, (void *)NULL, cx, NULL, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t51 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t48, &t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t52 = (void *)((uint8_t *)&F.l1);
                void * t53 = gm_l5;
                gm_tvul7d1mdc2eq t54;
                gm_f_dump_expr_l3bbdps((void *)&t54, (void *)NULL, cx, NULL, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t55 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t52, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t56 = gm_l6;
            if (t56) {
                void * t57 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t58;
                GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s3ia9jm7npe6t));
                GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(9));
                gm_tvul7d1mdc2eq t59;
                GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t59 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t59 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t59 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t59 + 8), t58);
                gm_b0_1 t60 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t57, &t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t61;
                GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sl4ns6hobicht));
                GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(5));
                gm_trqfvmjtt4sij t62 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&gm_l20, (void *)NULL, cx, NULL, t61, &t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t63 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)5ULL));
            if (!t64) {
                goto gm_lb7;
            }
            void * t65 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l7 = t65;
            {
                gm_b16_8 t66;
                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_shhr1hlq1ethc));
                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(3));
                void * t67 = gm_l7;
                gm_tvul7d1mdc2eq t68;
                gm_f_dump_pattern_q6u5c24((void *)&t68, (void *)NULL, cx, NULL, t67);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&gm_l20, (void *)NULL, cx, NULL, t66, &t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)6ULL));
            if (!t70) {
                goto gm_lb8;
            }
            void * t71 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l8 = t71;
            {
                gm_b16_8 t72;
                GM_ST(void *, (uint8_t *)&t72, (void *)(gm_s7oshd2r65q05));
                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(7));
                void * t73 = gm_l8;
                gm_tvul7d1mdc2eq t74;
                gm_f_dump_pattern_q6u5c24((void *)&t74, (void *)NULL, cx, NULL, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&gm_l20, (void *)NULL, cx, NULL, t72, &t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)7ULL));
            if (!t76) {
                goto gm_lb9;
            }
            void * t77 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l9 = t77;
            {
                gm_b16_8 t78;
                GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sm9i8cvoma5i7));
                GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(7));
                void * t79 = gm_l9;
                gm_tvul7d1mdc2eq t80;
                gm_f_dump_pattern_q6u5c24((void *)&t80, (void *)NULL, cx, NULL, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&gm_l20, (void *)NULL, cx, NULL, t78, &t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t82 = (uint8_t)(t81 == ((uint8_t)8ULL));
            if (!t82) {
                goto gm_lb10;
            }
            {
                memmove(((uint8_t *)&gm_l10), ((((uint8_t *)t26) + 8) + 8), 32);
            }
            {
                void * t83 = (void *)((uint8_t *)&F.l1);
                void * t84 = GM_LD(void *, ((uint8_t *)&gm_l10));
                gm_tvul7d1mdc2eq t85;
                gm_f_dump_expr_l3bbdps((void *)&t85, (void *)NULL, cx, NULL, t84);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t86 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t83, &t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t87 = (uint8_t)(((((uint8_t *)&gm_l10) + 8))[16] != 0);
                    if (!t87) {
                        goto gm_lb12;
                    }
                    gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                    gm_l11 = t88;
                    {
                        gm_trqfvmjtt4sij t89;
                        gm_f_list_ccsq5cl((void *)&t89, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l12 = t89;
                    }
                    gm_b16_8 t90 = gm_l11;
                    gm_l13 = t90;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t91 = gm_l14;
                            uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t93 = (t91 < t92);
                            if (!t93) {
                                goto gm_lb13;
                            }
                            {
                                void * t94 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t96 = gm_l14;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t94) + (uintptr_t)t96 * 120), 120);
                                        }
                                        {
                                            void * t97 = (void *)((uint8_t *)&F.l12);
                                            void * t98 = (void *)((uint8_t *)&F.l15);
                                            gm_tvul7d1mdc2eq t99;
                                            gm_f_dump_pat_arg_ai8l7kq((void *)&t99, (void *)NULL, cx, NULL, t98);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t100 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t97, &t99);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 728, 17);
                                }
gm_lb16:;
                            }
gm_lb15:;
                            uint64_t t101 = gm_l14;
                            uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
                            gm_l14 = t102;
                        }
                    }
gm_lb13:;
                    {
                        void * t103 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t104;
                        GM_ST(void *, (uint8_t *)&t104, (void *)(gm_s20t5qopq8n9u));
                        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(4));
                        gm_tvul7d1mdc2eq t105;
                        gm_f_node_dm1r8dn((void *)&t105, (void *)NULL, cx, NULL, t104, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l12)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t106 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t103, &t105);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb11;
                }
gm_lb12:;
            }
gm_lb11:;
            {
                gm_b16_8 t107;
                GM_ST(void *, (uint8_t *)&t107, (void *)(gm_smimi08sfrg0n));
                GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(4));
                gm_trqfvmjtt4sij t108 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&gm_l20, (void *)NULL, cx, NULL, t107, &t108);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)9ULL));
            if (!t110) {
                goto gm_lb18;
            }
            gm_b16_8 t111 = GM_LD(gm_b16_8, ((((uint8_t *)t26) + 8) + 8));
            gm_l16 = t111;
            gm_b16_8 t112 = gm_l16;
            gm_l17 = t112;
            gm_l18 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t113 = gm_l18;
                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint8_t t115 = (t113 < t114);
                    if (!t115) {
                        goto gm_lb19;
                    }
                    {
                        void * t116 = GM_LD(void *, ((uint8_t *)&gm_l17));
                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint64_t t118 = gm_l18;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l19), (((uint8_t *)t116) + (uintptr_t)t118 * 120), 120);
                                }
                                {
                                    void * t119 = (void *)((uint8_t *)&F.l1);
                                    void * t120 = (void *)((uint8_t *)&F.l19);
                                    gm_tvul7d1mdc2eq t121;
                                    gm_f_dump_pat_arg_ai8l7kq((void *)&t121, (void *)NULL, cx, NULL, t120);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t122 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t119, &t121);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb22;
                            }
gm_lb23:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 734, 13);
                        }
gm_lb22:;
                    }
gm_lb21:;
                    uint64_t t123 = gm_l18;
                    uint64_t t124 = (uint64_t)((uint64_t)t123 + (uint64_t)((uint64_t)1ULL));
                    gm_l18 = t124;
                }
            }
gm_lb19:;
            {
                gm_b16_8 t125;
                GM_ST(void *, (uint8_t *)&t125, (void *)(gm_sk83con0mdsfe));
                GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(5));
                gm_trqfvmjtt4sij t126 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&gm_l20, (void *)NULL, cx, NULL, t125, &t126);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 710, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l20), 32);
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
__attribute__((aligned(4))) void gm_f_dump_pattern_q6u5c24_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_pattern_q6u5c24 F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* id */
    void * gm_l3; /* e */
    void * gm_l4; /* lo */
    void * gm_l5; /* hi */
    uint8_t gm_l6; /* inclusive */
    void * gm_l7; /* inner */
    void * gm_l8; /* inner */
    void * gm_l9; /* inner */
    gm_tagc77imt2chm gm_l10; /* pp */
    gm_b16_8 gm_l11; /* xs */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_b16_8 gm_l16; /* args */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    GM_STACK_CHECK(&F, 1394u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l20;
    {
        gm_trqfvmjtt4sij t25;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t25;
    }
    void * t26 = gm_l0;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
            if (!t28) {
                goto gm_lb2;
            }
            gm_b16_8 t29;
            GM_ST(void *, (uint8_t *)&t29, (void *)(gm_s3brj349ts8fs));
            GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(8));
            GM_ST(uint8_t, (uint8_t *)&gm_l20 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l20 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l20 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l20 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l20 + 0), ((uint8_t)0ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l20 + 8), t29);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)1ULL));
            if (!t31) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t26) + 8) + 8), 32);
            }
            {
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_shmknkannurll));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(4));
                gm_tvul7d1mdc2eq t33;
                gm_f_ident_sx_kd0v352((void *)&t33, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l2)));
                gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t32, &t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)2ULL));
            if (!t35) {
                goto gm_lb4;
            }
            void * t36 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l3 = t36;
            {
                gm_b16_8 t37;
                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_shs3nem6t7u8g));
                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
                void * t38 = gm_l3;
                gm_tvul7d1mdc2eq t39;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t39, (void *)NULL, cx, NULL, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t37, &t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)3ULL));
            if (!t41) {
                goto gm_lb5;
            }
            gm_b16_8 t42;
            GM_ST(void *, (uint8_t *)&t42, (void *)(gm_suctgno4l10a5));
            GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(8));
            GM_ST(uint8_t, (uint8_t *)&gm_l20 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l20 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l20 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l20 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l20 + 0), ((uint8_t)0ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l20 + 8), t42);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t43 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)4ULL));
            if (!t44) {
                goto gm_lb6;
            }
            void * t45 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l4 = t45;
            void * t46 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 8));
            gm_l5 = t46;
            uint8_t t47 = GM_LD(uint8_t, (((((uint8_t *)t26) + 8) + 8) + 16));
            gm_l6 = t47;
            {
                void * t48 = (void *)((uint8_t *)&F.l1);
                void * t49 = gm_l4;
                gm_tvul7d1mdc2eq t50;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t50, (void *)NULL, cx, NULL, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t51 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t48, &t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t52 = (void *)((uint8_t *)&F.l1);
                void * t53 = gm_l5;
                gm_tvul7d1mdc2eq t54;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t54, (void *)NULL, cx, NULL, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t55 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t52, &t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t56 = gm_l6;
            if (t56) {
                void * t57 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t58;
                GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s3ia9jm7npe6t));
                GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(9));
                gm_tvul7d1mdc2eq t59;
                GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t59 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t59 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t59 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t59 + 8), t58);
                gm_b0_1 t60 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t57, &t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t61;
                GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sl4ns6hobicht));
                GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(5));
                gm_trqfvmjtt4sij t62 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t61, &t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t63 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)5ULL));
            if (!t64) {
                goto gm_lb7;
            }
            void * t65 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l7 = t65;
            {
                gm_b16_8 t66;
                GM_ST(void *, (uint8_t *)&t66, (void *)(gm_shhr1hlq1ethc));
                GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(3));
                void * t67 = gm_l7;
                gm_tvul7d1mdc2eq t68;
                gm_f_dump_pattern_q6u5c24_sso7d0d((void *)&t68, (void *)NULL, cx, NULL, t67);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t66, &t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)6ULL));
            if (!t70) {
                goto gm_lb8;
            }
            void * t71 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l8 = t71;
            {
                gm_b16_8 t72;
                GM_ST(void *, (uint8_t *)&t72, (void *)(gm_s7oshd2r65q05));
                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(7));
                void * t73 = gm_l8;
                gm_tvul7d1mdc2eq t74;
                gm_f_dump_pattern_q6u5c24_sso7d0d((void *)&t74, (void *)NULL, cx, NULL, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t72, &t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)7ULL));
            if (!t76) {
                goto gm_lb9;
            }
            void * t77 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l9 = t77;
            {
                gm_b16_8 t78;
                GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sm9i8cvoma5i7));
                GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(7));
                void * t79 = gm_l9;
                gm_tvul7d1mdc2eq t80;
                gm_f_dump_pattern_q6u5c24_sso7d0d((void *)&t80, (void *)NULL, cx, NULL, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t78, &t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t82 = (uint8_t)(t81 == ((uint8_t)8ULL));
            if (!t82) {
                goto gm_lb10;
            }
            {
                memmove(((uint8_t *)&gm_l10), ((((uint8_t *)t26) + 8) + 8), 32);
            }
            {
                void * t83 = (void *)((uint8_t *)&F.l1);
                void * t84 = GM_LD(void *, ((uint8_t *)&gm_l10));
                gm_tvul7d1mdc2eq t85;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t85, (void *)NULL, cx, NULL, t84);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t86 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t83, &t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t87 = (uint8_t)(((((uint8_t *)&gm_l10) + 8))[16] != 0);
                    if (!t87) {
                        goto gm_lb12;
                    }
                    gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                    gm_l11 = t88;
                    {
                        gm_trqfvmjtt4sij t89;
                        gm_f_list_ccsq5cl_sso7d0d((void *)&t89, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l12 = t89;
                    }
                    gm_b16_8 t90 = gm_l11;
                    gm_l13 = t90;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t91 = gm_l14;
                            uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t93 = (t91 < t92);
                            if (!t93) {
                                goto gm_lb13;
                            }
                            {
                                void * t94 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t96 = gm_l14;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t94) + (uintptr_t)t96 * 120), 120);
                                        }
                                        {
                                            void * t97 = (void *)((uint8_t *)&F.l12);
                                            void * t98 = (void *)((uint8_t *)&F.l15);
                                            gm_tvul7d1mdc2eq t99;
                                            gm_f_dump_pat_arg_ai8l7kq_sso7d0d((void *)&t99, (void *)NULL, cx, NULL, t98);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t100 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t97, &t99);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 728, 17);
                                }
gm_lb16:;
                            }
gm_lb15:;
                            uint64_t t101 = gm_l14;
                            uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
                            gm_l14 = t102;
                        }
                    }
gm_lb13:;
                    {
                        void * t103 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t104;
                        GM_ST(void *, (uint8_t *)&t104, (void *)(gm_s20t5qopq8n9u));
                        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(4));
                        gm_tvul7d1mdc2eq t105;
                        gm_f_node_dm1r8dn_sso7d0d((void *)&t105, (void *)NULL, cx, NULL, t104, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l12)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t106 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t103, &t105);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb11;
                }
gm_lb12:;
            }
gm_lb11:;
            {
                gm_b16_8 t107;
                GM_ST(void *, (uint8_t *)&t107, (void *)(gm_smimi08sfrg0n));
                GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(4));
                gm_trqfvmjtt4sij t108 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t107, &t108);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)9ULL));
            if (!t110) {
                goto gm_lb18;
            }
            gm_b16_8 t111 = GM_LD(gm_b16_8, ((((uint8_t *)t26) + 8) + 8));
            gm_l16 = t111;
            gm_b16_8 t112 = gm_l16;
            gm_l17 = t112;
            gm_l18 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t113 = gm_l18;
                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint8_t t115 = (t113 < t114);
                    if (!t115) {
                        goto gm_lb19;
                    }
                    {
                        void * t116 = GM_LD(void *, ((uint8_t *)&gm_l17));
                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint64_t t118 = gm_l18;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l19), (((uint8_t *)t116) + (uintptr_t)t118 * 120), 120);
                                }
                                {
                                    void * t119 = (void *)((uint8_t *)&F.l1);
                                    void * t120 = (void *)((uint8_t *)&F.l19);
                                    gm_tvul7d1mdc2eq t121;
                                    gm_f_dump_pat_arg_ai8l7kq_sso7d0d((void *)&t121, (void *)NULL, cx, NULL, t120);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t122 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t119, &t121);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb22;
                            }
gm_lb23:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 734, 13);
                        }
gm_lb22:;
                    }
gm_lb21:;
                    uint64_t t123 = gm_l18;
                    uint64_t t124 = (uint64_t)((uint64_t)t123 + (uint64_t)((uint64_t)1ULL));
                    gm_l18 = t124;
                }
            }
gm_lb19:;
            {
                gm_b16_8 t125;
                GM_ST(void *, (uint8_t *)&t125, (void *)(gm_sk83con0mdsfe));
                GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(5));
                gm_trqfvmjtt4sij t126 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t125, &t126);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 710, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l20), 32);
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
__attribute__((aligned(4))) void gm_f_dump_stmt_tfqg5dm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_stmt_tfqg5dm F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* attrs */
    gm_b16_8 gm_l4; /* places */
    gm_tjsp7bhdn2e8j gm_l5; /* op */
    void * gm_l6; /* value */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    void * gm_l12; /* e */
    uint8_t gm_l13; /* is_err */
    void * gm_l14; /* body */
    void * gm_l15; /* w */
    gm_t08olq97rscn3 gm_l18; /* l */
    void * gm_l21; /* t */
    void * gm_l23; /* value */
    void * gm_l24; /* fallback */
    GM_STACK_CHECK(&F, 2022u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l27;
    gm_b16_8 gm_l28;
    gm_b16_8 gm_l29;
    void * t21 = gm_l0;
    {
        {
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)0ULL));
            if (!t23) {
                goto gm_lb2;
            }
            gm_b16_8 t24 = GM_LD(gm_b16_8, ((((uint8_t *)t21) + 8) + 8));
            gm_l1 = t24;
            {
                memmove(((uint8_t *)&F.l2), (((((uint8_t *)t21) + 8) + 8) + 16), 64);
            }
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t26 = ((t25 == ((uint64_t)0ULL)));
            if (t26) {
                void * t27 = (void *)((uint8_t *)&F.l2);
                gm_f_dump_binding_b27qkdk((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
            {
                gm_trqfvmjtt4sij t28;
                gm_f_list_ccsq5cl((void *)&t28, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t28;
            }
            void * t29 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t30 = gm_l1;
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
            gm_b0_1 t32 = gm_f_push_attrs_a5l439c((void *)NULL, cx, NULL, t29, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t33 = (void *)((uint8_t *)&F.l3);
                void * t34 = (void *)((uint8_t *)&F.l2);
                gm_tvul7d1mdc2eq t35;
                gm_f_dump_binding_b27qkdk((void *)&t35, (void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t36 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t33, &t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t37;
                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_spl4qnmq2arsc));
                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(12));
                gm_trqfvmjtt4sij t38 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
                gm_f_node_dm1r8dn((void *)&gm_l27, (void *)NULL, cx, NULL, t37, &t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)1ULL));
            if (!t40) {
                goto gm_lb3;
            }
            gm_b16_8 t41 = GM_LD(gm_b16_8, ((((uint8_t *)t21) + 8) + 8));
            gm_l4 = t41;
            gm_tjsp7bhdn2e8j t42 = GM_LD(gm_tjsp7bhdn2e8j, (((((uint8_t *)t21) + 8) + 8) + 16));
            gm_l5 = t42;
            void * t43 = GM_LD(void *, (((((uint8_t *)t21) + 8) + 8) + 24));
            gm_l6 = t43;
            {
                gm_trqfvmjtt4sij t44;
                gm_f_list_ccsq5cl((void *)&t44, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t44;
            }
            gm_b16_8 t45 = gm_l4;
            gm_l8 = t45;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t46 = gm_l9;
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t48 = (t46 < t47);
                    if (!t48) {
                        goto gm_lb4;
                    }
                    {
                        void * t49 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t51 = gm_l9;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l10), (((uint8_t *)t49) + (uintptr_t)t51 * 96), 96);
                                }
                                {
                                    void * t52 = (void *)((uint8_t *)&F.l7);
                                    void * t53 = (void *)((uint8_t *)&F.l10);
                                    gm_tvul7d1mdc2eq t54;
                                    gm_f_dump_expr_l3bbdps((void *)&t54, (void *)NULL, cx, NULL, t53);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t55 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t52, &t54);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 288, 9);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t56 = gm_l9;
                    uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t57;
                }
            }
gm_lb4:;
            {
                gm_trqfvmjtt4sij t58;
                gm_f_list_ccsq5cl((void *)&t58, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l11 = t58;
            }
            {
                void * t59 = (void *)((uint8_t *)&F.l11);
                gm_tjsp7bhdn2e8j t60 = gm_l5;
                gm_b16_8 t61 = gm_f_assign_op_name_8crhefq((void *)NULL, cx, NULL, t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t62;
                GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t62 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t62 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t62 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t62 + 8), t61);
                gm_b0_1 t63 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t59, &t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t64 = (void *)((uint8_t *)&F.l11);
                gm_b16_8 t65;
                GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s0l81imssm78p));
                GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(6));
                gm_tvul7d1mdc2eq t66;
                gm_f_node_dm1r8dn((void *)&t66, (void *)NULL, cx, NULL, t65, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l7)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t67 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t64, &t66);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t68 = (void *)((uint8_t *)&F.l11);
                void * t69 = gm_l6;
                gm_tvul7d1mdc2eq t70;
                gm_f_dump_expr_l3bbdps((void *)&t70, (void *)NULL, cx, NULL, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t71 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t68, &t70);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t72;
                GM_ST(void *, (uint8_t *)&t72, (void *)(gm_sugq7dl55ocon));
                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(6));
                gm_trqfvmjtt4sij t73 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l11));
                gm_f_node_dm1r8dn((void *)&gm_l27, (void *)NULL, cx, NULL, t72, &t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t74 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t75 = (uint8_t)(t74 == ((uint8_t)2ULL));
            if (!t75) {
                goto gm_lb9;
            }
            void * t76 = GM_LD(void *, ((((uint8_t *)t21) + 8) + 8));
            gm_l12 = t76;
            {
                gm_b16_8 t77;
                GM_ST(void *, (uint8_t *)&t77, (void *)(gm_sk5s72mtujop8));
                GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(4));
                void * t78 = gm_l12;
                gm_tvul7d1mdc2eq t79;
                gm_f_dump_expr_l3bbdps((void *)&t79, (void *)NULL, cx, NULL, t78);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&gm_l27, (void *)NULL, cx, NULL, t77, &t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t80 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)3ULL));
            if (!t81) {
                goto gm_lb10;
            }
            uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 8));
            gm_l13 = t82;
            void * t83 = GM_LD(void *, (((((uint8_t *)t21) + 8) + 8) + 8));
            gm_l14 = t83;
            uint8_t t84 = gm_l13;
            if (t84) {
                gm_b16_8 t85;
                GM_ST(void *, (uint8_t *)&t85, (void *)(gm_ser8ip7vtbv6c));
                GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(8));
                gm_l28 = t85;
            } else {
                gm_b16_8 t86;
                GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sllcm1pqagh28));
                GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(5));
                gm_l28 = t86;
            }
            {
                gm_b16_8 t87 = gm_l28;
                void * t88 = gm_l14;
                gm_tvul7d1mdc2eq t89;
                gm_f_dump_stmt_tfqg5dm((void *)&t89, (void *)NULL, cx, NULL, t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&gm_l27, (void *)NULL, cx, NULL, t87, &t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)4ULL));
            if (!t91) {
                goto gm_lb11;
            }
            void * t92 = GM_LD(void *, ((((uint8_t *)t21) + 8) + 8));
            gm_l15 = t92;
            void * t93 = gm_l15;
            gm_f_dump_when_stmt_hdq14ev((void *)&gm_l27, (void *)NULL, cx, NULL, t93);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t94 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t95 = (uint8_t)(t94 == ((uint8_t)5ULL));
            if (!t95) {
                goto gm_lb12;
            }
            {
                memmove(((uint8_t *)&F.l16), ((((uint8_t *)t21) + 8) + 8), 112);
            }
            {
                gm_trqfvmjtt4sij t96;
                gm_f_list_ccsq5cl((void *)&t96, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l17 = t96;
            }
            {
                {
                    uint8_t t97 = (uint8_t)((((uint8_t *)&F.l16))[32] != 0);
                    if (!t97) {
                        goto gm_lb14;
                    }
                    {
                        memmove(((uint8_t *)&gm_l18), ((uint8_t *)&F.l16), 32);
                    }
                    {
                        void * t98 = (void *)((uint8_t *)&F.l17);
                        gm_b16_8 t99;
                        GM_ST(void *, (uint8_t *)&t99, (void *)(gm_su137hja0ebcd));
                        GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(5));
                        gm_tvul7d1mdc2eq t100;
                        gm_f_ident_sx_kd0v352((void *)&t100, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l18)));
                        gm_tvul7d1mdc2eq t101;
                        gm_f_node1_gpsjtpc((void *)&t101, (void *)NULL, cx, NULL, t99, &t100);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t102 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t98, &t101);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb13;
                }
gm_lb14:;
            }
gm_lb13:;
            {
                void * t103 = (void *)((uint8_t *)&F.l17);
                void * t104 = (void *)(((uint8_t *)&F.l16) + 40);
                gm_tvul7d1mdc2eq t105;
                gm_f_dump_cond_cu0s815((void *)&t105, (void *)NULL, cx, NULL, t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t106 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t103, &t105);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t107 = (void *)((uint8_t *)&F.l17);
                void * t108 = (void *)(((uint8_t *)&F.l16) + 72);
                gm_tvul7d1mdc2eq t109;
                gm_f_dump_block_5utjqg0((void *)&t109, (void *)NULL, cx, NULL, t108);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t110 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t107, &t109);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t111;
                GM_ST(void *, (uint8_t *)&t111, (void *)(gm_s5rv6umk4akl0));
                GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(5));
                gm_trqfvmjtt4sij t112 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l17));
                gm_f_node_dm1r8dn((void *)&gm_l27, (void *)NULL, cx, NULL, t111, &t112);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t113 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)6ULL));
            if (!t114) {
                goto gm_lb15;
            }
            {
                memmove(((uint8_t *)&F.l19), ((((uint8_t *)t21) + 8) + 8), 88);
            }
            {
                gm_trqfvmjtt4sij t115;
                gm_f_list_ccsq5cl((void *)&t115, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l20 = t115;
            }
            {
                void * t116 = (void *)((uint8_t *)&F.l20);
                gm_t9qkh0rsooc8d t117 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l19) + 72));
                uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&t117) + 0));
                uint8_t t119 = (uint8_t)((t118 == ((uint8_t)0ULL)));
                gm_t9qkh0rsooc8d t120;
                GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)0ULL));
                if (t119) {
                    gm_b16_8 t121;
                    GM_ST(void *, (uint8_t *)&t121, (void *)(gm_stugmrojdno85));
                    GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(5));
                    gm_l29 = t121;
                } else {
                    gm_b16_8 t122;
                    GM_ST(void *, (uint8_t *)&t122, (void *)(gm_soi4hbchhjloe));
                    GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(3));
                    gm_l29 = t122;
                }
                gm_b16_8 t123 = gm_l29;
                gm_tvul7d1mdc2eq t124;
                GM_ST(uint8_t, (uint8_t *)&t124 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t124 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t124 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t124 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 8), t123);
                gm_b0_1 t125 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t116, &t124);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t126 = (void *)((uint8_t *)&F.l20);
                void * t127 = (void *)((uint8_t *)&F.l19);
                gm_tvul7d1mdc2eq t128;
                gm_f_dump_pattern_q6u5c24((void *)&t128, (void *)NULL, cx, NULL, t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t129 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t126, &t128);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t130 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l19) + 64)) != 0);
                    if (!t130) {
                        goto gm_lb17;
                    }
                    void * t131 = GM_LD(void *, (((uint8_t *)&F.l19) + 64));
                    gm_l21 = t131;
                    {
                        void * t132 = (void *)((uint8_t *)&F.l20);
                        gm_b16_8 t133;
                        GM_ST(void *, (uint8_t *)&t133, (void *)(gm_s2737i1iq57nf));
                        GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(4));
                        void * t134 = gm_l21;
                        gm_tvul7d1mdc2eq t135;
                        gm_f_dump_expr_l3bbdps((void *)&t135, (void *)NULL, cx, NULL, t134);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t136;
                        gm_f_node1_gpsjtpc((void *)&t136, (void *)NULL, cx, NULL, t133, &t135);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t137 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t132, &t136);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb16;
                }
gm_lb17:;
            }
gm_lb16:;
            {
                void * t138 = (void *)((uint8_t *)&F.l20);
                void * t139 = GM_LD(void *, (((uint8_t *)&F.l19) + 80));
                gm_tvul7d1mdc2eq t140;
                gm_f_dump_expr_l3bbdps((void *)&t140, (void *)NULL, cx, NULL, t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t141 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t138, &t140);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t142;
                GM_ST(void *, (uint8_t *)&t142, (void *)(gm_snjfcgsh0d3ob));
                GM_ST(uintptr_t, (uint8_t *)&t142 + 8, (uintptr_t)(11));
                gm_trqfvmjtt4sij t143 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l20));
                gm_f_node_dm1r8dn((void *)&gm_l27, (void *)NULL, cx, NULL, t142, &t143);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb15:;
        {
            uint8_t t144 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t145 = (uint8_t)(t144 == ((uint8_t)7ULL));
            if (!t145) {
                goto gm_lb18;
            }
            {
                memmove(((uint8_t *)&F.l22), ((((uint8_t *)t21) + 8) + 8), 64);
            }
            void * t146 = GM_LD(void *, (((((uint8_t *)t21) + 8) + 8) + 64));
            gm_l23 = t146;
            void * t147 = GM_LD(void *, (((((uint8_t *)t21) + 8) + 8) + 72));
            gm_l24 = t147;
            {
                gm_trqfvmjtt4sij t148;
                gm_f_list_ccsq5cl((void *)&t148, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l25 = t148;
            }
            {
                void * t149 = (void *)((uint8_t *)&F.l25);
                void * t150 = (void *)((uint8_t *)&F.l22);
                gm_tvul7d1mdc2eq t151;
                gm_f_dump_pattern_q6u5c24((void *)&t151, (void *)NULL, cx, NULL, t150);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t152 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t149, &t151);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t153 = (void *)((uint8_t *)&F.l25);
                void * t154 = gm_l23;
                gm_tvul7d1mdc2eq t155;
                gm_f_dump_expr_l3bbdps((void *)&t155, (void *)NULL, cx, NULL, t154);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t156 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t153, &t155);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t157 = (void *)((uint8_t *)&F.l25);
                void * t158 = gm_l24;
                gm_tvul7d1mdc2eq t159;
                gm_f_dump_expr_l3bbdps((void *)&t159, (void *)NULL, cx, NULL, t158);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t160 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t157, &t159);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t161;
                GM_ST(void *, (uint8_t *)&t161, (void *)(gm_s283bs8hsleb3));
                GM_ST(uintptr_t, (uint8_t *)&t161 + 8, (uintptr_t)(8));
                gm_trqfvmjtt4sij t162 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l25));
                gm_f_node_dm1r8dn((void *)&gm_l27, (void *)NULL, cx, NULL, t161, &t162);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb18:;
        {
            uint8_t t163 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t164 = (uint8_t)(t163 == ((uint8_t)8ULL));
            if (!t164) {
                goto gm_lb19;
            }
            {
                memmove(((uint8_t *)&F.l26), ((((uint8_t *)t21) + 8) + 8), 40);
            }
            {
                void * t165 = (void *)((uint8_t *)&F.l26);
                gm_f_dump_block_5utjqg0((void *)&gm_l27, (void *)NULL, cx, NULL, t165);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb19:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 278, 54);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l27), 32);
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
__attribute__((aligned(4))) void gm_f_dump_stmt_tfqg5dm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_stmt_tfqg5dm F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* attrs */
    gm_b16_8 gm_l4; /* places */
    gm_tjsp7bhdn2e8j gm_l5; /* op */
    void * gm_l6; /* value */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    void * gm_l12; /* e */
    uint8_t gm_l13; /* is_err */
    void * gm_l14; /* body */
    void * gm_l15; /* w */
    gm_t08olq97rscn3 gm_l18; /* l */
    void * gm_l21; /* t */
    void * gm_l23; /* value */
    void * gm_l24; /* fallback */
    GM_STACK_CHECK(&F, 2022u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l27;
    gm_b16_8 gm_l28;
    gm_b16_8 gm_l29;
    void * t21 = gm_l0;
    {
        {
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)0ULL));
            if (!t23) {
                goto gm_lb2;
            }
            gm_b16_8 t24 = GM_LD(gm_b16_8, ((((uint8_t *)t21) + 8) + 8));
            gm_l1 = t24;
            {
                memmove(((uint8_t *)&F.l2), (((((uint8_t *)t21) + 8) + 8) + 16), 64);
            }
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t26 = ((t25 == ((uint64_t)0ULL)));
            if (t26) {
                void * t27 = (void *)((uint8_t *)&F.l2);
                gm_f_dump_binding_b27qkdk_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
            {
                gm_trqfvmjtt4sij t28;
                gm_f_list_ccsq5cl_sso7d0d((void *)&t28, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t28;
            }
            void * t29 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t30 = gm_l1;
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
            gm_b0_1 t32 = gm_f_push_attrs_a5l439c_sso7d0d((void *)NULL, cx, NULL, t29, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t33 = (void *)((uint8_t *)&F.l3);
                void * t34 = (void *)((uint8_t *)&F.l2);
                gm_tvul7d1mdc2eq t35;
                gm_f_dump_binding_b27qkdk_sso7d0d((void *)&t35, (void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t36 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t33, &t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t37;
                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_spl4qnmq2arsc));
                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(12));
                gm_trqfvmjtt4sij t38 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
                gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t37, &t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)1ULL));
            if (!t40) {
                goto gm_lb3;
            }
            gm_b16_8 t41 = GM_LD(gm_b16_8, ((((uint8_t *)t21) + 8) + 8));
            gm_l4 = t41;
            gm_tjsp7bhdn2e8j t42 = GM_LD(gm_tjsp7bhdn2e8j, (((((uint8_t *)t21) + 8) + 8) + 16));
            gm_l5 = t42;
            void * t43 = GM_LD(void *, (((((uint8_t *)t21) + 8) + 8) + 24));
            gm_l6 = t43;
            {
                gm_trqfvmjtt4sij t44;
                gm_f_list_ccsq5cl_sso7d0d((void *)&t44, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t44;
            }
            gm_b16_8 t45 = gm_l4;
            gm_l8 = t45;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t46 = gm_l9;
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t48 = (t46 < t47);
                    if (!t48) {
                        goto gm_lb4;
                    }
                    {
                        void * t49 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t51 = gm_l9;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l10), (((uint8_t *)t49) + (uintptr_t)t51 * 96), 96);
                                }
                                {
                                    void * t52 = (void *)((uint8_t *)&F.l7);
                                    void * t53 = (void *)((uint8_t *)&F.l10);
                                    gm_tvul7d1mdc2eq t54;
                                    gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t54, (void *)NULL, cx, NULL, t53);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t55 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t52, &t54);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 288, 9);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t56 = gm_l9;
                    uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t57;
                }
            }
gm_lb4:;
            {
                gm_trqfvmjtt4sij t58;
                gm_f_list_ccsq5cl_sso7d0d((void *)&t58, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l11 = t58;
            }
            {
                void * t59 = (void *)((uint8_t *)&F.l11);
                gm_tjsp7bhdn2e8j t60 = gm_l5;
                gm_b16_8 t61 = gm_f_assign_op_name_8crhefq_sso7d0d((void *)NULL, cx, NULL, t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t62;
                GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t62 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t62 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t62 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t62 + 8), t61);
                gm_b0_1 t63 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t59, &t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t64 = (void *)((uint8_t *)&F.l11);
                gm_b16_8 t65;
                GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s0l81imssm78p));
                GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(6));
                gm_tvul7d1mdc2eq t66;
                gm_f_node_dm1r8dn_sso7d0d((void *)&t66, (void *)NULL, cx, NULL, t65, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l7)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t67 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t64, &t66);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t68 = (void *)((uint8_t *)&F.l11);
                void * t69 = gm_l6;
                gm_tvul7d1mdc2eq t70;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t70, (void *)NULL, cx, NULL, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t71 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t68, &t70);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t72;
                GM_ST(void *, (uint8_t *)&t72, (void *)(gm_sugq7dl55ocon));
                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(6));
                gm_trqfvmjtt4sij t73 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l11));
                gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t72, &t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t74 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t75 = (uint8_t)(t74 == ((uint8_t)2ULL));
            if (!t75) {
                goto gm_lb9;
            }
            void * t76 = GM_LD(void *, ((((uint8_t *)t21) + 8) + 8));
            gm_l12 = t76;
            {
                gm_b16_8 t77;
                GM_ST(void *, (uint8_t *)&t77, (void *)(gm_sk5s72mtujop8));
                GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(4));
                void * t78 = gm_l12;
                gm_tvul7d1mdc2eq t79;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t79, (void *)NULL, cx, NULL, t78);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t77, &t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t80 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)3ULL));
            if (!t81) {
                goto gm_lb10;
            }
            uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 8));
            gm_l13 = t82;
            void * t83 = GM_LD(void *, (((((uint8_t *)t21) + 8) + 8) + 8));
            gm_l14 = t83;
            uint8_t t84 = gm_l13;
            if (t84) {
                gm_b16_8 t85;
                GM_ST(void *, (uint8_t *)&t85, (void *)(gm_ser8ip7vtbv6c));
                GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(8));
                gm_l28 = t85;
            } else {
                gm_b16_8 t86;
                GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sllcm1pqagh28));
                GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(5));
                gm_l28 = t86;
            }
            {
                gm_b16_8 t87 = gm_l28;
                void * t88 = gm_l14;
                gm_tvul7d1mdc2eq t89;
                gm_f_dump_stmt_tfqg5dm_sso7d0d((void *)&t89, (void *)NULL, cx, NULL, t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t87, &t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)4ULL));
            if (!t91) {
                goto gm_lb11;
            }
            void * t92 = GM_LD(void *, ((((uint8_t *)t21) + 8) + 8));
            gm_l15 = t92;
            void * t93 = gm_l15;
            gm_f_dump_when_stmt_hdq14ev_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t93);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t94 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t95 = (uint8_t)(t94 == ((uint8_t)5ULL));
            if (!t95) {
                goto gm_lb12;
            }
            {
                memmove(((uint8_t *)&F.l16), ((((uint8_t *)t21) + 8) + 8), 112);
            }
            {
                gm_trqfvmjtt4sij t96;
                gm_f_list_ccsq5cl_sso7d0d((void *)&t96, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l17 = t96;
            }
            {
                {
                    uint8_t t97 = (uint8_t)((((uint8_t *)&F.l16))[32] != 0);
                    if (!t97) {
                        goto gm_lb14;
                    }
                    {
                        memmove(((uint8_t *)&gm_l18), ((uint8_t *)&F.l16), 32);
                    }
                    {
                        void * t98 = (void *)((uint8_t *)&F.l17);
                        gm_b16_8 t99;
                        GM_ST(void *, (uint8_t *)&t99, (void *)(gm_su137hja0ebcd));
                        GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(5));
                        gm_tvul7d1mdc2eq t100;
                        gm_f_ident_sx_kd0v352((void *)&t100, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l18)));
                        gm_tvul7d1mdc2eq t101;
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&t101, (void *)NULL, cx, NULL, t99, &t100);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t102 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t98, &t101);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb13;
                }
gm_lb14:;
            }
gm_lb13:;
            {
                void * t103 = (void *)((uint8_t *)&F.l17);
                void * t104 = (void *)(((uint8_t *)&F.l16) + 40);
                gm_tvul7d1mdc2eq t105;
                gm_f_dump_cond_cu0s815_sso7d0d((void *)&t105, (void *)NULL, cx, NULL, t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t106 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t103, &t105);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t107 = (void *)((uint8_t *)&F.l17);
                void * t108 = (void *)(((uint8_t *)&F.l16) + 72);
                gm_tvul7d1mdc2eq t109;
                gm_f_dump_block_5utjqg0_sso7d0d((void *)&t109, (void *)NULL, cx, NULL, t108);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t110 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t107, &t109);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t111;
                GM_ST(void *, (uint8_t *)&t111, (void *)(gm_s5rv6umk4akl0));
                GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(5));
                gm_trqfvmjtt4sij t112 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l17));
                gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t111, &t112);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t113 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)6ULL));
            if (!t114) {
                goto gm_lb15;
            }
            {
                memmove(((uint8_t *)&F.l19), ((((uint8_t *)t21) + 8) + 8), 88);
            }
            {
                gm_trqfvmjtt4sij t115;
                gm_f_list_ccsq5cl_sso7d0d((void *)&t115, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l20 = t115;
            }
            {
                void * t116 = (void *)((uint8_t *)&F.l20);
                gm_t9qkh0rsooc8d t117 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l19) + 72));
                uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&t117) + 0));
                uint8_t t119 = (uint8_t)((t118 == ((uint8_t)0ULL)));
                gm_t9qkh0rsooc8d t120;
                GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)0ULL));
                if (t119) {
                    gm_b16_8 t121;
                    GM_ST(void *, (uint8_t *)&t121, (void *)(gm_stugmrojdno85));
                    GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(5));
                    gm_l29 = t121;
                } else {
                    gm_b16_8 t122;
                    GM_ST(void *, (uint8_t *)&t122, (void *)(gm_soi4hbchhjloe));
                    GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(3));
                    gm_l29 = t122;
                }
                gm_b16_8 t123 = gm_l29;
                gm_tvul7d1mdc2eq t124;
                GM_ST(uint8_t, (uint8_t *)&t124 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t124 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t124 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t124 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 8), t123);
                gm_b0_1 t125 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t116, &t124);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t126 = (void *)((uint8_t *)&F.l20);
                void * t127 = (void *)((uint8_t *)&F.l19);
                gm_tvul7d1mdc2eq t128;
                gm_f_dump_pattern_q6u5c24_sso7d0d((void *)&t128, (void *)NULL, cx, NULL, t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t129 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t126, &t128);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t130 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l19) + 64)) != 0);
                    if (!t130) {
                        goto gm_lb17;
                    }
                    void * t131 = GM_LD(void *, (((uint8_t *)&F.l19) + 64));
                    gm_l21 = t131;
                    {
                        void * t132 = (void *)((uint8_t *)&F.l20);
                        gm_b16_8 t133;
                        GM_ST(void *, (uint8_t *)&t133, (void *)(gm_s2737i1iq57nf));
                        GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(4));
                        void * t134 = gm_l21;
                        gm_tvul7d1mdc2eq t135;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t135, (void *)NULL, cx, NULL, t134);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t136;
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&t136, (void *)NULL, cx, NULL, t133, &t135);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t137 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t132, &t136);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb16;
                }
gm_lb17:;
            }
gm_lb16:;
            {
                void * t138 = (void *)((uint8_t *)&F.l20);
                void * t139 = GM_LD(void *, (((uint8_t *)&F.l19) + 80));
                gm_tvul7d1mdc2eq t140;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t140, (void *)NULL, cx, NULL, t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t141 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t138, &t140);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t142;
                GM_ST(void *, (uint8_t *)&t142, (void *)(gm_snjfcgsh0d3ob));
                GM_ST(uintptr_t, (uint8_t *)&t142 + 8, (uintptr_t)(11));
                gm_trqfvmjtt4sij t143 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l20));
                gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t142, &t143);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb15:;
        {
            uint8_t t144 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t145 = (uint8_t)(t144 == ((uint8_t)7ULL));
            if (!t145) {
                goto gm_lb18;
            }
            {
                memmove(((uint8_t *)&F.l22), ((((uint8_t *)t21) + 8) + 8), 64);
            }
            void * t146 = GM_LD(void *, (((((uint8_t *)t21) + 8) + 8) + 64));
            gm_l23 = t146;
            void * t147 = GM_LD(void *, (((((uint8_t *)t21) + 8) + 8) + 72));
            gm_l24 = t147;
            {
                gm_trqfvmjtt4sij t148;
                gm_f_list_ccsq5cl_sso7d0d((void *)&t148, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l25 = t148;
            }
            {
                void * t149 = (void *)((uint8_t *)&F.l25);
                void * t150 = (void *)((uint8_t *)&F.l22);
                gm_tvul7d1mdc2eq t151;
                gm_f_dump_pattern_q6u5c24_sso7d0d((void *)&t151, (void *)NULL, cx, NULL, t150);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t152 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t149, &t151);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t153 = (void *)((uint8_t *)&F.l25);
                void * t154 = gm_l23;
                gm_tvul7d1mdc2eq t155;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t155, (void *)NULL, cx, NULL, t154);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t156 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t153, &t155);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t157 = (void *)((uint8_t *)&F.l25);
                void * t158 = gm_l24;
                gm_tvul7d1mdc2eq t159;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t159, (void *)NULL, cx, NULL, t158);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t160 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t157, &t159);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t161;
                GM_ST(void *, (uint8_t *)&t161, (void *)(gm_s283bs8hsleb3));
                GM_ST(uintptr_t, (uint8_t *)&t161 + 8, (uintptr_t)(8));
                gm_trqfvmjtt4sij t162 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l25));
                gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t161, &t162);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb18:;
        {
            uint8_t t163 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t164 = (uint8_t)(t163 == ((uint8_t)8ULL));
            if (!t164) {
                goto gm_lb19;
            }
            {
                memmove(((uint8_t *)&F.l26), ((((uint8_t *)t21) + 8) + 8), 40);
            }
            {
                void * t165 = (void *)((uint8_t *)&F.l26);
                gm_f_dump_block_5utjqg0_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t165);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb19:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 278, 54);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l27), 32);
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
inline __attribute__((aligned(4))) void gm_f_dump_struct_lit_n9dqlnm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_struct_lit_n9dqlnm F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l2; /* p */
    gm_tvul7d1mdc2eq gm_l3; /* w */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 491u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4eh5qkgoio6s gm_l7;
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_ccsq5cl((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t11;
    }
    {
        {
            void * t12 = gm_l0;
            uint8_t t13 = (uint8_t)((((uint8_t *)t12))[16] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t12));
            gm_l2 = t14;
            void * t15 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t16 = gm_l2;
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_tvul7d1mdc2eq t18;
            gm_f_dump_params_vfgaabj((void *)&t18, (void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t19 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t15, &t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                void * t20 = gm_l0;
                gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 24));
                gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
                gm_f_dump_constraints_68aa75n((void *)&gm_l7, (void *)NULL, cx, NULL, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l7))[32] != 0);
            if (!t23) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l7), 32);
            }
            {
                void * t24 = (void *)((uint8_t *)&F.l1);
                gm_b0_1 t25 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t24, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l3)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t26 = gm_l0;
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t26) + 40));
    gm_l4 = t27;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t28 = gm_l5;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb5;
            }
            {
                void * t31 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t33 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t31) + (uintptr_t)t33 * 80), 80);
                        }
                        {
                            void * t34 = (void *)((uint8_t *)&F.l1);
                            void * t35 = (void *)((uint8_t *)&F.l6);
                            gm_tvul7d1mdc2eq t36;
                            gm_f_dump_struct_member_q034tdn((void *)&t36, (void *)NULL, cx, NULL, t35);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t37 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t34, &t36);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 602, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t38 = gm_l5;
            uint64_t t39 = (uint64_t)((uint64_t)t38 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t39;
        }
    }
gm_lb5:;
    {
        gm_b16_8 t40;
        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sc49g68j2cekh));
        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(6));
        gm_trqfvmjtt4sij t41 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t40, &t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_struct_lit_n9dqlnm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_struct_lit_n9dqlnm F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l2; /* p */
    gm_tvul7d1mdc2eq gm_l3; /* w */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 491u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4eh5qkgoio6s gm_l7;
    {
        gm_trqfvmjtt4sij t11;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t11;
    }
    {
        {
            void * t12 = gm_l0;
            uint8_t t13 = (uint8_t)((((uint8_t *)t12))[16] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t12));
            gm_l2 = t14;
            void * t15 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t16 = gm_l2;
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_tvul7d1mdc2eq t18;
            gm_f_dump_params_vfgaabj_sso7d0d((void *)&t18, (void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t19 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t15, &t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                void * t20 = gm_l0;
                gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 24));
                gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
                gm_f_dump_constraints_68aa75n_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l7))[32] != 0);
            if (!t23) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l7), 32);
            }
            {
                void * t24 = (void *)((uint8_t *)&F.l1);
                gm_b0_1 t25 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t24, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l3)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t26 = gm_l0;
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t26) + 40));
    gm_l4 = t27;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t28 = gm_l5;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb5;
            }
            {
                void * t31 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t33 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t31) + (uintptr_t)t33 * 80), 80);
                        }
                        {
                            void * t34 = (void *)((uint8_t *)&F.l1);
                            void * t35 = (void *)((uint8_t *)&F.l6);
                            gm_tvul7d1mdc2eq t36;
                            gm_f_dump_struct_member_q034tdn_sso7d0d((void *)&t36, (void *)NULL, cx, NULL, t35);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t37 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t34, &t36);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 602, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t38 = gm_l5;
            uint64_t t39 = (uint64_t)((uint64_t)t38 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t39;
        }
    }
gm_lb5:;
    {
        gm_b16_8 t40;
        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sc49g68j2cekh));
        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(6));
        gm_trqfvmjtt4sij t41 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t40, &t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) void gm_f_dump_struct_member_q034tdn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_struct_member_q034tdn F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l3; /* vis */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t08olq97rscn3 gm_l7; /* n */
    void * gm_l8; /* d */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l14; /* members */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    GM_STACK_CHECK(&F, 1404u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l19;
    gm_th2lqbo77pvsc gm_l20;
    {
        gm_trqfvmjtt4sij t26;
        gm_f_list_ccsq5cl((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t26;
    }
    void * t27 = gm_l0;
    {
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
            if (!t29) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), (((uint8_t *)t27) + 8), 72);
            }
            void * t30 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
            gm_b0_1 t33 = gm_f_push_attrs_a5l439c((void *)NULL, cx, NULL, t30, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    {
                        gm_t9qkh0rsooc8d t34 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 16));
                        gm_f_visibility_u2ipb12((void *)&gm_l20, t34);
                    }
                    uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                    if (!t35) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                    gm_l3 = t36;
                    {
                        void * t37 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t38 = gm_l3;
                        gm_tvul7d1mdc2eq t39;
                        GM_ST(uint8_t, (uint8_t *)&t39 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t39 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t39 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t39 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 8), t38);
                        gm_b0_1 t40 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t37, &t39);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 17));
            if (t41) {
                void * t42 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_smu48daue2qai));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t44;
                GM_ST(uint8_t, (uint8_t *)&t44 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t44 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t44 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t44 + 8), t43);
                gm_b0_1 t45 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t42, &t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t46;
                gm_f_list_ccsq5cl((void *)&t46, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l4 = t46;
            }
            gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 24));
            gm_l5 = t47;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t48 = gm_l6;
                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t50 = (t48 < t49);
                    if (!t50) {
                        goto gm_lb5;
                    }
                    {
                        void * t51 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t53 = gm_l6;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&gm_l7), (((uint8_t *)t51) + (uintptr_t)t53 * 32), 32);
                                }
                                {
                                    void * t54 = (void *)((uint8_t *)&F.l4);
                                    gm_tvul7d1mdc2eq t55;
                                    gm_f_ident_sx_kd0v352((void *)&t55, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l7)));
                                    gm_b0_1 t56 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t54, &t55);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 614, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t57 = gm_l6;
                    uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t58;
                }
            }
gm_lb5:;
            {
                void * t59 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t60;
                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_sm56lhobvb6g5));
                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t61;
                gm_f_node_dm1r8dn((void *)&t61, (void *)NULL, cx, NULL, t60, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l4)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t62 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t59, &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t63 = (void *)((uint8_t *)&F.l1);
                void * t64 = GM_LD(void *, (((uint8_t *)&F.l2) + 40));
                gm_tvul7d1mdc2eq t65;
                gm_f_dump_expr_l3bbdps((void *)&t65, (void *)NULL, cx, NULL, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t66 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t63, &t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t67 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 48)) != 0);
                    if (!t67) {
                        goto gm_lb11;
                    }
                    void * t68 = GM_LD(void *, (((uint8_t *)&F.l2) + 48));
                    gm_l8 = t68;
                    {
                        void * t69 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t70;
                        GM_ST(void *, (uint8_t *)&t70, (void *)(gm_ses9qtp6kdd22));
                        GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(7));
                        void * t71 = gm_l8;
                        gm_tvul7d1mdc2eq t72;
                        gm_f_dump_expr_l3bbdps((void *)&t72, (void *)NULL, cx, NULL, t71);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t73;
                        gm_f_node1_gpsjtpc((void *)&t73, (void *)NULL, cx, NULL, t70, &t72);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t74 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t69, &t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb10;
                }
gm_lb11:;
            }
gm_lb10:;
            {
                gm_b16_8 t75;
                GM_ST(void *, (uint8_t *)&t75, (void *)(gm_s1jboc8lkvac0));
                GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(5));
                gm_trqfvmjtt4sij t76 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&gm_l19, (void *)NULL, cx, NULL, t75, &t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)1ULL));
            if (!t78) {
                goto gm_lb12;
            }
            {
                memmove(((uint8_t *)&F.l9), (((uint8_t *)t27) + 8), 64);
            }
            {
                void * t79 = (void *)((uint8_t *)&F.l1);
                void * t80 = GM_LD(void *, ((uint8_t *)&F.l9));
                gm_tvul7d1mdc2eq t81;
                gm_f_dump_expr_l3bbdps((void *)&t81, (void *)NULL, cx, NULL, t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t82 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t79, &t81);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t83;
                gm_f_list_ccsq5cl((void *)&t83, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l10 = t83;
            }
            gm_b16_8 t84 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 8));
            gm_l11 = t84;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t85 = gm_l12;
                    uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t87 = (t85 < t86);
                    if (!t87) {
                        goto gm_lb13;
                    }
                    {
                        void * t88 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t90 = gm_l12;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l13), (((uint8_t *)t88) + (uintptr_t)t90 * 80), 80);
                                }
                                {
                                    void * t91 = (void *)((uint8_t *)&F.l10);
                                    void * t92 = (void *)((uint8_t *)&F.l13);
                                    gm_tvul7d1mdc2eq t93;
                                    gm_f_dump_struct_member_q034tdn((void *)&t93, (void *)NULL, cx, NULL, t92);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t94 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t91, &t93);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 623, 13);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t95 = gm_l12;
                    uint64_t t96 = (uint64_t)((uint64_t)t95 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t96;
                }
            }
gm_lb13:;
            {
                void * t97 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t98;
                GM_ST(void *, (uint8_t *)&t98, (void *)(gm_sofbtko7t8taa));
                GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(4));
                gm_tvul7d1mdc2eq t99;
                gm_f_bnode_hu9fd4q((void *)&t99, (void *)NULL, cx, NULL, t98, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l10)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t100 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t97, &t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t101 = (uint8_t)(((((uint8_t *)&F.l9) + 24))[16] != 0);
                    if (!t101) {
                        goto gm_lb19;
                    }
                    gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 24));
                    gm_l14 = t102;
                    {
                        gm_trqfvmjtt4sij t103;
                        gm_f_list_ccsq5cl((void *)&t103, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l15 = t103;
                    }
                    gm_b16_8 t104 = gm_l14;
                    gm_l16 = t104;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t105 = gm_l17;
                            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t107 = (t105 < t106);
                            if (!t107) {
                                goto gm_lb20;
                            }
                            {
                                void * t108 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t110 = gm_l17;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l18), (((uint8_t *)t108) + (uintptr_t)t110 * 80), 80);
                                        }
                                        {
                                            void * t111 = (void *)((uint8_t *)&F.l15);
                                            void * t112 = (void *)((uint8_t *)&F.l18);
                                            gm_tvul7d1mdc2eq t113;
                                            gm_f_dump_struct_member_q034tdn((void *)&t113, (void *)NULL, cx, NULL, t112);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t114 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t111, &t113);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 627, 17);
                                }
gm_lb23:;
                            }
gm_lb22:;
                            uint64_t t115 = gm_l17;
                            uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
                            gm_l17 = t116;
                        }
                    }
gm_lb20:;
                    {
                        void * t117 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t118;
                        GM_ST(void *, (uint8_t *)&t118, (void *)(gm_s9es2tos1bhfp));
                        GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(4));
                        gm_tvul7d1mdc2eq t119;
                        gm_f_bnode_hu9fd4q((void *)&t119, (void *)NULL, cx, NULL, t118, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l15)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t120 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t117, &t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb18;
                }
gm_lb19:;
            }
gm_lb18:;
            {
                gm_b16_8 t121;
                GM_ST(void *, (uint8_t *)&t121, (void *)(gm_s11b339fv56g1));
                GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(12));
                gm_trqfvmjtt4sij t122 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_bnode_hu9fd4q((void *)&gm_l19, (void *)NULL, cx, NULL, t121, &t122);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 608, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l19), 32);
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
__attribute__((aligned(4))) void gm_f_dump_struct_member_q034tdn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_struct_member_q034tdn F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l3; /* vis */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t08olq97rscn3 gm_l7; /* n */
    void * gm_l8; /* d */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l14; /* members */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    GM_STACK_CHECK(&F, 1404u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l19;
    gm_th2lqbo77pvsc gm_l20;
    {
        gm_trqfvmjtt4sij t26;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t26;
    }
    void * t27 = gm_l0;
    {
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
            if (!t29) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), (((uint8_t *)t27) + 8), 72);
            }
            void * t30 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
            gm_b0_1 t33 = gm_f_push_attrs_a5l439c_sso7d0d((void *)NULL, cx, NULL, t30, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    {
                        gm_t9qkh0rsooc8d t34 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 16));
                        gm_f_visibility_u2ipb12((void *)&gm_l20, t34);
                    }
                    uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                    if (!t35) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                    gm_l3 = t36;
                    {
                        void * t37 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t38 = gm_l3;
                        gm_tvul7d1mdc2eq t39;
                        GM_ST(uint8_t, (uint8_t *)&t39 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t39 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t39 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t39 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 8), t38);
                        gm_b0_1 t40 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t37, &t39);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 17));
            if (t41) {
                void * t42 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_smu48daue2qai));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t44;
                GM_ST(uint8_t, (uint8_t *)&t44 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t44 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t44 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t44 + 8), t43);
                gm_b0_1 t45 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t42, &t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t46;
                gm_f_list_ccsq5cl_sso7d0d((void *)&t46, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l4 = t46;
            }
            gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 24));
            gm_l5 = t47;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t48 = gm_l6;
                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t50 = (t48 < t49);
                    if (!t50) {
                        goto gm_lb5;
                    }
                    {
                        void * t51 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t53 = gm_l6;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&gm_l7), (((uint8_t *)t51) + (uintptr_t)t53 * 32), 32);
                                }
                                {
                                    void * t54 = (void *)((uint8_t *)&F.l4);
                                    gm_tvul7d1mdc2eq t55;
                                    gm_f_ident_sx_kd0v352((void *)&t55, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l7)));
                                    gm_b0_1 t56 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t54, &t55);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 614, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t57 = gm_l6;
                    uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t58;
                }
            }
gm_lb5:;
            {
                void * t59 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t60;
                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_sm56lhobvb6g5));
                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t61;
                gm_f_node_dm1r8dn_sso7d0d((void *)&t61, (void *)NULL, cx, NULL, t60, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l4)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t62 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t59, &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t63 = (void *)((uint8_t *)&F.l1);
                void * t64 = GM_LD(void *, (((uint8_t *)&F.l2) + 40));
                gm_tvul7d1mdc2eq t65;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t65, (void *)NULL, cx, NULL, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t66 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t63, &t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t67 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 48)) != 0);
                    if (!t67) {
                        goto gm_lb11;
                    }
                    void * t68 = GM_LD(void *, (((uint8_t *)&F.l2) + 48));
                    gm_l8 = t68;
                    {
                        void * t69 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t70;
                        GM_ST(void *, (uint8_t *)&t70, (void *)(gm_ses9qtp6kdd22));
                        GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(7));
                        void * t71 = gm_l8;
                        gm_tvul7d1mdc2eq t72;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t72, (void *)NULL, cx, NULL, t71);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t73;
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&t73, (void *)NULL, cx, NULL, t70, &t72);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t74 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t69, &t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb10;
                }
gm_lb11:;
            }
gm_lb10:;
            {
                gm_b16_8 t75;
                GM_ST(void *, (uint8_t *)&t75, (void *)(gm_s1jboc8lkvac0));
                GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(5));
                gm_trqfvmjtt4sij t76 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l19, (void *)NULL, cx, NULL, t75, &t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)1ULL));
            if (!t78) {
                goto gm_lb12;
            }
            {
                memmove(((uint8_t *)&F.l9), (((uint8_t *)t27) + 8), 64);
            }
            {
                void * t79 = (void *)((uint8_t *)&F.l1);
                void * t80 = GM_LD(void *, ((uint8_t *)&F.l9));
                gm_tvul7d1mdc2eq t81;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t81, (void *)NULL, cx, NULL, t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t82 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t79, &t81);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t83;
                gm_f_list_ccsq5cl_sso7d0d((void *)&t83, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l10 = t83;
            }
            gm_b16_8 t84 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 8));
            gm_l11 = t84;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t85 = gm_l12;
                    uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t87 = (t85 < t86);
                    if (!t87) {
                        goto gm_lb13;
                    }
                    {
                        void * t88 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t90 = gm_l12;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l13), (((uint8_t *)t88) + (uintptr_t)t90 * 80), 80);
                                }
                                {
                                    void * t91 = (void *)((uint8_t *)&F.l10);
                                    void * t92 = (void *)((uint8_t *)&F.l13);
                                    gm_tvul7d1mdc2eq t93;
                                    gm_f_dump_struct_member_q034tdn_sso7d0d((void *)&t93, (void *)NULL, cx, NULL, t92);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t94 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t91, &t93);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 623, 13);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t95 = gm_l12;
                    uint64_t t96 = (uint64_t)((uint64_t)t95 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t96;
                }
            }
gm_lb13:;
            {
                void * t97 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t98;
                GM_ST(void *, (uint8_t *)&t98, (void *)(gm_sofbtko7t8taa));
                GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(4));
                gm_tvul7d1mdc2eq t99;
                gm_f_bnode_hu9fd4q_sso7d0d((void *)&t99, (void *)NULL, cx, NULL, t98, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l10)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t100 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t97, &t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t101 = (uint8_t)(((((uint8_t *)&F.l9) + 24))[16] != 0);
                    if (!t101) {
                        goto gm_lb19;
                    }
                    gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 24));
                    gm_l14 = t102;
                    {
                        gm_trqfvmjtt4sij t103;
                        gm_f_list_ccsq5cl_sso7d0d((void *)&t103, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l15 = t103;
                    }
                    gm_b16_8 t104 = gm_l14;
                    gm_l16 = t104;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t105 = gm_l17;
                            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t107 = (t105 < t106);
                            if (!t107) {
                                goto gm_lb20;
                            }
                            {
                                void * t108 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t110 = gm_l17;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l18), (((uint8_t *)t108) + (uintptr_t)t110 * 80), 80);
                                        }
                                        {
                                            void * t111 = (void *)((uint8_t *)&F.l15);
                                            void * t112 = (void *)((uint8_t *)&F.l18);
                                            gm_tvul7d1mdc2eq t113;
                                            gm_f_dump_struct_member_q034tdn_sso7d0d((void *)&t113, (void *)NULL, cx, NULL, t112);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t114 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t111, &t113);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 627, 17);
                                }
gm_lb23:;
                            }
gm_lb22:;
                            uint64_t t115 = gm_l17;
                            uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
                            gm_l17 = t116;
                        }
                    }
gm_lb20:;
                    {
                        void * t117 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t118;
                        GM_ST(void *, (uint8_t *)&t118, (void *)(gm_s9es2tos1bhfp));
                        GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(4));
                        gm_tvul7d1mdc2eq t119;
                        gm_f_bnode_hu9fd4q_sso7d0d((void *)&t119, (void *)NULL, cx, NULL, t118, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l15)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t120 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t117, &t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb18;
                }
gm_lb19:;
            }
gm_lb18:;
            {
                gm_b16_8 t121;
                GM_ST(void *, (uint8_t *)&t121, (void *)(gm_s11b339fv56g1));
                GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(12));
                gm_trqfvmjtt4sij t122 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_bnode_hu9fd4q_sso7d0d((void *)&gm_l19, (void *)NULL, cx, NULL, t121, &t122);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 608, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l19), 32);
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
inline __attribute__((aligned(4))) void gm_f_dump_tuple_elem_bul8rgi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_tuple_elem_bul8rgi F;
    void * gm_l0; /* t */
    gm_t08olq97rscn3 gm_l1; /* n */
    GM_STACK_CHECK(&F, 234u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            {
                void * t4 = gm_l0;
                uint8_t t5 = (uint8_t)((((uint8_t *)t4))[32] != 0);
                if (!t5) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)t4), 32);
            }
            {
                gm_b16_8 t6;
                GM_ST(void *, (uint8_t *)&t6, (void *)(gm_s19ndlkgdtviu));
                GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t7;
                gm_f_ident_sx_kd0v352((void *)&t7, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l1)));
                void * t8 = gm_l0;
                void * t9 = (void *)(((uint8_t *)t8) + 40);
                gm_tvul7d1mdc2eq t10;
                gm_f_dump_expr_l3bbdps((void *)&t10, (void *)NULL, cx, NULL, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node2_b4qpqat((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t6, &t7, &t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t11) + 136));
    if (t12) {
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s80ddhqa1o9i9));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(6));
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 40);
        gm_tvul7d1mdc2eq t16;
        gm_f_dump_expr_l3bbdps((void *)&t16, (void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t13, &t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 40);
    gm_f_dump_expr_l3bbdps((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t18);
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
inline __attribute__((aligned(4))) void gm_f_dump_tuple_elem_bul8rgi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_tuple_elem_bul8rgi F;
    void * gm_l0; /* t */
    gm_t08olq97rscn3 gm_l1; /* n */
    GM_STACK_CHECK(&F, 234u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            {
                void * t4 = gm_l0;
                uint8_t t5 = (uint8_t)((((uint8_t *)t4))[32] != 0);
                if (!t5) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)t4), 32);
            }
            {
                gm_b16_8 t6;
                GM_ST(void *, (uint8_t *)&t6, (void *)(gm_s19ndlkgdtviu));
                GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(5));
                gm_tvul7d1mdc2eq t7;
                gm_f_ident_sx_kd0v352((void *)&t7, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l1)));
                void * t8 = gm_l0;
                void * t9 = (void *)(((uint8_t *)t8) + 40);
                gm_tvul7d1mdc2eq t10;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t10, (void *)NULL, cx, NULL, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node2_b4qpqat_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t6, &t7, &t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t11) + 136));
    if (t12) {
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s80ddhqa1o9i9));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(6));
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 40);
        gm_tvul7d1mdc2eq t16;
        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t16, (void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_node1_gpsjtpc_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t13, &t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 40);
    gm_f_dump_expr_l3bbdps_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t18);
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
inline __attribute__((aligned(4))) void gm_f_dump_union_lit_leu6qp2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_union_lit_leu6qp2 F;
    void * gm_l0; /* u */
    void * gm_l2; /* t */
    gm_b16_8 gm_l3; /* p */
    gm_tvul7d1mdc2eq gm_l4; /* w */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 612u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4eh5qkgoio6s gm_l8;
    {
        gm_trqfvmjtt4sij t13;
        gm_f_list_ccsq5cl((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t13;
    }
    {
        {
            void * t14 = gm_l0;
            uint8_t t15 = (uint8_t)(GM_LD(void *, ((uint8_t *)t14)) != 0);
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = GM_LD(void *, ((uint8_t *)t14));
            gm_l2 = t16;
            {
                void * t17 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s420tm9ua7ggg));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(3));
                void * t19 = gm_l2;
                gm_tvul7d1mdc2eq t20;
                gm_f_dump_expr_l3bbdps((void *)&t20, (void *)NULL, cx, NULL, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t21;
                gm_f_node1_gpsjtpc((void *)&t21, (void *)NULL, cx, NULL, t18, &t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t22 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t17, &t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t23 = gm_l0;
            uint8_t t24 = (uint8_t)(((((uint8_t *)t23) + 8))[16] != 0);
            if (!t24) {
                goto gm_lb4;
            }
            gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t23) + 8));
            gm_l3 = t25;
            void * t26 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t27 = gm_l3;
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
            gm_tvul7d1mdc2eq t29;
            gm_f_dump_params_vfgaabj((void *)&t29, (void *)NULL, cx, NULL, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t30 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t26, &t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            {
                void * t31 = gm_l0;
                gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 32));
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                gm_f_dump_constraints_68aa75n((void *)&gm_l8, (void *)NULL, cx, NULL, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l8))[32] != 0);
            if (!t34) {
                goto gm_lb6;
            }
            {
                memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l8), 32);
            }
            {
                void * t35 = (void *)((uint8_t *)&F.l1);
                gm_b0_1 t36 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t35, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l4)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    void * t37 = gm_l0;
    gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 48));
    gm_l5 = t38;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t39 = gm_l6;
            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t41 = (t39 < t40);
            if (!t41) {
                goto gm_lb7;
            }
            {
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t44 = gm_l6;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t42) + (uintptr_t)t44 * 72), 72);
                        }
                        {
                            void * t45 = (void *)((uint8_t *)&F.l1);
                            void * t46 = (void *)((uint8_t *)&F.l7);
                            gm_tvul7d1mdc2eq t47;
                            gm_f_dump_union_member_4lopa45((void *)&t47, (void *)NULL, cx, NULL, t46);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t48 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t45, &t47);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 640, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t49 = gm_l6;
            uint64_t t50 = (uint64_t)((uint64_t)t49 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t50;
        }
    }
gm_lb7:;
    {
        gm_b16_8 t51;
        GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s8p1h96ji9kh0));
        GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(5));
        gm_trqfvmjtt4sij t52 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t51, &t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_union_lit_leu6qp2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_union_lit_leu6qp2 F;
    void * gm_l0; /* u */
    void * gm_l2; /* t */
    gm_b16_8 gm_l3; /* p */
    gm_tvul7d1mdc2eq gm_l4; /* w */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 612u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4eh5qkgoio6s gm_l8;
    {
        gm_trqfvmjtt4sij t13;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t13;
    }
    {
        {
            void * t14 = gm_l0;
            uint8_t t15 = (uint8_t)(GM_LD(void *, ((uint8_t *)t14)) != 0);
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = GM_LD(void *, ((uint8_t *)t14));
            gm_l2 = t16;
            {
                void * t17 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s420tm9ua7ggg));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(3));
                void * t19 = gm_l2;
                gm_tvul7d1mdc2eq t20;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t20, (void *)NULL, cx, NULL, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t21;
                gm_f_node1_gpsjtpc_sso7d0d((void *)&t21, (void *)NULL, cx, NULL, t18, &t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t22 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t17, &t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t23 = gm_l0;
            uint8_t t24 = (uint8_t)(((((uint8_t *)t23) + 8))[16] != 0);
            if (!t24) {
                goto gm_lb4;
            }
            gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t23) + 8));
            gm_l3 = t25;
            void * t26 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t27 = gm_l3;
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
            gm_tvul7d1mdc2eq t29;
            gm_f_dump_params_vfgaabj_sso7d0d((void *)&t29, (void *)NULL, cx, NULL, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t30 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t26, &t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            {
                void * t31 = gm_l0;
                gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 32));
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                gm_f_dump_constraints_68aa75n_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l8))[32] != 0);
            if (!t34) {
                goto gm_lb6;
            }
            {
                memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l8), 32);
            }
            {
                void * t35 = (void *)((uint8_t *)&F.l1);
                gm_b0_1 t36 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t35, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l4)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    void * t37 = gm_l0;
    gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 48));
    gm_l5 = t38;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t39 = gm_l6;
            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t41 = (t39 < t40);
            if (!t41) {
                goto gm_lb7;
            }
            {
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t44 = gm_l6;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t42) + (uintptr_t)t44 * 72), 72);
                        }
                        {
                            void * t45 = (void *)((uint8_t *)&F.l1);
                            void * t46 = (void *)((uint8_t *)&F.l7);
                            gm_tvul7d1mdc2eq t47;
                            gm_f_dump_union_member_4lopa45_sso7d0d((void *)&t47, (void *)NULL, cx, NULL, t46);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t48 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t45, &t47);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 640, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t49 = gm_l6;
            uint64_t t50 = (uint64_t)((uint64_t)t49 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t50;
        }
    }
gm_lb7:;
    {
        gm_b16_8 t51;
        GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s8p1h96ji9kh0));
        GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(5));
        gm_trqfvmjtt4sij t52 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t51, &t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) void gm_f_dump_union_member_4lopa45(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_union_member_4lopa45 F;
    void * gm_l0; /* m */
    void * gm_l3; /* p */
    void * gm_l4; /* x */
    gm_t63o49kghhc9t gm_l5; /* sp */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l11; /* members */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    GM_STACK_CHECK(&F, 1115u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l16;
    {
        gm_trqfvmjtt4sij t22;
        gm_f_list_ccsq5cl((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t22;
    }
    void * t23 = gm_l0;
    {
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)0ULL));
            if (!t25) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), (((uint8_t *)t23) + 8), 64);
            }
            {
                void * t26 = (void *)((uint8_t *)&F.l1);
                gm_tvul7d1mdc2eq t27;
                gm_f_ident_sx_kd0v352((void *)&t27, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l2)));
                gm_b0_1 t28 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t26, &t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t29 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 32)) != 0);
                    if (!t29) {
                        goto gm_lb4;
                    }
                    void * t30 = GM_LD(void *, (((uint8_t *)&F.l2) + 32));
                    gm_l3 = t30;
                    {
                        void * t31 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t32;
                        GM_ST(void *, (uint8_t *)&t32, (void *)(gm_sd9regb2pbgv1));
                        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(7));
                        void * t33 = gm_l3;
                        gm_tvul7d1mdc2eq t34;
                        gm_f_dump_expr_l3bbdps((void *)&t34, (void *)NULL, cx, NULL, t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t35;
                        gm_f_node1_gpsjtpc((void *)&t35, (void *)NULL, cx, NULL, t32, &t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t36 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t31, &t35);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                {
                    uint8_t t37 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 40)) != 0);
                    if (!t37) {
                        goto gm_lb6;
                    }
                    void * t38 = GM_LD(void *, (((uint8_t *)&F.l2) + 40));
                    gm_l4 = t38;
                    {
                        void * t39 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t40;
                        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_s5qkai093c1q0));
                        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(5));
                        void * t41 = gm_l4;
                        gm_tvul7d1mdc2eq t42;
                        gm_f_dump_expr_l3bbdps((void *)&t42, (void *)NULL, cx, NULL, t41);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t43;
                        gm_f_node1_gpsjtpc((void *)&t43, (void *)NULL, cx, NULL, t40, &t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t44 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t39, &t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
            {
                gm_b16_8 t45;
                GM_ST(void *, (uint8_t *)&t45, (void *)(gm_spj9t9b8lqlpp));
                GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(7));
                gm_trqfvmjtt4sij t46 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn((void *)&gm_l16, (void *)NULL, cx, NULL, t45, &t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)2ULL));
            if (!t48) {
                goto gm_lb7;
            }
            {
                memmove(((uint8_t *)&gm_l5), (((uint8_t *)t23) + 8), 24);
            }
            {
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s80ddhqa1o9i9));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(6));
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_tvul7d1mdc2eq t51;
                gm_f_dump_expr_l3bbdps((void *)&t51, (void *)NULL, cx, NULL, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc((void *)&gm_l16, (void *)NULL, cx, NULL, t49, &t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)1ULL));
            if (!t53) {
                goto gm_lb8;
            }
            {
                memmove(((uint8_t *)&F.l6), (((uint8_t *)t23) + 8), 64);
            }
            {
                void * t54 = (void *)((uint8_t *)&F.l1);
                void * t55 = GM_LD(void *, ((uint8_t *)&F.l6));
                gm_tvul7d1mdc2eq t56;
                gm_f_dump_expr_l3bbdps((void *)&t56, (void *)NULL, cx, NULL, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t57 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t54, &t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t58;
                gm_f_list_ccsq5cl((void *)&t58, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t58;
            }
            gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 8));
            gm_l8 = t59;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t60 = gm_l9;
                    uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t62 = (t60 < t61);
                    if (!t62) {
                        goto gm_lb9;
                    }
                    {
                        void * t63 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t65 = gm_l9;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l10), (((uint8_t *)t63) + (uintptr_t)t65 * 72), 72);
                                }
                                {
                                    void * t66 = (void *)((uint8_t *)&F.l7);
                                    void * t67 = (void *)((uint8_t *)&F.l10);
                                    gm_tvul7d1mdc2eq t68;
                                    gm_f_dump_union_member_4lopa45((void *)&t68, (void *)NULL, cx, NULL, t67);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t69 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t66, &t68);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb12;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 657, 13);
                        }
gm_lb12:;
                    }
gm_lb11:;
                    uint64_t t70 = gm_l9;
                    uint64_t t71 = (uint64_t)((uint64_t)t70 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t71;
                }
            }
gm_lb9:;
            {
                void * t72 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t73;
                GM_ST(void *, (uint8_t *)&t73, (void *)(gm_sofbtko7t8taa));
                GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(4));
                gm_tvul7d1mdc2eq t74;
                gm_f_bnode_hu9fd4q((void *)&t74, (void *)NULL, cx, NULL, t73, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l7)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t75 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t72, &t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t76 = (uint8_t)(((((uint8_t *)&F.l6) + 24))[16] != 0);
                    if (!t76) {
                        goto gm_lb15;
                    }
                    gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 24));
                    gm_l11 = t77;
                    {
                        gm_trqfvmjtt4sij t78;
                        gm_f_list_ccsq5cl((void *)&t78, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l12 = t78;
                    }
                    gm_b16_8 t79 = gm_l11;
                    gm_l13 = t79;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t80 = gm_l14;
                            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t82 = (t80 < t81);
                            if (!t82) {
                                goto gm_lb16;
                            }
                            {
                                void * t83 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t85 = gm_l14;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t83) + (uintptr_t)t85 * 72), 72);
                                        }
                                        {
                                            void * t86 = (void *)((uint8_t *)&F.l12);
                                            void * t87 = (void *)((uint8_t *)&F.l15);
                                            gm_tvul7d1mdc2eq t88;
                                            gm_f_dump_union_member_4lopa45((void *)&t88, (void *)NULL, cx, NULL, t87);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t89 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t86, &t88);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 661, 17);
                                }
gm_lb19:;
                            }
gm_lb18:;
                            uint64_t t90 = gm_l14;
                            uint64_t t91 = (uint64_t)((uint64_t)t90 + (uint64_t)((uint64_t)1ULL));
                            gm_l14 = t91;
                        }
                    }
gm_lb16:;
                    {
                        void * t92 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t93;
                        GM_ST(void *, (uint8_t *)&t93, (void *)(gm_s9es2tos1bhfp));
                        GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(4));
                        gm_tvul7d1mdc2eq t94;
                        gm_f_bnode_hu9fd4q((void *)&t94, (void *)NULL, cx, NULL, t93, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l12)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t95 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t92, &t94);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb14;
                }
gm_lb15:;
            }
gm_lb14:;
            {
                gm_b16_8 t96;
                GM_ST(void *, (uint8_t *)&t96, (void *)(gm_s11b339fv56g1));
                GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(12));
                gm_trqfvmjtt4sij t97 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_bnode_hu9fd4q((void *)&gm_l16, (void *)NULL, cx, NULL, t96, &t97);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 646, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l16), 32);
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
__attribute__((aligned(4))) void gm_f_dump_union_member_4lopa45_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_union_member_4lopa45 F;
    void * gm_l0; /* m */
    void * gm_l3; /* p */
    void * gm_l4; /* x */
    gm_t63o49kghhc9t gm_l5; /* sp */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l11; /* members */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    GM_STACK_CHECK(&F, 1115u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tvul7d1mdc2eq gm_l16;
    {
        gm_trqfvmjtt4sij t22;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t22;
    }
    void * t23 = gm_l0;
    {
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)0ULL));
            if (!t25) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), (((uint8_t *)t23) + 8), 64);
            }
            {
                void * t26 = (void *)((uint8_t *)&F.l1);
                gm_tvul7d1mdc2eq t27;
                gm_f_ident_sx_kd0v352((void *)&t27, &(*(gm_t08olq97rscn3 *)((uint8_t *)&F.l2)));
                gm_b0_1 t28 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t26, &t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t29 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 32)) != 0);
                    if (!t29) {
                        goto gm_lb4;
                    }
                    void * t30 = GM_LD(void *, (((uint8_t *)&F.l2) + 32));
                    gm_l3 = t30;
                    {
                        void * t31 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t32;
                        GM_ST(void *, (uint8_t *)&t32, (void *)(gm_sd9regb2pbgv1));
                        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(7));
                        void * t33 = gm_l3;
                        gm_tvul7d1mdc2eq t34;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t34, (void *)NULL, cx, NULL, t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t35;
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&t35, (void *)NULL, cx, NULL, t32, &t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t36 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t31, &t35);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                {
                    uint8_t t37 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 40)) != 0);
                    if (!t37) {
                        goto gm_lb6;
                    }
                    void * t38 = GM_LD(void *, (((uint8_t *)&F.l2) + 40));
                    gm_l4 = t38;
                    {
                        void * t39 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t40;
                        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_s5qkai093c1q0));
                        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(5));
                        void * t41 = gm_l4;
                        gm_tvul7d1mdc2eq t42;
                        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t42, (void *)NULL, cx, NULL, t41);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tvul7d1mdc2eq t43;
                        gm_f_node1_gpsjtpc_sso7d0d((void *)&t43, (void *)NULL, cx, NULL, t40, &t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t44 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t39, &t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
            {
                gm_b16_8 t45;
                GM_ST(void *, (uint8_t *)&t45, (void *)(gm_spj9t9b8lqlpp));
                GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(7));
                gm_trqfvmjtt4sij t46 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_node_dm1r8dn_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t45, &t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)2ULL));
            if (!t48) {
                goto gm_lb7;
            }
            {
                memmove(((uint8_t *)&gm_l5), (((uint8_t *)t23) + 8), 24);
            }
            {
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s80ddhqa1o9i9));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(6));
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_tvul7d1mdc2eq t51;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t51, (void *)NULL, cx, NULL, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_node1_gpsjtpc_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t49, &t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)1ULL));
            if (!t53) {
                goto gm_lb8;
            }
            {
                memmove(((uint8_t *)&F.l6), (((uint8_t *)t23) + 8), 64);
            }
            {
                void * t54 = (void *)((uint8_t *)&F.l1);
                void * t55 = GM_LD(void *, ((uint8_t *)&F.l6));
                gm_tvul7d1mdc2eq t56;
                gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t56, (void *)NULL, cx, NULL, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t57 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t54, &t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t58;
                gm_f_list_ccsq5cl_sso7d0d((void *)&t58, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t58;
            }
            gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 8));
            gm_l8 = t59;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t60 = gm_l9;
                    uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t62 = (t60 < t61);
                    if (!t62) {
                        goto gm_lb9;
                    }
                    {
                        void * t63 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t65 = gm_l9;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l10), (((uint8_t *)t63) + (uintptr_t)t65 * 72), 72);
                                }
                                {
                                    void * t66 = (void *)((uint8_t *)&F.l7);
                                    void * t67 = (void *)((uint8_t *)&F.l10);
                                    gm_tvul7d1mdc2eq t68;
                                    gm_f_dump_union_member_4lopa45_sso7d0d((void *)&t68, (void *)NULL, cx, NULL, t67);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t69 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t66, &t68);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb12;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 657, 13);
                        }
gm_lb12:;
                    }
gm_lb11:;
                    uint64_t t70 = gm_l9;
                    uint64_t t71 = (uint64_t)((uint64_t)t70 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t71;
                }
            }
gm_lb9:;
            {
                void * t72 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t73;
                GM_ST(void *, (uint8_t *)&t73, (void *)(gm_sofbtko7t8taa));
                GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(4));
                gm_tvul7d1mdc2eq t74;
                gm_f_bnode_hu9fd4q_sso7d0d((void *)&t74, (void *)NULL, cx, NULL, t73, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l7)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t75 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t72, &t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t76 = (uint8_t)(((((uint8_t *)&F.l6) + 24))[16] != 0);
                    if (!t76) {
                        goto gm_lb15;
                    }
                    gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 24));
                    gm_l11 = t77;
                    {
                        gm_trqfvmjtt4sij t78;
                        gm_f_list_ccsq5cl_sso7d0d((void *)&t78, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l12 = t78;
                    }
                    gm_b16_8 t79 = gm_l11;
                    gm_l13 = t79;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t80 = gm_l14;
                            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t82 = (t80 < t81);
                            if (!t82) {
                                goto gm_lb16;
                            }
                            {
                                void * t83 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t85 = gm_l14;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t83) + (uintptr_t)t85 * 72), 72);
                                        }
                                        {
                                            void * t86 = (void *)((uint8_t *)&F.l12);
                                            void * t87 = (void *)((uint8_t *)&F.l15);
                                            gm_tvul7d1mdc2eq t88;
                                            gm_f_dump_union_member_4lopa45_sso7d0d((void *)&t88, (void *)NULL, cx, NULL, t87);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t89 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t86, &t88);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 661, 17);
                                }
gm_lb19:;
                            }
gm_lb18:;
                            uint64_t t90 = gm_l14;
                            uint64_t t91 = (uint64_t)((uint64_t)t90 + (uint64_t)((uint64_t)1ULL));
                            gm_l14 = t91;
                        }
                    }
gm_lb16:;
                    {
                        void * t92 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t93;
                        GM_ST(void *, (uint8_t *)&t93, (void *)(gm_s9es2tos1bhfp));
                        GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(4));
                        gm_tvul7d1mdc2eq t94;
                        gm_f_bnode_hu9fd4q_sso7d0d((void *)&t94, (void *)NULL, cx, NULL, t93, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l12)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t95 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t92, &t94);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb14;
                }
gm_lb15:;
            }
gm_lb14:;
            {
                gm_b16_8 t96;
                GM_ST(void *, (uint8_t *)&t96, (void *)(gm_s11b339fv56g1));
                GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(12));
                gm_trqfvmjtt4sij t97 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
                gm_f_bnode_hu9fd4q_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t96, &t97);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 646, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l16), 32);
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
inline __attribute__((aligned(4))) void gm_f_dump_when_items_16tgm3i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_when_items_16tgm3i F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l2; /* e */
    GM_STACK_CHECK(&F, 385u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t4;
        gm_f_list_ccsq5cl((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t4;
    }
    {
        void * t5 = (void *)((uint8_t *)&F.l1);
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        gm_tvul7d1mdc2eq t8;
        gm_f_dump_expr_l3bbdps((void *)&t8, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t9 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t5, &t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sofbtko7t8taa));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(4));
        void * t12 = gm_l0;
        gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 8));
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
        gm_tvul7d1mdc2eq t15;
        gm_f_dump_items_atcioo9((void *)&t15, (void *)NULL, cx, NULL, t11, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t16 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t10, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t17 = gm_l0;
            uint8_t t18 = (uint8_t)(((((uint8_t *)t17) + 24))[16] != 0);
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 24));
            gm_l2 = t19;
            void * t20 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t21;
            GM_ST(void *, (uint8_t *)&t21, (void *)(gm_s9es2tos1bhfp));
            GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(4));
            gm_b16_8 t22 = gm_l2;
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_tvul7d1mdc2eq t24;
            gm_f_dump_items_atcioo9((void *)&t24, (void *)NULL, cx, NULL, t21, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t25 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t20, &t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sgmcjv273u32m));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(10));
        gm_trqfvmjtt4sij t27 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t26, &t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_when_items_16tgm3i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_when_items_16tgm3i F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l2; /* e */
    GM_STACK_CHECK(&F, 385u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t4;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t4;
    }
    {
        void * t5 = (void *)((uint8_t *)&F.l1);
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        gm_tvul7d1mdc2eq t8;
        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t8, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t9 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t5, &t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sofbtko7t8taa));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(4));
        void * t12 = gm_l0;
        gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 8));
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
        gm_tvul7d1mdc2eq t15;
        gm_f_dump_items_atcioo9_sso7d0d((void *)&t15, (void *)NULL, cx, NULL, t11, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t16 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t10, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t17 = gm_l0;
            uint8_t t18 = (uint8_t)(((((uint8_t *)t17) + 24))[16] != 0);
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 24));
            gm_l2 = t19;
            void * t20 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t21;
            GM_ST(void *, (uint8_t *)&t21, (void *)(gm_s9es2tos1bhfp));
            GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(4));
            gm_b16_8 t22 = gm_l2;
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_tvul7d1mdc2eq t24;
            gm_f_dump_items_atcioo9_sso7d0d((void *)&t24, (void *)NULL, cx, NULL, t21, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t25 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t20, &t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sgmcjv273u32m));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(10));
        gm_trqfvmjtt4sij t27 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_bnode_hu9fd4q_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t26, &t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_when_stmt_hdq14ev(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_when_stmt_hdq14ev F;
    void * gm_l0; /* w */
    void * gm_l3; /* inner */
    GM_STACK_CHECK(&F, 439u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t6;
        gm_f_list_ccsq5cl((void *)&t6, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t6;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l1);
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, ((uint8_t *)t8));
        gm_tvul7d1mdc2eq t10;
        gm_f_dump_expr_l3bbdps((void *)&t10, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t11 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t7, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t12 = (void *)((uint8_t *)&F.l1);
        void * t13 = gm_l0;
        void * t14 = (void *)(((uint8_t *)t13) + 8);
        gm_tvul7d1mdc2eq t15;
        gm_f_dump_block_5utjqg0((void *)&t15, (void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t16 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t12, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t17 = gm_l0;
    {
        {
            uint8_t t18 = (uint8_t)(((((uint8_t *)t17) + 48))[48] != 0);
            if (t18) {
                goto gm_lb2;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = (uint8_t)(((((uint8_t *)t17) + 48))[48] != 0);
            if (!t19) {
                goto gm_lb3;
            }
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t17) + 48) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
            if (!t21) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&F.l2), ((((uint8_t *)t17) + 48) + 8), 40);
            }
            {
                void * t22 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s9es2tos1bhfp));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(4));
                void * t24 = (void *)((uint8_t *)&F.l2);
                gm_tvul7d1mdc2eq t25;
                gm_f_dump_block_5utjqg0((void *)&t25, (void *)NULL, cx, NULL, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t26;
                gm_f_node1_gpsjtpc((void *)&t26, (void *)NULL, cx, NULL, t23, &t25);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t27 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t22, &t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t28 = (uint8_t)(((((uint8_t *)t17) + 48))[48] != 0);
            if (!t28) {
                goto gm_lb4;
            }
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t17) + 48) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)1ULL));
            if (!t30) {
                goto gm_lb4;
            }
            void * t31 = GM_LD(void *, ((((uint8_t *)t17) + 48) + 8));
            gm_l3 = t31;
            {
                void * t32 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t33;
                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s9es2tos1bhfp));
                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(4));
                void * t34 = gm_l3;
                gm_tvul7d1mdc2eq t35;
                gm_f_dump_when_stmt_hdq14ev((void *)&t35, (void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t36;
                gm_f_node1_gpsjtpc((void *)&t36, (void *)NULL, cx, NULL, t33, &t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t37 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t32, &t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 327, 5);
    }
gm_lb1:;
    {
        gm_b16_8 t38;
        GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s4dis7c905evg));
        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(9));
        gm_trqfvmjtt4sij t39 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t38, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_dump_when_stmt_hdq14ev_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dump_when_stmt_hdq14ev F;
    void * gm_l0; /* w */
    void * gm_l3; /* inner */
    GM_STACK_CHECK(&F, 439u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t6;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t6, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t6;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l1);
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, ((uint8_t *)t8));
        gm_tvul7d1mdc2eq t10;
        gm_f_dump_expr_l3bbdps_sso7d0d((void *)&t10, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t11 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t7, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t12 = (void *)((uint8_t *)&F.l1);
        void * t13 = gm_l0;
        void * t14 = (void *)(((uint8_t *)t13) + 8);
        gm_tvul7d1mdc2eq t15;
        gm_f_dump_block_5utjqg0_sso7d0d((void *)&t15, (void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t16 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t12, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t17 = gm_l0;
    {
        {
            uint8_t t18 = (uint8_t)(((((uint8_t *)t17) + 48))[48] != 0);
            if (t18) {
                goto gm_lb2;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = (uint8_t)(((((uint8_t *)t17) + 48))[48] != 0);
            if (!t19) {
                goto gm_lb3;
            }
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t17) + 48) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
            if (!t21) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&F.l2), ((((uint8_t *)t17) + 48) + 8), 40);
            }
            {
                void * t22 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s9es2tos1bhfp));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(4));
                void * t24 = (void *)((uint8_t *)&F.l2);
                gm_tvul7d1mdc2eq t25;
                gm_f_dump_block_5utjqg0_sso7d0d((void *)&t25, (void *)NULL, cx, NULL, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t26;
                gm_f_node1_gpsjtpc_sso7d0d((void *)&t26, (void *)NULL, cx, NULL, t23, &t25);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t27 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t22, &t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t28 = (uint8_t)(((((uint8_t *)t17) + 48))[48] != 0);
            if (!t28) {
                goto gm_lb4;
            }
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t17) + 48) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)1ULL));
            if (!t30) {
                goto gm_lb4;
            }
            void * t31 = GM_LD(void *, ((((uint8_t *)t17) + 48) + 8));
            gm_l3 = t31;
            {
                void * t32 = (void *)((uint8_t *)&F.l1);
                gm_b16_8 t33;
                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s9es2tos1bhfp));
                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(4));
                void * t34 = gm_l3;
                gm_tvul7d1mdc2eq t35;
                gm_f_dump_when_stmt_hdq14ev_sso7d0d((void *)&t35, (void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tvul7d1mdc2eq t36;
                gm_f_node1_gpsjtpc_sso7d0d((void *)&t36, (void *)NULL, cx, NULL, t33, &t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t37 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t32, &t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 327, 5);
    }
gm_lb1:;
    {
        gm_b16_8 t38;
        GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s4dis7c905evg));
        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(9));
        gm_trqfvmjtt4sij t39 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_node_dm1r8dn_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t38, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) uint8_t gm_f_fits_mco2o3v(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fits_mco2o3v F;
    void * gm_l0; /* sx */
    void * gm_l1; /* budget */
    gm_b16_8 gm_l2; /* s */
    gm_b16_8 gm_l3; /* items */
    uint8_t gm_l4; /* brk */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_tvul7d1mdc2eq gm_l7; /* item */
    GM_STACK_CHECK(&F, 425u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    void * t12 = gm_l0;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)0ULL));
            if (!t14) {
                goto gm_lb2;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 8));
            gm_l2 = t15;
            void * t16 = gm_l1;
            void * t17 = gm_l1;
            int64_t t18 = GM_LD(int64_t, ((uint8_t *)t17));
            gm_b16_8 t19 = gm_l2;
            uint64_t t20 = gm_f_char_count_76unqru(t19);
            if (!((uint64_t)(t20) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srck6bk8q21r07v, 65, 20);
            int64_t t21 = (int64_t)t20;
            int64_t r22; bool o23 = __builtin_sub_overflow(t18, t21, &r22);
            if (o23) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 65, 9);
            int64_t t24 = r22;
            GM_ST(int64_t, ((uint8_t *)t16), t24);
            void * t25 = gm_l1;
            int64_t t26 = GM_LD(int64_t, ((uint8_t *)t25));
            uint8_t t27 = (t26 >= ((int64_t)0LL));
            gm_l8 = t27;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
            if (!t29) {
                goto gm_lb3;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 8));
            gm_l3 = t30;
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 16));
            gm_l4 = t31;
            {
                {
                    uint8_t t32 = gm_l4;
                    if (!t32) {
                        goto gm_lb5;
                    }
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t34 = (t33 > ((uint64_t)1ULL));
                    if (!t34) {
                        goto gm_lb5;
                    }
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb5:;
            }
gm_lb4:;
            void * t35 = gm_l1;
            void * t36 = gm_l1;
            int64_t t37 = GM_LD(int64_t, ((uint8_t *)t36));
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t39 = (t38 > ((uint64_t)1ULL) ? t38 : ((uint64_t)1ULL));
            if (!((uint64_t)(t39) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srck6bk8q21r07v, 70, 24);
            int64_t t40 = (int64_t)t39;
            int64_t r41; bool o42 = __builtin_add_overflow(((int64_t)2LL), t40, &r41);
            if (o42) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 70, 20);
            int64_t t43 = r41;
            int64_t r44; bool o45 = __builtin_sub_overflow(t43, ((int64_t)1LL), &r44);
            if (o45) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 70, 20);
            int64_t t46 = r44;
            int64_t r47; bool o48 = __builtin_sub_overflow(t37, t46, &r47);
            if (o48) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 70, 9);
            int64_t t49 = r47;
            GM_ST(int64_t, ((uint8_t *)t35), t49);
            void * t50 = gm_l1;
            int64_t t51 = GM_LD(int64_t, ((uint8_t *)t50));
            uint8_t t52 = (t51 < ((int64_t)0LL));
            if (t52) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            gm_b16_8 t53 = gm_l3;
            gm_l5 = t53;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t54 = gm_l6;
                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t56 = (t54 < t55);
                    if (!t56) {
                        goto gm_lb6;
                    }
                    {
                        void * t57 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t59 = gm_l6;
                        {
                            {
                                memmove(((uint8_t *)&gm_l7), (((uint8_t *)t57) + (uintptr_t)t59 * 32), 32);
                                void * t60 = (void *)((uint8_t *)&gm_l7);
                                void * t61 = gm_l1;
                                uint8_t t62 = gm_f_fits_mco2o3v(t60, t61);
                                uint8_t t63 = (uint8_t)!t62;
                                if (t63) {
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 72, 9);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t64 = gm_l6;
                    uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t65;
                }
            }
gm_lb6:;
            gm_l8 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 63, 54);
    }
gm_lb1:;
    uint8_t t66 = gm_l8;
    F.ret = t66;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_flat_hstd39j(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_flat_hstd39j F;
    void * gm_l0; /* sx */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* s */
    gm_b16_8 gm_l3; /* items */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_tvul7d1mdc2eq gm_l7; /* item */
    GM_STACK_CHECK(&F, 406u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_toho9hmgj287v gm_l8;
    void * t10 = gm_l0;
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)0ULL));
            if (!t12) {
                goto gm_lb2;
            }
            gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 8));
            gm_l2 = t13;
            void * t14 = gm_l1;
            gm_b16_8 t15 = gm_l2;
            gm_b0_1 t16 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t14, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t10) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)1ULL));
            if (!t18) {
                goto gm_lb3;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 8));
            gm_l3 = t19;
            void * t20 = gm_l1;
            gm_b0_1 t21 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t20, ((uint8_t)40ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t22 = gm_l3;
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_l4 = t23;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t24 = gm_l5;
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t26 = (t24 < t25);
                    if (!t26) {
                        goto gm_lb4;
                    }
                    {
                        {
                            uint64_t t27 = gm_l5;
                            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t30 = gm_l5;
                            gm_tvul7d1mdc2eq t31 = GM_LD(gm_tvul7d1mdc2eq, (((uint8_t *)t28) + (uintptr_t)t30 * 32));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l8 + 0), t27);
                            GM_ST(gm_tvul7d1mdc2eq, ((uint8_t *)&gm_l8 + 8), t31);
                        }
                        {
                            {
                                uint64_t t32 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                                gm_l6 = t32;
                                memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l8) + 8), 32);
                                uint64_t t33 = gm_l6;
                                uint8_t t34 = (t33 > ((uint64_t)0ULL));
                                if (t34) {
                                    void * t35 = gm_l1;
                                    gm_b0_1 t36 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t35, ((uint8_t)32ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t37 = (void *)((uint8_t *)&gm_l7);
                                void * t38 = gm_l1;
                                gm_b0_1 t39 = gm_f_flat_hstd39j((void *)NULL, cx, NULL, t37, t38);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 84, 13);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t40 = gm_l5;
                    uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t41;
                }
            }
gm_lb4:;
            void * t42 = gm_l1;
            gm_b0_1 t43 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t42, ((uint8_t)41ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 80, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_flat_hstd39j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_flat_hstd39j F;
    void * gm_l0; /* sx */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* s */
    gm_b16_8 gm_l3; /* items */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_tvul7d1mdc2eq gm_l7; /* item */
    GM_STACK_CHECK(&F, 406u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_toho9hmgj287v gm_l8;
    void * t10 = gm_l0;
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)0ULL));
            if (!t12) {
                goto gm_lb2;
            }
            gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 8));
            gm_l2 = t13;
            void * t14 = gm_l1;
            gm_b16_8 t15 = gm_l2;
            gm_b0_1 t16 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t14, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t10) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)1ULL));
            if (!t18) {
                goto gm_lb3;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 8));
            gm_l3 = t19;
            void * t20 = gm_l1;
            gm_b0_1 t21 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t20, ((uint8_t)40ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t22 = gm_l3;
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_l4 = t23;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t24 = gm_l5;
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t26 = (t24 < t25);
                    if (!t26) {
                        goto gm_lb4;
                    }
                    {
                        {
                            uint64_t t27 = gm_l5;
                            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t30 = gm_l5;
                            gm_tvul7d1mdc2eq t31 = GM_LD(gm_tvul7d1mdc2eq, (((uint8_t *)t28) + (uintptr_t)t30 * 32));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l8 + 0), t27);
                            GM_ST(gm_tvul7d1mdc2eq, ((uint8_t *)&gm_l8 + 8), t31);
                        }
                        {
                            {
                                uint64_t t32 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                                gm_l6 = t32;
                                memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l8) + 8), 32);
                                uint64_t t33 = gm_l6;
                                uint8_t t34 = (t33 > ((uint64_t)0ULL));
                                if (t34) {
                                    void * t35 = gm_l1;
                                    gm_b0_1 t36 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t35, ((uint8_t)32ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t37 = (void *)((uint8_t *)&gm_l7);
                                void * t38 = gm_l1;
                                gm_b0_1 t39 = gm_f_flat_hstd39j_sso7d0d((void *)NULL, cx, NULL, t37, t38);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 84, 13);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t40 = gm_l5;
                    uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t41;
                }
            }
gm_lb4:;
            void * t42 = gm_l1;
            gm_b0_1 t43 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t42, ((uint8_t)41ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 80, 5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_float_suffix_7g3bh9c(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_float_suffix_7g3bh9c F;
    gm_t9qkh0rsooc8d gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 119u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_shnig5tqtdedi));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(3));
            gm_l1 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb3;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sm9e81djuncnu));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(3));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)2ULL));
            if (!t13) {
                goto gm_lb4;
            }
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sqqajgod2bb4o));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(3));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 149, 56);
    }
gm_lb1:;
    gm_b16_8 t15 = gm_l1;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_ident_sx_kd0v352(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_tvul7d1mdc2eq gm_f_ident_sx_kd0v352_c(gm_t08olq97rscn3 a0) { gm_tvul7d1mdc2eq gm_r; gm_f_ident_sx_kd0v352(&gm_r, &a0); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_make_list_cicccjr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, uint8_t a2) {
    struct gm_fr_make_list_cicccjr F;
    gm_b16_8 gm_l0; /* head */
    uint8_t gm_l2; /* brk */
    GM_STACK_CHECK(&F, 194u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ccsq5cl((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t4 = gm_l0;
        gm_tvul7d1mdc2eq t5;
        GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t5 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t5 + 8), t4);
        gm_b0_1 t6 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t3, &t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t7 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    gm_b0_1 t10 = gm_f_extend_i72a9oi((void *)NULL, cx, NULL, t7, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        uint8_t t12 = gm_l2;
        gm_th2lqbo77pvsc t13;
        GM_ST(uint8_t, (uint8_t *)&t13 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t13 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t13 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t11);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 16), t12);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)1ULL));
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t13);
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
inline __attribute__((aligned(4))) void gm_f_make_list_cicccjr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, uint8_t a2) {
    struct gm_fr_make_list_cicccjr F;
    gm_b16_8 gm_l0; /* head */
    uint8_t gm_l2; /* brk */
    GM_STACK_CHECK(&F, 194u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t4 = gm_l0;
        gm_tvul7d1mdc2eq t5;
        GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t5 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t5 + 8), t4);
        gm_b0_1 t6 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t3, &t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t7 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    gm_b0_1 t10 = gm_f_extend_i72a9oi_sso7d0d((void *)NULL, cx, NULL, t7, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        uint8_t t12 = gm_l2;
        gm_th2lqbo77pvsc t13;
        GM_ST(uint8_t, (uint8_t *)&t13 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t13 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t13 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t11);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 16), t12);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 0), ((uint8_t)1ULL));
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_tvul7d1mdc2eq *)gm_out) + 8), t13);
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
extern __attribute__((aligned(4))) void gm_f_node1_gpsjtpc(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_node1_gpsjtpc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_node2_b4qpqat(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, const void * a2) {
    struct gm_fr_node2_b4qpqat F;
    gm_b16_8 gm_l0; /* head */
    gm_tvul7d1mdc2eq gm_l1; /* x */
    gm_tvul7d1mdc2eq gm_l2; /* y */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    memcpy(&gm_l2, a2, sizeof gm_l2);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ccsq5cl((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l3);
        gm_b0_1 t4 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t3, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = (void *)((uint8_t *)&F.l3);
        gm_b0_1 t6 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t5, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t7 = gm_l0;
        gm_trqfvmjtt4sij t8 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_f_node_dm1r8dn((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t7, &t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_node2_b4qpqat_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, const void * a2) {
    struct gm_fr_node2_b4qpqat F;
    gm_b16_8 gm_l0; /* head */
    gm_tvul7d1mdc2eq gm_l1; /* x */
    gm_tvul7d1mdc2eq gm_l2; /* y */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    memcpy(&gm_l2, a2, sizeof gm_l2);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ccsq5cl_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l3);
        gm_b0_1 t4 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = (void *)((uint8_t *)&F.l3);
        gm_b0_1 t6 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t5, &(*(gm_tvul7d1mdc2eq *)((uint8_t *)&gm_l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t7 = gm_l0;
        gm_trqfvmjtt4sij t8 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_f_node_dm1r8dn_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t7, &t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
extern __attribute__((aligned(4))) void gm_f_node_dm1r8dn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_node_dm1r8dn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_attrs_a5l439c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_attrs_a5l439c F;
    void * gm_l0; /* v */
    gm_b16_8 gm_l1; /* attrs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t7 = gm_l1;
    gm_l2 = t7;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l3;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t13 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t11) + (uintptr_t)t13 * 72), 72);
                        }
                        {
                            void * t14 = gm_l0;
                            void * t15 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t16;
                            gm_f_dump_attr_qdd7k06((void *)&t16, (void *)NULL, cx, NULL, t15);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t17 = gm_f_push_mjiecfq((void *)NULL, cx, NULL, t14, &t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 188, 5);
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_attrs_a5l439c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_attrs_a5l439c F;
    void * gm_l0; /* v */
    gm_b16_8 gm_l1; /* attrs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t7 = gm_l1;
    gm_l2 = t7;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l3;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t13 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t11) + (uintptr_t)t13 * 72), 72);
                        }
                        {
                            void * t14 = gm_l0;
                            void * t15 = (void *)((uint8_t *)&F.l4);
                            gm_tvul7d1mdc2eq t16;
                            gm_f_dump_attr_qdd7k06_sso7d0d((void *)&t16, (void *)NULL, cx, NULL, t15);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t17 = gm_f_push_mjiecfq_sso7d0d((void *)NULL, cx, NULL, t14, &t16);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 188, 5);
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_render_7k3fqtk(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, void * a2) {
    struct gm_fr_render_7k3fqtk F;
    void * gm_l0; /* sx */
    int64_t gm_l1; /* indent */
    void * gm_l2; /* out */
    int64_t gm_l3; /* budget */
    gm_b16_8 gm_l4; /* items */
    uint8_t gm_l5; /* brk */
    int64_t gm_l6; /* col */
    uint8_t gm_l7; /* inline */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    gm_tvul7d1mdc2eq gm_l11; /* item */
    int64_t gm_l12; /* room */
    int64_t gm_l14; /* <tmp> */
    int64_t gm_l15; /* <tmp> */
    GM_STACK_CHECK(&F, 784u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_toho9hmgj287v gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    int64_t t17 = gm_l1;
    int64_t r18; bool o19 = __builtin_sub_overflow(((int64_t)92LL), t17, &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 94, 15);
    int64_t t20 = r18;
    gm_l3 = t20;
    void * t21 = gm_l0;
    void * t22 = (void *)((uint8_t *)&gm_l3);
    uint8_t t23 = gm_f_fits_mco2o3v(t21, t22);
    if (t23) {
        void * t24 = gm_l0;
        void * t25 = gm_l2;
        gm_b0_1 t26 = gm_f_flat_hstd39j((void *)NULL, cx, NULL, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            void * t27 = gm_l0;
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
            if (!t29) {
                goto gm_lb2;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 8));
            gm_l4 = t30;
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 16));
            gm_l5 = t31;
            void * t32 = gm_l2;
            gm_b0_1 t33 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t32, ((uint8_t)40ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            int64_t t34 = gm_l1;
            int64_t r35; bool o36 = __builtin_add_overflow(t34, ((int64_t)1LL), &r35);
            if (o36) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 103, 12);
            int64_t t37 = r35;
            gm_l6 = t37;
            gm_l7 = ((uint8_t)1);
            gm_b16_8 t38 = gm_l4;
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
            gm_l8 = t39;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t40 = gm_l9;
                    uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t42 = (t40 < t41);
                    if (!t42) {
                        goto gm_lb3;
                    }
                    {
                        {
                            uint64_t t43 = gm_l9;
                            void * t44 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t46 = gm_l9;
                            gm_tvul7d1mdc2eq t47 = GM_LD(gm_tvul7d1mdc2eq, (((uint8_t *)t44) + (uintptr_t)t46 * 32));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l16 + 0), t43);
                            GM_ST(gm_tvul7d1mdc2eq, ((uint8_t *)&gm_l16 + 8), t47);
                        }
                        {
                            {
                                uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                                gm_l10 = t48;
                                memmove(((uint8_t *)&gm_l11), (((uint8_t *)&gm_l16) + 8), 32);
                                uint8_t t49 = gm_l7;
                                if (t49) {
                                    int64_t t50 = gm_l6;
                                    int64_t r51; bool o52 = __builtin_sub_overflow(((int64_t)92LL), t50, &r51);
                                    if (o52) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 107, 21);
                                    int64_t t53 = r51;
                                    int64_t r54; bool o55 = __builtin_sub_overflow(t53, ((int64_t)1LL), &r54);
                                    if (o55) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 107, 21);
                                    int64_t t56 = r54;
                                    gm_l12 = t56;
                                    {
                                        {
                                            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                                            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                                            if (!t58) {
                                                goto gm_lb9;
                                            }
                                            gm_l18 = ((uint8_t)1);
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        {
                                            gm_l18 = ((uint8_t)0);
                                            goto gm_lb8;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 108, 16);
                                    }
gm_lb8:;
                                    uint8_t t59 = gm_l18;
                                    if (t59) {
                                        gm_l17 = ((uint8_t)1);
                                    } else {
                                        uint8_t t60 = gm_l5;
                                        uint8_t t61 = (uint8_t)!t60;
                                        if (t61) {
                                            uint64_t t62 = gm_l10;
                                            uint8_t t63 = (t62 > ((uint64_t)0ULL));
                                            gm_l20 = t63;
                                        } else {
                                            gm_l20 = ((uint8_t)0);
                                        }
                                        uint8_t t64 = gm_l20;
                                        if (t64) {
                                            void * t65 = (void *)((uint8_t *)&gm_l11);
                                            void * t66 = (void *)((uint8_t *)&gm_l12);
                                            uint8_t t67 = gm_f_fits_mco2o3v(t65, t66);
                                            gm_l19 = t67;
                                        } else {
                                            gm_l19 = ((uint8_t)0);
                                        }
                                        uint8_t t68 = gm_l19;
                                        gm_l17 = t68;
                                    }
                                    uint8_t t69 = gm_l17;
                                    if (t69) {
                                        gm_trqfvmjtt4sij t70;
                                        gm_f_list_uvfu1k1((void *)&t70, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l13 = t70;
                                        void * t71 = (void *)((uint8_t *)&gm_l11);
                                        void * t72 = (void *)((uint8_t *)&F.l13);
                                        gm_b0_1 t73 = gm_f_flat_hstd39j((void *)NULL, cx, NULL, t71, t72);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint64_t t74 = gm_l10;
                                        uint8_t t75 = (t74 > ((uint64_t)0ULL));
                                        if (t75) {
                                            void * t76 = gm_l2;
                                            gm_b0_1 t77 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t76, ((uint8_t)32ULL));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            int64_t t78 = gm_l6;
                                            int64_t r79; bool o80 = __builtin_add_overflow(t78, ((int64_t)1LL), &r79);
                                            if (o80) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 113, 21);
                                            int64_t t81 = r79;
                                            gm_l6 = t81;
                                        }
                                        int64_t t82 = gm_l6;
                                        gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
                                        uint64_t t85 = gm_f_char_count_76unqru(t84);
                                        if (!((uint64_t)(t85) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srck6bk8q21r07v, 115, 24);
                                        int64_t t86 = (int64_t)t85;
                                        int64_t r87; bool o88 = __builtin_add_overflow(t82, t86, &r87);
                                        if (o88) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 115, 17);
                                        int64_t t89 = r87;
                                        gm_l6 = t89;
                                        void * t90 = gm_l2;
                                        gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                        gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&t91));
                                        gm_b0_1 t93 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t90, t92);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb5;
                                    }
                                    gm_l7 = ((uint8_t)0);
                                }
                                void * t94 = gm_l2;
                                gm_b0_1 t95 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t94, ((uint8_t)10ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l15 = ((int64_t)0LL);
                                int64_t t96 = gm_l1;
                                int64_t r97; bool o98 = __builtin_add_overflow(t96, ((int64_t)2LL), &r97);
                                if (o98) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 122, 21);
                                int64_t t99 = r97;
                                gm_l14 = t99;
                                {
                                    for (;;) {
                                        int64_t t100 = gm_l15;
                                        int64_t t101 = gm_l14;
                                        uint8_t t102 = (t100 < t101);
                                        if (!t102) {
                                            goto gm_lb11;
                                        }
                                        {
                                            {
                                                {
                                                    void * t103 = gm_l2;
                                                    gm_b0_1 t104 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t103, ((uint8_t)32ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 122, 9);
                                            }
gm_lb14:;
                                        }
gm_lb13:;
                                        int64_t t105 = gm_l15;
                                        int64_t t106 = (int64_t)((uint64_t)t105 + (uint64_t)((int64_t)1LL));
                                        gm_l15 = t106;
                                    }
                                }
gm_lb11:;
                                void * t107 = (void *)((uint8_t *)&gm_l11);
                                int64_t t108 = gm_l1;
                                int64_t r109; bool o110 = __builtin_add_overflow(t108, ((int64_t)2LL), &r109);
                                if (o110) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 123, 23);
                                int64_t t111 = r109;
                                void * t112 = gm_l2;
                                gm_b0_1 t113 = gm_f_render_7k3fqtk((void *)NULL, cx, NULL, t107, t111, t112);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 105, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t114 = gm_l9;
                    uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t115;
                }
            }
gm_lb3:;
            void * t116 = gm_l2;
            gm_b0_1 t117 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t116, ((uint8_t)41ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_render_7k3fqtk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1, void * a2) {
    struct gm_fr_render_7k3fqtk F;
    void * gm_l0; /* sx */
    int64_t gm_l1; /* indent */
    void * gm_l2; /* out */
    int64_t gm_l3; /* budget */
    gm_b16_8 gm_l4; /* items */
    uint8_t gm_l5; /* brk */
    int64_t gm_l6; /* col */
    uint8_t gm_l7; /* inline */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    gm_tvul7d1mdc2eq gm_l11; /* item */
    int64_t gm_l12; /* room */
    int64_t gm_l14; /* <tmp> */
    int64_t gm_l15; /* <tmp> */
    GM_STACK_CHECK(&F, 784u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_toho9hmgj287v gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    int64_t t17 = gm_l1;
    int64_t r18; bool o19 = __builtin_sub_overflow(((int64_t)92LL), t17, &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 94, 15);
    int64_t t20 = r18;
    gm_l3 = t20;
    void * t21 = gm_l0;
    void * t22 = (void *)((uint8_t *)&gm_l3);
    uint8_t t23 = gm_f_fits_mco2o3v(t21, t22);
    if (t23) {
        void * t24 = gm_l0;
        void * t25 = gm_l2;
        gm_b0_1 t26 = gm_f_flat_hstd39j_sso7d0d((void *)NULL, cx, NULL, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            void * t27 = gm_l0;
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
            if (!t29) {
                goto gm_lb2;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 8));
            gm_l4 = t30;
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 16));
            gm_l5 = t31;
            void * t32 = gm_l2;
            gm_b0_1 t33 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t32, ((uint8_t)40ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            int64_t t34 = gm_l1;
            int64_t r35; bool o36 = __builtin_add_overflow(t34, ((int64_t)1LL), &r35);
            if (o36) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 103, 12);
            int64_t t37 = r35;
            gm_l6 = t37;
            gm_l7 = ((uint8_t)1);
            gm_b16_8 t38 = gm_l4;
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
            gm_l8 = t39;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t40 = gm_l9;
                    uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t42 = (t40 < t41);
                    if (!t42) {
                        goto gm_lb3;
                    }
                    {
                        {
                            uint64_t t43 = gm_l9;
                            void * t44 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t46 = gm_l9;
                            gm_tvul7d1mdc2eq t47 = GM_LD(gm_tvul7d1mdc2eq, (((uint8_t *)t44) + (uintptr_t)t46 * 32));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l16 + 0), t43);
                            GM_ST(gm_tvul7d1mdc2eq, ((uint8_t *)&gm_l16 + 8), t47);
                        }
                        {
                            {
                                uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                                gm_l10 = t48;
                                memmove(((uint8_t *)&gm_l11), (((uint8_t *)&gm_l16) + 8), 32);
                                uint8_t t49 = gm_l7;
                                if (t49) {
                                    int64_t t50 = gm_l6;
                                    int64_t r51; bool o52 = __builtin_sub_overflow(((int64_t)92LL), t50, &r51);
                                    if (o52) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 107, 21);
                                    int64_t t53 = r51;
                                    int64_t r54; bool o55 = __builtin_sub_overflow(t53, ((int64_t)1LL), &r54);
                                    if (o55) gm_trap("integer overflow in `-`", gm_srck6bk8q21r07v, 107, 21);
                                    int64_t t56 = r54;
                                    gm_l12 = t56;
                                    {
                                        {
                                            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                                            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                                            if (!t58) {
                                                goto gm_lb9;
                                            }
                                            gm_l18 = ((uint8_t)1);
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        {
                                            gm_l18 = ((uint8_t)0);
                                            goto gm_lb8;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 108, 16);
                                    }
gm_lb8:;
                                    uint8_t t59 = gm_l18;
                                    if (t59) {
                                        gm_l17 = ((uint8_t)1);
                                    } else {
                                        uint8_t t60 = gm_l5;
                                        uint8_t t61 = (uint8_t)!t60;
                                        if (t61) {
                                            uint64_t t62 = gm_l10;
                                            uint8_t t63 = (t62 > ((uint64_t)0ULL));
                                            gm_l20 = t63;
                                        } else {
                                            gm_l20 = ((uint8_t)0);
                                        }
                                        uint8_t t64 = gm_l20;
                                        if (t64) {
                                            void * t65 = (void *)((uint8_t *)&gm_l11);
                                            void * t66 = (void *)((uint8_t *)&gm_l12);
                                            uint8_t t67 = gm_f_fits_mco2o3v(t65, t66);
                                            gm_l19 = t67;
                                        } else {
                                            gm_l19 = ((uint8_t)0);
                                        }
                                        uint8_t t68 = gm_l19;
                                        gm_l17 = t68;
                                    }
                                    uint8_t t69 = gm_l17;
                                    if (t69) {
                                        gm_trqfvmjtt4sij t70;
                                        gm_f_list_uvfu1k1_sso7d0d((void *)&t70, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l13 = t70;
                                        void * t71 = (void *)((uint8_t *)&gm_l11);
                                        void * t72 = (void *)((uint8_t *)&F.l13);
                                        gm_b0_1 t73 = gm_f_flat_hstd39j_sso7d0d((void *)NULL, cx, NULL, t71, t72);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint64_t t74 = gm_l10;
                                        uint8_t t75 = (t74 > ((uint64_t)0ULL));
                                        if (t75) {
                                            void * t76 = gm_l2;
                                            gm_b0_1 t77 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t76, ((uint8_t)32ULL));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            int64_t t78 = gm_l6;
                                            int64_t r79; bool o80 = __builtin_add_overflow(t78, ((int64_t)1LL), &r79);
                                            if (o80) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 113, 21);
                                            int64_t t81 = r79;
                                            gm_l6 = t81;
                                        }
                                        int64_t t82 = gm_l6;
                                        gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
                                        uint64_t t85 = gm_f_char_count_76unqru(t84);
                                        if (!((uint64_t)(t85) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srck6bk8q21r07v, 115, 24);
                                        int64_t t86 = (int64_t)t85;
                                        int64_t r87; bool o88 = __builtin_add_overflow(t82, t86, &r87);
                                        if (o88) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 115, 17);
                                        int64_t t89 = r87;
                                        gm_l6 = t89;
                                        void * t90 = gm_l2;
                                        gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                        gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&t91));
                                        gm_b0_1 t93 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t90, t92);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb5;
                                    }
                                    gm_l7 = ((uint8_t)0);
                                }
                                void * t94 = gm_l2;
                                gm_b0_1 t95 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t94, ((uint8_t)10ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l15 = ((int64_t)0LL);
                                int64_t t96 = gm_l1;
                                int64_t r97; bool o98 = __builtin_add_overflow(t96, ((int64_t)2LL), &r97);
                                if (o98) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 122, 21);
                                int64_t t99 = r97;
                                gm_l14 = t99;
                                {
                                    for (;;) {
                                        int64_t t100 = gm_l15;
                                        int64_t t101 = gm_l14;
                                        uint8_t t102 = (t100 < t101);
                                        if (!t102) {
                                            goto gm_lb11;
                                        }
                                        {
                                            {
                                                {
                                                    void * t103 = gm_l2;
                                                    gm_b0_1 t104 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t103, ((uint8_t)32ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                                gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 122, 9);
                                            }
gm_lb14:;
                                        }
gm_lb13:;
                                        int64_t t105 = gm_l15;
                                        int64_t t106 = (int64_t)((uint64_t)t105 + (uint64_t)((int64_t)1LL));
                                        gm_l15 = t106;
                                    }
                                }
gm_lb11:;
                                void * t107 = (void *)((uint8_t *)&gm_l11);
                                int64_t t108 = gm_l1;
                                int64_t r109; bool o110 = __builtin_add_overflow(t108, ((int64_t)2LL), &r109);
                                if (o110) gm_trap("integer overflow in `+`", gm_srck6bk8q21r07v, 123, 23);
                                int64_t t111 = r109;
                                void * t112 = gm_l2;
                                gm_b0_1 t113 = gm_f_render_7k3fqtk_sso7d0d((void *)NULL, cx, NULL, t107, t111, t112);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 105, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t114 = gm_l9;
                    uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t115;
                }
            }
gm_lb3:;
            void * t116 = gm_l2;
            gm_b0_1 t117 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t116, ((uint8_t)41ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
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
inline __attribute__((aligned(4))) void gm_f_str_lit_a2k13t3(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_str_lit_a2k13t3 F;
    gm_tibupt4dmcqai gm_l0; /* s */
    gm_b16_8 gm_l1; /* head */
    GM_STACK_CHECK(&F, 174u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&gm_l0, a0, sizeof gm_l0);
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)&gm_l0) + 16) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_s6pilvbjelm5p));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(3));
            gm_l1 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, ((((uint8_t *)&gm_l0) + 16) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb3;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sltau19rt9o73));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(7));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)&gm_l0) + 16) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)2ULL));
            if (!t13) {
                goto gm_lb4;
            }
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_squ5nrnqo0b0l));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(5));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 141, 13);
    }
gm_lb1:;
    {
        gm_b16_8 t15 = gm_l1;
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l0));
        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
        gm_tvul7d1mdc2eq t18;
        gm_f_atom_of_bytes_dj32elq((void *)&t18, (void *)NULL, cx, NULL, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_node1_gpsjtpc((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t15, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_str_lit_a2k13t3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_str_lit_a2k13t3 F;
    gm_tibupt4dmcqai gm_l0; /* s */
    gm_b16_8 gm_l1; /* head */
    GM_STACK_CHECK(&F, 174u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&gm_l0, a0, sizeof gm_l0);
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)&gm_l0) + 16) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_s6pilvbjelm5p));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(3));
            gm_l1 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, ((((uint8_t *)&gm_l0) + 16) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb3;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sltau19rt9o73));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(7));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)&gm_l0) + 16) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)2ULL));
            if (!t13) {
                goto gm_lb4;
            }
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_squ5nrnqo0b0l));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(5));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 141, 13);
    }
gm_lb1:;
    {
        gm_b16_8 t15 = gm_l1;
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l0));
        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
        gm_tvul7d1mdc2eq t18;
        gm_f_atom_of_bytes_dj32elq_sso7d0d((void *)&t18, (void *)NULL, cx, NULL, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_node1_gpsjtpc_sso7d0d((void *)&(*(gm_tvul7d1mdc2eq *)gm_out), (void *)NULL, cx, NULL, t15, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unop_name_j99tcv9(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unop_name_j99tcv9 F;
    gm_t9qkh0rsooc8d gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 173u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_seb76g152eseg));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(3));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)1ULL));
            if (!t13) {
                goto gm_lb3;
            }
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sgs4qi36v3o5v));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(7));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)2ULL));
            if (!t16) {
                goto gm_lb4;
            }
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sukutl224cgkm));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(7));
            gm_l1 = t17;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)3ULL));
            if (!t19) {
                goto gm_lb5;
            }
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sn581p3lbgrjg));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(8));
            gm_l1 = t20;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)4ULL));
            if (!t22) {
                goto gm_lb6;
            }
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s4fd35uidvgkn));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(3));
            gm_l1 = t23;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)5ULL));
            if (!t25) {
                goto gm_lb7;
            }
            gm_b16_8 t26;
            GM_ST(void *, (uint8_t *)&t26, (void *)(gm_scvhpklutvpjg));
            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(3));
            gm_l1 = t26;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 162, 40);
    }
gm_lb1:;
    gm_b16_8 t27 = gm_l1;
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_visibility_u2ipb12(void *gm_out, gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_visibility_u2ipb12 F;
    gm_t9qkh0rsooc8d gm_l0; /* vis */
    GM_STACK_CHECK_SHALLOW(&F, 63u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l1;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            memset(&gm_l1, 0, sizeof gm_l1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)1ULL));
            if (!t9) {
                goto gm_lb3;
            }
            gm_b16_8 t10;
            GM_ST(void *, (uint8_t *)&t10, (void *)(gm_shofa8pdml9fb));
            GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(12));
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l1), t10);
            ((uint8_t *)&gm_l1)[16] = 1;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)2ULL));
            if (!t12) {
                goto gm_lb4;
            }
            gm_b16_8 t13;
            GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sjqs7q3ostqbm));
            GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(3));
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l1), t13);
            ((uint8_t *)&gm_l1)[16] = 1;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srck6bk8q21r07v, 194, 49);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l1), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_visibility_u2ipb12_c(gm_t9qkh0rsooc8d a0) { gm_th2lqbo77pvsc gm_r; gm_f_visibility_u2ipb12(&gm_r, a0); return gm_r; }
