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
typedef struct gm_cs2lqoac0a5ng4 { _Bool f0; uint32_t f1; uint64_t f2; } gm_cs2lqoac0a5ng4;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { unsigned __int128 f0; unsigned __int128 f1; } gm_t793vlgpa3b88;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint64_t f2; } gm_tuglhjjmj2g58;
_Static_assert(sizeof(gm_cs2lqoac0a5ng4) == 16 && _Alignof(gm_cs2lqoac0a5ng4) == 8 && offsetof(gm_cs2lqoac0a5ng4, f0) == 0 && offsetof(gm_cs2lqoac0a5ng4, f1) == 4 && offsetof(gm_cs2lqoac0a5ng4, f2) == 8, "layout of `IntInfo`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tuglhjjmj2g58 v0; uint16_t v1; } f1; } gm_t5v8n6qrn4rh4;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t793vlgpa3b88) == 32 && _Alignof(gm_t793vlgpa3b88) == 16 && offsetof(gm_t793vlgpa3b88, f0) == 0 && offsetof(gm_t793vlgpa3b88, f1) == 16, "layout of `(lo: u128, hi: u128)`");
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint32_t f2; uint8_t pe[4]; } gm_td7tfovebirdn;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; gm_b16_8 f7; } gm_tg1t0c5hkovn5;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint64_t f3; uint64_t f4; } gm_tg23pq9a29gh1;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; } gm_th2d9c7aju8hp;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; } gm_tif3elqk01bdl;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint32_t f3; uint8_t pe[4]; } gm_tj4tbafenpsjm;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t p2[4]; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tp6khiphboddr;
typedef struct { gm_tuglhjjmj2g58 f0; uint8_t f1; uint8_t pe[7]; } gm_tqcc6dmlne11b;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
_Static_assert(sizeof(gm_tuglhjjmj2g58) == 16 && _Alignof(gm_tuglhjjmj2g58) == 8 && offsetof(gm_tuglhjjmj2g58, f0) == 0 && offsetof(gm_tuglhjjmj2g58, f1) == 4 && offsetof(gm_tuglhjjmj2g58, f2) == 8, "layout of `(signed: bool, bits: u32, storage: u64)`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_b16_8 v1; } f1; } gm_t5o0tpv5jka2l;
_Static_assert(sizeof(gm_t5v8n6qrn4rh4) == 24 && _Alignof(gm_t5v8n6qrn4rh4) == 8 && offsetof(gm_t5v8n6qrn4rh4, f0) == 0 && offsetof(gm_t5v8n6qrn4rh4, f1) == 8, "layout of `Repr`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_td7tfovebirdn) == 40 && _Alignof(gm_td7tfovebirdn) == 8 && offsetof(gm_td7tfovebirdn, f0) == 0 && offsetof(gm_td7tfovebirdn, f1) == 16 && offsetof(gm_td7tfovebirdn, f2) == 32, "layout of `([]u8, string, u32)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tg1t0c5hkovn5) == 128 && _Alignof(gm_tg1t0c5hkovn5) == 8 && offsetof(gm_tg1t0c5hkovn5, f0) == 0 && offsetof(gm_tg1t0c5hkovn5, f1) == 16 && offsetof(gm_tg1t0c5hkovn5, f2) == 32 && offsetof(gm_tg1t0c5hkovn5, f3) == 48 && offsetof(gm_tg1t0c5hkovn5, f4) == 64 && offsetof(gm_tg1t0c5hkovn5, f5) == 80 && offsetof(gm_tg1t0c5hkovn5, f6) == 96 && offsetof(gm_tg1t0c5hkovn5, f7) == 112, "layout of `(string, string, string, string, string, string, string, []u8)`");
_Static_assert(sizeof(gm_tg23pq9a29gh1) == 64 && _Alignof(gm_tg23pq9a29gh1) == 8 && offsetof(gm_tg23pq9a29gh1, f0) == 0 && offsetof(gm_tg23pq9a29gh1, f1) == 16 && offsetof(gm_tg23pq9a29gh1, f2) == 32 && offsetof(gm_tg23pq9a29gh1, f3) == 48 && offsetof(gm_tg23pq9a29gh1, f4) == 56, "layout of `(string, string, string, u64, u64)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2d9c7aju8hp) == 112 && _Alignof(gm_th2d9c7aju8hp) == 8 && offsetof(gm_th2d9c7aju8hp, f0) == 0 && offsetof(gm_th2d9c7aju8hp, f1) == 16 && offsetof(gm_th2d9c7aju8hp, f2) == 32 && offsetof(gm_th2d9c7aju8hp, f3) == 48 && offsetof(gm_th2d9c7aju8hp, f4) == 64 && offsetof(gm_th2d9c7aju8hp, f5) == 80 && offsetof(gm_th2d9c7aju8hp, f6) == 96, "layout of `(string, string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_tif3elqk01bdl) == 96 && _Alignof(gm_tif3elqk01bdl) == 8 && offsetof(gm_tif3elqk01bdl, f0) == 0 && offsetof(gm_tif3elqk01bdl, f1) == 16 && offsetof(gm_tif3elqk01bdl, f2) == 32 && offsetof(gm_tif3elqk01bdl, f3) == 48 && offsetof(gm_tif3elqk01bdl, f4) == 64 && offsetof(gm_tif3elqk01bdl, f5) == 80, "layout of `(string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tj4tbafenpsjm) == 56 && _Alignof(gm_tj4tbafenpsjm) == 8 && offsetof(gm_tj4tbafenpsjm, f0) == 0 && offsetof(gm_tj4tbafenpsjm, f1) == 16 && offsetof(gm_tj4tbafenpsjm, f2) == 32 && offsetof(gm_tj4tbafenpsjm, f3) == 48, "layout of `(string, string, string, u32)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tp6khiphboddr) == 72 && _Alignof(gm_tp6khiphboddr) == 8 && offsetof(gm_tp6khiphboddr, f0) == 0 && offsetof(gm_tp6khiphboddr, f1) == 16 && offsetof(gm_tp6khiphboddr, f2) == 24 && offsetof(gm_tp6khiphboddr, f3) == 40 && offsetof(gm_tp6khiphboddr, f4) == 56, "layout of `([]u8, u32, []u8, string, string)`");
_Static_assert(sizeof(gm_tqcc6dmlne11b) == 24 && _Alignof(gm_tqcc6dmlne11b) == 8 && offsetof(gm_tqcc6dmlne11b, f0) == 0 && offsetof(gm_tqcc6dmlne11b, f1) == 16, "layout of `?IntInfo`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t5o0tpv5jka2l) == 40 && _Alignof(gm_t5o0tpv5jka2l) == 8 && offsetof(gm_t5o0tpv5jka2l, f0) == 0 && offsetof(gm_t5o0tpv5jka2l, f1) == 8, "layout of `Unsup!string`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
struct gm_fr_align_of_k6eqqrn {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_align_uu2harl {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_arith_fits_7degt3e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_arith_flavor_e1m6u89 {
    gm_frame h;
    gm_taari1s0m51a7 ret;
};
struct gm_fr_arith_pointee_align_vqoa1mk {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_bits128_jigkui4 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    unsigned __int128 ret;
};
struct gm_fr_copy_pmkg67r {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbci5ospk5nnn l1; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_84b0b46 {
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
struct gm_fr_finish_int_cr0p55i {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_float_from_r6b8fu0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_0p6a28s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_1ck6tsm {
    gm_frame h;
    gm_tj4tbafenpsjm l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_21ahlbb {
    gm_frame h;
    gm_tif3elqk01bdl l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_3vtl3te {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4q9e8cc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5pe4c2v {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_5r372o6 {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_67eb57q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9221qv6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_dlemvkb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e0d41cg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e6ar907 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_eb9vbgb {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_fsfutor {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hb3htfv {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_jagvq3q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kr44ep8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_las1g7o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_loa1toi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mp5vmqe {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_norassj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_o8nngn3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_oe49e3n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_otgiqbn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_q6prg09 {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_sflh0jm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tth3l1d {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_u9gq54a {
    gm_frame h;
    gm_tg23pq9a29gh1 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_uhjjs86 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_v2sfrt0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fresh_5kokjmg {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_from_u128_pgnduj3 {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* z */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_u64_6b0rbab {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_u64_ud13q5v {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_ii_cty_i2b4e03 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_ii_exact_g6a19dp {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_ii_max_gtp5h90 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_ii_min_lku7pdi {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_ii_ucty_b40h5ot {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_int_binary_kp3u7i8 {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_int_info_2tcdf1n {
    gm_frame h;
    gm_tqcc6dmlne11b ret;
};
struct gm_fr_kind_ghvav22 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_line_l6u87p9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_13gk771 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_20g2f9r {
    gm_frame h;
    gm_td7tfovebirdn l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_a8sab3a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_bbhpasi {
    gm_frame h;
    gm_td7tfovebirdn l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_bq6igl9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_calnga5 {
    gm_frame h;
    gm_tif3elqk01bdl l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_dpq84co {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_fdhsfa1 {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_g6msml8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_gh0ah67 {
    gm_frame h;
    gm_tud7oovfvnf43 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_pamii31 {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_qi8elfs {
    gm_frame h;
    gm_tif3elqk01bdl l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_r08knlm {
    gm_frame h;
    gm_th2d9c7aju8hp l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_rb04pc9 {
    gm_frame h;
    gm_tg1t0c5hkovn5 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_rf3vkph {
    gm_frame h;
    gm_tp6khiphboddr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_v6ea1vv {
    gm_frame h;
    gm_tif3elqk01bdl l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_neg_agd5c5k {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_neg_qphmfdv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_normalize_jch381e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_shl_qqecl81 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_show_5qbi623 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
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
struct gm_fr_split_u128_vrmr6en {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* v */
    gm_t793vlgpa3b88 ret;
};
struct gm_fr_sub_njblicf {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_sub_pktm5cr {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_unary_value_0v9h22p {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_unsupported_531q51r {
    gm_frame h;
    gm_t08olq97rscn3 ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_k6eqqrn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_k6eqqrn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_uu2harl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_uu2harl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_arith_fits_7degt3e(void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_arith_fits_7degt3e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_arith_flavor_e1m6u89(gm_ts6oqppjh0ba3 a0);
__attribute__((aligned(4))) uint64_t gm_f_arith_pointee_align_vqoa1mk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint64_t gm_f_arith_pointee_align_vqoa1mk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_binop_symbol_9ijp0eo(gm_ts6oqppjh0ba3 a0);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_finish_int_cr0p55i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tuglhjjmj2g58 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6, gm_b16_8 a7, gm_b16_8 a8, gm_b16_8 a9);
__attribute__((aligned(4))) void gm_f_finish_int_cr0p55i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tuglhjjmj2g58 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6, gm_b16_8 a7, gm_b16_8 a8, gm_b16_8 a9);
__attribute__((aligned(4))) gm_b16_8 gm_f_float_from_r6b8fu0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_float_from_r6b8fu0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0p6a28s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0p6a28s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_15426cv(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_15426cv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1ck6tsm(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1ck6tsm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_21ahlbb(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_21ahlbb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3vtl3te(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3vtl3te_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4q9e8cc(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4q9e8cc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5pe4c2v(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5pe4c2v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5r372o6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5r372o6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_67eb57q(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_67eb57q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6hrn7j8(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6hrn7j8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_8ghesn9(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_8ghesn9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9221qv6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9221qv6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dlemvkb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dlemvkb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e0d41cg(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e0d41cg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e6ar907(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e6ar907_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eb9vbgb(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eb9vbgb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fsfutor(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fsfutor_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hb3htfv(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hb3htfv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ig8f8pl(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ig8f8pl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jagvq3q(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jagvq3q_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_kgp4bin(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_kgp4bin_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kr44ep8(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kr44ep8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_las1g7o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_las1g7o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_loa1toi(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_loa1toi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mervo2q(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mervo2q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mp5vmqe(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mp5vmqe_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_norassj(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_norassj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o8nngn3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o8nngn3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_oe49e3n(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_oe49e3n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_otgiqbn(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_otgiqbn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q6prg09(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q6prg09_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rjuhqv1(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rjuhqv1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sflh0jm(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sflh0jm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tth3l1d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tth3l1d_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u9gq54a(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u9gq54a_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uhjjs86(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uhjjs86_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v2sfrt0(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v2sfrt0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_5kokjmg(void * a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_ii_cty_i2b4e03(gm_cs2lqoac0a5ng4 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_ii_exact_g6a19dp(gm_cs2lqoac0a5ng4 a0);
__attribute__((aligned(4))) void gm_f_ii_max_gtp5h90(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0);
__attribute__((aligned(4))) void gm_f_ii_max_gtp5h90_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0);
__attribute__((aligned(4))) void gm_f_ii_min_lku7pdi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0);
__attribute__((aligned(4))) void gm_f_ii_min_lku7pdi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_ii_ucty_b40h5ot(gm_cs2lqoac0a5ng4 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_indent_line_b3mckqa(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_indent_line_b3mckqa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_int_binary_kp3u7i8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) void gm_f_int_binary_kp3u7i8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) gm_b16_8 gm_f_int_cty_s62af0i(uint8_t a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_int_info_2tcdf1n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_int_info_2tcdf1n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_int_lit_ai37456(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_int_lit_ai37456_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2);
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_13gk771(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_13gk771_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_20g2f9r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_20g2f9r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_2iuqifd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_2iuqifd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_6n9epdm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_6n9epdm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_7afcl2l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_7afcl2l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_8v6p2qr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_8v6p2qr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_a8sab3a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_a8sab3a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ao39327(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ao39327_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bbhpasi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bbhpasi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bq6igl9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bq6igl9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_calnga5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_calnga5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_dpq84co(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_dpq84co_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_evtoou6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_evtoou6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_fa323qa(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_fa323qa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_fdhsfa1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_fdhsfa1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_g6msml8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_g6msml8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_gh0ah67(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_gh0ah67_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_h1g22bh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_h1g22bh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_m9jdfi1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_m9jdfi1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_onigi7o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_onigi7o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_pamii31(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_pamii31_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qi8elfs(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qi8elfs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_qk177qj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_qk177qj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_r08knlm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_r08knlm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rb04pc9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rb04pc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rf3vkph(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rf3vkph_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_slpvrc7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_slpvrc7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_v4quu36(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_v4quu36_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_v6ea1vv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_v6ea1vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_none_v2s8s0l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_none_v2s8s0l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_some_9aqq928(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_some_9aqq928_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_norm_2c73j8u(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_normalize_jch381e(void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_normalize_jch381e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) void gm_f_repr_53quqki(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_repr_53quqki_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_split_u128_vrmr6en(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_src_loc_lrhtj7i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_src_loc_lrhtj7i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uninit_jr39s5u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uninit_jr39s5u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uohsptq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uohsptq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_unary_value_0v9h22p(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_unary_value_0v9h22p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5);
inline __attribute__((aligned(4))) void gm_f_unsupported_531q51r(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_unsupported_531q51r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf(const void * a0);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const uint8_t gm_s02uuedsru1qu[9];
extern const uint8_t gm_s1a1r1qe3ssot[9];
extern const uint8_t gm_s1lomal6al3te[71];
extern const uint8_t gm_s1qml6papvbci[11];
extern const uint8_t gm_s20ub1e2774km[42];
extern const uint8_t gm_s22lkrbtp01c5[23];
extern const uint8_t gm_s25h5btu4ug6a[12];
extern const uint8_t gm_s28ggq4c4bg4u[32];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s2u5mf7vjj6ie[24];
extern const uint8_t gm_s2u5posfkbgnq[2];
extern const uint8_t gm_s4o70d89183c2[4];
extern const uint8_t gm_s619rbci7p06v[20];
extern const uint8_t gm_s6kdg7lm3oo3m[51];
extern const uint8_t gm_s6s96daqmhcs9[2];
extern const uint8_t gm_s8olahjn69at6[21];
extern const uint8_t gm_s946k82tp96q3[46];
extern const uint8_t gm_s9kudvjpckcsm[10];
extern const uint8_t gm_sajhum9b4nr96[2];
extern const uint8_t gm_sakd84ad205ot[4];
extern const uint8_t gm_sal17k00cm1q9[23];
extern const uint8_t gm_saqhrs072atsq[10];
extern const uint8_t gm_sb8b1gf0gtt49[43];
extern const uint8_t gm_sc96am1bplmoh[80];
extern const uint8_t gm_sckj2gedlq7u6[55];
extern const uint8_t gm_sd70ob31745fn[4];
extern const uint8_t gm_sdsb9longvn22[40];
extern const uint8_t gm_seak1jbr9qmd1[9];
extern const uint8_t gm_sfbb5kv3rbn0v[29];
extern const uint8_t gm_sfltedqje18on[9];
extern const uint8_t gm_sggtjelvr2g5r[36];
extern const uint8_t gm_sgkuqlapm8vur[12];
extern const uint8_t gm_shjbutqe8bgfp[49];
extern const uint8_t gm_sht50491g5jgu[31];
extern const uint8_t gm_si62ejtp0vbct[3];
extern const uint8_t gm_sica240oidke0[8];
extern const uint8_t gm_sicgmpca63jln[2];
extern const uint8_t gm_sidk0bupbfuvu[11];
extern const uint8_t gm_sifvl6bvepiob[9];
extern const uint8_t gm_siv1vjr1gaenb[13];
extern const uint8_t gm_sivr8g8c8o0kq[13];
extern const uint8_t gm_sjl0s4joed61f[15];
extern const uint8_t gm_sjr44k79a48mq[4];
extern const uint8_t gm_sjtp8ip8t28uh[7];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_sl9pujidpnv0r[4];
extern const uint8_t gm_sm89ieaqiarhc[54];
extern const uint8_t gm_smerqm8g793l6[2];
extern const uint8_t gm_smgvt83efirng[53];
extern const uint8_t gm_smpmbscbko3gk[4];
extern const uint8_t gm_snqbu1qqmr5lp[4];
extern const uint8_t gm_so43rnba8j5pb[35];
extern const uint8_t gm_sq0pl92g4hdc6[47];
extern const uint8_t gm_sq2es9bij87b7[14];
extern const uint8_t gm_sqk2n9kn6vnik[25];
extern const uint8_t gm_sr1lb1m0kmmrh[46];
extern const char gm_src0gtuh94b1fce[];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src4pc97o88riqc[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcmok80ho8hh01[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srs1vrn2uaams[2];
extern const uint8_t gm_ss2v2ursd8pms[4];
extern const uint8_t gm_ssoik29mo3fp0[53];
extern const uint8_t gm_ssscpugolo2j1[37];
extern const uint8_t gm_svubtddeidu1d[2];
extern const gm_tmpl gm_tpl1f1njss89nj4;
extern const gm_tmpl gm_tpl1irt5kietk82;
extern const gm_tmpl gm_tpl1sdu3l536hkg;
extern const gm_tmpl gm_tpl2r84u6vnc58k;
extern const gm_tmpl gm_tpl3bdcsso3qmi0;
extern const gm_tmpl gm_tpl3t5edr01qp5c;
extern const gm_tmpl gm_tpl52abrhccsn8n;
extern const gm_tmpl gm_tpl570sljg0ivt5;
extern const gm_tmpl gm_tpl5c6n9e2iidjc;
extern const gm_tmpl gm_tpl9iaqf5bbsv8o;
extern const gm_tmpl gm_tpl9j9ok1j4nn18;
extern const gm_tmpl gm_tpl9qg0hlqqke7e;
extern const gm_tmpl gm_tpl9rm8d4b25q2c;
extern const gm_tmpl gm_tplaoelja80vfud;
extern const gm_tmpl gm_tplbdrnrpalngql;
extern const gm_tmpl gm_tplc9tn3pkjdpf4;
extern const gm_tmpl gm_tplchsi5ghu9772;
extern const gm_tmpl gm_tpld9ts015fint3;
extern const gm_tmpl gm_tplda38mm1025ge;
extern const gm_tmpl gm_tplgp08d1iih1si;
extern const gm_tmpl gm_tplgursfbit7uc3;
extern const gm_tmpl gm_tpli4rfoi75onhj;
extern const gm_tmpl gm_tplio7v2odie8p1;
extern const gm_tmpl gm_tplirssmhh6k0ov;
extern const gm_tmpl gm_tplj78420ela1cg;
extern const gm_tmpl gm_tplkkvn546crm4n;
extern const gm_tmpl gm_tplmekan10d5buf;
extern const gm_tmpl gm_tplnd5opdv87prb;
extern const gm_tmpl gm_tplnjctn3dh4uh8;
extern const gm_tmpl gm_tplnm352386bmep;
extern const gm_tmpl gm_tplo66949vs5pfo;
extern const gm_tmpl gm_tplolsc5tfmth66;
extern const gm_tmpl gm_tplp21batijmilu;
extern const gm_tmpl gm_tplplkqcb01ocrd;
extern const gm_tmpl gm_tplpv6nab1nov2l;
extern const gm_tmpl gm_tplqt9e8rihgogv;
extern const gm_tmpl gm_tplrgtnfea81qcj;
extern const gm_tmpl gm_tpls2fio2pf4rdq;
extern const gm_tmpl gm_tpls80s4u4ujepk;
extern const gm_tmpl gm_tplt3knh0ehirt7;
extern const gm_tmpl gm_tpltlq1bga4cgul;
extern const gm_tmpl gm_tplttoavo0o7ugf;
extern const gm_tmpl gm_tplu58b6rd4mq28;
extern const gm_tmpl gm_tplu7gq2cm8aanh;
extern const gm_tmpl gm_tplviqo6u6r0sr3;
extern const gm_tmpl gm_tplvm52cg2hs7v4;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_k6eqqrn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_k6eqqrn F;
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
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_k6eqqrn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_k6eqqrn F;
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
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_uu2harl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_uu2harl F;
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
    uint64_t t5 = gm_f_align_of_k6eqqrn((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_uu2harl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_uu2harl F;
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
    uint64_t t5 = gm_f_align_of_k6eqqrn_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits128_jigkui4 F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    unsigned __int128 t2 = gm_f_wrap_u128_tai5qlf(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_copy_pmkg67r F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbci5ospk5nnn t2;
        gm_f_new_20tfatq((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_set_ikc6iap((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_tbci5ospk5nnn t5 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l1));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t5);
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
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_copy_pmkg67r F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbci5ospk5nnn t2;
        gm_f_new_20tfatq_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_set_ikc6iap_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_tbci5ospk5nnn t5 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l1));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t5);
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
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_bmj0um5 F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_f_deinit_v2ik7pl(t3);
    void * t4 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t4), ((uint8_t)0));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_v2ik7pl F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)8ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_84b0b46 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0p6a28s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_0p6a28s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1qml6papvbci));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbdrnrpalngql), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0p6a28s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_0p6a28s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1qml6papvbci));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbdrnrpalngql), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1ck6tsm(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_1ck6tsm F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_so43rnba8j5pb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(34));
    gm_b16_8 t3 = gm_f_format_mervo2q((void *)NULL, cx, NULL, &(*(gm_tj4tbafenpsjm *)((uint8_t *)a0)), ((void *)&gm_tplolsc5tfmth66), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1ck6tsm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_1ck6tsm F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_so43rnba8j5pb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(34));
    gm_b16_8 t3 = gm_f_format_mervo2q_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tj4tbafenpsjm *)((uint8_t *)a0)), ((void *)&gm_tplolsc5tfmth66), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_21ahlbb(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_21ahlbb F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sal17k00cm1q9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_6hrn7j8((void *)NULL, cx, NULL, &(*(gm_tif3elqk01bdl *)((uint8_t *)a0)), ((void *)&gm_tplrgtnfea81qcj), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_21ahlbb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_21ahlbb F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sal17k00cm1q9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_6hrn7j8_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tif3elqk01bdl *)((uint8_t *)a0)), ((void *)&gm_tplrgtnfea81qcj), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3vtl3te(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3vtl3te F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjtp8ip8t28uh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqt9e8rihgogv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3vtl3te_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3vtl3te F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjtp8ip8t28uh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqt9e8rihgogv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4q9e8cc(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4q9e8cc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9kudvjpckcsm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9j9ok1j4nn18), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4q9e8cc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4q9e8cc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9kudvjpckcsm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9j9ok1j4nn18), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5pe4c2v(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5pe4c2v F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqk2n9kn6vnik));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_65ee4ra((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tplgp08d1iih1si), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5pe4c2v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5pe4c2v F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqk2n9kn6vnik));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_65ee4ra_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tplgp08d1iih1si), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5r372o6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5r372o6 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8olahjn69at6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplu58b6rd4mq28), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5r372o6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5r372o6 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8olahjn69at6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplu58b6rd4mq28), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_67eb57q(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_67eb57q F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s28ggq4c4bg4u));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplgursfbit7uc3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_67eb57q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_67eb57q F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s28ggq4c4bg4u));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_b16_8 t3 = gm_f_format_01lon97_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplgursfbit7uc3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9221qv6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9221qv6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sivr8g8c8o0kq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplplkqcb01ocrd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9221qv6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9221qv6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sivr8g8c8o0kq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplplkqcb01ocrd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dlemvkb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dlemvkb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd70ob31745fn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9qg0hlqqke7e), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dlemvkb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dlemvkb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd70ob31745fn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9qg0hlqqke7e), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e0d41cg(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_e0d41cg F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_saqhrs072atsq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplo66949vs5pfo), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e0d41cg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_e0d41cg F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_saqhrs072atsq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplo66949vs5pfo), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e6ar907(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_e6ar907 F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb8b1gf0gtt49));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(42));
    gm_b16_8 t4 = gm_f_format_ig8f8pl((void *)NULL, cx, NULL, t2, ((void *)&gm_tplc9tn3pkjdpf4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e6ar907_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_e6ar907 F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb8b1gf0gtt49));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(42));
    gm_b16_8 t4 = gm_f_format_ig8f8pl_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplc9tn3pkjdpf4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eb9vbgb(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_eb9vbgb F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2u5mf7vjj6ie));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_8ghesn9((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplkkvn546crm4n), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eb9vbgb_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_eb9vbgb F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2u5mf7vjj6ie));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_b16_8 t3 = gm_f_format_8ghesn9_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplkkvn546crm4n), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fsfutor(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fsfutor F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdsb9longvn22));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu7gq2cm8aanh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fsfutor_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fsfutor F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdsb9longvn22));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu7gq2cm8aanh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hb3htfv(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hb3htfv F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s619rbci7p06v));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_15426cv((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl570sljg0ivt5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hb3htfv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hb3htfv F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s619rbci7p06v));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_15426cv_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl570sljg0ivt5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jagvq3q(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_jagvq3q F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjr44k79a48mq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplj78420ela1cg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jagvq3q_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_jagvq3q F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjr44k79a48mq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplj78420ela1cg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kr44ep8(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kr44ep8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s22lkrbtp01c5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplio7v2odie8p1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kr44ep8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kr44ep8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s22lkrbtp01c5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplio7v2odie8p1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_las1g7o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_las1g7o F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq2es9bij87b7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9iaqf5bbsv8o), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_las1g7o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_las1g7o F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq2es9bij87b7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9iaqf5bbsv8o), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_loa1toi(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_loa1toi F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgkuqlapm8vur));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnd5opdv87prb), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_loa1toi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_loa1toi F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgkuqlapm8vur));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnd5opdv87prb), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mp5vmqe(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mp5vmqe F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_seak1jbr9qmd1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnm352386bmep), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mp5vmqe_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mp5vmqe F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_seak1jbr9qmd1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnm352386bmep), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_norassj(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_norassj F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss2v2ursd8pms));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmekan10d5buf), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_norassj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_norassj F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss2v2ursd8pms));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmekan10d5buf), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o8nngn3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_o8nngn3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sifvl6bvepiob));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpv6nab1nov2l), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o8nngn3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_o8nngn3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sifvl6bvepiob));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpv6nab1nov2l), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_oe49e3n(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_oe49e3n F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sica240oidke0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplviqo6u6r0sr3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_oe49e3n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_oe49e3n F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sica240oidke0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplviqo6u6r0sr3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_otgiqbn(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_otgiqbn F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sakd84ad205ot));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl52abrhccsn8n), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_otgiqbn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_otgiqbn F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sakd84ad205ot));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl52abrhccsn8n), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q6prg09(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_q6prg09 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sc96am1bplmoh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(79));
    gm_b16_8 t3 = gm_f_format_rjuhqv1((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tpl2r84u6vnc58k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q6prg09_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_q6prg09 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sc96am1bplmoh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(79));
    gm_b16_8 t3 = gm_f_format_rjuhqv1_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tpl2r84u6vnc58k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sflh0jm(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_sflh0jm F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sckj2gedlq7u6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_ig8f8pl((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli4rfoi75onhj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sflh0jm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_sflh0jm F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sckj2gedlq7u6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_ig8f8pl_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli4rfoi75onhj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tth3l1d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_tth3l1d F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjl0s4joed61f));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplttoavo0o7ugf), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tth3l1d_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_tth3l1d F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjl0s4joed61f));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplttoavo0o7ugf), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u9gq54a(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_u9gq54a F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sfbb5kv3rbn0v));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(28));
    gm_b16_8 t3 = gm_f_format_kgp4bin((void *)NULL, cx, NULL, &(*(gm_tg23pq9a29gh1 *)((uint8_t *)a0)), ((void *)&gm_tpls2fio2pf4rdq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u9gq54a_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_u9gq54a F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sfbb5kv3rbn0v));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(28));
    gm_b16_8 t3 = gm_f_format_kgp4bin_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tg23pq9a29gh1 *)((uint8_t *)a0)), ((void *)&gm_tpls2fio2pf4rdq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uhjjs86(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uhjjs86 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfltedqje18on));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpld9ts015fint3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uhjjs86_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uhjjs86 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfltedqje18on));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpld9ts015fint3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v2sfrt0(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_v2sfrt0 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl9pujidpnv0r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt3knh0ehirt7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v2sfrt0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_v2sfrt0 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl9pujidpnv0r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt3knh0ehirt7), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_sso7d0d((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u64_6b0rbab((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u64_6b0rbab_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_ii_cty_i2b4e03(gm_cs2lqoac0a5ng4 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ii_cty_i2b4e03 F;
    gm_tuglhjjmj2g58 gm_l0; /* ii */
    GM_STACK_CHECK_SHALLOW(&F, 73u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tuglhjjmj2g58, a0);
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&gm_l0));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b16_8 t4 = gm_f_int_cty_s62af0i(t2, t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_ii_exact_g6a19dp(gm_cs2lqoac0a5ng4 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ii_exact_g6a19dp F;
    gm_tuglhjjmj2g58 gm_l0; /* ii */
    GM_STACK_CHECK_SHALLOW(&F, 47u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tuglhjjmj2g58, a0);
    uint32_t t2 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    uint64_t t3 = (uint64_t)t2;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r5; bool o6 = __builtin_mul_overflow(t4, ((uint64_t)8ULL), &r5);
    if (o6) gm_trap("integer overflow in `*`", gm_src4pc97o88riqc, 22, 56);
    uint64_t t7 = r5;
    uint8_t t8 = ((t3 == t7));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_ii_ucty_b40h5ot(gm_cs2lqoac0a5ng4 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ii_ucty_b40h5ot F;
    gm_tuglhjjmj2g58 gm_l0; /* ii */
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tuglhjjmj2g58, a0);
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b16_8 t3 = gm_f_int_cty_s62af0i(((uint8_t)0), t2);
    F.ret = t3;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_13gk771(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_13gk771 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s946k82tp96q3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b0_1 t4 = gm_f_linef_fa323qa((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplchsi5ghu9772), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_13gk771_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_13gk771 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s946k82tp96q3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b0_1 t4 = gm_f_linef_fa323qa_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplchsi5ghu9772), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_20g2f9r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_20g2f9r F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6kdg7lm3oo3m));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b0_1 t4 = gm_f_linef_v4quu36((void *)NULL, cx, NULL, t2, &(*(gm_td7tfovebirdn *)((uint8_t *)a1)), ((void *)&gm_tplirssmhh6k0ov), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_20g2f9r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_20g2f9r F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6kdg7lm3oo3m));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b0_1 t4 = gm_f_linef_v4quu36_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_td7tfovebirdn *)((uint8_t *)a1)), ((void *)&gm_tplirssmhh6k0ov), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_a8sab3a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_a8sab3a F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr1lb1m0kmmrh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b0_1 t4 = gm_f_linef_slpvrc7((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl3t5edr01qp5c), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_a8sab3a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_a8sab3a F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr1lb1m0kmmrh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b0_1 t4 = gm_f_linef_slpvrc7_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl3t5edr01qp5c), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bbhpasi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_bbhpasi F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sggtjelvr2g5r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_b0_1 t4 = gm_f_linef_v4quu36((void *)NULL, cx, NULL, t2, &(*(gm_td7tfovebirdn *)((uint8_t *)a1)), ((void *)&gm_tplp21batijmilu), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bbhpasi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_bbhpasi F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sggtjelvr2g5r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_b0_1 t4 = gm_f_linef_v4quu36_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_td7tfovebirdn *)((uint8_t *)a1)), ((void *)&gm_tplp21batijmilu), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bq6igl9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_bq6igl9 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_siv1vjr1gaenb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b0_1 t4 = gm_f_linef_slpvrc7((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl1f1njss89nj4), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bq6igl9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_bq6igl9 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_siv1vjr1gaenb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b0_1 t4 = gm_f_linef_slpvrc7_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl1f1njss89nj4), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_calnga5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_calnga5 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sht50491g5jgu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b0_1 t4 = gm_f_linef_8v6p2qr((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tplda38mm1025ge), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_calnga5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_calnga5 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sht50491g5jgu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b0_1 t4 = gm_f_linef_8v6p2qr_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tplda38mm1025ge), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_dpq84co(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_dpq84co F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s25h5btu4ug6a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b0_1 t4 = gm_f_linef_qk177qj((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl3bdcsso3qmi0), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_dpq84co_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_dpq84co F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s25h5btu4ug6a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b0_1 t4 = gm_f_linef_qk177qj_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl3bdcsso3qmi0), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_fdhsfa1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_fdhsfa1 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sm89ieaqiarhc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b0_1 t4 = gm_f_linef_ao39327((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplvm52cg2hs7v4), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_fdhsfa1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_fdhsfa1 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sm89ieaqiarhc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b0_1 t4 = gm_f_linef_ao39327_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplvm52cg2hs7v4), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_g6msml8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_g6msml8 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sidk0bupbfuvu));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_linef_7afcl2l((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9rm8d4b25q2c), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_g6msml8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_g6msml8 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sidk0bupbfuvu));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_linef_7afcl2l_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9rm8d4b25q2c), t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_gh0ah67(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_gh0ah67 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssscpugolo2j1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(36));
    gm_b0_1 t4 = gm_f_linef_m9jdfi1((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tpl1irt5kietk82), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_gh0ah67_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_gh0ah67 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssscpugolo2j1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(36));
    gm_b0_1 t4 = gm_f_linef_m9jdfi1_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tpl1irt5kietk82), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_pamii31(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_pamii31 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shjbutqe8bgfp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(48));
    gm_b0_1 t4 = gm_f_linef_ao39327((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl5c6n9e2iidjc), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_pamii31_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_pamii31 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shjbutqe8bgfp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(48));
    gm_b0_1 t4 = gm_f_linef_ao39327_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl5c6n9e2iidjc), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qi8elfs(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_qi8elfs F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq0pl92g4hdc6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(46));
    gm_b0_1 t4 = gm_f_linef_onigi7o((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tpltlq1bga4cgul), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_qi8elfs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_qi8elfs F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq0pl92g4hdc6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(46));
    gm_b0_1 t4 = gm_f_linef_onigi7o_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tpltlq1bga4cgul), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_r08knlm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_r08knlm F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssoik29mo3fp0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_linef_6n9epdm((void *)NULL, cx, NULL, t2, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a1)), ((void *)&gm_tpls80s4u4ujepk), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_r08knlm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_r08knlm F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssoik29mo3fp0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_linef_6n9epdm_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a1)), ((void *)&gm_tpls80s4u4ujepk), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rb04pc9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_rb04pc9 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s20ub1e2774km));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b0_1 t4 = gm_f_linef_h1g22bh((void *)NULL, cx, NULL, t2, &(*(gm_tg1t0c5hkovn5 *)((uint8_t *)a1)), ((void *)&gm_tplnjctn3dh4uh8), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rb04pc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_rb04pc9 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s20ub1e2774km));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b0_1 t4 = gm_f_linef_h1g22bh_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tg1t0c5hkovn5 *)((uint8_t *)a1)), ((void *)&gm_tplnjctn3dh4uh8), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rf3vkph(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_rf3vkph F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smgvt83efirng));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_linef_evtoou6((void *)NULL, cx, NULL, t2, &(*(gm_tp6khiphboddr *)((uint8_t *)a1)), ((void *)&gm_tpl1sdu3l536hkg), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_rf3vkph_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_rf3vkph F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smgvt83efirng));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_linef_evtoou6_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tp6khiphboddr *)((uint8_t *)a1)), ((void *)&gm_tpl1sdu3l536hkg), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_v6ea1vv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_v6ea1vv F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1lomal6al3te));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(70));
    gm_b0_1 t4 = gm_f_linef_2iuqifd((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tplaoelja80vfud), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_v6ea1vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_v6ea1vv F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1lomal6al3te));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(70));
    gm_b0_1 t4 = gm_f_linef_2iuqifd_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tplaoelja80vfud), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_agd5c5k F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_neg_qphmfdv(t3);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_agd5c5k F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_neg_qphmfdv(t3);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_neg_qphmfdv F;
    void * gm_l0; /* z */
    GM_STACK_CHECK_SHALLOW(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)t3));
    uint8_t t5 = (uint8_t)!t4;
    GM_ST(uint8_t, ((uint8_t *)t2), t5);
    void * t6 = gm_l0;
    gm_f_norm_2c73j8u(t6);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shl_qqecl81 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    uint64_t t4 = gm_l1;
    uint64_t t5 = (uint64_t)t4;
    gm_b0_1 t6 = gm_f_shl_c49pt9m((void *)NULL, cx, NULL, t3, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shl_qqecl81 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    uint64_t t4 = gm_l1;
    uint64_t t5 = (uint64_t)t4;
    gm_b0_1 t6 = gm_f_shl_c49pt9m_sso7d0d((void *)NULL, cx, NULL, t3, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_5qbi623 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_b16_8 t6 = gm_f_show_kmjeh8s((void *)NULL, cx, NULL, t4, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_5qbi623 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_b16_8 t6 = gm_f_show_kmjeh8s_sso7d0d((void *)NULL, cx, NULL, t4, t5);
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
inline __attribute__((aligned(4))) void gm_f_split_u128_vrmr6en(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_split_u128_vrmr6en F;
    unsigned __int128 gm_l1; /* m */
    GM_STACK_CHECK_SHALLOW(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        unsigned __int128 t2 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        gm_l1 = t2;
    }
    {
        unsigned __int128 t3 = gm_l1;
        unsigned __int128 t4 = (unsigned __int128)(t3 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 18446744073709551615ULL)));
        unsigned __int128 t5 = gm_l1;
        unsigned __int128 n6 = (unsigned __int128)((uint64_t)64ULL);
        if (n6 >= 128) gm_trap_shift((uint64_t)n6, "u128", gm_src0gtuh94b1fce, 754, 33);
        unsigned __int128 t7 = (unsigned __int128)(t5 >> (int)n6);
        gm_t793vlgpa3b88 t8;
        GM_ST(unsigned __int128, ((uint8_t *)&t8 + 0), t4);
        GM_ST(unsigned __int128, ((uint8_t *)&t8 + 16), t7);
        memmove(gm_out, (((uint8_t *)&t8) + 0), 32);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr((void *)NULL, cx, NULL, t2, t4, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr_sso7d0d((void *)NULL, cx, NULL, t2, t4, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_pktm5cr F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_sub_njblicf((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_pktm5cr F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_sub_njblicf_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_unsupported_531q51r(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_unsupported_531q51r F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_fsfutor((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_tl874t2atnlh3 t6 = gm_l0;
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 28, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 0), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 16), t6);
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
inline __attribute__((aligned(4))) void gm_f_unsupported_531q51r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_unsupported_531q51r F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_fsfutor_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_tl874t2atnlh3 t6 = gm_l0;
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 28, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 0), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 16), t6);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_new_20tfatq((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_new_20tfatq_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_arith_fits_7degt3e(void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_arith_fits_7degt3e F;
    gm_tuglhjjmj2g58 gm_l0; /* ii */
    gm_b16_8 gm_l1; /* v */
    uint8_t gm_l2; /* signed */
    gm_t793vlgpa3b88 gm_l3; /* max */
    gm_b16_8 gm_l4; /* max_lit */
    gm_t793vlgpa3b88 gm_l5; /* min */
    gm_b16_8 gm_l6; /* min_lit */
    GM_STACK_CHECK(&F, 738u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_tuglhjjmj2g58 t2 = gm_l0;
        gm_tbil905j7kv47 t3;
        gm_f_ii_max_gtp5h90((void *)&t3, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_split_u128_vrmr6en((void *)&gm_l3, &t3);
    }
    unsigned __int128 t4 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l3) + 16));
    uint64_t t5 = (uint64_t)t4;
    unsigned __int128 t6 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l3));
    uint64_t t7 = (uint64_t)t6;
    gm_t2lqu8jsj511d t8;
    GM_ST(uint64_t, ((uint8_t *)&t8 + 0), t5);
    GM_ST(uint64_t, ((uint8_t *)&t8 + 8), t7);
    gm_b16_8 t9 = gm_f_format_e6ar907((void *)NULL, cx, NULL, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t9;
    uint8_t t10 = gm_l2;
    if (t10) {
        {
            gm_tuglhjjmj2g58 t11 = gm_l0;
            gm_tbil905j7kv47 t12;
            gm_f_ii_min_lku7pdi((void *)&t12, (void *)NULL, cx, NULL, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_f_split_u128_vrmr6en((void *)&gm_l5, &t12);
        }
        unsigned __int128 t13 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l5) + 16));
        uint64_t t14 = (uint64_t)t13;
        unsigned __int128 t15 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l5));
        uint64_t t16 = (uint64_t)t15;
        gm_t2lqu8jsj511d t17;
        GM_ST(uint64_t, ((uint8_t *)&t17 + 0), t14);
        GM_ST(uint64_t, ((uint8_t *)&t17 + 8), t16);
        gm_b16_8 t18 = gm_f_format_sflh0jm((void *)NULL, cx, NULL, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t18;
        {
            gm_b16_8 t19 = gm_l1;
            gm_b16_8 t20 = gm_l6;
            gm_b16_8 t21 = gm_l1;
            gm_b16_8 t22 = gm_l1;
            gm_b16_8 t23 = gm_l4;
            gm_tud7oovfvnf43 t24;
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t19);
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 16), t20);
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 32), t21);
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 48), t22);
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 64), t23);
            gm_b16_8 t25 = gm_f_format_q6prg09((void *)NULL, cx, NULL, &t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
            F.ret = t26;
            goto gm_fret;
        }
    }
    {
        gm_b16_8 t27 = gm_l1;
        gm_b16_8 t28 = gm_l4;
        gm_t6j6smj7qoctu t29;
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 16), t28);
        gm_b16_8 t30 = gm_f_format_67eb57q((void *)NULL, cx, NULL, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
        F.ret = t31;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_arith_fits_7degt3e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0, gm_b16_8 a1, uint8_t a2) {
    struct gm_fr_arith_fits_7degt3e F;
    gm_tuglhjjmj2g58 gm_l0; /* ii */
    gm_b16_8 gm_l1; /* v */
    uint8_t gm_l2; /* signed */
    gm_t793vlgpa3b88 gm_l3; /* max */
    gm_b16_8 gm_l4; /* max_lit */
    gm_t793vlgpa3b88 gm_l5; /* min */
    gm_b16_8 gm_l6; /* min_lit */
    GM_STACK_CHECK(&F, 738u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_tuglhjjmj2g58 t2 = gm_l0;
        gm_tbil905j7kv47 t3;
        gm_f_ii_max_gtp5h90_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_split_u128_vrmr6en((void *)&gm_l3, &t3);
    }
    unsigned __int128 t4 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l3) + 16));
    uint64_t t5 = (uint64_t)t4;
    unsigned __int128 t6 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l3));
    uint64_t t7 = (uint64_t)t6;
    gm_t2lqu8jsj511d t8;
    GM_ST(uint64_t, ((uint8_t *)&t8 + 0), t5);
    GM_ST(uint64_t, ((uint8_t *)&t8 + 8), t7);
    gm_b16_8 t9 = gm_f_format_e6ar907_sso7d0d((void *)NULL, cx, NULL, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t9;
    uint8_t t10 = gm_l2;
    if (t10) {
        {
            gm_tuglhjjmj2g58 t11 = gm_l0;
            gm_tbil905j7kv47 t12;
            gm_f_ii_min_lku7pdi_sso7d0d((void *)&t12, (void *)NULL, cx, NULL, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_f_split_u128_vrmr6en((void *)&gm_l5, &t12);
        }
        unsigned __int128 t13 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l5) + 16));
        uint64_t t14 = (uint64_t)t13;
        unsigned __int128 t15 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l5));
        uint64_t t16 = (uint64_t)t15;
        gm_t2lqu8jsj511d t17;
        GM_ST(uint64_t, ((uint8_t *)&t17 + 0), t14);
        GM_ST(uint64_t, ((uint8_t *)&t17 + 8), t16);
        gm_b16_8 t18 = gm_f_format_sflh0jm_sso7d0d((void *)NULL, cx, NULL, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t18;
        {
            gm_b16_8 t19 = gm_l1;
            gm_b16_8 t20 = gm_l6;
            gm_b16_8 t21 = gm_l1;
            gm_b16_8 t22 = gm_l1;
            gm_b16_8 t23 = gm_l4;
            gm_tud7oovfvnf43 t24;
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t19);
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 16), t20);
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 32), t21);
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 48), t22);
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 64), t23);
            gm_b16_8 t25 = gm_f_format_q6prg09_sso7d0d((void *)NULL, cx, NULL, &t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
            F.ret = t26;
            goto gm_fret;
        }
    }
    {
        gm_b16_8 t27 = gm_l1;
        gm_b16_8 t28 = gm_l4;
        gm_t6j6smj7qoctu t29;
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 16), t28);
        gm_b16_8 t30 = gm_f_format_67eb57q_sso7d0d((void *)NULL, cx, NULL, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
        F.ret = t31;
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
inline __attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_arith_flavor_e1m6u89(gm_ts6oqppjh0ba3 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_arith_flavor_e1m6u89 F;
    gm_ts6oqppjh0ba3 gm_l0; /* op */
    gm_t9qkh0rsooc8d gm_l1; /* f */
    gm_t9qkh0rsooc8d gm_l2; /* f */
    gm_t9qkh0rsooc8d gm_l3; /* f */
    gm_t9qkh0rsooc8d gm_l4; /* f */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_taari1s0m51a7 gm_l5;
    {
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)0ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l0) + 1));
            gm_l1 = t10;
            gm_t9qkh0rsooc8d t11 = gm_l1;
            gm_taari1s0m51a7 t12;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12), t11);
            ((uint8_t *)&t12)[1] = 1;
            gm_l5 = t12;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)1ULL));
            if (!t14) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t15 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l0) + 1));
            gm_l2 = t15;
            gm_t9qkh0rsooc8d t16 = gm_l2;
            gm_taari1s0m51a7 t17;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17), t16);
            ((uint8_t *)&t17)[1] = 1;
            gm_l5 = t17;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
            if (!t19) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t20 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l0) + 1));
            gm_l3 = t20;
            gm_t9qkh0rsooc8d t21 = gm_l3;
            gm_taari1s0m51a7 t22;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t22), t21);
            ((uint8_t *)&t22)[1] = 1;
            gm_l5 = t22;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)3ULL));
            if (!t24) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t25 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l0) + 1));
            gm_l4 = t25;
            gm_t9qkh0rsooc8d t26 = gm_l4;
            gm_taari1s0m51a7 t27;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27), t26);
            ((uint8_t *)&t27)[1] = 1;
            gm_l5 = t27;
            goto gm_lb1;
        }
gm_lb5:;
        {
            gm_taari1s0m51a7 t28;
            memset(&t28, 0, sizeof t28);
            gm_l5 = t28;
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 41, 53);
    }
gm_lb1:;
    gm_taari1s0m51a7 t29 = gm_l5;
    F.ret = t29;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_arith_pointee_align_vqoa1mk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_arith_pointee_align_vqoa1mk F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* p */
    gm_t88rcucg1b7uk gm_l3; /* p */
    gm_t88rcucg1b7uk gm_l4; /* x */
    GM_STACK_CHECK(&F, 251u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l5;
    gm_tlehlk3mrhb8h gm_l6;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_t88rcucg1b7uk t12 = gm_l1;
    gm_f_kind_ghvav22((void *)&gm_l6, t11, GM_CONV(gm_csguankko4lmhd, t12));
    {
        {
            {
                {
                    uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t14 = (uint8_t)(t13 == ((uint8_t)8ULL));
                    if (!t14) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
                    gm_l2 = t15;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)9ULL));
                    if (!t17) {
                        goto gm_lb5;
                    }
                    gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
                    gm_l2 = t18;
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t19 = gm_l0;
            void * t20 = GM_LD(void *, ((uint8_t *)t19));
            void * t21 = (void *)(((uint8_t *)t20) + 8);
            gm_t88rcucg1b7uk t22 = gm_l2;
            uint64_t t23 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t24 = ((t23 == ((uint64_t)0ULL)));
            if (t24) {
                F.ret = ((uint64_t)1ULL);
                goto gm_fret;
            }
            void * t25 = gm_l0;
            void * t26 = GM_LD(void *, ((uint8_t *)t25));
            void * t27 = (void *)(((uint8_t *)t26) + 8);
            gm_t88rcucg1b7uk t28 = gm_l2;
            uint64_t t29 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t27, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t29;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)13ULL));
            if (!t31) {
                goto gm_lb6;
            }
            gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
            gm_l4 = t32;
            void * t33 = gm_l0;
            gm_t88rcucg1b7uk t34 = gm_l4;
            uint64_t t35 = gm_f_arith_pointee_align_vqoa1mk((void *)NULL, cx, NULL, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t35;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_l5 = ((uint64_t)1ULL);
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 241, 68);
    }
gm_lb1:;
    uint64_t t36 = gm_l5;
    F.ret = t36;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_arith_pointee_align_vqoa1mk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_arith_pointee_align_vqoa1mk F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* p */
    gm_t88rcucg1b7uk gm_l3; /* p */
    gm_t88rcucg1b7uk gm_l4; /* x */
    GM_STACK_CHECK(&F, 251u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l5;
    gm_tlehlk3mrhb8h gm_l6;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_t88rcucg1b7uk t12 = gm_l1;
    gm_f_kind_ghvav22((void *)&gm_l6, t11, GM_CONV(gm_csguankko4lmhd, t12));
    {
        {
            {
                {
                    uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t14 = (uint8_t)(t13 == ((uint8_t)8ULL));
                    if (!t14) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
                    gm_l2 = t15;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)9ULL));
                    if (!t17) {
                        goto gm_lb5;
                    }
                    gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
                    gm_l2 = t18;
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t19 = gm_l0;
            void * t20 = GM_LD(void *, ((uint8_t *)t19));
            void * t21 = (void *)(((uint8_t *)t20) + 8);
            gm_t88rcucg1b7uk t22 = gm_l2;
            uint64_t t23 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t24 = ((t23 == ((uint64_t)0ULL)));
            if (t24) {
                F.ret = ((uint64_t)1ULL);
                goto gm_fret;
            }
            void * t25 = gm_l0;
            void * t26 = GM_LD(void *, ((uint8_t *)t25));
            void * t27 = (void *)(((uint8_t *)t26) + 8);
            gm_t88rcucg1b7uk t28 = gm_l2;
            uint64_t t29 = gm_f_align_uu2harl_sso7d0d((void *)NULL, cx, NULL, t27, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t29;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)13ULL));
            if (!t31) {
                goto gm_lb6;
            }
            gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
            gm_l4 = t32;
            void * t33 = gm_l0;
            gm_t88rcucg1b7uk t34 = gm_l4;
            uint64_t t35 = gm_f_arith_pointee_align_vqoa1mk_sso7d0d((void *)NULL, cx, NULL, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t35;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_l5 = ((uint64_t)1ULL);
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 241, 68);
    }
gm_lb1:;
    uint64_t t36 = gm_l5;
    F.ret = t36;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_finish_int_cr0p55i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tuglhjjmj2g58 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6, gm_b16_8 a7, gm_b16_8 a8, gm_b16_8 a9) {
    struct gm_fr_finish_int_cr0p55i F;
    void * gm_l0; /* fg */
    gm_t9qkh0rsooc8d gm_l1; /* fl */
    gm_tuglhjjmj2g58 gm_l2; /* ii */
    gm_t88rcucg1b7uk gm_l3; /* lt */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_b16_8 gm_l5; /* r */
    gm_b16_8 gm_l6; /* o */
    gm_b16_8 gm_l7; /* sat_up */
    gm_b16_8 gm_l8; /* loc */
    gm_b16_8 gm_l9; /* sym */
    gm_b16_8 gm_l10; /* wrapped */
    gm_b16_8 gm_l11; /* min */
    gm_b16_8 gm_l12; /* max */
    gm_b16_8 gm_l13; /* res */
    gm_b16_8 gm_l14; /* none */
    gm_b16_8 gm_l15; /* w */
    gm_b16_8 gm_l16; /* some */
    GM_STACK_CHECK(&F, 1326u);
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
    gm_l8 = a8;
    gm_l9 = a9;
    gm_t5o0tpv5jka2l gm_l17;
    gm_tuglhjjmj2g58 t7 = gm_l2;
    gm_b16_8 t8 = gm_l5;
    gm_b16_8 t9 = gm_f_normalize_jch381e((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t9;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l0;
            void * t13 = GM_LD(void *, ((uint8_t *)t12));
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + 1240));
            if (t14) {
                void * t15 = gm_l0;
                gm_b16_8 t16 = gm_l6;
                gm_b16_8 t17 = gm_l9;
                gm_b16_8 t18 = gm_l8;
                gm_tfeab279c16rr t19;
                GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t16);
                GM_ST(gm_b16_8, ((uint8_t *)&t19 + 16), t17);
                GM_ST(gm_b16_8, ((uint8_t *)&t19 + 32), t18);
                gm_b0_1 t20 = gm_f_linef_pamii31((void *)NULL, cx, NULL, t15, &t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t21 = gm_l0;
            gm_t88rcucg1b7uk t22 = gm_l4;
            gm_b16_8 t23 = gm_l10;
            gm_b16_8 t24 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t21, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 32, 0);
            ((uint8_t *)&gm_l17)[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l17 + 8), t24);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)1ULL));
            if (!t26) {
                goto gm_lb3;
            }
            void * t27 = gm_l0;
            gm_t88rcucg1b7uk t28 = gm_l4;
            gm_b16_8 t29 = gm_l10;
            gm_b16_8 t30 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t27, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 32, 0);
            ((uint8_t *)&gm_l17)[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l17 + 8), t30);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)2ULL));
            if (!t32) {
                goto gm_lb4;
            }
            {
                void * t33 = gm_l0;
                gm_t88rcucg1b7uk t34 = gm_l3;
                gm_tuglhjjmj2g58 t35 = gm_l2;
                gm_tbil905j7kv47 t36;
                gm_f_ii_min_lku7pdi((void *)&t36, (void *)NULL, cx, NULL, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t37 = gm_f_int_lit_ai37456((void *)NULL, cx, NULL, t33, t34, &t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t37;
            }
            {
                void * t38 = gm_l0;
                gm_t88rcucg1b7uk t39 = gm_l3;
                gm_tuglhjjmj2g58 t40 = gm_l2;
                gm_tbil905j7kv47 t41;
                gm_f_ii_max_gtp5h90((void *)&t41, (void *)NULL, cx, NULL, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t42 = gm_f_int_lit_ai37456((void *)NULL, cx, NULL, t38, t39, &t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t42;
            }
            {
                void * t43 = gm_l0;
                gm_t88rcucg1b7uk t44 = gm_l4;
                gm_b16_8 t45 = gm_l6;
                gm_b16_8 t46 = gm_l7;
                gm_b16_8 t47 = gm_l12;
                gm_b16_8 t48 = gm_l11;
                gm_b16_8 t49 = gm_l10;
                gm_tud7oovfvnf43 t50;
                GM_ST(gm_b16_8, ((uint8_t *)&t50 + 0), t45);
                GM_ST(gm_b16_8, ((uint8_t *)&t50 + 16), t46);
                GM_ST(gm_b16_8, ((uint8_t *)&t50 + 32), t47);
                GM_ST(gm_b16_8, ((uint8_t *)&t50 + 48), t48);
                GM_ST(gm_b16_8, ((uint8_t *)&t50 + 64), t49);
                gm_b16_8 t51 = gm_f_format_5pe4c2v((void *)NULL, cx, NULL, &t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                gm_b16_8 t53 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t43, t44, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 32, 0);
                ((uint8_t *)&gm_l17)[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l17 + 8), t53);
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)3ULL));
            if (!t55) {
                goto gm_lb5;
            }
            void * t56 = gm_l0;
            gm_t88rcucg1b7uk t57 = gm_l4;
            gm_b16_8 t58 = gm_f_tmp_uninit_jr39s5u((void *)NULL, cx, NULL, t56, t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t58;
            void * t59 = gm_l0;
            gm_b16_8 t60 = gm_l6;
            gm_tnpifv20irnph t61;
            GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t60);
            gm_b0_1 t62 = gm_f_linef_g6msml8((void *)NULL, cx, NULL, t59, t61);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t63 = gm_l0;
            gm_t88rcucg1b7uk t64 = gm_l4;
            gm_b16_8 t65 = gm_f_make_none_v2s8s0l((void *)NULL, cx, NULL, t63, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l14 = t65;
            {
                void * t66 = gm_l0;
                gm_b16_8 t67 = gm_l13;
                gm_b16_8 t68 = gm_l14;
                gm_t6j6smj7qoctu t69;
                GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t67);
                GM_ST(gm_b16_8, ((uint8_t *)&t69 + 16), t68);
                gm_b0_1 t70 = gm_f_linef_bq6igl9((void *)NULL, cx, NULL, t66, &t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t71 = gm_l0;
            gm_b16_8 t72;
            GM_ST(void *, (uint8_t *)&t72, (void *)(gm_s02uuedsru1qu));
            GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(8));
            gm_b0_1 t73 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t71, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t74 = gm_l0;
            gm_t88rcucg1b7uk t75 = gm_l3;
            gm_b16_8 t76 = gm_l10;
            gm_b16_8 t77 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t74, t75, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t77;
            void * t78 = gm_l0;
            gm_t88rcucg1b7uk t79 = gm_l4;
            gm_b16_8 t80 = gm_l15;
            gm_b16_8 t81 = gm_f_make_some_9aqq928((void *)NULL, cx, NULL, t78, t79, t80);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t81;
            {
                void * t82 = gm_l0;
                gm_b16_8 t83 = gm_l13;
                gm_b16_8 t84 = gm_l16;
                gm_t6j6smj7qoctu t85;
                GM_ST(gm_b16_8, ((uint8_t *)&t85 + 0), t83);
                GM_ST(gm_b16_8, ((uint8_t *)&t85 + 16), t84);
                gm_b0_1 t86 = gm_f_linef_bq6igl9((void *)NULL, cx, NULL, t82, &t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t87 = gm_l0;
            gm_b16_8 t88;
            GM_ST(void *, (uint8_t *)&t88, (void *)(gm_s2cuflhqkkuaq));
            GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(1));
            gm_b0_1 t89 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t87, t88);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_b16_8 t90 = gm_l13;
                GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 32, 0);
                ((uint8_t *)&gm_l17)[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l17 + 8), t90);
            }
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 201, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l17), 40);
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
__attribute__((aligned(4))) void gm_f_finish_int_cr0p55i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tuglhjjmj2g58 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6, gm_b16_8 a7, gm_b16_8 a8, gm_b16_8 a9) {
    struct gm_fr_finish_int_cr0p55i F;
    void * gm_l0; /* fg */
    gm_t9qkh0rsooc8d gm_l1; /* fl */
    gm_tuglhjjmj2g58 gm_l2; /* ii */
    gm_t88rcucg1b7uk gm_l3; /* lt */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_b16_8 gm_l5; /* r */
    gm_b16_8 gm_l6; /* o */
    gm_b16_8 gm_l7; /* sat_up */
    gm_b16_8 gm_l8; /* loc */
    gm_b16_8 gm_l9; /* sym */
    gm_b16_8 gm_l10; /* wrapped */
    gm_b16_8 gm_l11; /* min */
    gm_b16_8 gm_l12; /* max */
    gm_b16_8 gm_l13; /* res */
    gm_b16_8 gm_l14; /* none */
    gm_b16_8 gm_l15; /* w */
    gm_b16_8 gm_l16; /* some */
    GM_STACK_CHECK(&F, 1326u);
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
    gm_l8 = a8;
    gm_l9 = a9;
    gm_t5o0tpv5jka2l gm_l17;
    gm_tuglhjjmj2g58 t7 = gm_l2;
    gm_b16_8 t8 = gm_l5;
    gm_b16_8 t9 = gm_f_normalize_jch381e_sso7d0d((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t9;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l0;
            void * t13 = GM_LD(void *, ((uint8_t *)t12));
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + 1240));
            if (t14) {
                void * t15 = gm_l0;
                gm_b16_8 t16 = gm_l6;
                gm_b16_8 t17 = gm_l9;
                gm_b16_8 t18 = gm_l8;
                gm_tfeab279c16rr t19;
                GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t16);
                GM_ST(gm_b16_8, ((uint8_t *)&t19 + 16), t17);
                GM_ST(gm_b16_8, ((uint8_t *)&t19 + 32), t18);
                gm_b0_1 t20 = gm_f_linef_pamii31_sso7d0d((void *)NULL, cx, NULL, t15, &t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t21 = gm_l0;
            gm_t88rcucg1b7uk t22 = gm_l4;
            gm_b16_8 t23 = gm_l10;
            gm_b16_8 t24 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t21, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 32, 0);
            ((uint8_t *)&gm_l17)[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l17 + 8), t24);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)1ULL));
            if (!t26) {
                goto gm_lb3;
            }
            void * t27 = gm_l0;
            gm_t88rcucg1b7uk t28 = gm_l4;
            gm_b16_8 t29 = gm_l10;
            gm_b16_8 t30 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t27, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l17 + 32, 0);
            ((uint8_t *)&gm_l17)[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l17 + 8), t30);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)2ULL));
            if (!t32) {
                goto gm_lb4;
            }
            {
                void * t33 = gm_l0;
                gm_t88rcucg1b7uk t34 = gm_l3;
                gm_tuglhjjmj2g58 t35 = gm_l2;
                gm_tbil905j7kv47 t36;
                gm_f_ii_min_lku7pdi_sso7d0d((void *)&t36, (void *)NULL, cx, NULL, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t37 = gm_f_int_lit_ai37456_sso7d0d((void *)NULL, cx, NULL, t33, t34, &t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t37;
            }
            {
                void * t38 = gm_l0;
                gm_t88rcucg1b7uk t39 = gm_l3;
                gm_tuglhjjmj2g58 t40 = gm_l2;
                gm_tbil905j7kv47 t41;
                gm_f_ii_max_gtp5h90_sso7d0d((void *)&t41, (void *)NULL, cx, NULL, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t42 = gm_f_int_lit_ai37456_sso7d0d((void *)NULL, cx, NULL, t38, t39, &t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t42;
            }
            {
                void * t43 = gm_l0;
                gm_t88rcucg1b7uk t44 = gm_l4;
                gm_b16_8 t45 = gm_l6;
                gm_b16_8 t46 = gm_l7;
                gm_b16_8 t47 = gm_l12;
                gm_b16_8 t48 = gm_l11;
                gm_b16_8 t49 = gm_l10;
                gm_tud7oovfvnf43 t50;
                GM_ST(gm_b16_8, ((uint8_t *)&t50 + 0), t45);
                GM_ST(gm_b16_8, ((uint8_t *)&t50 + 16), t46);
                GM_ST(gm_b16_8, ((uint8_t *)&t50 + 32), t47);
                GM_ST(gm_b16_8, ((uint8_t *)&t50 + 48), t48);
                GM_ST(gm_b16_8, ((uint8_t *)&t50 + 64), t49);
                gm_b16_8 t51 = gm_f_format_5pe4c2v_sso7d0d((void *)NULL, cx, NULL, &t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                gm_b16_8 t53 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t43, t44, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 32, 0);
                ((uint8_t *)&gm_l17)[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l17 + 8), t53);
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)3ULL));
            if (!t55) {
                goto gm_lb5;
            }
            void * t56 = gm_l0;
            gm_t88rcucg1b7uk t57 = gm_l4;
            gm_b16_8 t58 = gm_f_tmp_uninit_jr39s5u_sso7d0d((void *)NULL, cx, NULL, t56, t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t58;
            void * t59 = gm_l0;
            gm_b16_8 t60 = gm_l6;
            gm_tnpifv20irnph t61;
            GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t60);
            gm_b0_1 t62 = gm_f_linef_g6msml8_sso7d0d((void *)NULL, cx, NULL, t59, t61);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t63 = gm_l0;
            gm_t88rcucg1b7uk t64 = gm_l4;
            gm_b16_8 t65 = gm_f_make_none_v2s8s0l_sso7d0d((void *)NULL, cx, NULL, t63, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l14 = t65;
            {
                void * t66 = gm_l0;
                gm_b16_8 t67 = gm_l13;
                gm_b16_8 t68 = gm_l14;
                gm_t6j6smj7qoctu t69;
                GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t67);
                GM_ST(gm_b16_8, ((uint8_t *)&t69 + 16), t68);
                gm_b0_1 t70 = gm_f_linef_bq6igl9_sso7d0d((void *)NULL, cx, NULL, t66, &t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t71 = gm_l0;
            gm_b16_8 t72;
            GM_ST(void *, (uint8_t *)&t72, (void *)(gm_s02uuedsru1qu));
            GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(8));
            gm_b0_1 t73 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t71, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t74 = gm_l0;
            gm_t88rcucg1b7uk t75 = gm_l3;
            gm_b16_8 t76 = gm_l10;
            gm_b16_8 t77 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t74, t75, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t77;
            void * t78 = gm_l0;
            gm_t88rcucg1b7uk t79 = gm_l4;
            gm_b16_8 t80 = gm_l15;
            gm_b16_8 t81 = gm_f_make_some_9aqq928_sso7d0d((void *)NULL, cx, NULL, t78, t79, t80);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t81;
            {
                void * t82 = gm_l0;
                gm_b16_8 t83 = gm_l13;
                gm_b16_8 t84 = gm_l16;
                gm_t6j6smj7qoctu t85;
                GM_ST(gm_b16_8, ((uint8_t *)&t85 + 0), t83);
                GM_ST(gm_b16_8, ((uint8_t *)&t85 + 16), t84);
                gm_b0_1 t86 = gm_f_linef_bq6igl9_sso7d0d((void *)NULL, cx, NULL, t82, &t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t87 = gm_l0;
            gm_b16_8 t88;
            GM_ST(void *, (uint8_t *)&t88, (void *)(gm_s2cuflhqkkuaq));
            GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(1));
            gm_b0_1 t89 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t87, t88);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_b16_8 t90 = gm_l13;
                GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 32, 0);
                ((uint8_t *)&gm_l17)[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l17 + 8), t90);
            }
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 201, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l17), 40);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_float_from_r6b8fu0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_float_from_r6b8fu0 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    GM_STACK_CHECK(&F, 393u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        void * t4 = (void *)(((uint8_t *)t3) + 8);
        gm_t88rcucg1b7uk t5 = gm_l1;
        gm_tlehlk3mrhb8h t6;
        gm_f_kind_ghvav22((void *)&t6, t4, GM_CONV(gm_csguankko4lmhd, t5));
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
        uint8_t t8 = (uint8_t)(t7 == ((uint8_t)3ULL));
        if (t8) {
            uint16_t t9 = GM_LD(uint16_t, (((uint8_t *)&t6) + 8));
            t8 = (uint8_t)(t9 == ((uint16_t)16ULL));
        }
        uint8_t t10 = (uint8_t)(t8);
        gm_tlehlk3mrhb8h t11;
        memset(&t11, 0, sizeof t11);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)3ULL));
        GM_ST(uint16_t, ((uint8_t *)&t11 + 8), ((uint16_t)16ULL));
        if (t10) {
            gm_b16_8 t12 = gm_l2;
            gm_tnpifv20irnph t13;
            GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
            gm_b16_8 t14 = gm_f_format_0p6a28s((void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
            F.ret = t15;
            goto gm_fret;
        }
    }
    {
        void * t16 = gm_l0;
        void * t17 = GM_LD(void *, ((uint8_t *)t16));
        void * t18 = (void *)(((uint8_t *)t17) + 8);
        gm_t88rcucg1b7uk t19 = gm_l1;
        gm_b16_8 t20 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t21 = gm_l2;
        gm_t6j6smj7qoctu t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
        gm_b16_8 t23 = gm_f_format_mp5vmqe((void *)NULL, cx, NULL, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        F.ret = t24;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_float_from_r6b8fu0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_float_from_r6b8fu0 F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    GM_STACK_CHECK(&F, 393u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        void * t4 = (void *)(((uint8_t *)t3) + 8);
        gm_t88rcucg1b7uk t5 = gm_l1;
        gm_tlehlk3mrhb8h t6;
        gm_f_kind_ghvav22((void *)&t6, t4, GM_CONV(gm_csguankko4lmhd, t5));
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
        uint8_t t8 = (uint8_t)(t7 == ((uint8_t)3ULL));
        if (t8) {
            uint16_t t9 = GM_LD(uint16_t, (((uint8_t *)&t6) + 8));
            t8 = (uint8_t)(t9 == ((uint16_t)16ULL));
        }
        uint8_t t10 = (uint8_t)(t8);
        gm_tlehlk3mrhb8h t11;
        memset(&t11, 0, sizeof t11);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)3ULL));
        GM_ST(uint16_t, ((uint8_t *)&t11 + 8), ((uint16_t)16ULL));
        if (t10) {
            gm_b16_8 t12 = gm_l2;
            gm_tnpifv20irnph t13;
            GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
            gm_b16_8 t14 = gm_f_format_0p6a28s_sso7d0d((void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
            F.ret = t15;
            goto gm_fret;
        }
    }
    {
        void * t16 = gm_l0;
        void * t17 = GM_LD(void *, ((uint8_t *)t16));
        void * t18 = (void *)(((uint8_t *)t17) + 8);
        gm_t88rcucg1b7uk t19 = gm_l1;
        gm_b16_8 t20 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t21 = gm_l2;
        gm_t6j6smj7qoctu t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
        gm_b16_8 t23 = gm_f_format_mp5vmqe_sso7d0d((void *)NULL, cx, NULL, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        F.ret = t24;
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_ii_cty_i2b4e03(gm_cs2lqoac0a5ng4 a0);
extern __attribute__((aligned(4))) uint8_t gm_f_ii_exact_g6a19dp(gm_cs2lqoac0a5ng4 a0);
inline __attribute__((aligned(4))) void gm_f_ii_max_gtp5h90(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0) {
    struct gm_fr_ii_max_gtp5h90 F;
    gm_tuglhjjmj2g58 gm_l0; /* ii */
    GM_STACK_CHECK(&F, 337u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&gm_l0));
    if (t2) {
        gm_tbil905j7kv47 t3;
        gm_f_one_08qg1op((void *)&t3, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
        uint64_t t5 = (uint64_t)t4;
        uint64_t x8 = t5;
        uint64_t r6 = (uint64_t)(x8 - ((uint64_t)1ULL)); bool o7 = r6 > x8;
        if (o7) gm_trap("integer overflow in `-`", gm_src4pc97o88riqc, 36, 63);
        uint64_t t9 = r6;
        gm_tbil905j7kv47 t10;
        gm_f_shl_qqecl81((void *)&t10, (void *)NULL, cx, NULL, &t3, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t11;
        gm_f_one_08qg1op((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_sub_pktm5cr((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, &t10, &t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        gm_tbil905j7kv47 t12;
        gm_f_one_08qg1op((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
        uint64_t t14 = (uint64_t)t13;
        gm_tbil905j7kv47 t15;
        gm_f_shl_qqecl81((void *)&t15, (void *)NULL, cx, NULL, &t12, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t16;
        gm_f_one_08qg1op((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_sub_pktm5cr((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, &t15, &t16);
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
inline __attribute__((aligned(4))) void gm_f_ii_max_gtp5h90_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0) {
    struct gm_fr_ii_max_gtp5h90 F;
    gm_tuglhjjmj2g58 gm_l0; /* ii */
    GM_STACK_CHECK(&F, 337u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&gm_l0));
    if (t2) {
        gm_tbil905j7kv47 t3;
        gm_f_one_08qg1op_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
        uint64_t t5 = (uint64_t)t4;
        uint64_t x8 = t5;
        uint64_t r6 = (uint64_t)(x8 - ((uint64_t)1ULL)); bool o7 = r6 > x8;
        if (o7) gm_trap("integer overflow in `-`", gm_src4pc97o88riqc, 36, 63);
        uint64_t t9 = r6;
        gm_tbil905j7kv47 t10;
        gm_f_shl_qqecl81_sso7d0d((void *)&t10, (void *)NULL, cx, NULL, &t3, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t11;
        gm_f_one_08qg1op_sso7d0d((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_sub_pktm5cr_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, &t10, &t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        gm_tbil905j7kv47 t12;
        gm_f_one_08qg1op_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
        uint64_t t14 = (uint64_t)t13;
        gm_tbil905j7kv47 t15;
        gm_f_shl_qqecl81_sso7d0d((void *)&t15, (void *)NULL, cx, NULL, &t12, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t16;
        gm_f_one_08qg1op_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_sub_pktm5cr_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, &t15, &t16);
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
inline __attribute__((aligned(4))) void gm_f_ii_min_lku7pdi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0) {
    struct gm_fr_ii_min_lku7pdi F;
    gm_tuglhjjmj2g58 gm_l0; /* ii */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&gm_l0));
    if (t2) {
        gm_tbil905j7kv47 t3;
        gm_f_one_08qg1op((void *)&t3, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
        uint64_t t5 = (uint64_t)t4;
        uint64_t x8 = t5;
        uint64_t r6 = (uint64_t)(x8 - ((uint64_t)1ULL)); bool o7 = r6 > x8;
        if (o7) gm_trap("integer overflow in `-`", gm_src4pc97o88riqc, 31, 63);
        uint64_t t9 = r6;
        gm_tbil905j7kv47 t10;
        gm_f_shl_qqecl81((void *)&t10, (void *)NULL, cx, NULL, &t3, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_neg_agd5c5k((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    gm_f_zero_s25l990((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL);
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
inline __attribute__((aligned(4))) void gm_f_ii_min_lku7pdi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0) {
    struct gm_fr_ii_min_lku7pdi F;
    gm_tuglhjjmj2g58 gm_l0; /* ii */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&gm_l0));
    if (t2) {
        gm_tbil905j7kv47 t3;
        gm_f_one_08qg1op_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
        uint64_t t5 = (uint64_t)t4;
        uint64_t x8 = t5;
        uint64_t r6 = (uint64_t)(x8 - ((uint64_t)1ULL)); bool o7 = r6 > x8;
        if (o7) gm_trap("integer overflow in `-`", gm_src4pc97o88riqc, 31, 63);
        uint64_t t9 = r6;
        gm_tbil905j7kv47 t10;
        gm_f_shl_qqecl81_sso7d0d((void *)&t10, (void *)NULL, cx, NULL, &t3, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_neg_agd5c5k_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    gm_f_zero_s25l990_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_ii_ucty_b40h5ot(gm_cs2lqoac0a5ng4 a0);
__attribute__((aligned(4))) void gm_f_int_binary_kp3u7i8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_int_binary_kp3u7i8 F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_ts6oqppjh0ba3 gm_l3; /* op */
    gm_t88rcucg1b7uk gm_l4; /* lt */
    gm_b16_8 gm_l5; /* a */
    gm_b16_8 gm_l6; /* b */
    gm_tuglhjjmj2g58 gm_l7; /* ii */
    gm_b16_8 gm_l8; /* c */
    gm_b16_8 gm_l9; /* loc */
    gm_t9qkh0rsooc8d gm_l10; /* fl */
    gm_t9qkh0rsooc8d gm_l11; /* fl */
    gm_t9qkh0rsooc8d gm_l12; /* fl */
    gm_b16_8 gm_l13; /* sym */
    gm_b16_8 gm_l14; /* u */
    gm_b16_8 gm_l15; /* raw */
    gm_b16_8 gm_l16; /* name */
    gm_b16_8 gm_l17; /* r */
    gm_b16_8 gm_l18; /* o */
    gm_b16_8 gm_l19; /* x */
    gm_b16_8 gm_l20; /* min */
    gm_b16_8 gm_l21; /* max */
    gm_b16_8 gm_l22; /* sat */
    gm_t9qkh0rsooc8d gm_l23; /* fl */
    gm_b16_8 gm_l24; /* n */
    gm_b16_8 gm_l25; /* raw */
    gm_b16_8 gm_l26; /* norm */
    gm_b16_8 gm_l27; /* r */
    gm_b16_8 gm_l28; /* o */
    gm_b16_8 gm_l29; /* sat */
    gm_b16_8 gm_l30; /* sym */
    gm_b16_8 gm_l31; /* min */
    gm_b16_8 gm_l32; /* r */
    gm_b16_8 gm_l33; /* s */
    GM_STACK_CHECK(&F, 5527u);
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
    gm_tqcc6dmlne11b gm_l34;
    gm_t5o0tpv5jka2l gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    gm_t5o0tpv5jka2l gm_l39;
    gm_taari1s0m51a7 gm_l40;
    uint8_t gm_l41;
    uint8_t gm_l42;
    gm_t5o0tpv5jka2l gm_l43;
    {
        void * t45 = gm_l0;
        gm_t88rcucg1b7uk t46 = gm_l4;
        gm_f_int_info_2tcdf1n((void *)&gm_l34, (void *)NULL, cx, NULL, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l34))[16] != 0);
        if (!t47) gm_trap("unwrap of null", gm_src4pc97o88riqc, 99, 11);
        gm_tuglhjjmj2g58 t48 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l34));
        gm_l7 = t48;
        gm_tuglhjjmj2g58 t49 = gm_l7;
        gm_b16_8 t50 = gm_f_ii_cty_i2b4e03(GM_CONV(gm_cs2lqoac0a5ng4, t49));
        gm_l8 = t50;
        void * t51 = gm_l0;
        void * t52 = GM_LD(void *, ((uint8_t *)t51));
        gm_tl874t2atnlh3 t53 = gm_l1;
        gm_b16_8 t54 = gm_f_src_loc_lrhtj7i((void *)NULL, cx, NULL, t52, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t54;
        {
            {
                {
                    {
                        {
                            {
                                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)0ULL));
                                if (!t56) {
                                    goto gm_lb4;
                                }
                                gm_t9qkh0rsooc8d t57 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
                                gm_l10 = t57;
                                goto gm_lb3;
                            }
gm_lb4:;
                            {
                                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t59 = (uint8_t)(t58 == ((uint8_t)1ULL));
                                if (!t59) {
                                    goto gm_lb5;
                                }
                                gm_t9qkh0rsooc8d t60 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
                                gm_l10 = t60;
                                goto gm_lb3;
                            }
gm_lb5:;
                            {
                                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t62 = (uint8_t)(t61 == ((uint8_t)2ULL));
                                if (!t62) {
                                    goto gm_lb6;
                                }
                                gm_t9qkh0rsooc8d t63 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
                                gm_l10 = t63;
                                goto gm_lb3;
                            }
gm_lb6:;
                            goto gm_lb2;
                        }
gm_lb3:;
                        gm_t9qkh0rsooc8d t64 = gm_l10;
                        uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&t64) + 0));
                        uint8_t t66 = (uint8_t)((t65 == ((uint8_t)1ULL)));
                        gm_t9qkh0rsooc8d t67;
                        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)1ULL));
                        if (t66) {
                            gm_l36 = ((uint8_t)1);
                        } else {
                            gm_t9qkh0rsooc8d t68 = gm_l10;
                            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&t68) + 0));
                            uint8_t t70 = (uint8_t)((t69 == ((uint8_t)0ULL)));
                            gm_t9qkh0rsooc8d t71;
                            GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)0ULL));
                            if (t70) {
                                void * t72 = gm_l0;
                                void * t73 = GM_LD(void *, ((uint8_t *)t72));
                                uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t73) + 1240));
                                uint8_t t75 = (uint8_t)!t74;
                                gm_l37 = t75;
                            } else {
                                gm_l37 = ((uint8_t)0);
                            }
                            uint8_t t76 = gm_l37;
                            gm_l36 = t76;
                        }
                        uint8_t t77 = gm_l36;
                        if (t77) {
                            {
                                {
                                    uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)0ULL));
                                    if (!t79) {
                                        goto gm_lb8;
                                    }
                                    gm_b16_8 t80;
                                    GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sajhum9b4nr96));
                                    GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(1));
                                    gm_l13 = t80;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                {
                                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)1ULL));
                                    if (!t82) {
                                        goto gm_lb9;
                                    }
                                    gm_b16_8 t83;
                                    GM_ST(void *, (uint8_t *)&t83, (void *)(gm_skolmnfc0ccbd));
                                    GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(1));
                                    gm_l13 = t83;
                                    goto gm_lb7;
                                }
gm_lb9:;
                                {
                                    gm_b16_8 t84;
                                    GM_ST(void *, (uint8_t *)&t84, (void *)(gm_s6s96daqmhcs9));
                                    GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(1));
                                    gm_l13 = t84;
                                    goto gm_lb7;
                                }
gm_lb10:;
                                gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 105, 31);
                            }
gm_lb7:;
                            gm_tuglhjjmj2g58 t85 = gm_l7;
                            gm_b16_8 t86 = gm_f_ii_ucty_b40h5ot(GM_CONV(gm_cs2lqoac0a5ng4, t85));
                            gm_l14 = t86;
                            {
                                gm_b16_8 t87 = gm_l8;
                                gm_b16_8 t88 = gm_l14;
                                gm_b16_8 t89 = gm_l5;
                                gm_b16_8 t90 = gm_l13;
                                gm_b16_8 t91 = gm_l14;
                                gm_b16_8 t92 = gm_l6;
                                gm_tif3elqk01bdl t93;
                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t87);
                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t88);
                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 32), t89);
                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 48), t90);
                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 64), t91);
                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 80), t92);
                                gm_b16_8 t94 = gm_f_format_21ahlbb((void *)NULL, cx, NULL, &t93);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l15 = t94;
                            }
                            {
                                void * t95 = gm_l0;
                                gm_t88rcucg1b7uk t96 = gm_l2;
                                gm_tuglhjjmj2g58 t97 = gm_l7;
                                gm_b16_8 t98 = gm_l15;
                                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
                                gm_b16_8 t100 = gm_f_normalize_jch381e((void *)NULL, cx, NULL, t97, t99);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t101 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t95, t96, t100);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t101);
                                goto gm_fdone;
                            }
                        }
                    }
                    {
                        {
                            {
                                uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t103 = (uint8_t)(t102 == ((uint8_t)0ULL));
                                if (!t103) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t104;
                                GM_ST(void *, (uint8_t *)&t104, (void *)(gm_s4o70d89183c2));
                                GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(3));
                                gm_l16 = t104;
                                goto gm_lb11;
                            }
gm_lb12:;
                            {
                                uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t106 = (uint8_t)(t105 == ((uint8_t)1ULL));
                                if (!t106) {
                                    goto gm_lb13;
                                }
                                gm_b16_8 t107;
                                GM_ST(void *, (uint8_t *)&t107, (void *)(gm_snqbu1qqmr5lp));
                                GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(3));
                                gm_l16 = t107;
                                goto gm_lb11;
                            }
gm_lb13:;
                            {
                                gm_b16_8 t108;
                                GM_ST(void *, (uint8_t *)&t108, (void *)(gm_smpmbscbko3gk));
                                GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(3));
                                gm_l16 = t108;
                                goto gm_lb11;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 114, 28);
                        }
gm_lb11:;
                        void * t109 = gm_l0;
                        uint32_t t110 = gm_f_fresh_5kokjmg(t109);
                        gm_t88rcucg1b7uk t111;
                        GM_ST(uint32_t, ((uint8_t *)&t111 + 0), t110);
                        gm_b16_8 t112 = gm_f_format_jagvq3q((void *)NULL, cx, NULL, t111);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t112;
                        void * t113 = gm_l0;
                        uint32_t t114 = gm_f_fresh_5kokjmg(t113);
                        gm_t88rcucg1b7uk t115;
                        GM_ST(uint32_t, ((uint8_t *)&t115 + 0), t114);
                        gm_b16_8 t116 = gm_f_format_v2sfrt0((void *)NULL, cx, NULL, t115);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l18 = t116;
                        {
                            {
                                gm_b16_8 t117 = gm_l16;
                                gm_b16_8 t118;
                                GM_ST(void *, (uint8_t *)&t118, (void *)(gm_smpmbscbko3gk));
                                GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(3));
                                uint8_t t119 = (gm_eq0iqiubfm7e(((uint8_t *)&t117), ((uint8_t *)&t118)));
                                if (!t119) {
                                    goto gm_lb16;
                                }
                                uint8_t t120 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                                if (!t120) {
                                    goto gm_lb16;
                                }
                                gm_b16_8 t121 = gm_l8;
                                gm_b16_8 t122;
                                GM_ST(void *, (uint8_t *)&t122, (void *)(gm_s1a1r1qe3ssot));
                                GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(8));
                                uint8_t t123 = (gm_eq0iqiubfm7e(((uint8_t *)&t121), ((uint8_t *)&t122)));
                                if (!t123) {
                                    goto gm_lb16;
                                }
                                void * t124 = gm_l0;
                                gm_b16_8 t125 = gm_l8;
                                gm_b16_8 t126 = gm_l17;
                                gm_b16_8 t127 = gm_l18;
                                gm_b16_8 t128 = gm_l5;
                                gm_b16_8 t129 = gm_l6;
                                gm_b16_8 t130 = gm_l17;
                                gm_tif3elqk01bdl t131;
                                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 0), t125);
                                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 16), t126);
                                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 32), t127);
                                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 48), t128);
                                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 64), t129);
                                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 80), t130);
                                gm_b0_1 t132 = gm_f_linef_qi8elfs((void *)NULL, cx, NULL, t124, &t131);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb15;
                            }
gm_lb16:;
                            {
                                {
                                    gm_b16_8 t133 = gm_l16;
                                    gm_b16_8 t134;
                                    GM_ST(void *, (uint8_t *)&t134, (void *)(gm_snqbu1qqmr5lp));
                                    GM_ST(uintptr_t, (uint8_t *)&t134 + 8, (uintptr_t)(3));
                                    uint8_t t135 = (gm_eq0iqiubfm7e(((uint8_t *)&t133), ((uint8_t *)&t134)));
                                    if (!t135) {
                                        goto gm_lb18;
                                    }
                                    uint8_t t136 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                                    uint8_t t137 = (uint8_t)!t136;
                                    if (!t137) {
                                        goto gm_lb18;
                                    }
                                    void * t138 = gm_l0;
                                    uint32_t t139 = gm_f_fresh_5kokjmg(t138);
                                    gm_t88rcucg1b7uk t140;
                                    GM_ST(uint32_t, ((uint8_t *)&t140 + 0), t139);
                                    gm_b16_8 t141 = gm_f_format_otgiqbn((void *)NULL, cx, NULL, t140);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l19 = t141;
                                    {
                                        void * t142 = gm_l0;
                                        gm_b16_8 t143 = gm_l8;
                                        gm_b16_8 t144 = gm_l19;
                                        gm_b16_8 t145 = gm_l5;
                                        gm_tfeab279c16rr t146;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t146 + 0), t143);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t146 + 16), t144);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t146 + 32), t145);
                                        gm_b0_1 t147 = gm_f_linef_dpq84co((void *)NULL, cx, NULL, t142, &t146);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        void * t148 = gm_l0;
                                        gm_b16_8 t149 = gm_l8;
                                        gm_b16_8 t150 = gm_l17;
                                        gm_b16_8 t151 = gm_l8;
                                        gm_b16_8 t152 = gm_l19;
                                        gm_b16_8 t153 = gm_l6;
                                        gm_b16_8 t154 = gm_l18;
                                        gm_b16_8 t155 = gm_l17;
                                        gm_b16_8 t156 = gm_l19;
                                        gm_tg1t0c5hkovn5 t157;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 0), t149);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 16), t150);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 32), t151);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 48), t152);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 64), t153);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 80), t154);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 96), t155);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 112), t156);
                                        gm_b0_1 t158 = gm_f_linef_rb04pc9((void *)NULL, cx, NULL, t148, &t157);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb17;
                                }
gm_lb18:;
                                void * t159 = gm_l0;
                                gm_b16_8 t160 = gm_l8;
                                gm_b16_8 t161 = gm_l17;
                                gm_b16_8 t162 = gm_l18;
                                gm_b16_8 t163 = gm_l16;
                                gm_b16_8 t164 = gm_l5;
                                gm_b16_8 t165 = gm_l6;
                                gm_b16_8 t166 = gm_l17;
                                gm_th2d9c7aju8hp t167;
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 0), t160);
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 16), t161);
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 32), t162);
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 48), t163);
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 64), t164);
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 80), t165);
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 96), t166);
                                gm_b0_1 t168 = gm_f_linef_r08knlm((void *)NULL, cx, NULL, t159, &t167);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb17:;
                        }
gm_lb15:;
                    }
                    {
                        gm_tuglhjjmj2g58 t169 = gm_l7;
                        uint8_t t170 = gm_f_ii_exact_g6a19dp(GM_CONV(gm_cs2lqoac0a5ng4, t169));
                        uint8_t t171 = (uint8_t)!t170;
                        if (t171) {
                            {
                                void * t172 = gm_l0;
                                gm_t88rcucg1b7uk t173 = gm_l4;
                                gm_tuglhjjmj2g58 t174 = gm_l7;
                                gm_tbil905j7kv47 t175;
                                gm_f_ii_min_lku7pdi((void *)&t175, (void *)NULL, cx, NULL, t174);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t176 = gm_f_int_lit_ai37456((void *)NULL, cx, NULL, t172, t173, &t175);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l20 = t176;
                            }
                            {
                                void * t177 = gm_l0;
                                gm_t88rcucg1b7uk t178 = gm_l4;
                                gm_tuglhjjmj2g58 t179 = gm_l7;
                                gm_tbil905j7kv47 t180;
                                gm_f_ii_max_gtp5h90((void *)&t180, (void *)NULL, cx, NULL, t179);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t181 = gm_f_int_lit_ai37456((void *)NULL, cx, NULL, t177, t178, &t180);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l21 = t181;
                            }
                            {
                                void * t182 = gm_l0;
                                gm_b16_8 t183 = gm_l18;
                                gm_b16_8 t184 = gm_l18;
                                gm_b16_8 t185 = gm_l17;
                                gm_b16_8 t186 = gm_l20;
                                gm_b16_8 t187 = gm_l17;
                                gm_b16_8 t188 = gm_l21;
                                gm_tif3elqk01bdl t189;
                                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 0), t183);
                                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 16), t184);
                                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 32), t185);
                                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 48), t186);
                                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 64), t187);
                                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 80), t188);
                                gm_b0_1 t190 = gm_f_linef_calnga5((void *)NULL, cx, NULL, t182, &t189);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        gm_b16_8 t191;
                        GM_ST(void *, (uint8_t *)&t191, (void *)(gm_svubtddeidu1d));
                        GM_ST(uintptr_t, (uint8_t *)&t191 + 8, (uintptr_t)(1));
                        gm_l22 = t191;
                        uint8_t t192 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                        if (t192) {
                            {
                                {
                                    uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t194 = (uint8_t)(t193 == ((uint8_t)0ULL));
                                    if (!t194) {
                                        goto gm_lb20;
                                    }
                                    gm_b16_8 t195 = gm_l6;
                                    gm_tnpifv20irnph t196;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t196 + 0), t195);
                                    gm_b16_8 t197 = gm_f_format_o8nngn3((void *)NULL, cx, NULL, t196);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&t197));
                                    gm_l22 = t198;
                                    goto gm_lb19;
                                }
gm_lb20:;
                                {
                                    uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)1ULL));
                                    if (!t200) {
                                        goto gm_lb21;
                                    }
                                    gm_b16_8 t201 = gm_l6;
                                    gm_tnpifv20irnph t202;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t202 + 0), t201);
                                    gm_b16_8 t203 = gm_f_format_uhjjs86((void *)NULL, cx, NULL, t202);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&t203));
                                    gm_l22 = t204;
                                    goto gm_lb19;
                                }
gm_lb21:;
                                {
                                    gm_b16_8 t205 = gm_l5;
                                    gm_b16_8 t206 = gm_l6;
                                    gm_t6j6smj7qoctu t207;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t207 + 0), t205);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t207 + 16), t206);
                                    gm_b16_8 t208 = gm_f_format_kr44ep8((void *)NULL, cx, NULL, &t207);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t209 = GM_LD(gm_b16_8, ((uint8_t *)&t208));
                                    gm_l22 = t209;
                                    goto gm_lb19;
                                }
gm_lb22:;
                                gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 142, 17);
                            }
gm_lb19:;
                        } else {
                            {
                                {
                                    uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t211 = (uint8_t)(t210 == ((uint8_t)1ULL));
                                    if (!t211) {
                                        goto gm_lb24;
                                    }
                                    gm_l38 = ((uint8_t)1);
                                    goto gm_lb23;
                                }
gm_lb24:;
                                {
                                    gm_l38 = ((uint8_t)0);
                                    goto gm_lb23;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 147, 23);
                            }
gm_lb23:;
                            uint8_t t212 = gm_l38;
                            if (t212) {
                                gm_b16_8 t213;
                                GM_ST(void *, (uint8_t *)&t213, (void *)(gm_sicgmpca63jln));
                                GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(1));
                                gm_l22 = t213;
                            }
                        }
                    }
                    {
                        void * t214 = gm_l0;
                        gm_t9qkh0rsooc8d t215 = gm_l10;
                        gm_tuglhjjmj2g58 t216 = gm_l7;
                        gm_t88rcucg1b7uk t217 = gm_l4;
                        gm_t88rcucg1b7uk t218 = gm_l2;
                        gm_b16_8 t219 = gm_l17;
                        gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&t219));
                        gm_b16_8 t221 = gm_l18;
                        gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
                        gm_b16_8 t223 = gm_l22;
                        gm_b16_8 t224 = gm_l9;
                        gm_ts6oqppjh0ba3 t225 = gm_l3;
                        gm_b16_8 t226 = gm_f_binop_symbol_9ijp0eo(t225);
                        gm_f_finish_int_cr0p55i((void *)&gm_l39, (void *)NULL, cx, NULL, t214, t215, t216, t217, t218, t220, t222, t223, t224, t226);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t227 = (uint8_t)!((((uint8_t *)&gm_l39))[0] != 0);
                        if (t227) {
                        } else {
                            gm_t08olq97rscn3 t228 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l39) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t228);
                            goto gm_fdone;
                        }
                        gm_b16_8 t229 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l39) + 8));
                        GM_ST(uint8_t, (uint8_t *)&gm_l35 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l35 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l35 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 32, 0);
                        ((uint8_t *)&gm_l35)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l35 + 8), t229);
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                {
                    {
                        {
                            uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t231 = (uint8_t)(t230 == ((uint8_t)3ULL));
                            if (!t231) {
                                goto gm_lb28;
                            }
                            goto gm_lb27;
                        }
gm_lb28:;
                        {
                            uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t233 = (uint8_t)(t232 == ((uint8_t)6ULL));
                            if (!t233) {
                                goto gm_lb29;
                            }
                            goto gm_lb27;
                        }
gm_lb29:;
                        goto gm_lb26;
                    }
gm_lb27:;
                    gm_ts6oqppjh0ba3 t234 = gm_l3;
                    gm_taari1s0m51a7 t235 = gm_f_arith_flavor_e1m6u89(t234);
                    gm_l40 = t235;
                    uint8_t t236 = (uint8_t)((((uint8_t *)&gm_l40))[1] != 0);
                    if (t236) {
                        gm_t9qkh0rsooc8d t237 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l40));
                        gm_l23 = t237;
                    } else {
                        gm_t9qkh0rsooc8d t238;
                        GM_ST(uint8_t, ((uint8_t *)&t238 + 0), ((uint8_t)0ULL));
                        gm_l23 = t238;
                    }
                    void * t239 = gm_l0;
                    uint32_t t240 = gm_f_fresh_5kokjmg(t239);
                    gm_t88rcucg1b7uk t241;
                    GM_ST(uint32_t, ((uint8_t *)&t241 + 0), t240);
                    gm_b16_8 t242 = gm_f_format_norassj((void *)NULL, cx, NULL, t241);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l24 = t242;
                    void * t243 = gm_l0;
                    void * t244 = GM_LD(void *, ((uint8_t *)t243));
                    uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)t244) + 1240));
                    if (t245) {
                        {
                            void * t246 = gm_l0;
                            gm_b16_8 t247 = gm_l24;
                            gm_b16_8 t248 = gm_l6;
                            gm_t6j6smj7qoctu t249;
                            GM_ST(gm_b16_8, ((uint8_t *)&t249 + 0), t247);
                            GM_ST(gm_b16_8, ((uint8_t *)&t249 + 16), t248);
                            gm_b0_1 t250 = gm_f_linef_13gk771((void *)NULL, cx, NULL, t246, &t249);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t251 = gm_l0;
                            gm_b16_8 t252 = gm_l24;
                            uint32_t t253 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            gm_b16_8 t254 = gm_l24;
                            void * t255 = gm_l0;
                            void * t256 = GM_LD(void *, ((uint8_t *)t255));
                            void * t257 = (void *)(((uint8_t *)t256) + 8);
                            gm_t88rcucg1b7uk t258 = gm_l4;
                            gm_b16_8 t259 = gm_f_show_5qbi623((void *)NULL, cx, NULL, t257, t258);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t260 = gm_l9;
                            gm_tp6khiphboddr t261;
                            GM_ST(uint32_t, (uint8_t *)&t261 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t261 + 0), t252);
                            GM_ST(uint32_t, ((uint8_t *)&t261 + 16), t253);
                            GM_ST(gm_b16_8, ((uint8_t *)&t261 + 24), t254);
                            GM_ST(gm_b16_8, ((uint8_t *)&t261 + 40), t259);
                            GM_ST(gm_b16_8, ((uint8_t *)&t261 + 56), t260);
                            gm_b0_1 t262 = gm_f_linef_rf3vkph((void *)NULL, cx, NULL, t251, &t261);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    } else {
                        gm_tuglhjjmj2g58 t263 = gm_l7;
                        uint8_t t264 = gm_f_ii_exact_g6a19dp(GM_CONV(gm_cs2lqoac0a5ng4, t263));
                        if (t264) {
                            void * t265 = gm_l0;
                            gm_b16_8 t266 = gm_l24;
                            gm_b16_8 t267 = gm_l6;
                            uint32_t t268 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            uint32_t x271 = t268;
                            uint32_t r269 = (uint32_t)(x271 - ((uint32_t)1ULL)); bool o270 = r269 > x271;
                            if (o270) gm_trap("integer overflow in `-`", gm_src4pc97o88riqc, 159, 71);
                            uint32_t t272 = r269;
                            gm_td7tfovebirdn t273;
                            GM_ST(uint32_t, (uint8_t *)&t273 + 36, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t273 + 0), t266);
                            GM_ST(gm_b16_8, ((uint8_t *)&t273 + 16), t267);
                            GM_ST(uint32_t, ((uint8_t *)&t273 + 32), t272);
                            gm_b0_1 t274 = gm_f_linef_bbhpasi((void *)NULL, cx, NULL, t265, &t273);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t275 = gm_l0;
                            gm_b16_8 t276 = gm_l24;
                            gm_b16_8 t277 = gm_l6;
                            uint32_t t278 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            gm_td7tfovebirdn t279;
                            GM_ST(uint32_t, (uint8_t *)&t279 + 36, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t279 + 0), t276);
                            GM_ST(gm_b16_8, ((uint8_t *)&t279 + 16), t277);
                            GM_ST(uint32_t, ((uint8_t *)&t279 + 32), t278);
                            gm_b0_1 t280 = gm_f_linef_20g2f9r((void *)NULL, cx, NULL, t275, &t279);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    gm_ts6oqppjh0ba3 t281 = gm_l3;
                    uint8_t t282 = GM_LD(uint8_t, (((uint8_t *)&t281) + 0));
                    uint8_t t283 = (uint8_t)((t282 == ((uint8_t)6ULL)));
                    gm_ts6oqppjh0ba3 t284;
                    GM_ST(uint8_t, (uint8_t *)&t284 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t284 + 0), ((uint8_t)6ULL));
                    if (t283) {
                        void * t285 = gm_l0;
                        gm_t88rcucg1b7uk t286 = gm_l2;
                        gm_b16_8 t287 = gm_l8;
                        gm_b16_8 t288 = gm_l5;
                        gm_b16_8 t289 = gm_l24;
                        gm_tfeab279c16rr t290;
                        GM_ST(gm_b16_8, ((uint8_t *)&t290 + 0), t287);
                        GM_ST(gm_b16_8, ((uint8_t *)&t290 + 16), t288);
                        GM_ST(gm_b16_8, ((uint8_t *)&t290 + 32), t289);
                        gm_b16_8 t291 = gm_f_format_hb3htfv((void *)NULL, cx, NULL, &t290);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t292 = GM_LD(gm_b16_8, ((uint8_t *)&t291));
                        gm_b16_8 t293 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t285, t286, t292);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t293);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t294 = gm_l8;
                        gm_tuglhjjmj2g58 t295 = gm_l7;
                        gm_b16_8 t296 = gm_f_ii_ucty_b40h5ot(GM_CONV(gm_cs2lqoac0a5ng4, t295));
                        gm_b16_8 t297 = gm_l5;
                        gm_b16_8 t298 = gm_l24;
                        gm_t0uuhaljsf410 t299;
                        GM_ST(gm_b16_8, ((uint8_t *)&t299 + 0), t294);
                        GM_ST(gm_b16_8, ((uint8_t *)&t299 + 16), t296);
                        GM_ST(gm_b16_8, ((uint8_t *)&t299 + 32), t297);
                        GM_ST(gm_b16_8, ((uint8_t *)&t299 + 48), t298);
                        gm_b16_8 t300 = gm_f_format_eb9vbgb((void *)NULL, cx, NULL, &t299);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l25 = t300;
                    }
                    gm_tuglhjjmj2g58 t301 = gm_l7;
                    gm_b16_8 t302 = gm_l25;
                    gm_b16_8 t303 = GM_LD(gm_b16_8, ((uint8_t *)&t302));
                    gm_b16_8 t304 = gm_f_normalize_jch381e((void *)NULL, cx, NULL, t301, t303);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t304;
                    gm_t9qkh0rsooc8d t305 = gm_l23;
                    uint8_t t306 = GM_LD(uint8_t, (((uint8_t *)&t305) + 0));
                    uint8_t t307 = (uint8_t)((t306 == ((uint8_t)1ULL)));
                    gm_t9qkh0rsooc8d t308;
                    GM_ST(uint8_t, ((uint8_t *)&t308 + 0), ((uint8_t)1ULL));
                    if (t307) {
                        gm_l41 = ((uint8_t)1);
                    } else {
                        gm_t9qkh0rsooc8d t309 = gm_l23;
                        uint8_t t310 = GM_LD(uint8_t, (((uint8_t *)&t309) + 0));
                        uint8_t t311 = (uint8_t)((t310 == ((uint8_t)0ULL)));
                        gm_t9qkh0rsooc8d t312;
                        GM_ST(uint8_t, ((uint8_t *)&t312 + 0), ((uint8_t)0ULL));
                        if (t311) {
                            void * t313 = gm_l0;
                            void * t314 = GM_LD(void *, ((uint8_t *)t313));
                            uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)t314) + 1240));
                            uint8_t t316 = (uint8_t)!t315;
                            gm_l42 = t316;
                        } else {
                            gm_l42 = ((uint8_t)0);
                        }
                        uint8_t t317 = gm_l42;
                        gm_l41 = t317;
                    }
                    uint8_t t318 = gm_l41;
                    if (t318) {
                        void * t319 = gm_l0;
                        gm_t88rcucg1b7uk t320 = gm_l2;
                        gm_b16_8 t321 = gm_l26;
                        gm_b16_8 t322 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t319, t320, t321);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t322);
                        goto gm_fdone;
                    }
                    void * t323 = gm_l0;
                    uint32_t t324 = gm_f_fresh_5kokjmg(t323);
                    gm_t88rcucg1b7uk t325;
                    GM_ST(uint32_t, ((uint8_t *)&t325 + 0), t324);
                    gm_b16_8 t326 = gm_f_format_jagvq3q((void *)NULL, cx, NULL, t325);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l27 = t326;
                    {
                        void * t327 = gm_l0;
                        gm_b16_8 t328 = gm_l8;
                        gm_b16_8 t329 = gm_l27;
                        gm_b16_8 t330 = gm_l26;
                        gm_tfeab279c16rr t331;
                        GM_ST(gm_b16_8, ((uint8_t *)&t331 + 0), t328);
                        GM_ST(gm_b16_8, ((uint8_t *)&t331 + 16), t329);
                        GM_ST(gm_b16_8, ((uint8_t *)&t331 + 32), t330);
                        gm_b0_1 t332 = gm_f_linef_dpq84co((void *)NULL, cx, NULL, t327, &t331);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t333 = gm_l0;
                    uint32_t t334 = gm_f_fresh_5kokjmg(t333);
                    gm_t88rcucg1b7uk t335;
                    GM_ST(uint32_t, ((uint8_t *)&t335 + 0), t334);
                    gm_b16_8 t336 = gm_f_format_v2sfrt0((void *)NULL, cx, NULL, t335);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l28 = t336;
                    {
                        void * t337 = gm_l0;
                        gm_b16_8 t338 = gm_l28;
                        gm_b16_8 t339 = gm_l8;
                        gm_b16_8 t340 = gm_l27;
                        gm_b16_8 t341 = gm_l24;
                        gm_b16_8 t342 = gm_l5;
                        gm_tud7oovfvnf43 t343;
                        GM_ST(gm_b16_8, ((uint8_t *)&t343 + 0), t338);
                        GM_ST(gm_b16_8, ((uint8_t *)&t343 + 16), t339);
                        GM_ST(gm_b16_8, ((uint8_t *)&t343 + 32), t340);
                        GM_ST(gm_b16_8, ((uint8_t *)&t343 + 48), t341);
                        GM_ST(gm_b16_8, ((uint8_t *)&t343 + 64), t342);
                        gm_b0_1 t344 = gm_f_linef_gh0ah67((void *)NULL, cx, NULL, t337, &t343);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t345 = gm_l5;
                    gm_tnpifv20irnph t346;
                    GM_ST(gm_b16_8, ((uint8_t *)&t346 + 0), t345);
                    gm_b16_8 t347 = gm_f_format_o8nngn3((void *)NULL, cx, NULL, t346);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t347;
                    {
                        void * t348 = gm_l0;
                        gm_t9qkh0rsooc8d t349 = gm_l23;
                        gm_tuglhjjmj2g58 t350 = gm_l7;
                        gm_t88rcucg1b7uk t351 = gm_l4;
                        gm_t88rcucg1b7uk t352 = gm_l2;
                        gm_b16_8 t353 = gm_l27;
                        gm_b16_8 t354 = GM_LD(gm_b16_8, ((uint8_t *)&t353));
                        gm_b16_8 t355 = gm_l28;
                        gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)&t355));
                        gm_b16_8 t357 = gm_l29;
                        gm_b16_8 t358 = GM_LD(gm_b16_8, ((uint8_t *)&t357));
                        gm_b16_8 t359 = gm_l9;
                        gm_b16_8 t360;
                        GM_ST(void *, (uint8_t *)&t360, (void *)(gm_si62ejtp0vbct));
                        GM_ST(uintptr_t, (uint8_t *)&t360 + 8, (uintptr_t)(2));
                        gm_f_finish_int_cr0p55i((void *)&gm_l43, (void *)NULL, cx, NULL, t348, t349, t350, t351, t352, t354, t356, t358, t359, t360);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t361 = (uint8_t)!((((uint8_t *)&gm_l43))[0] != 0);
                    if (t361) {
                    } else {
                        gm_t08olq97rscn3 t362 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l43) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t362);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t363 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l43) + 8));
                        GM_ST(uint8_t, (uint8_t *)&gm_l35 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l35 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l35 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 32, 0);
                        ((uint8_t *)&gm_l35)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l35 + 8), t363);
                    }
                    goto gm_lb1;
                }
gm_lb26:;
            }
            {
                {
                    {
                        {
                            uint8_t t364 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t365 = (uint8_t)(t364 == ((uint8_t)4ULL));
                            if (!t365) {
                                goto gm_lb32;
                            }
                            goto gm_lb31;
                        }
gm_lb32:;
                        {
                            uint8_t t366 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t367 = (uint8_t)(t366 == ((uint8_t)5ULL));
                            if (!t367) {
                                goto gm_lb33;
                            }
                            goto gm_lb31;
                        }
gm_lb33:;
                        goto gm_lb30;
                    }
gm_lb31:;
                    gm_ts6oqppjh0ba3 t368 = gm_l3;
                    gm_b16_8 t369 = gm_f_binop_symbol_9ijp0eo(t368);
                    gm_l30 = t369;
                    {
                        void * t370 = gm_l0;
                        gm_b16_8 t371 = gm_l6;
                        gm_b16_8 t372 = gm_l9;
                        gm_t6j6smj7qoctu t373;
                        GM_ST(gm_b16_8, ((uint8_t *)&t373 + 0), t371);
                        GM_ST(gm_b16_8, ((uint8_t *)&t373 + 16), t372);
                        gm_b0_1 t374 = gm_f_linef_a8sab3a((void *)NULL, cx, NULL, t370, &t373);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t375 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                    if (t375) {
                        {
                            void * t376 = gm_l0;
                            gm_t88rcucg1b7uk t377 = gm_l4;
                            gm_tuglhjjmj2g58 t378 = gm_l7;
                            gm_tbil905j7kv47 t379;
                            gm_f_ii_min_lku7pdi((void *)&t379, (void *)NULL, cx, NULL, t378);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t380 = gm_f_int_lit_ai37456((void *)NULL, cx, NULL, t376, t377, &t379);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l31 = t380;
                        }
                        {
                            void * t381 = gm_l0;
                            gm_b16_8 t382 = gm_l5;
                            gm_b16_8 t383 = gm_l31;
                            gm_b16_8 t384 = gm_l6;
                            gm_b16_8 t385 = gm_l8;
                            gm_b16_8 t386 = gm_l30;
                            gm_b16_8 t387 = gm_l9;
                            gm_tif3elqk01bdl t388;
                            GM_ST(gm_b16_8, ((uint8_t *)&t388 + 0), t382);
                            GM_ST(gm_b16_8, ((uint8_t *)&t388 + 16), t383);
                            GM_ST(gm_b16_8, ((uint8_t *)&t388 + 32), t384);
                            GM_ST(gm_b16_8, ((uint8_t *)&t388 + 48), t385);
                            GM_ST(gm_b16_8, ((uint8_t *)&t388 + 64), t386);
                            GM_ST(gm_b16_8, ((uint8_t *)&t388 + 80), t387);
                            gm_b0_1 t389 = gm_f_linef_v6ea1vv((void *)NULL, cx, NULL, t381, &t388);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    gm_ts6oqppjh0ba3 t390 = gm_l3;
                    uint8_t t391 = GM_LD(uint8_t, (((uint8_t *)&t390) + 0));
                    uint8_t t392 = (uint8_t)((t391 == ((uint8_t)4ULL)));
                    gm_ts6oqppjh0ba3 t393;
                    GM_ST(uint8_t, (uint8_t *)&t393 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t393 + 0), ((uint8_t)4ULL));
                    if (t392) {
                        gm_b16_8 t394 = gm_l5;
                        gm_b16_8 t395 = gm_l6;
                        gm_t6j6smj7qoctu t396;
                        GM_ST(gm_b16_8, ((uint8_t *)&t396 + 0), t394);
                        GM_ST(gm_b16_8, ((uint8_t *)&t396 + 16), t395);
                        gm_b16_8 t397 = gm_f_format_e0d41cg((void *)NULL, cx, NULL, &t396);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t398 = GM_LD(gm_b16_8, ((uint8_t *)&t397));
                        gm_l32 = t398;
                    } else {
                        gm_b16_8 t399 = gm_l5;
                        gm_b16_8 t400 = gm_l6;
                        gm_t6j6smj7qoctu t401;
                        GM_ST(gm_b16_8, ((uint8_t *)&t401 + 0), t399);
                        GM_ST(gm_b16_8, ((uint8_t *)&t401 + 16), t400);
                        gm_b16_8 t402 = gm_f_format_4q9e8cc((void *)NULL, cx, NULL, &t401);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t403 = GM_LD(gm_b16_8, ((uint8_t *)&t402));
                        gm_l32 = t403;
                    }
                    {
                        void * t404 = gm_l0;
                        gm_t88rcucg1b7uk t405 = gm_l2;
                        gm_b16_8 t406 = gm_l8;
                        gm_b16_8 t407 = gm_l32;
                        gm_t6j6smj7qoctu t408;
                        GM_ST(gm_b16_8, ((uint8_t *)&t408 + 0), t406);
                        GM_ST(gm_b16_8, ((uint8_t *)&t408 + 16), t407);
                        gm_b16_8 t409 = gm_f_format_3vtl3te((void *)NULL, cx, NULL, &t408);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&t409));
                        gm_b16_8 t411 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t404, t405, t410);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l35 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l35 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l35 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 32, 0);
                        ((uint8_t *)&gm_l35)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l35 + 8), t411);
                    }
                    goto gm_lb1;
                }
gm_lb30:;
                {
                    {
                        {
                            uint8_t t412 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t413 = (uint8_t)(t412 == ((uint8_t)7ULL));
                            if (!t413) {
                                goto gm_lb36;
                            }
                            goto gm_lb35;
                        }
gm_lb36:;
                        {
                            uint8_t t414 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t415 = (uint8_t)(t414 == ((uint8_t)8ULL));
                            if (!t415) {
                                goto gm_lb37;
                            }
                            goto gm_lb35;
                        }
gm_lb37:;
                        {
                            uint8_t t416 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t417 = (uint8_t)(t416 == ((uint8_t)9ULL));
                            if (!t417) {
                                goto gm_lb38;
                            }
                            goto gm_lb35;
                        }
gm_lb38:;
                        goto gm_lb34;
                    }
gm_lb35:;
                    {
                        {
                            uint8_t t418 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t419 = (uint8_t)(t418 == ((uint8_t)7ULL));
                            if (!t419) {
                                goto gm_lb40;
                            }
                            gm_b16_8 t420;
                            GM_ST(void *, (uint8_t *)&t420, (void *)(gm_smerqm8g793l6));
                            GM_ST(uintptr_t, (uint8_t *)&t420 + 8, (uintptr_t)(1));
                            gm_l33 = t420;
                            goto gm_lb39;
                        }
gm_lb40:;
                        {
                            uint8_t t421 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t422 = (uint8_t)(t421 == ((uint8_t)8ULL));
                            if (!t422) {
                                goto gm_lb41;
                            }
                            gm_b16_8 t423;
                            GM_ST(void *, (uint8_t *)&t423, (void *)(gm_s2u5posfkbgnq));
                            GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(1));
                            gm_l33 = t423;
                            goto gm_lb39;
                        }
gm_lb41:;
                        {
                            gm_b16_8 t424;
                            GM_ST(void *, (uint8_t *)&t424, (void *)(gm_srs1vrn2uaams));
                            GM_ST(uintptr_t, (uint8_t *)&t424 + 8, (uintptr_t)(1));
                            gm_l33 = t424;
                            goto gm_lb39;
                        }
gm_lb42:;
                        gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 185, 25);
                    }
gm_lb39:;
                    {
                        void * t425 = gm_l0;
                        gm_t88rcucg1b7uk t426 = gm_l2;
                        gm_b16_8 t427 = gm_l8;
                        gm_b16_8 t428 = gm_l5;
                        gm_b16_8 t429 = gm_l33;
                        gm_b16_8 t430 = gm_l6;
                        gm_t0uuhaljsf410 t431;
                        GM_ST(gm_b16_8, ((uint8_t *)&t431 + 0), t427);
                        GM_ST(gm_b16_8, ((uint8_t *)&t431 + 16), t428);
                        GM_ST(gm_b16_8, ((uint8_t *)&t431 + 32), t429);
                        GM_ST(gm_b16_8, ((uint8_t *)&t431 + 48), t430);
                        gm_b16_8 t432 = gm_f_format_tth3l1d((void *)NULL, cx, NULL, &t431);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t433 = GM_LD(gm_b16_8, ((uint8_t *)&t432));
                        gm_b16_8 t434 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t425, t426, t433);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l35 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l35 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l35 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 32, 0);
                        ((uint8_t *)&gm_l35)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l35 + 8), t434);
                    }
                    goto gm_lb1;
                }
gm_lb34:;
            }
            {
                {
                    gm_trap("reached `@unreachable()`", gm_src4pc97o88riqc, 192, 14);
                }
gm_lb43:;
                gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 102, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l35), 40);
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
__attribute__((aligned(4))) void gm_f_int_binary_kp3u7i8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_int_binary_kp3u7i8 F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_ts6oqppjh0ba3 gm_l3; /* op */
    gm_t88rcucg1b7uk gm_l4; /* lt */
    gm_b16_8 gm_l5; /* a */
    gm_b16_8 gm_l6; /* b */
    gm_tuglhjjmj2g58 gm_l7; /* ii */
    gm_b16_8 gm_l8; /* c */
    gm_b16_8 gm_l9; /* loc */
    gm_t9qkh0rsooc8d gm_l10; /* fl */
    gm_t9qkh0rsooc8d gm_l11; /* fl */
    gm_t9qkh0rsooc8d gm_l12; /* fl */
    gm_b16_8 gm_l13; /* sym */
    gm_b16_8 gm_l14; /* u */
    gm_b16_8 gm_l15; /* raw */
    gm_b16_8 gm_l16; /* name */
    gm_b16_8 gm_l17; /* r */
    gm_b16_8 gm_l18; /* o */
    gm_b16_8 gm_l19; /* x */
    gm_b16_8 gm_l20; /* min */
    gm_b16_8 gm_l21; /* max */
    gm_b16_8 gm_l22; /* sat */
    gm_t9qkh0rsooc8d gm_l23; /* fl */
    gm_b16_8 gm_l24; /* n */
    gm_b16_8 gm_l25; /* raw */
    gm_b16_8 gm_l26; /* norm */
    gm_b16_8 gm_l27; /* r */
    gm_b16_8 gm_l28; /* o */
    gm_b16_8 gm_l29; /* sat */
    gm_b16_8 gm_l30; /* sym */
    gm_b16_8 gm_l31; /* min */
    gm_b16_8 gm_l32; /* r */
    gm_b16_8 gm_l33; /* s */
    GM_STACK_CHECK(&F, 5527u);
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
    gm_tqcc6dmlne11b gm_l34;
    gm_t5o0tpv5jka2l gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    gm_t5o0tpv5jka2l gm_l39;
    gm_taari1s0m51a7 gm_l40;
    uint8_t gm_l41;
    uint8_t gm_l42;
    gm_t5o0tpv5jka2l gm_l43;
    {
        void * t45 = gm_l0;
        gm_t88rcucg1b7uk t46 = gm_l4;
        gm_f_int_info_2tcdf1n_sso7d0d((void *)&gm_l34, (void *)NULL, cx, NULL, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l34))[16] != 0);
        if (!t47) gm_trap("unwrap of null", gm_src4pc97o88riqc, 99, 11);
        gm_tuglhjjmj2g58 t48 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l34));
        gm_l7 = t48;
        gm_tuglhjjmj2g58 t49 = gm_l7;
        gm_b16_8 t50 = gm_f_ii_cty_i2b4e03(GM_CONV(gm_cs2lqoac0a5ng4, t49));
        gm_l8 = t50;
        void * t51 = gm_l0;
        void * t52 = GM_LD(void *, ((uint8_t *)t51));
        gm_tl874t2atnlh3 t53 = gm_l1;
        gm_b16_8 t54 = gm_f_src_loc_lrhtj7i_sso7d0d((void *)NULL, cx, NULL, t52, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t54;
        {
            {
                {
                    {
                        {
                            {
                                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)0ULL));
                                if (!t56) {
                                    goto gm_lb4;
                                }
                                gm_t9qkh0rsooc8d t57 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
                                gm_l10 = t57;
                                goto gm_lb3;
                            }
gm_lb4:;
                            {
                                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t59 = (uint8_t)(t58 == ((uint8_t)1ULL));
                                if (!t59) {
                                    goto gm_lb5;
                                }
                                gm_t9qkh0rsooc8d t60 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
                                gm_l10 = t60;
                                goto gm_lb3;
                            }
gm_lb5:;
                            {
                                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t62 = (uint8_t)(t61 == ((uint8_t)2ULL));
                                if (!t62) {
                                    goto gm_lb6;
                                }
                                gm_t9qkh0rsooc8d t63 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
                                gm_l10 = t63;
                                goto gm_lb3;
                            }
gm_lb6:;
                            goto gm_lb2;
                        }
gm_lb3:;
                        gm_t9qkh0rsooc8d t64 = gm_l10;
                        uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&t64) + 0));
                        uint8_t t66 = (uint8_t)((t65 == ((uint8_t)1ULL)));
                        gm_t9qkh0rsooc8d t67;
                        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)1ULL));
                        if (t66) {
                            gm_l36 = ((uint8_t)1);
                        } else {
                            gm_t9qkh0rsooc8d t68 = gm_l10;
                            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&t68) + 0));
                            uint8_t t70 = (uint8_t)((t69 == ((uint8_t)0ULL)));
                            gm_t9qkh0rsooc8d t71;
                            GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)0ULL));
                            if (t70) {
                                void * t72 = gm_l0;
                                void * t73 = GM_LD(void *, ((uint8_t *)t72));
                                uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t73) + 1240));
                                uint8_t t75 = (uint8_t)!t74;
                                gm_l37 = t75;
                            } else {
                                gm_l37 = ((uint8_t)0);
                            }
                            uint8_t t76 = gm_l37;
                            gm_l36 = t76;
                        }
                        uint8_t t77 = gm_l36;
                        if (t77) {
                            {
                                {
                                    uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)0ULL));
                                    if (!t79) {
                                        goto gm_lb8;
                                    }
                                    gm_b16_8 t80;
                                    GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sajhum9b4nr96));
                                    GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(1));
                                    gm_l13 = t80;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                {
                                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)1ULL));
                                    if (!t82) {
                                        goto gm_lb9;
                                    }
                                    gm_b16_8 t83;
                                    GM_ST(void *, (uint8_t *)&t83, (void *)(gm_skolmnfc0ccbd));
                                    GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(1));
                                    gm_l13 = t83;
                                    goto gm_lb7;
                                }
gm_lb9:;
                                {
                                    gm_b16_8 t84;
                                    GM_ST(void *, (uint8_t *)&t84, (void *)(gm_s6s96daqmhcs9));
                                    GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(1));
                                    gm_l13 = t84;
                                    goto gm_lb7;
                                }
gm_lb10:;
                                gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 105, 31);
                            }
gm_lb7:;
                            gm_tuglhjjmj2g58 t85 = gm_l7;
                            gm_b16_8 t86 = gm_f_ii_ucty_b40h5ot(GM_CONV(gm_cs2lqoac0a5ng4, t85));
                            gm_l14 = t86;
                            {
                                gm_b16_8 t87 = gm_l8;
                                gm_b16_8 t88 = gm_l14;
                                gm_b16_8 t89 = gm_l5;
                                gm_b16_8 t90 = gm_l13;
                                gm_b16_8 t91 = gm_l14;
                                gm_b16_8 t92 = gm_l6;
                                gm_tif3elqk01bdl t93;
                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t87);
                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t88);
                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 32), t89);
                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 48), t90);
                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 64), t91);
                                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 80), t92);
                                gm_b16_8 t94 = gm_f_format_21ahlbb_sso7d0d((void *)NULL, cx, NULL, &t93);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l15 = t94;
                            }
                            {
                                void * t95 = gm_l0;
                                gm_t88rcucg1b7uk t96 = gm_l2;
                                gm_tuglhjjmj2g58 t97 = gm_l7;
                                gm_b16_8 t98 = gm_l15;
                                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
                                gm_b16_8 t100 = gm_f_normalize_jch381e_sso7d0d((void *)NULL, cx, NULL, t97, t99);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t101 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t95, t96, t100);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t101);
                                goto gm_fdone;
                            }
                        }
                    }
                    {
                        {
                            {
                                uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t103 = (uint8_t)(t102 == ((uint8_t)0ULL));
                                if (!t103) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t104;
                                GM_ST(void *, (uint8_t *)&t104, (void *)(gm_s4o70d89183c2));
                                GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(3));
                                gm_l16 = t104;
                                goto gm_lb11;
                            }
gm_lb12:;
                            {
                                uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t106 = (uint8_t)(t105 == ((uint8_t)1ULL));
                                if (!t106) {
                                    goto gm_lb13;
                                }
                                gm_b16_8 t107;
                                GM_ST(void *, (uint8_t *)&t107, (void *)(gm_snqbu1qqmr5lp));
                                GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(3));
                                gm_l16 = t107;
                                goto gm_lb11;
                            }
gm_lb13:;
                            {
                                gm_b16_8 t108;
                                GM_ST(void *, (uint8_t *)&t108, (void *)(gm_smpmbscbko3gk));
                                GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(3));
                                gm_l16 = t108;
                                goto gm_lb11;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 114, 28);
                        }
gm_lb11:;
                        void * t109 = gm_l0;
                        uint32_t t110 = gm_f_fresh_5kokjmg(t109);
                        gm_t88rcucg1b7uk t111;
                        GM_ST(uint32_t, ((uint8_t *)&t111 + 0), t110);
                        gm_b16_8 t112 = gm_f_format_jagvq3q_sso7d0d((void *)NULL, cx, NULL, t111);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t112;
                        void * t113 = gm_l0;
                        uint32_t t114 = gm_f_fresh_5kokjmg(t113);
                        gm_t88rcucg1b7uk t115;
                        GM_ST(uint32_t, ((uint8_t *)&t115 + 0), t114);
                        gm_b16_8 t116 = gm_f_format_v2sfrt0_sso7d0d((void *)NULL, cx, NULL, t115);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l18 = t116;
                        {
                            {
                                gm_b16_8 t117 = gm_l16;
                                gm_b16_8 t118;
                                GM_ST(void *, (uint8_t *)&t118, (void *)(gm_smpmbscbko3gk));
                                GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(3));
                                uint8_t t119 = (gm_eq0iqiubfm7e(((uint8_t *)&t117), ((uint8_t *)&t118)));
                                if (!t119) {
                                    goto gm_lb16;
                                }
                                uint8_t t120 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                                if (!t120) {
                                    goto gm_lb16;
                                }
                                gm_b16_8 t121 = gm_l8;
                                gm_b16_8 t122;
                                GM_ST(void *, (uint8_t *)&t122, (void *)(gm_s1a1r1qe3ssot));
                                GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(8));
                                uint8_t t123 = (gm_eq0iqiubfm7e(((uint8_t *)&t121), ((uint8_t *)&t122)));
                                if (!t123) {
                                    goto gm_lb16;
                                }
                                void * t124 = gm_l0;
                                gm_b16_8 t125 = gm_l8;
                                gm_b16_8 t126 = gm_l17;
                                gm_b16_8 t127 = gm_l18;
                                gm_b16_8 t128 = gm_l5;
                                gm_b16_8 t129 = gm_l6;
                                gm_b16_8 t130 = gm_l17;
                                gm_tif3elqk01bdl t131;
                                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 0), t125);
                                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 16), t126);
                                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 32), t127);
                                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 48), t128);
                                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 64), t129);
                                GM_ST(gm_b16_8, ((uint8_t *)&t131 + 80), t130);
                                gm_b0_1 t132 = gm_f_linef_qi8elfs_sso7d0d((void *)NULL, cx, NULL, t124, &t131);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb15;
                            }
gm_lb16:;
                            {
                                {
                                    gm_b16_8 t133 = gm_l16;
                                    gm_b16_8 t134;
                                    GM_ST(void *, (uint8_t *)&t134, (void *)(gm_snqbu1qqmr5lp));
                                    GM_ST(uintptr_t, (uint8_t *)&t134 + 8, (uintptr_t)(3));
                                    uint8_t t135 = (gm_eq0iqiubfm7e(((uint8_t *)&t133), ((uint8_t *)&t134)));
                                    if (!t135) {
                                        goto gm_lb18;
                                    }
                                    uint8_t t136 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                                    uint8_t t137 = (uint8_t)!t136;
                                    if (!t137) {
                                        goto gm_lb18;
                                    }
                                    void * t138 = gm_l0;
                                    uint32_t t139 = gm_f_fresh_5kokjmg(t138);
                                    gm_t88rcucg1b7uk t140;
                                    GM_ST(uint32_t, ((uint8_t *)&t140 + 0), t139);
                                    gm_b16_8 t141 = gm_f_format_otgiqbn_sso7d0d((void *)NULL, cx, NULL, t140);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l19 = t141;
                                    {
                                        void * t142 = gm_l0;
                                        gm_b16_8 t143 = gm_l8;
                                        gm_b16_8 t144 = gm_l19;
                                        gm_b16_8 t145 = gm_l5;
                                        gm_tfeab279c16rr t146;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t146 + 0), t143);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t146 + 16), t144);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t146 + 32), t145);
                                        gm_b0_1 t147 = gm_f_linef_dpq84co_sso7d0d((void *)NULL, cx, NULL, t142, &t146);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        void * t148 = gm_l0;
                                        gm_b16_8 t149 = gm_l8;
                                        gm_b16_8 t150 = gm_l17;
                                        gm_b16_8 t151 = gm_l8;
                                        gm_b16_8 t152 = gm_l19;
                                        gm_b16_8 t153 = gm_l6;
                                        gm_b16_8 t154 = gm_l18;
                                        gm_b16_8 t155 = gm_l17;
                                        gm_b16_8 t156 = gm_l19;
                                        gm_tg1t0c5hkovn5 t157;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 0), t149);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 16), t150);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 32), t151);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 48), t152);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 64), t153);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 80), t154);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 96), t155);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t157 + 112), t156);
                                        gm_b0_1 t158 = gm_f_linef_rb04pc9_sso7d0d((void *)NULL, cx, NULL, t148, &t157);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb17;
                                }
gm_lb18:;
                                void * t159 = gm_l0;
                                gm_b16_8 t160 = gm_l8;
                                gm_b16_8 t161 = gm_l17;
                                gm_b16_8 t162 = gm_l18;
                                gm_b16_8 t163 = gm_l16;
                                gm_b16_8 t164 = gm_l5;
                                gm_b16_8 t165 = gm_l6;
                                gm_b16_8 t166 = gm_l17;
                                gm_th2d9c7aju8hp t167;
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 0), t160);
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 16), t161);
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 32), t162);
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 48), t163);
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 64), t164);
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 80), t165);
                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 96), t166);
                                gm_b0_1 t168 = gm_f_linef_r08knlm_sso7d0d((void *)NULL, cx, NULL, t159, &t167);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb17:;
                        }
gm_lb15:;
                    }
                    {
                        gm_tuglhjjmj2g58 t169 = gm_l7;
                        uint8_t t170 = gm_f_ii_exact_g6a19dp(GM_CONV(gm_cs2lqoac0a5ng4, t169));
                        uint8_t t171 = (uint8_t)!t170;
                        if (t171) {
                            {
                                void * t172 = gm_l0;
                                gm_t88rcucg1b7uk t173 = gm_l4;
                                gm_tuglhjjmj2g58 t174 = gm_l7;
                                gm_tbil905j7kv47 t175;
                                gm_f_ii_min_lku7pdi_sso7d0d((void *)&t175, (void *)NULL, cx, NULL, t174);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t176 = gm_f_int_lit_ai37456_sso7d0d((void *)NULL, cx, NULL, t172, t173, &t175);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l20 = t176;
                            }
                            {
                                void * t177 = gm_l0;
                                gm_t88rcucg1b7uk t178 = gm_l4;
                                gm_tuglhjjmj2g58 t179 = gm_l7;
                                gm_tbil905j7kv47 t180;
                                gm_f_ii_max_gtp5h90_sso7d0d((void *)&t180, (void *)NULL, cx, NULL, t179);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t181 = gm_f_int_lit_ai37456_sso7d0d((void *)NULL, cx, NULL, t177, t178, &t180);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l21 = t181;
                            }
                            {
                                void * t182 = gm_l0;
                                gm_b16_8 t183 = gm_l18;
                                gm_b16_8 t184 = gm_l18;
                                gm_b16_8 t185 = gm_l17;
                                gm_b16_8 t186 = gm_l20;
                                gm_b16_8 t187 = gm_l17;
                                gm_b16_8 t188 = gm_l21;
                                gm_tif3elqk01bdl t189;
                                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 0), t183);
                                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 16), t184);
                                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 32), t185);
                                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 48), t186);
                                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 64), t187);
                                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 80), t188);
                                gm_b0_1 t190 = gm_f_linef_calnga5_sso7d0d((void *)NULL, cx, NULL, t182, &t189);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        gm_b16_8 t191;
                        GM_ST(void *, (uint8_t *)&t191, (void *)(gm_svubtddeidu1d));
                        GM_ST(uintptr_t, (uint8_t *)&t191 + 8, (uintptr_t)(1));
                        gm_l22 = t191;
                        uint8_t t192 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                        if (t192) {
                            {
                                {
                                    uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t194 = (uint8_t)(t193 == ((uint8_t)0ULL));
                                    if (!t194) {
                                        goto gm_lb20;
                                    }
                                    gm_b16_8 t195 = gm_l6;
                                    gm_tnpifv20irnph t196;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t196 + 0), t195);
                                    gm_b16_8 t197 = gm_f_format_o8nngn3_sso7d0d((void *)NULL, cx, NULL, t196);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&t197));
                                    gm_l22 = t198;
                                    goto gm_lb19;
                                }
gm_lb20:;
                                {
                                    uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)1ULL));
                                    if (!t200) {
                                        goto gm_lb21;
                                    }
                                    gm_b16_8 t201 = gm_l6;
                                    gm_tnpifv20irnph t202;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t202 + 0), t201);
                                    gm_b16_8 t203 = gm_f_format_uhjjs86_sso7d0d((void *)NULL, cx, NULL, t202);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&t203));
                                    gm_l22 = t204;
                                    goto gm_lb19;
                                }
gm_lb21:;
                                {
                                    gm_b16_8 t205 = gm_l5;
                                    gm_b16_8 t206 = gm_l6;
                                    gm_t6j6smj7qoctu t207;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t207 + 0), t205);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t207 + 16), t206);
                                    gm_b16_8 t208 = gm_f_format_kr44ep8_sso7d0d((void *)NULL, cx, NULL, &t207);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t209 = GM_LD(gm_b16_8, ((uint8_t *)&t208));
                                    gm_l22 = t209;
                                    goto gm_lb19;
                                }
gm_lb22:;
                                gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 142, 17);
                            }
gm_lb19:;
                        } else {
                            {
                                {
                                    uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                    uint8_t t211 = (uint8_t)(t210 == ((uint8_t)1ULL));
                                    if (!t211) {
                                        goto gm_lb24;
                                    }
                                    gm_l38 = ((uint8_t)1);
                                    goto gm_lb23;
                                }
gm_lb24:;
                                {
                                    gm_l38 = ((uint8_t)0);
                                    goto gm_lb23;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 147, 23);
                            }
gm_lb23:;
                            uint8_t t212 = gm_l38;
                            if (t212) {
                                gm_b16_8 t213;
                                GM_ST(void *, (uint8_t *)&t213, (void *)(gm_sicgmpca63jln));
                                GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(1));
                                gm_l22 = t213;
                            }
                        }
                    }
                    {
                        void * t214 = gm_l0;
                        gm_t9qkh0rsooc8d t215 = gm_l10;
                        gm_tuglhjjmj2g58 t216 = gm_l7;
                        gm_t88rcucg1b7uk t217 = gm_l4;
                        gm_t88rcucg1b7uk t218 = gm_l2;
                        gm_b16_8 t219 = gm_l17;
                        gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&t219));
                        gm_b16_8 t221 = gm_l18;
                        gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
                        gm_b16_8 t223 = gm_l22;
                        gm_b16_8 t224 = gm_l9;
                        gm_ts6oqppjh0ba3 t225 = gm_l3;
                        gm_b16_8 t226 = gm_f_binop_symbol_9ijp0eo(t225);
                        gm_f_finish_int_cr0p55i_sso7d0d((void *)&gm_l39, (void *)NULL, cx, NULL, t214, t215, t216, t217, t218, t220, t222, t223, t224, t226);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t227 = (uint8_t)!((((uint8_t *)&gm_l39))[0] != 0);
                        if (t227) {
                        } else {
                            gm_t08olq97rscn3 t228 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l39) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t228);
                            goto gm_fdone;
                        }
                        gm_b16_8 t229 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l39) + 8));
                        GM_ST(uint8_t, (uint8_t *)&gm_l35 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l35 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l35 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 32, 0);
                        ((uint8_t *)&gm_l35)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l35 + 8), t229);
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                {
                    {
                        {
                            uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t231 = (uint8_t)(t230 == ((uint8_t)3ULL));
                            if (!t231) {
                                goto gm_lb28;
                            }
                            goto gm_lb27;
                        }
gm_lb28:;
                        {
                            uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t233 = (uint8_t)(t232 == ((uint8_t)6ULL));
                            if (!t233) {
                                goto gm_lb29;
                            }
                            goto gm_lb27;
                        }
gm_lb29:;
                        goto gm_lb26;
                    }
gm_lb27:;
                    gm_ts6oqppjh0ba3 t234 = gm_l3;
                    gm_taari1s0m51a7 t235 = gm_f_arith_flavor_e1m6u89(t234);
                    gm_l40 = t235;
                    uint8_t t236 = (uint8_t)((((uint8_t *)&gm_l40))[1] != 0);
                    if (t236) {
                        gm_t9qkh0rsooc8d t237 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l40));
                        gm_l23 = t237;
                    } else {
                        gm_t9qkh0rsooc8d t238;
                        GM_ST(uint8_t, ((uint8_t *)&t238 + 0), ((uint8_t)0ULL));
                        gm_l23 = t238;
                    }
                    void * t239 = gm_l0;
                    uint32_t t240 = gm_f_fresh_5kokjmg(t239);
                    gm_t88rcucg1b7uk t241;
                    GM_ST(uint32_t, ((uint8_t *)&t241 + 0), t240);
                    gm_b16_8 t242 = gm_f_format_norassj_sso7d0d((void *)NULL, cx, NULL, t241);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l24 = t242;
                    void * t243 = gm_l0;
                    void * t244 = GM_LD(void *, ((uint8_t *)t243));
                    uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)t244) + 1240));
                    if (t245) {
                        {
                            void * t246 = gm_l0;
                            gm_b16_8 t247 = gm_l24;
                            gm_b16_8 t248 = gm_l6;
                            gm_t6j6smj7qoctu t249;
                            GM_ST(gm_b16_8, ((uint8_t *)&t249 + 0), t247);
                            GM_ST(gm_b16_8, ((uint8_t *)&t249 + 16), t248);
                            gm_b0_1 t250 = gm_f_linef_13gk771_sso7d0d((void *)NULL, cx, NULL, t246, &t249);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t251 = gm_l0;
                            gm_b16_8 t252 = gm_l24;
                            uint32_t t253 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            gm_b16_8 t254 = gm_l24;
                            void * t255 = gm_l0;
                            void * t256 = GM_LD(void *, ((uint8_t *)t255));
                            void * t257 = (void *)(((uint8_t *)t256) + 8);
                            gm_t88rcucg1b7uk t258 = gm_l4;
                            gm_b16_8 t259 = gm_f_show_5qbi623_sso7d0d((void *)NULL, cx, NULL, t257, t258);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t260 = gm_l9;
                            gm_tp6khiphboddr t261;
                            GM_ST(uint32_t, (uint8_t *)&t261 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t261 + 0), t252);
                            GM_ST(uint32_t, ((uint8_t *)&t261 + 16), t253);
                            GM_ST(gm_b16_8, ((uint8_t *)&t261 + 24), t254);
                            GM_ST(gm_b16_8, ((uint8_t *)&t261 + 40), t259);
                            GM_ST(gm_b16_8, ((uint8_t *)&t261 + 56), t260);
                            gm_b0_1 t262 = gm_f_linef_rf3vkph_sso7d0d((void *)NULL, cx, NULL, t251, &t261);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    } else {
                        gm_tuglhjjmj2g58 t263 = gm_l7;
                        uint8_t t264 = gm_f_ii_exact_g6a19dp(GM_CONV(gm_cs2lqoac0a5ng4, t263));
                        if (t264) {
                            void * t265 = gm_l0;
                            gm_b16_8 t266 = gm_l24;
                            gm_b16_8 t267 = gm_l6;
                            uint32_t t268 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            uint32_t x271 = t268;
                            uint32_t r269 = (uint32_t)(x271 - ((uint32_t)1ULL)); bool o270 = r269 > x271;
                            if (o270) gm_trap("integer overflow in `-`", gm_src4pc97o88riqc, 159, 71);
                            uint32_t t272 = r269;
                            gm_td7tfovebirdn t273;
                            GM_ST(uint32_t, (uint8_t *)&t273 + 36, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t273 + 0), t266);
                            GM_ST(gm_b16_8, ((uint8_t *)&t273 + 16), t267);
                            GM_ST(uint32_t, ((uint8_t *)&t273 + 32), t272);
                            gm_b0_1 t274 = gm_f_linef_bbhpasi_sso7d0d((void *)NULL, cx, NULL, t265, &t273);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t275 = gm_l0;
                            gm_b16_8 t276 = gm_l24;
                            gm_b16_8 t277 = gm_l6;
                            uint32_t t278 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            gm_td7tfovebirdn t279;
                            GM_ST(uint32_t, (uint8_t *)&t279 + 36, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t279 + 0), t276);
                            GM_ST(gm_b16_8, ((uint8_t *)&t279 + 16), t277);
                            GM_ST(uint32_t, ((uint8_t *)&t279 + 32), t278);
                            gm_b0_1 t280 = gm_f_linef_20g2f9r_sso7d0d((void *)NULL, cx, NULL, t275, &t279);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    gm_ts6oqppjh0ba3 t281 = gm_l3;
                    uint8_t t282 = GM_LD(uint8_t, (((uint8_t *)&t281) + 0));
                    uint8_t t283 = (uint8_t)((t282 == ((uint8_t)6ULL)));
                    gm_ts6oqppjh0ba3 t284;
                    GM_ST(uint8_t, (uint8_t *)&t284 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t284 + 0), ((uint8_t)6ULL));
                    if (t283) {
                        void * t285 = gm_l0;
                        gm_t88rcucg1b7uk t286 = gm_l2;
                        gm_b16_8 t287 = gm_l8;
                        gm_b16_8 t288 = gm_l5;
                        gm_b16_8 t289 = gm_l24;
                        gm_tfeab279c16rr t290;
                        GM_ST(gm_b16_8, ((uint8_t *)&t290 + 0), t287);
                        GM_ST(gm_b16_8, ((uint8_t *)&t290 + 16), t288);
                        GM_ST(gm_b16_8, ((uint8_t *)&t290 + 32), t289);
                        gm_b16_8 t291 = gm_f_format_hb3htfv_sso7d0d((void *)NULL, cx, NULL, &t290);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t292 = GM_LD(gm_b16_8, ((uint8_t *)&t291));
                        gm_b16_8 t293 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t285, t286, t292);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t293);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t294 = gm_l8;
                        gm_tuglhjjmj2g58 t295 = gm_l7;
                        gm_b16_8 t296 = gm_f_ii_ucty_b40h5ot(GM_CONV(gm_cs2lqoac0a5ng4, t295));
                        gm_b16_8 t297 = gm_l5;
                        gm_b16_8 t298 = gm_l24;
                        gm_t0uuhaljsf410 t299;
                        GM_ST(gm_b16_8, ((uint8_t *)&t299 + 0), t294);
                        GM_ST(gm_b16_8, ((uint8_t *)&t299 + 16), t296);
                        GM_ST(gm_b16_8, ((uint8_t *)&t299 + 32), t297);
                        GM_ST(gm_b16_8, ((uint8_t *)&t299 + 48), t298);
                        gm_b16_8 t300 = gm_f_format_eb9vbgb_sso7d0d((void *)NULL, cx, NULL, &t299);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l25 = t300;
                    }
                    gm_tuglhjjmj2g58 t301 = gm_l7;
                    gm_b16_8 t302 = gm_l25;
                    gm_b16_8 t303 = GM_LD(gm_b16_8, ((uint8_t *)&t302));
                    gm_b16_8 t304 = gm_f_normalize_jch381e_sso7d0d((void *)NULL, cx, NULL, t301, t303);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t304;
                    gm_t9qkh0rsooc8d t305 = gm_l23;
                    uint8_t t306 = GM_LD(uint8_t, (((uint8_t *)&t305) + 0));
                    uint8_t t307 = (uint8_t)((t306 == ((uint8_t)1ULL)));
                    gm_t9qkh0rsooc8d t308;
                    GM_ST(uint8_t, ((uint8_t *)&t308 + 0), ((uint8_t)1ULL));
                    if (t307) {
                        gm_l41 = ((uint8_t)1);
                    } else {
                        gm_t9qkh0rsooc8d t309 = gm_l23;
                        uint8_t t310 = GM_LD(uint8_t, (((uint8_t *)&t309) + 0));
                        uint8_t t311 = (uint8_t)((t310 == ((uint8_t)0ULL)));
                        gm_t9qkh0rsooc8d t312;
                        GM_ST(uint8_t, ((uint8_t *)&t312 + 0), ((uint8_t)0ULL));
                        if (t311) {
                            void * t313 = gm_l0;
                            void * t314 = GM_LD(void *, ((uint8_t *)t313));
                            uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)t314) + 1240));
                            uint8_t t316 = (uint8_t)!t315;
                            gm_l42 = t316;
                        } else {
                            gm_l42 = ((uint8_t)0);
                        }
                        uint8_t t317 = gm_l42;
                        gm_l41 = t317;
                    }
                    uint8_t t318 = gm_l41;
                    if (t318) {
                        void * t319 = gm_l0;
                        gm_t88rcucg1b7uk t320 = gm_l2;
                        gm_b16_8 t321 = gm_l26;
                        gm_b16_8 t322 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t319, t320, t321);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t322);
                        goto gm_fdone;
                    }
                    void * t323 = gm_l0;
                    uint32_t t324 = gm_f_fresh_5kokjmg(t323);
                    gm_t88rcucg1b7uk t325;
                    GM_ST(uint32_t, ((uint8_t *)&t325 + 0), t324);
                    gm_b16_8 t326 = gm_f_format_jagvq3q_sso7d0d((void *)NULL, cx, NULL, t325);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l27 = t326;
                    {
                        void * t327 = gm_l0;
                        gm_b16_8 t328 = gm_l8;
                        gm_b16_8 t329 = gm_l27;
                        gm_b16_8 t330 = gm_l26;
                        gm_tfeab279c16rr t331;
                        GM_ST(gm_b16_8, ((uint8_t *)&t331 + 0), t328);
                        GM_ST(gm_b16_8, ((uint8_t *)&t331 + 16), t329);
                        GM_ST(gm_b16_8, ((uint8_t *)&t331 + 32), t330);
                        gm_b0_1 t332 = gm_f_linef_dpq84co_sso7d0d((void *)NULL, cx, NULL, t327, &t331);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t333 = gm_l0;
                    uint32_t t334 = gm_f_fresh_5kokjmg(t333);
                    gm_t88rcucg1b7uk t335;
                    GM_ST(uint32_t, ((uint8_t *)&t335 + 0), t334);
                    gm_b16_8 t336 = gm_f_format_v2sfrt0_sso7d0d((void *)NULL, cx, NULL, t335);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l28 = t336;
                    {
                        void * t337 = gm_l0;
                        gm_b16_8 t338 = gm_l28;
                        gm_b16_8 t339 = gm_l8;
                        gm_b16_8 t340 = gm_l27;
                        gm_b16_8 t341 = gm_l24;
                        gm_b16_8 t342 = gm_l5;
                        gm_tud7oovfvnf43 t343;
                        GM_ST(gm_b16_8, ((uint8_t *)&t343 + 0), t338);
                        GM_ST(gm_b16_8, ((uint8_t *)&t343 + 16), t339);
                        GM_ST(gm_b16_8, ((uint8_t *)&t343 + 32), t340);
                        GM_ST(gm_b16_8, ((uint8_t *)&t343 + 48), t341);
                        GM_ST(gm_b16_8, ((uint8_t *)&t343 + 64), t342);
                        gm_b0_1 t344 = gm_f_linef_gh0ah67_sso7d0d((void *)NULL, cx, NULL, t337, &t343);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t345 = gm_l5;
                    gm_tnpifv20irnph t346;
                    GM_ST(gm_b16_8, ((uint8_t *)&t346 + 0), t345);
                    gm_b16_8 t347 = gm_f_format_o8nngn3_sso7d0d((void *)NULL, cx, NULL, t346);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t347;
                    {
                        void * t348 = gm_l0;
                        gm_t9qkh0rsooc8d t349 = gm_l23;
                        gm_tuglhjjmj2g58 t350 = gm_l7;
                        gm_t88rcucg1b7uk t351 = gm_l4;
                        gm_t88rcucg1b7uk t352 = gm_l2;
                        gm_b16_8 t353 = gm_l27;
                        gm_b16_8 t354 = GM_LD(gm_b16_8, ((uint8_t *)&t353));
                        gm_b16_8 t355 = gm_l28;
                        gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)&t355));
                        gm_b16_8 t357 = gm_l29;
                        gm_b16_8 t358 = GM_LD(gm_b16_8, ((uint8_t *)&t357));
                        gm_b16_8 t359 = gm_l9;
                        gm_b16_8 t360;
                        GM_ST(void *, (uint8_t *)&t360, (void *)(gm_si62ejtp0vbct));
                        GM_ST(uintptr_t, (uint8_t *)&t360 + 8, (uintptr_t)(2));
                        gm_f_finish_int_cr0p55i_sso7d0d((void *)&gm_l43, (void *)NULL, cx, NULL, t348, t349, t350, t351, t352, t354, t356, t358, t359, t360);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t361 = (uint8_t)!((((uint8_t *)&gm_l43))[0] != 0);
                    if (t361) {
                    } else {
                        gm_t08olq97rscn3 t362 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l43) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t362);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t363 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l43) + 8));
                        GM_ST(uint8_t, (uint8_t *)&gm_l35 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l35 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l35 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 32, 0);
                        ((uint8_t *)&gm_l35)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l35 + 8), t363);
                    }
                    goto gm_lb1;
                }
gm_lb26:;
            }
            {
                {
                    {
                        {
                            uint8_t t364 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t365 = (uint8_t)(t364 == ((uint8_t)4ULL));
                            if (!t365) {
                                goto gm_lb32;
                            }
                            goto gm_lb31;
                        }
gm_lb32:;
                        {
                            uint8_t t366 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t367 = (uint8_t)(t366 == ((uint8_t)5ULL));
                            if (!t367) {
                                goto gm_lb33;
                            }
                            goto gm_lb31;
                        }
gm_lb33:;
                        goto gm_lb30;
                    }
gm_lb31:;
                    gm_ts6oqppjh0ba3 t368 = gm_l3;
                    gm_b16_8 t369 = gm_f_binop_symbol_9ijp0eo(t368);
                    gm_l30 = t369;
                    {
                        void * t370 = gm_l0;
                        gm_b16_8 t371 = gm_l6;
                        gm_b16_8 t372 = gm_l9;
                        gm_t6j6smj7qoctu t373;
                        GM_ST(gm_b16_8, ((uint8_t *)&t373 + 0), t371);
                        GM_ST(gm_b16_8, ((uint8_t *)&t373 + 16), t372);
                        gm_b0_1 t374 = gm_f_linef_a8sab3a_sso7d0d((void *)NULL, cx, NULL, t370, &t373);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t375 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                    if (t375) {
                        {
                            void * t376 = gm_l0;
                            gm_t88rcucg1b7uk t377 = gm_l4;
                            gm_tuglhjjmj2g58 t378 = gm_l7;
                            gm_tbil905j7kv47 t379;
                            gm_f_ii_min_lku7pdi_sso7d0d((void *)&t379, (void *)NULL, cx, NULL, t378);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t380 = gm_f_int_lit_ai37456_sso7d0d((void *)NULL, cx, NULL, t376, t377, &t379);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l31 = t380;
                        }
                        {
                            void * t381 = gm_l0;
                            gm_b16_8 t382 = gm_l5;
                            gm_b16_8 t383 = gm_l31;
                            gm_b16_8 t384 = gm_l6;
                            gm_b16_8 t385 = gm_l8;
                            gm_b16_8 t386 = gm_l30;
                            gm_b16_8 t387 = gm_l9;
                            gm_tif3elqk01bdl t388;
                            GM_ST(gm_b16_8, ((uint8_t *)&t388 + 0), t382);
                            GM_ST(gm_b16_8, ((uint8_t *)&t388 + 16), t383);
                            GM_ST(gm_b16_8, ((uint8_t *)&t388 + 32), t384);
                            GM_ST(gm_b16_8, ((uint8_t *)&t388 + 48), t385);
                            GM_ST(gm_b16_8, ((uint8_t *)&t388 + 64), t386);
                            GM_ST(gm_b16_8, ((uint8_t *)&t388 + 80), t387);
                            gm_b0_1 t389 = gm_f_linef_v6ea1vv_sso7d0d((void *)NULL, cx, NULL, t381, &t388);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    gm_ts6oqppjh0ba3 t390 = gm_l3;
                    uint8_t t391 = GM_LD(uint8_t, (((uint8_t *)&t390) + 0));
                    uint8_t t392 = (uint8_t)((t391 == ((uint8_t)4ULL)));
                    gm_ts6oqppjh0ba3 t393;
                    GM_ST(uint8_t, (uint8_t *)&t393 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t393 + 0), ((uint8_t)4ULL));
                    if (t392) {
                        gm_b16_8 t394 = gm_l5;
                        gm_b16_8 t395 = gm_l6;
                        gm_t6j6smj7qoctu t396;
                        GM_ST(gm_b16_8, ((uint8_t *)&t396 + 0), t394);
                        GM_ST(gm_b16_8, ((uint8_t *)&t396 + 16), t395);
                        gm_b16_8 t397 = gm_f_format_e0d41cg_sso7d0d((void *)NULL, cx, NULL, &t396);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t398 = GM_LD(gm_b16_8, ((uint8_t *)&t397));
                        gm_l32 = t398;
                    } else {
                        gm_b16_8 t399 = gm_l5;
                        gm_b16_8 t400 = gm_l6;
                        gm_t6j6smj7qoctu t401;
                        GM_ST(gm_b16_8, ((uint8_t *)&t401 + 0), t399);
                        GM_ST(gm_b16_8, ((uint8_t *)&t401 + 16), t400);
                        gm_b16_8 t402 = gm_f_format_4q9e8cc_sso7d0d((void *)NULL, cx, NULL, &t401);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t403 = GM_LD(gm_b16_8, ((uint8_t *)&t402));
                        gm_l32 = t403;
                    }
                    {
                        void * t404 = gm_l0;
                        gm_t88rcucg1b7uk t405 = gm_l2;
                        gm_b16_8 t406 = gm_l8;
                        gm_b16_8 t407 = gm_l32;
                        gm_t6j6smj7qoctu t408;
                        GM_ST(gm_b16_8, ((uint8_t *)&t408 + 0), t406);
                        GM_ST(gm_b16_8, ((uint8_t *)&t408 + 16), t407);
                        gm_b16_8 t409 = gm_f_format_3vtl3te_sso7d0d((void *)NULL, cx, NULL, &t408);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&t409));
                        gm_b16_8 t411 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t404, t405, t410);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l35 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l35 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l35 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 32, 0);
                        ((uint8_t *)&gm_l35)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l35 + 8), t411);
                    }
                    goto gm_lb1;
                }
gm_lb30:;
                {
                    {
                        {
                            uint8_t t412 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t413 = (uint8_t)(t412 == ((uint8_t)7ULL));
                            if (!t413) {
                                goto gm_lb36;
                            }
                            goto gm_lb35;
                        }
gm_lb36:;
                        {
                            uint8_t t414 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t415 = (uint8_t)(t414 == ((uint8_t)8ULL));
                            if (!t415) {
                                goto gm_lb37;
                            }
                            goto gm_lb35;
                        }
gm_lb37:;
                        {
                            uint8_t t416 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t417 = (uint8_t)(t416 == ((uint8_t)9ULL));
                            if (!t417) {
                                goto gm_lb38;
                            }
                            goto gm_lb35;
                        }
gm_lb38:;
                        goto gm_lb34;
                    }
gm_lb35:;
                    {
                        {
                            uint8_t t418 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t419 = (uint8_t)(t418 == ((uint8_t)7ULL));
                            if (!t419) {
                                goto gm_lb40;
                            }
                            gm_b16_8 t420;
                            GM_ST(void *, (uint8_t *)&t420, (void *)(gm_smerqm8g793l6));
                            GM_ST(uintptr_t, (uint8_t *)&t420 + 8, (uintptr_t)(1));
                            gm_l33 = t420;
                            goto gm_lb39;
                        }
gm_lb40:;
                        {
                            uint8_t t421 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t422 = (uint8_t)(t421 == ((uint8_t)8ULL));
                            if (!t422) {
                                goto gm_lb41;
                            }
                            gm_b16_8 t423;
                            GM_ST(void *, (uint8_t *)&t423, (void *)(gm_s2u5posfkbgnq));
                            GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(1));
                            gm_l33 = t423;
                            goto gm_lb39;
                        }
gm_lb41:;
                        {
                            gm_b16_8 t424;
                            GM_ST(void *, (uint8_t *)&t424, (void *)(gm_srs1vrn2uaams));
                            GM_ST(uintptr_t, (uint8_t *)&t424 + 8, (uintptr_t)(1));
                            gm_l33 = t424;
                            goto gm_lb39;
                        }
gm_lb42:;
                        gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 185, 25);
                    }
gm_lb39:;
                    {
                        void * t425 = gm_l0;
                        gm_t88rcucg1b7uk t426 = gm_l2;
                        gm_b16_8 t427 = gm_l8;
                        gm_b16_8 t428 = gm_l5;
                        gm_b16_8 t429 = gm_l33;
                        gm_b16_8 t430 = gm_l6;
                        gm_t0uuhaljsf410 t431;
                        GM_ST(gm_b16_8, ((uint8_t *)&t431 + 0), t427);
                        GM_ST(gm_b16_8, ((uint8_t *)&t431 + 16), t428);
                        GM_ST(gm_b16_8, ((uint8_t *)&t431 + 32), t429);
                        GM_ST(gm_b16_8, ((uint8_t *)&t431 + 48), t430);
                        gm_b16_8 t432 = gm_f_format_tth3l1d_sso7d0d((void *)NULL, cx, NULL, &t431);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t433 = GM_LD(gm_b16_8, ((uint8_t *)&t432));
                        gm_b16_8 t434 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t425, t426, t433);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l35 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l35 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l35 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l35 + 32, 0);
                        ((uint8_t *)&gm_l35)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l35 + 8), t434);
                    }
                    goto gm_lb1;
                }
gm_lb34:;
            }
            {
                {
                    gm_trap("reached `@unreachable()`", gm_src4pc97o88riqc, 192, 14);
                }
gm_lb43:;
                gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 102, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l35), 40);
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
inline __attribute__((aligned(4))) void gm_f_int_info_2tcdf1n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_int_info_2tcdf1n F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* signed */
    uint32_t gm_l3; /* bits */
    uint64_t gm_l4; /* storage */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqcc6dmlne11b gm_l5;
    gm_t5v8n6qrn4rh4 gm_l6;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = GM_LD(void *, ((uint8_t *)t4));
                void * t6 = (void *)(((uint8_t *)t5) + 8);
                gm_t88rcucg1b7uk t7 = gm_l1;
                gm_f_repr_53quqki((void *)&gm_l6, (void *)NULL, cx, NULL, t6, t7);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)0ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 8));
            gm_l2 = t10;
            uint32_t t11 = GM_LD(uint32_t, ((((uint8_t *)&gm_l6) + 8) + 4));
            gm_l3 = t11;
            uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)&gm_l6) + 8) + 8));
            gm_l4 = t12;
            {
                uint8_t t13 = gm_l2;
                uint32_t t14 = gm_l3;
                uint64_t t15 = gm_l4;
                gm_tuglhjjmj2g58 t16;
                GM_ST(uint8_t, (uint8_t *)&t16 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t16 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t16 + 0), t13);
                GM_ST(uint32_t, ((uint8_t *)&t16 + 4), t14);
                GM_ST(uint64_t, ((uint8_t *)&t16 + 8), t15);
                GM_ST(uint8_t, (uint8_t *)&gm_l5 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l5 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l5 + 20, 0);
                GM_ST(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l5), t16);
                ((uint8_t *)&gm_l5)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_tqcc6dmlne11b *)gm_out), 0, sizeof (*(gm_tqcc6dmlne11b *)gm_out));
        goto gm_fdone;
        gm_l5 = GM_ZERO(gm_tqcc6dmlne11b);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l5), 24);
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
inline __attribute__((aligned(4))) void gm_f_int_info_2tcdf1n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_int_info_2tcdf1n F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* signed */
    uint32_t gm_l3; /* bits */
    uint64_t gm_l4; /* storage */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqcc6dmlne11b gm_l5;
    gm_t5v8n6qrn4rh4 gm_l6;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = GM_LD(void *, ((uint8_t *)t4));
                void * t6 = (void *)(((uint8_t *)t5) + 8);
                gm_t88rcucg1b7uk t7 = gm_l1;
                gm_f_repr_53quqki_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t6, t7);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)0ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 8));
            gm_l2 = t10;
            uint32_t t11 = GM_LD(uint32_t, ((((uint8_t *)&gm_l6) + 8) + 4));
            gm_l3 = t11;
            uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)&gm_l6) + 8) + 8));
            gm_l4 = t12;
            {
                uint8_t t13 = gm_l2;
                uint32_t t14 = gm_l3;
                uint64_t t15 = gm_l4;
                gm_tuglhjjmj2g58 t16;
                GM_ST(uint8_t, (uint8_t *)&t16 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t16 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t16 + 0), t13);
                GM_ST(uint32_t, ((uint8_t *)&t16 + 4), t14);
                GM_ST(uint64_t, ((uint8_t *)&t16 + 8), t15);
                GM_ST(uint8_t, (uint8_t *)&gm_l5 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l5 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l5 + 20, 0);
                GM_ST(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l5), t16);
                ((uint8_t *)&gm_l5)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_tqcc6dmlne11b *)gm_out), 0, sizeof (*(gm_tqcc6dmlne11b *)gm_out));
        goto gm_fdone;
        gm_l5 = GM_ZERO(gm_tqcc6dmlne11b);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l5), 24);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_normalize_jch381e(void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0, gm_b16_8 a1) {
    struct gm_fr_normalize_jch381e F;
    gm_tuglhjjmj2g58 gm_l0; /* ii */
    gm_b16_8 gm_l1; /* v */
    uint64_t gm_l2; /* shift */
    GM_STACK_CHECK(&F, 506u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tuglhjjmj2g58 t2 = gm_l0;
    uint8_t t3 = gm_f_ii_exact_g6a19dp(GM_CONV(gm_cs2lqoac0a5ng4, t2));
    if (t3) {
        gm_b16_8 t4 = gm_l1;
        F.ret = t4;
        goto gm_fret;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r6; bool o7 = __builtin_mul_overflow(t5, ((uint64_t)8ULL), &r6);
    if (o7) gm_trap("integer overflow in `*`", gm_src4pc97o88riqc, 57, 14);
    uint64_t t8 = r6;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    uint64_t t10 = (uint64_t)t9;
    uint64_t x13 = t8;
    uint64_t r11 = (uint64_t)(x13 - t10); bool o12 = r11 > x13;
    if (o12) gm_trap("integer overflow in `-`", gm_src4pc97o88riqc, 57, 14);
    uint64_t t14 = r11;
    gm_l2 = t14;
    uint8_t t15 = GM_LD(uint8_t, ((uint8_t *)&gm_l0));
    if (t15) {
        gm_tuglhjjmj2g58 t16 = gm_l0;
        gm_b16_8 t17 = gm_f_ii_cty_i2b4e03(GM_CONV(gm_cs2lqoac0a5ng4, t16));
        gm_tuglhjjmj2g58 t18 = gm_l0;
        gm_b16_8 t19 = gm_f_ii_ucty_b40h5ot(GM_CONV(gm_cs2lqoac0a5ng4, t18));
        gm_b16_8 t20 = gm_l1;
        uint64_t t21 = gm_l2;
        uint64_t t22 = gm_l2;
        gm_tg23pq9a29gh1 t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t17);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 32), t20);
        GM_ST(uint64_t, ((uint8_t *)&t23 + 48), t21);
        GM_ST(uint64_t, ((uint8_t *)&t23 + 56), t22);
        gm_b16_8 t24 = gm_f_format_u9gq54a((void *)NULL, cx, NULL, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        F.ret = t25;
        goto gm_fret;
    }
    gm_tuglhjjmj2g58 t26 = gm_l0;
    gm_b16_8 t27 = gm_f_ii_cty_i2b4e03(GM_CONV(gm_cs2lqoac0a5ng4, t26));
    gm_b16_8 t28 = gm_l1;
    gm_tuglhjjmj2g58 t29 = gm_l0;
    gm_b16_8 t30 = gm_f_ii_cty_i2b4e03(GM_CONV(gm_cs2lqoac0a5ng4, t29));
    uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    gm_tj4tbafenpsjm t32;
    GM_ST(uint32_t, (uint8_t *)&t32 + 52, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t32 + 0), t27);
    GM_ST(gm_b16_8, ((uint8_t *)&t32 + 16), t28);
    GM_ST(gm_b16_8, ((uint8_t *)&t32 + 32), t30);
    GM_ST(uint32_t, ((uint8_t *)&t32 + 48), t31);
    gm_b16_8 t33 = gm_f_format_1ck6tsm((void *)NULL, cx, NULL, &t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
    F.ret = t34;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_normalize_jch381e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tuglhjjmj2g58 a0, gm_b16_8 a1) {
    struct gm_fr_normalize_jch381e F;
    gm_tuglhjjmj2g58 gm_l0; /* ii */
    gm_b16_8 gm_l1; /* v */
    uint64_t gm_l2; /* shift */
    GM_STACK_CHECK(&F, 506u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tuglhjjmj2g58 t2 = gm_l0;
    uint8_t t3 = gm_f_ii_exact_g6a19dp(GM_CONV(gm_cs2lqoac0a5ng4, t2));
    if (t3) {
        gm_b16_8 t4 = gm_l1;
        F.ret = t4;
        goto gm_fret;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r6; bool o7 = __builtin_mul_overflow(t5, ((uint64_t)8ULL), &r6);
    if (o7) gm_trap("integer overflow in `*`", gm_src4pc97o88riqc, 57, 14);
    uint64_t t8 = r6;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    uint64_t t10 = (uint64_t)t9;
    uint64_t x13 = t8;
    uint64_t r11 = (uint64_t)(x13 - t10); bool o12 = r11 > x13;
    if (o12) gm_trap("integer overflow in `-`", gm_src4pc97o88riqc, 57, 14);
    uint64_t t14 = r11;
    gm_l2 = t14;
    uint8_t t15 = GM_LD(uint8_t, ((uint8_t *)&gm_l0));
    if (t15) {
        gm_tuglhjjmj2g58 t16 = gm_l0;
        gm_b16_8 t17 = gm_f_ii_cty_i2b4e03(GM_CONV(gm_cs2lqoac0a5ng4, t16));
        gm_tuglhjjmj2g58 t18 = gm_l0;
        gm_b16_8 t19 = gm_f_ii_ucty_b40h5ot(GM_CONV(gm_cs2lqoac0a5ng4, t18));
        gm_b16_8 t20 = gm_l1;
        uint64_t t21 = gm_l2;
        uint64_t t22 = gm_l2;
        gm_tg23pq9a29gh1 t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t17);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 32), t20);
        GM_ST(uint64_t, ((uint8_t *)&t23 + 48), t21);
        GM_ST(uint64_t, ((uint8_t *)&t23 + 56), t22);
        gm_b16_8 t24 = gm_f_format_u9gq54a_sso7d0d((void *)NULL, cx, NULL, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        F.ret = t25;
        goto gm_fret;
    }
    gm_tuglhjjmj2g58 t26 = gm_l0;
    gm_b16_8 t27 = gm_f_ii_cty_i2b4e03(GM_CONV(gm_cs2lqoac0a5ng4, t26));
    gm_b16_8 t28 = gm_l1;
    gm_tuglhjjmj2g58 t29 = gm_l0;
    gm_b16_8 t30 = gm_f_ii_cty_i2b4e03(GM_CONV(gm_cs2lqoac0a5ng4, t29));
    uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    gm_tj4tbafenpsjm t32;
    GM_ST(uint32_t, (uint8_t *)&t32 + 52, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t32 + 0), t27);
    GM_ST(gm_b16_8, ((uint8_t *)&t32 + 16), t28);
    GM_ST(gm_b16_8, ((uint8_t *)&t32 + 32), t30);
    GM_ST(uint32_t, ((uint8_t *)&t32 + 48), t31);
    gm_b16_8 t33 = gm_f_format_1ck6tsm_sso7d0d((void *)NULL, cx, NULL, &t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
    F.ret = t34;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_unary_value_0v9h22p(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5) {
    struct gm_fr_unary_value_0v9h22p F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t9qkh0rsooc8d gm_l3; /* op */
    gm_t88rcucg1b7uk gm_l4; /* xt */
    gm_b16_8 gm_l5; /* v */
    gm_tuglhjjmj2g58 gm_l6; /* ii */
    gm_b16_8 gm_l7; /* min */
    gm_b16_8 gm_l8; /* loc */
    gm_b16_8 gm_l9; /* r */
    gm_b16_8 gm_l10; /* r2 */
    gm_tuglhjjmj2g58 gm_l11; /* ii */
    gm_b16_8 gm_l12; /* r */
    GM_STACK_CHECK(&F, 1606u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t5o0tpv5jka2l gm_l13;
    gm_t5o0tpv5jka2l gm_l14;
    gm_t5v8n6qrn4rh4 gm_l15;
    gm_tqcc6dmlne11b gm_l16;
    gm_tqcc6dmlne11b gm_l17;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)2ULL));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l0;
            gm_t88rcucg1b7uk t13 = gm_l2;
            gm_b16_8 t14 = gm_l5;
            gm_tnpifv20irnph t15;
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
            gm_b16_8 t16 = gm_f_format_9221qv6((void *)NULL, cx, NULL, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_b16_8 t18 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t12, t13, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l13 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l13 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l13 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l13 + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l13 + 32, 0);
            ((uint8_t *)&gm_l13)[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l13 + 8), t18);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
            if (!t20) {
                goto gm_lb3;
            }
            {
                void * t21 = gm_l0;
                void * t22 = GM_LD(void *, ((uint8_t *)t21));
                void * t23 = (void *)(((uint8_t *)t22) + 8);
                gm_t88rcucg1b7uk t24 = gm_l4;
                gm_f_repr_53quqki((void *)&gm_l15, (void *)NULL, cx, NULL, t23, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)1ULL));
                    if (!t26) {
                        goto gm_lb5;
                    }
                    void * t27 = gm_l0;
                    gm_t88rcucg1b7uk t28 = gm_l2;
                    gm_b16_8 t29 = gm_l5;
                    gm_tnpifv20irnph t30;
                    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t29);
                    gm_b16_8 t31 = gm_f_format_dlemvkb((void *)NULL, cx, NULL, t30);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                    gm_b16_8 t33 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t27, t28, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l14 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l14 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l14 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l14 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l14 + 32, 0);
                    ((uint8_t *)&gm_l14)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l14 + 8), t33);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                    if (!t35) {
                        goto gm_lb6;
                    }
                    {
                        void * t36 = gm_l0;
                        gm_t88rcucg1b7uk t37 = gm_l4;
                        gm_f_int_info_2tcdf1n((void *)&gm_l16, (void *)NULL, cx, NULL, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                    if (!t38) gm_trap("unwrap of null", gm_src4pc97o88riqc, 70, 19);
                    gm_tuglhjjmj2g58 t39 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l16));
                    gm_l6 = t39;
                    {
                        void * t40 = gm_l0;
                        gm_t88rcucg1b7uk t41 = gm_l4;
                        gm_tuglhjjmj2g58 t42 = gm_l6;
                        gm_tbil905j7kv47 t43;
                        gm_f_ii_min_lku7pdi((void *)&t43, (void *)NULL, cx, NULL, t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t44 = gm_f_int_lit_ai37456((void *)NULL, cx, NULL, t40, t41, &t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l7 = t44;
                    }
                    void * t45 = gm_l0;
                    void * t46 = GM_LD(void *, ((uint8_t *)t45));
                    uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t46) + 1240));
                    if (t47) {
                        void * t48 = gm_l0;
                        void * t49 = GM_LD(void *, ((uint8_t *)t48));
                        gm_tl874t2atnlh3 t50 = gm_l1;
                        gm_b16_8 t51 = gm_f_src_loc_lrhtj7i((void *)NULL, cx, NULL, t49, t50);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t51;
                        void * t52 = gm_l0;
                        gm_b16_8 t53 = gm_l5;
                        gm_b16_8 t54 = gm_l7;
                        gm_b16_8 t55 = gm_l8;
                        gm_tfeab279c16rr t56;
                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t53);
                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t54);
                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 32), t55);
                        gm_b0_1 t57 = gm_f_linef_fdhsfa1((void *)NULL, cx, NULL, t52, &t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_tuglhjjmj2g58 t58 = gm_l6;
                        gm_b16_8 t59 = gm_f_ii_cty_i2b4e03(GM_CONV(gm_cs2lqoac0a5ng4, t58));
                        gm_tuglhjjmj2g58 t60 = gm_l6;
                        gm_b16_8 t61 = gm_f_ii_ucty_b40h5ot(GM_CONV(gm_cs2lqoac0a5ng4, t60));
                        gm_tuglhjjmj2g58 t62 = gm_l6;
                        gm_b16_8 t63 = gm_f_ii_ucty_b40h5ot(GM_CONV(gm_cs2lqoac0a5ng4, t62));
                        gm_b16_8 t64 = gm_l5;
                        gm_t0uuhaljsf410 t65;
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t59);
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 16), t61);
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 32), t63);
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 48), t64);
                        gm_b16_8 t66 = gm_f_format_5r372o6((void *)NULL, cx, NULL, &t65);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l9 = t66;
                    }
                    gm_tuglhjjmj2g58 t67 = gm_l6;
                    gm_b16_8 t68 = gm_l9;
                    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
                    gm_b16_8 t70 = gm_f_normalize_jch381e((void *)NULL, cx, NULL, t67, t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t70;
                    {
                        void * t71 = gm_l0;
                        gm_t88rcucg1b7uk t72 = gm_l2;
                        gm_b16_8 t73 = gm_l10;
                        gm_b16_8 t74 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t71, t72, t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l14 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l14 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l14 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l14 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l14 + 32, 0);
                        ((uint8_t *)&gm_l14)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l14 + 8), t74);
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    {
                        gm_tl874t2atnlh3 t75 = gm_l1;
                        void * t76 = gm_l0;
                        void * t77 = GM_LD(void *, ((uint8_t *)t76));
                        void * t78 = (void *)(((uint8_t *)t77) + 8);
                        gm_t88rcucg1b7uk t79 = gm_l4;
                        gm_b16_8 t80 = gm_f_show_5qbi623((void *)NULL, cx, NULL, t78, t79);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t81;
                        GM_ST(gm_b16_8, ((uint8_t *)&t81 + 0), t80);
                        gm_b16_8 t82 = gm_f_format_las1g7o((void *)NULL, cx, NULL, t81);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&t82));
                        gm_t08olq97rscn3 t84;
                        gm_f_unsupported_531q51r((void *)&t84, (void *)NULL, cx, NULL, t75, t83);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l14 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l14 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l14 + 4, 0);
                        ((uint8_t *)&gm_l14)[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l14 + 8), t84);
                    }
                    goto gm_lb4;
                }
gm_lb7:;
                gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 67, 13);
            }
gm_lb4:;
            {
                memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l14), 40);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)1ULL));
            if (!t86) {
                goto gm_lb8;
            }
            {
                void * t87 = gm_l0;
                gm_t88rcucg1b7uk t88 = gm_l4;
                gm_f_int_info_2tcdf1n((void *)&gm_l17, (void *)NULL, cx, NULL, t87, t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
            if (t89) {
                gm_tuglhjjmj2g58 t90 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l17));
                gm_l11 = t90;
            } else {
                gm_tl874t2atnlh3 t91 = gm_l1;
                void * t92 = gm_l0;
                void * t93 = GM_LD(void *, ((uint8_t *)t92));
                void * t94 = (void *)(((uint8_t *)t93) + 8);
                gm_t88rcucg1b7uk t95 = gm_l4;
                gm_b16_8 t96 = gm_f_show_5qbi623((void *)NULL, cx, NULL, t94, t95);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t97;
                GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t96);
                gm_b16_8 t98 = gm_f_format_loa1toi((void *)NULL, cx, NULL, t97);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
                gm_t08olq97rscn3 t100;
                gm_f_unsupported_531q51r((void *)&t100, (void *)NULL, cx, NULL, t91, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t100);
                goto gm_fdone;
            }
            {
                gm_tuglhjjmj2g58 t101 = gm_l11;
                gm_tuglhjjmj2g58 t102 = gm_l11;
                gm_b16_8 t103 = gm_f_ii_cty_i2b4e03(GM_CONV(gm_cs2lqoac0a5ng4, t102));
                gm_b16_8 t104 = gm_l5;
                gm_t6j6smj7qoctu t105;
                GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t103);
                GM_ST(gm_b16_8, ((uint8_t *)&t105 + 16), t104);
                gm_b16_8 t106 = gm_f_format_oe49e3n((void *)NULL, cx, NULL, &t105);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                gm_b16_8 t108 = gm_f_normalize_jch381e((void *)NULL, cx, NULL, t101, t107);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t108;
            }
            {
                void * t109 = gm_l0;
                gm_t88rcucg1b7uk t110 = gm_l2;
                gm_b16_8 t111 = gm_l12;
                gm_b16_8 t112 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t109, t110, t111);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l13 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l13 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l13 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l13 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l13 + 32, 0);
                ((uint8_t *)&gm_l13)[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l13 + 8), t112);
            }
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 65, 125);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l13), 40);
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
__attribute__((aligned(4))) void gm_f_unary_value_0v9h22p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5) {
    struct gm_fr_unary_value_0v9h22p F;
    void * gm_l0; /* fg */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t9qkh0rsooc8d gm_l3; /* op */
    gm_t88rcucg1b7uk gm_l4; /* xt */
    gm_b16_8 gm_l5; /* v */
    gm_tuglhjjmj2g58 gm_l6; /* ii */
    gm_b16_8 gm_l7; /* min */
    gm_b16_8 gm_l8; /* loc */
    gm_b16_8 gm_l9; /* r */
    gm_b16_8 gm_l10; /* r2 */
    gm_tuglhjjmj2g58 gm_l11; /* ii */
    gm_b16_8 gm_l12; /* r */
    GM_STACK_CHECK(&F, 1606u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t5o0tpv5jka2l gm_l13;
    gm_t5o0tpv5jka2l gm_l14;
    gm_t5v8n6qrn4rh4 gm_l15;
    gm_tqcc6dmlne11b gm_l16;
    gm_tqcc6dmlne11b gm_l17;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)2ULL));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l0;
            gm_t88rcucg1b7uk t13 = gm_l2;
            gm_b16_8 t14 = gm_l5;
            gm_tnpifv20irnph t15;
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
            gm_b16_8 t16 = gm_f_format_9221qv6_sso7d0d((void *)NULL, cx, NULL, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_b16_8 t18 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t12, t13, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l13 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l13 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l13 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l13 + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l13 + 32, 0);
            ((uint8_t *)&gm_l13)[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l13 + 8), t18);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
            if (!t20) {
                goto gm_lb3;
            }
            {
                void * t21 = gm_l0;
                void * t22 = GM_LD(void *, ((uint8_t *)t21));
                void * t23 = (void *)(((uint8_t *)t22) + 8);
                gm_t88rcucg1b7uk t24 = gm_l4;
                gm_f_repr_53quqki_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t23, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)1ULL));
                    if (!t26) {
                        goto gm_lb5;
                    }
                    void * t27 = gm_l0;
                    gm_t88rcucg1b7uk t28 = gm_l2;
                    gm_b16_8 t29 = gm_l5;
                    gm_tnpifv20irnph t30;
                    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t29);
                    gm_b16_8 t31 = gm_f_format_dlemvkb_sso7d0d((void *)NULL, cx, NULL, t30);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                    gm_b16_8 t33 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t27, t28, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l14 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l14 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l14 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l14 + 24, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l14 + 32, 0);
                    ((uint8_t *)&gm_l14)[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l14 + 8), t33);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                    if (!t35) {
                        goto gm_lb6;
                    }
                    {
                        void * t36 = gm_l0;
                        gm_t88rcucg1b7uk t37 = gm_l4;
                        gm_f_int_info_2tcdf1n_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                    if (!t38) gm_trap("unwrap of null", gm_src4pc97o88riqc, 70, 19);
                    gm_tuglhjjmj2g58 t39 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l16));
                    gm_l6 = t39;
                    {
                        void * t40 = gm_l0;
                        gm_t88rcucg1b7uk t41 = gm_l4;
                        gm_tuglhjjmj2g58 t42 = gm_l6;
                        gm_tbil905j7kv47 t43;
                        gm_f_ii_min_lku7pdi_sso7d0d((void *)&t43, (void *)NULL, cx, NULL, t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t44 = gm_f_int_lit_ai37456_sso7d0d((void *)NULL, cx, NULL, t40, t41, &t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l7 = t44;
                    }
                    void * t45 = gm_l0;
                    void * t46 = GM_LD(void *, ((uint8_t *)t45));
                    uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t46) + 1240));
                    if (t47) {
                        void * t48 = gm_l0;
                        void * t49 = GM_LD(void *, ((uint8_t *)t48));
                        gm_tl874t2atnlh3 t50 = gm_l1;
                        gm_b16_8 t51 = gm_f_src_loc_lrhtj7i_sso7d0d((void *)NULL, cx, NULL, t49, t50);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t51;
                        void * t52 = gm_l0;
                        gm_b16_8 t53 = gm_l5;
                        gm_b16_8 t54 = gm_l7;
                        gm_b16_8 t55 = gm_l8;
                        gm_tfeab279c16rr t56;
                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t53);
                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t54);
                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 32), t55);
                        gm_b0_1 t57 = gm_f_linef_fdhsfa1_sso7d0d((void *)NULL, cx, NULL, t52, &t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_tuglhjjmj2g58 t58 = gm_l6;
                        gm_b16_8 t59 = gm_f_ii_cty_i2b4e03(GM_CONV(gm_cs2lqoac0a5ng4, t58));
                        gm_tuglhjjmj2g58 t60 = gm_l6;
                        gm_b16_8 t61 = gm_f_ii_ucty_b40h5ot(GM_CONV(gm_cs2lqoac0a5ng4, t60));
                        gm_tuglhjjmj2g58 t62 = gm_l6;
                        gm_b16_8 t63 = gm_f_ii_ucty_b40h5ot(GM_CONV(gm_cs2lqoac0a5ng4, t62));
                        gm_b16_8 t64 = gm_l5;
                        gm_t0uuhaljsf410 t65;
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t59);
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 16), t61);
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 32), t63);
                        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 48), t64);
                        gm_b16_8 t66 = gm_f_format_5r372o6_sso7d0d((void *)NULL, cx, NULL, &t65);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l9 = t66;
                    }
                    gm_tuglhjjmj2g58 t67 = gm_l6;
                    gm_b16_8 t68 = gm_l9;
                    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
                    gm_b16_8 t70 = gm_f_normalize_jch381e_sso7d0d((void *)NULL, cx, NULL, t67, t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t70;
                    {
                        void * t71 = gm_l0;
                        gm_t88rcucg1b7uk t72 = gm_l2;
                        gm_b16_8 t73 = gm_l10;
                        gm_b16_8 t74 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t71, t72, t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l14 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l14 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l14 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l14 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l14 + 32, 0);
                        ((uint8_t *)&gm_l14)[0] = 0;
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l14 + 8), t74);
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    {
                        gm_tl874t2atnlh3 t75 = gm_l1;
                        void * t76 = gm_l0;
                        void * t77 = GM_LD(void *, ((uint8_t *)t76));
                        void * t78 = (void *)(((uint8_t *)t77) + 8);
                        gm_t88rcucg1b7uk t79 = gm_l4;
                        gm_b16_8 t80 = gm_f_show_5qbi623_sso7d0d((void *)NULL, cx, NULL, t78, t79);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t81;
                        GM_ST(gm_b16_8, ((uint8_t *)&t81 + 0), t80);
                        gm_b16_8 t82 = gm_f_format_las1g7o_sso7d0d((void *)NULL, cx, NULL, t81);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&t82));
                        gm_t08olq97rscn3 t84;
                        gm_f_unsupported_531q51r_sso7d0d((void *)&t84, (void *)NULL, cx, NULL, t75, t83);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l14 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l14 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l14 + 4, 0);
                        ((uint8_t *)&gm_l14)[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l14 + 8), t84);
                    }
                    goto gm_lb4;
                }
gm_lb7:;
                gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 67, 13);
            }
gm_lb4:;
            {
                memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l14), 40);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)1ULL));
            if (!t86) {
                goto gm_lb8;
            }
            {
                void * t87 = gm_l0;
                gm_t88rcucg1b7uk t88 = gm_l4;
                gm_f_int_info_2tcdf1n_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t87, t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
            if (t89) {
                gm_tuglhjjmj2g58 t90 = GM_LD(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l17));
                gm_l11 = t90;
            } else {
                gm_tl874t2atnlh3 t91 = gm_l1;
                void * t92 = gm_l0;
                void * t93 = GM_LD(void *, ((uint8_t *)t92));
                void * t94 = (void *)(((uint8_t *)t93) + 8);
                gm_t88rcucg1b7uk t95 = gm_l4;
                gm_b16_8 t96 = gm_f_show_5qbi623_sso7d0d((void *)NULL, cx, NULL, t94, t95);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t97;
                GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t96);
                gm_b16_8 t98 = gm_f_format_loa1toi_sso7d0d((void *)NULL, cx, NULL, t97);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
                gm_t08olq97rscn3 t100;
                gm_f_unsupported_531q51r_sso7d0d((void *)&t100, (void *)NULL, cx, NULL, t91, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t100);
                goto gm_fdone;
            }
            {
                gm_tuglhjjmj2g58 t101 = gm_l11;
                gm_tuglhjjmj2g58 t102 = gm_l11;
                gm_b16_8 t103 = gm_f_ii_cty_i2b4e03(GM_CONV(gm_cs2lqoac0a5ng4, t102));
                gm_b16_8 t104 = gm_l5;
                gm_t6j6smj7qoctu t105;
                GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t103);
                GM_ST(gm_b16_8, ((uint8_t *)&t105 + 16), t104);
                gm_b16_8 t106 = gm_f_format_oe49e3n_sso7d0d((void *)NULL, cx, NULL, &t105);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                gm_b16_8 t108 = gm_f_normalize_jch381e_sso7d0d((void *)NULL, cx, NULL, t101, t107);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t108;
            }
            {
                void * t109 = gm_l0;
                gm_t88rcucg1b7uk t110 = gm_l2;
                gm_b16_8 t111 = gm_l12;
                gm_b16_8 t112 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t109, t110, t111);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l13 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l13 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l13 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l13 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l13 + 32, 0);
                ((uint8_t *)&gm_l13)[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l13 + 8), t112);
            }
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_src4pc97o88riqc, 65, 125);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l13), 40);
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
