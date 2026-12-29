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
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5m9lemc4jn_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kba69021uoh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjqpf95jhcm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_koedfqu36hd_t;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_t617vr72bd7b3;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_tn68el8d14vku f0; uint64_t f1; } gm_t8bj1pf5g7mv1;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; } gm_tplpbqf3duvn3;
typedef struct { gm_tl874t2atnlh3 f0; gm_t88rcucg1b7uk f1; } gm_trlabqsjjp0ds;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_tcmkompbl09il f0; uint8_t f1; uint8_t pe[7]; } gm_t57euh612ligr;
_Static_assert(sizeof(gm_t617vr72bd7b3) == 16 && _Alignof(gm_t617vr72bd7b3) == 8 && offsetof(gm_t617vr72bd7b3, f0) == 0 && offsetof(gm_t617vr72bd7b3, f1) == 8, "layout of `DirEntry`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint64_t v1; } f1; } gm_t833u93mr4iob;
_Static_assert(sizeof(gm_t8bj1pf5g7mv1) == 24 && _Alignof(gm_t8bj1pf5g7mv1) == 8 && offsetof(gm_t8bj1pf5g7mv1, f0) == 0 && offsetof(gm_t8bj1pf5g7mv1, f1) == 16, "layout of `Slot((usize, u32), u64)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { gm_tlcm4lvu3g1a8 f0; uint8_t f1; uint8_t pe[7]; } gm_tb7u19loo3j87;
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t76123gfet73g v0; unsigned __int128 v1; } f1; } gm_tdlro53ljvkl0;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tkaapcii86udk f0; uint64_t f1; } gm_to6glrduves6o;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2lqu8jsj511d v0; gm_t617vr72bd7b3 v1; gm_t66j1im9ip128 v2; gm_t2lqu8jsj511d v3; uint64_t v4; gm_t617vr72bd7b3 v5; } f1; } gm_tpekhfs32op0f;
_Static_assert(sizeof(gm_tplpbqf3duvn3) == 8 && _Alignof(gm_tplpbqf3duvn3) == 4 && offsetof(gm_tplpbqf3duvn3, f0) == 0 && offsetof(gm_tplpbqf3duvn3, f1) == 4, "layout of `WithSlot`");
typedef struct { uint64_t f0; gm_b16_8 f1; gm_t88rcucg1b7uk f2; uint8_t p3[4]; uint64_t f3; void * f4; uint8_t f5; uint8_t p6[7]; gm_th2lqbo77pvsc f6; gm_tf5srh4mp4b3i f7; void * f8; } gm_tq7qjpkmqmc5s;
_Static_assert(sizeof(gm_trlabqsjjp0ds) == 16 && _Alignof(gm_trlabqsjjp0ds) == 4 && offsetof(gm_trlabqsjjp0ds, f0) == 0 && offsetof(gm_trlabqsjjp0ds, f1) == 12, "layout of `(Span, Ty)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint64_t f0; gm_tlcm4lvu3g1a8 f1; } gm_tuhv4s2m3rvv3;
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t57euh612ligr) == 32 && _Alignof(gm_t57euh612ligr) == 8 && offsetof(gm_t57euh612ligr, f0) == 0 && offsetof(gm_t57euh612ligr, f1) == 24, "layout of `?BitsLayout`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { unsigned __int128 v0; double v1; uint8_t v2; void * v3; gm_tkaapcii86udk v4; gm_to6glrduves6o v5; void * v6; void * v7; void * v8; gm_ttggq7ng4kp3p v9; uint32_t v10; gm_ttggq7ng4kp3p v11; gm_ttggq7ng4kp3p v12; } f1; } gm_t6evimt84lndq;
_Static_assert(sizeof(gm_t833u93mr4iob) == 32 && _Alignof(gm_t833u93mr4iob) == 8 && offsetof(gm_t833u93mr4iob, f0) == 0 && offsetof(gm_t833u93mr4iob, f1) == 8, "layout of `Flow!u64`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tb7u19loo3j87) == 24 && _Alignof(gm_tb7u19loo3j87) == 8 && offsetof(gm_tb7u19loo3j87, f0) == 0 && offsetof(gm_tb7u19loo3j87, f1) == 16, "layout of `?(len: u64, elem: Ty)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdlro53ljvkl0) == 48 && _Alignof(gm_tdlro53ljvkl0) == 16 && offsetof(gm_tdlro53ljvkl0, f0) == 0 && offsetof(gm_tdlro53ljvkl0, f1) == 16, "layout of `Flow!u128`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; } f1; } gm_tgfdnufetdnfc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_to6glrduves6o) == 32 && _Alignof(gm_to6glrduves6o) == 8 && offsetof(gm_to6glrduves6o, f0) == 0 && offsetof(gm_to6glrduves6o, f1) == 24, "layout of `(start: Place, len: u64)`");
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tpekhfs32op0f) == 40 && _Alignof(gm_tpekhfs32op0f) == 8 && offsetof(gm_tpekhfs32op0f, f0) == 0 && offsetof(gm_tpekhfs32op0f, f1) == 8, "layout of `MemError`");
_Static_assert(sizeof(gm_tq7qjpkmqmc5s) == 104 && _Alignof(gm_tq7qjpkmqmc5s) == 8 && offsetof(gm_tq7qjpkmqmc5s, f0) == 0 && offsetof(gm_tq7qjpkmqmc5s, f1) == 8 && offsetof(gm_tq7qjpkmqmc5s, f2) == 24 && offsetof(gm_tq7qjpkmqmc5s, f3) == 32 && offsetof(gm_tq7qjpkmqmc5s, f4) == 40 && offsetof(gm_tq7qjpkmqmc5s, f5) == 48 && offsetof(gm_tq7qjpkmqmc5s, f6) == 56 && offsetof(gm_tq7qjpkmqmc5s, f7) == 80 && offsetof(gm_tq7qjpkmqmc5s, f8) == 96, "layout of `GlobalInfo`");
_Static_assert(sizeof(gm_tuhv4s2m3rvv3) == 24 && _Alignof(gm_tuhv4s2m3rvv3) == 8 && offsetof(gm_tuhv4s2m3rvv3, f0) == 0 && offsetof(gm_tuhv4s2m3rvv3, f1) == 8, "layout of `Slot(usize, (addr: u64, ty: Ty))`");
_Static_assert(sizeof(gm_t6evimt84lndq) == 48 && _Alignof(gm_t6evimt84lndq) == 16 && offsetof(gm_t6evimt84lndq, f0) == 0 && offsetof(gm_t6evimt84lndq, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tgfdnufetdnfc) == 48 && _Alignof(gm_tgfdnufetdnfc) == 8 && offsetof(gm_tgfdnufetdnfc, f0) == 0 && offsetof(gm_tgfdnufetdnfc, f1) == 8, "layout of `MemError!()`");
typedef struct { uint64_t f0; uint8_t p1[8]; gm_t6evimt84lndq f1; } gm_thf8as07kj3uj;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
_Static_assert(sizeof(gm_thf8as07kj3uj) == 64 && _Alignof(gm_thf8as07kj3uj) == 16 && offsetof(gm_thf8as07kj3uj, f0) == 0 && offsetof(gm_thf8as07kj3uj, f1) == 16, "layout of `(usize, Value)`");
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
struct gm_fr_align_15fjgq1 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_bit_width_0fd5f52 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_bits128_jigkui4 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    unsigned __int128 ret;
};
struct gm_fr_cell_addr_bl2jmen {
    gm_frame h;
    gm_t833u93mr4iob ret;
    gm_b0_1 w0;
};
struct gm_fr_cleanup_alloc_6ctj98l {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_const_addr_heqn3dl {
    gm_frame h;
    gm_t833u93mr4iob ret;
};
struct gm_fr_const_bits_1of8c6t {
    gm_frame h;
    gm_t6evimt84lndq l2; /* v */
    gm_t6evimt84lndq l14; /* x */
    gm_tdlro53ljvkl0 ret;
};
struct gm_fr_const_id_2mlh0og {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_entry_h0s9ehq {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_io79ut2 {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_find_8gjlcrm {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_72aakis {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_dvcqok7 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_iofduou {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_mod8kqd {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_addr_odbbf6a {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_50 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_51 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_format_3tqcmdm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_46el73v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_ftjmcbc {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_get_pk8ncss {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_global_addr_9an4270 {
    gm_frame h;
    gm_tq7qjpkmqmc5s l4; /* gl */
    gm_t833u93mr4iob ret;
    gm_b0_1 w0;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_ai5cphs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_j09ja61 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_key_eq_bfh3735 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_g427kh8 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_hnl9lqh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_bppd0ek {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_qa443hf {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_tdeuuks {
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
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_offsets_qpt7c30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_opt_inner_q4ga84u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_payload_offset_la0c8ft {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_place_addr_m751en7 {
    gm_frame h;
    gm_tpautr4br7h3l l17; /* sd */
    gm_t833u93mr4iob ret;
};
struct gm_fr_put_f99phma {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_ptr_188p3mm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_t4gfk5t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_u64_irp77r2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_unsupported_70vvk1e {
    gm_frame h;
    gm_t76123gfet73g ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_value_bytes_l7s126n {
    gm_frame h;
    gm_t6evimt84lndq l2; /* v */
    gm_tn8h8p6g79tcs l18; /* vd */
    gm_t6evimt84lndq l28; /* x */
    gm_t6evimt84lndq l34; /* x */
    gm_tpautr4br7h3l l36; /* sd */
    gm_t6evimt84lndq l43; /* x */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_wr_word_npte9fs {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq1r633cskta(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqrdgmlnt5m2(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) uint64_t gm_f_align_15fjgq1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_alloc_mem_0vu6kcs(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2, uint64_t a3, gm_t9qkh0rsooc8d a4, uint8_t a5);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_array_th8sdi3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint32_t gm_f_bit_width_0fd5f52(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0);
__attribute__((aligned(4))) gm_tplpbqf3duvn3 gm_f_bits_field_vqua3kd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_cell_addr_bl2jmen(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_t88rcucg1b7uk a3, uint64_t a4, uint8_t a5);
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_const_addr_heqn3dl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_const_bits_1of8c6t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_h0s9ehq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tn68el8d14vku a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_io79ut2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tlcm4lvu3g1a8 a2);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8gjlcrm(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_72aakis(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_dvcqok7(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_iofduou(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_mod8kqd(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_addr_odbbf6a(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_50(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_51(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3tqcmdm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46el73v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_rkuh2rm_sb9n84p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_ftjmcbc(void * a0, gm_tn68el8d14vku a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1);
__attribute__((aligned(4))) void gm_f_get_srnes22(void *gm_out, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_global_addr_9an4270(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_global_index_q3mtqph(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ai5cphs(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_j09ja61(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) void gm_f_init_9fuf99v(void *gm_out, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_bfh3735(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_g427kh8(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_hnl9lqh(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_bppd0ek(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_qa443hf(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_tdeuuks(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_jpvm0kc(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_qpt7c30(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_opt_inner_q4ga84u(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint64_t gm_f_payload_offset_la0c8ft(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_place_addr_m751en7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_f99phma(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tn68el8d14vku a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_put_float_fiad72d(void * a0, gm_csguankko4lmhd a1, double a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void gm_f_put_ptr_188p3mm(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_put_slice_ko14loi(void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_t4gfk5t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tlcm4lvu3g1a8 a2);
inline __attribute__((aligned(4))) void gm_f_put_u64_irp77r2(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
__attribute__((aligned(4))) gm_tgglga8ro3isc gm_f_res_types_pg7rvck(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_union_def_h8mvf4t(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_unsupported_70vvk1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_value_bytes_l7s126n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf(const void * a0);
inline uint64_t gm_hash1r633cskta(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash6groq37ram(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash9m6mvtmgde(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h);
inline uint64_t gm_hashrdgmlnt5m2(const uint8_t *v, uint64_t h);
extern void *const gm_hdc8vom6of5j[];
extern const gm_k5m9lemc4jn_t gm_k5m9lemc4jn[1] __attribute__((aligned(8)));
extern const gm_kba69021uoh_t gm_kba69021uoh[1] __attribute__((aligned(8)));
extern const gm_kjqpf95jhcm_t gm_kjqpf95jhcm[1] __attribute__((aligned(8)));
extern const gm_koedfqu36hd_t gm_koedfqu36hd[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0ggo8ek7kfrt[34];
extern const uint8_t gm_s3js9g3l46oiv[40];
extern const uint8_t gm_s67fd8s6hf84e[24];
extern const uint8_t gm_sa6mes8ijqmmk[30];
extern const uint8_t gm_sbbavs945cjhp[32];
extern const uint8_t gm_sbvmilijbiuka[26];
extern const uint8_t gm_sct0vr0h329vl[43];
extern const uint8_t gm_sfali8nl85hc9[25];
extern const uint8_t gm_sgiqpj781s1a9[36];
extern const uint8_t gm_slnkfiltk5b43[57];
extern const uint8_t gm_sqrl3kgomorsv[39];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src6hq50r4rk7e6[];
extern const char gm_src8sgunk80orlb[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcnqtpfma6qe4a[];
extern const uint8_t gm_svlcdvcv2bp94[24];
extern const gm_tmpl gm_tplav8bdvvt8rem;
extern const gm_tmpl gm_tplhs7ofk4c8qgg;
inline bool gm_eq1r633cskta(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqff85ac10o3(a + 0, b + 0)) return false;
    if (!gm_eq9m6mvtmgde(a + 12, b + 12)) return false;
    return true;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqrdgmlnt5m2(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq6groq37ram(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) uint64_t gm_f_align_15fjgq1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_15fjgq1 F;
    void * gm_l0; /* m */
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
inline __attribute__((aligned(4))) uint32_t gm_f_bit_width_0fd5f52(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bit_width_0fd5f52 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint32_t t5 = gm_f_field_bits_2ktfm1k((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_cleanup_alloc_6ctj98l F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_node *pn2 = gm_find(cx, 587034433);
    if (!pn2) gm_trap("no handler installed for effect `Alloc`", gm_srcf5u59b6eh8ac, 60, 70);
    gm_t3mf58gv9kf3n t3;
    t3 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t2cmv53p8kr8d t4;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t4 + 0), t3);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_const_id_2mlh0og F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 2320);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_trlabqsjjp0ds t6;
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t6 + 12), t5);
    gm_t9805qtonbsag t7 = gm_f_get_pk8ncss(t3, t6);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_h0s9ehq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tn68el8d14vku a1, uint64_t a2) {
    struct gm_fr_entry_h0s9ehq F;
    void * gm_l0; /* m */
    gm_tn68el8d14vku gm_l1; /* k */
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
    uint64_t t7 = gm_f_key_hash_tdeuuks(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_dvcqok7(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_ai5cphs((void *)NULL, cx, NULL, t28);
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
        gm_tn68el8d14vku t63 = gm_l1;
        uint64_t t64 = gm_l2;
        gm_t8bj1pf5g7mv1 t65;
        GM_ST(gm_tn68el8d14vku, ((uint8_t *)&t65 + 0), t63);
        GM_ST(uint64_t, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_t8bj1pf5g7mv1, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_io79ut2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tlcm4lvu3g1a8 a2) {
    struct gm_fr_entry_io79ut2 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_tlcm4lvu3g1a8 gm_l2; /* default */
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
    uint64_t t7 = gm_f_key_hash_bppd0ek(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_iofduou(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_j09ja61((void *)NULL, cx, NULL, t28);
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
        uint64_t t63 = gm_l1;
        gm_tlcm4lvu3g1a8 t64 = gm_l2;
        gm_tuhv4s2m3rvv3 t65;
        GM_ST(uint64_t, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_tlcm4lvu3g1a8, ((uint8_t *)&t65 + 8), t64);
        GM_ST(gm_tuhv4s2m3rvv3, ((uint8_t *)t62), t65);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8gjlcrm(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_8gjlcrm F;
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
    uint64_t t11 = gm_f_key_hash_qa443hf(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_72aakis(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_72aakis(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_72aakis F;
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
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 20);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_g427kh8(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_dvcqok7(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_dvcqok7 F;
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
                            uint8_t t62 = gm_f_key_eq_bfh3735(t60, t61);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_iofduou(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_iofduou F;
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
                            uint8_t t62 = gm_f_key_eq_hnl9lqh(t60, t61);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_mod8kqd(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_mod8kqd F;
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
    uint64_t t11 = gm_f_key_hash_tdeuuks(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_dvcqok7(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_addr_odbbf6a(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_addr_odbbf6a F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK_SHALLOW(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    uint64_t r4; bool o5 = __builtin_mul_overflow(((uint64_t)16ULL), t3, &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_src6hq50r4rk7e6, 5, 64);
    uint64_t t6 = r4;
    uint64_t r7; bool o8 = __builtin_add_overflow(((uint64_t)4096ULL), t6, &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_src6hq50r4rk7e6, 5, 52);
    uint64_t t9 = r7;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_50(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_50 F;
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
    uint64_t t6 = gm_f_key_hash_bppd0ek(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_51(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_51 F;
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
    uint64_t t6 = gm_f_key_hash_tdeuuks(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3tqcmdm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3tqcmdm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbvmilijbiuka));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhs7ofk4c8qgg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46el73v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_46el73v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slnkfiltk5b43));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(56));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplav8bdvvt8rem), t3);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_ftjmcbc(void * a0, gm_tn68el8d14vku a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_ftjmcbc F;
    void * gm_l0; /* m */
    gm_tn68el8d14vku gm_l1; /* k */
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
    gm_tf5srh4mp4b3i t4 = gm_f_find_mod8kqd(t2, t3);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_pk8ncss F;
    void * gm_l0; /* m */
    gm_trlabqsjjp0ds gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_8gjlcrm(t2, t3);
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
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 20) + 16));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_ai5cphs(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_ai5cphs F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_51));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_j09ja61(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_j09ja61 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_50));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_bfh3735(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_bfh3735 F;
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
    gm_tn68el8d14vku t12 = GM_LD(gm_tn68el8d14vku, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_tn68el8d14vku t14 = GM_LD(gm_tn68el8d14vku, ((uint8_t *)t13));
    uint8_t t15 = (gm_eqrdgmlnt5m2(((uint8_t *)&t12), ((uint8_t *)&t14)));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_g427kh8(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_g427kh8 F;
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
    gm_trlabqsjjp0ds t12 = GM_LD(gm_trlabqsjjp0ds, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_trlabqsjjp0ds t14 = GM_LD(gm_trlabqsjjp0ds, ((uint8_t *)t13));
    uint8_t t15 = (gm_eq1r633cskta(((uint8_t *)&t12), ((uint8_t *)&t14)));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_hnl9lqh(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_hnl9lqh F;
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
    uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)t11));
    void * t13 = gm_l1;
    uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)t13));
    uint8_t t15 = ((t12 == t14));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_bppd0ek(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_bppd0ek F;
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
    uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash6groq37ram(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_qa443hf(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_qa443hf F;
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
    gm_trlabqsjjp0ds t12 = GM_LD(gm_trlabqsjjp0ds, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash1r633cskta(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_tdeuuks(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_tdeuuks F;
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
    gm_tn68el8d14vku t12 = GM_LD(gm_tn68el8d14vku, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hashrdgmlnt5m2(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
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
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_opt_inner_q4ga84u(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_opt_inner_q4ga84u F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* inner */
    GM_STACK_CHECK_SHALLOW(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_t88rcucg1b7uk gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    {
        {
            void * t4 = gm_l0;
            gm_t88rcucg1b7uk t5 = gm_l1;
            gm_f_kind_htv6093((void *)&gm_l4, t4, GM_CONV(gm_csguankko4lmhd, t5));
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)13ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            gm_t88rcucg1b7uk t9 = gm_l2;
            gm_l3 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        gm_t88rcucg1b7uk t10 = gm_l1;
        F.ret = t10;
        goto gm_fret;
        gm_l3 = GM_ZERO(gm_t88rcucg1b7uk);
    }
gm_lb1:;
    gm_t88rcucg1b7uk t11 = gm_l3;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
gm_fprop:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_f99phma(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tn68el8d14vku a1, uint64_t a2) {
    struct gm_fr_put_f99phma F;
    void * gm_l0; /* m */
    gm_tn68el8d14vku gm_l1; /* k */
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
    gm_tn68el8d14vku t3 = gm_l1;
    uint64_t t4 = gm_l2;
    gm_f_entry_h0s9ehq((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_put_ptr_188p3mm(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_ptr_188p3mm F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* addr */
    GM_STACK_CHECK_SHALLOW(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 104));
    uint64_t t7 = gm_f_us_cuv01fp(t6);
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t4) gm_trap_slice(t8, t9, t4, gm_srcnqtpfma6qe4a, 93, 67);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    uint64_t t12 = gm_l2;
    gm_f_put_u64_irp77r2(t2, t11, t12);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_t4gfk5t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tlcm4lvu3g1a8 a2) {
    struct gm_fr_put_t4gfk5t F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    gm_tlcm4lvu3g1a8 gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_tlcm4lvu3g1a8 t4 = gm_l2;
    gm_f_entry_io79ut2((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        gm_tlcm4lvu3g1a8 t7 = gm_l2;
        GM_ST(gm_tlcm4lvu3g1a8, ((uint8_t *)t6), t7);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_put_u64_irp77r2(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_u64_irp77r2 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_l2;
        gm_f_wr_word_npte9fs(t4, t5, t6);
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        uint64_t t9 = gm_l2;
        unsigned __int128 t10 = (unsigned __int128)t9;
        gm_f_put_uint_cddin99(t7, t8, t10);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) void gm_f_unsupported_70vvk1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_70vvk1e F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b16_8 t6 = gm_f_format_46el73v((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t2, t3, t7);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wr_word_npte9fs F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    uint64_t gm_l3; /* x */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint64_t gm_l7; /* x */
    uint64_t gm_l8; /* i */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 17));
    if (t11) {
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t13 = ((t12 == ((uint64_t)8ULL)));
        if (t13) {
            void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t15, gm_srcnqtpfma6qe4a, 336, 13);
            uint64_t t16 = gm_l2;
            uint8_t t17 = (uint8_t)t16;
            GM_ST(uint8_t, (((uint8_t *)t14) + (uintptr_t)((uint64_t)0ULL) * 1), t17);
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t19, gm_srcnqtpfma6qe4a, 337, 13);
            uint64_t t20 = gm_l2;
            unsigned __int128 n21 = (unsigned __int128)((uint64_t)8ULL);
            if (n21 >= 64) gm_trap_shift((uint64_t)n21, "u64", gm_srcnqtpfma6qe4a, 337, 21);
            uint64_t t22 = (uint64_t)(t20 >> (int)n21);
            uint8_t t23 = (uint8_t)t22;
            GM_ST(uint8_t, (((uint8_t *)t18) + (uintptr_t)((uint64_t)1ULL) * 1), t23);
            void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t25, gm_srcnqtpfma6qe4a, 338, 13);
            uint64_t t26 = gm_l2;
            unsigned __int128 n27 = (unsigned __int128)((uint64_t)16ULL);
            if (n27 >= 64) gm_trap_shift((uint64_t)n27, "u64", gm_srcnqtpfma6qe4a, 338, 21);
            uint64_t t28 = (uint64_t)(t26 >> (int)n27);
            uint8_t t29 = (uint8_t)t28;
            GM_ST(uint8_t, (((uint8_t *)t24) + (uintptr_t)((uint64_t)2ULL) * 1), t29);
            void * t30 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t31, gm_srcnqtpfma6qe4a, 339, 13);
            uint64_t t32 = gm_l2;
            unsigned __int128 n33 = (unsigned __int128)((uint64_t)24ULL);
            if (n33 >= 64) gm_trap_shift((uint64_t)n33, "u64", gm_srcnqtpfma6qe4a, 339, 21);
            uint64_t t34 = (uint64_t)(t32 >> (int)n33);
            uint8_t t35 = (uint8_t)t34;
            GM_ST(uint8_t, (((uint8_t *)t30) + (uintptr_t)((uint64_t)3ULL) * 1), t35);
            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t37, gm_srcnqtpfma6qe4a, 340, 13);
            uint64_t t38 = gm_l2;
            unsigned __int128 n39 = (unsigned __int128)((uint64_t)32ULL);
            if (n39 >= 64) gm_trap_shift((uint64_t)n39, "u64", gm_srcnqtpfma6qe4a, 340, 21);
            uint64_t t40 = (uint64_t)(t38 >> (int)n39);
            uint8_t t41 = (uint8_t)t40;
            GM_ST(uint8_t, (((uint8_t *)t36) + (uintptr_t)((uint64_t)4ULL) * 1), t41);
            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t43, gm_srcnqtpfma6qe4a, 341, 13);
            uint64_t t44 = gm_l2;
            unsigned __int128 n45 = (unsigned __int128)((uint64_t)40ULL);
            if (n45 >= 64) gm_trap_shift((uint64_t)n45, "u64", gm_srcnqtpfma6qe4a, 341, 21);
            uint64_t t46 = (uint64_t)(t44 >> (int)n45);
            uint8_t t47 = (uint8_t)t46;
            GM_ST(uint8_t, (((uint8_t *)t42) + (uintptr_t)((uint64_t)5ULL) * 1), t47);
            void * t48 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t49, gm_srcnqtpfma6qe4a, 342, 13);
            uint64_t t50 = gm_l2;
            unsigned __int128 n51 = (unsigned __int128)((uint64_t)48ULL);
            if (n51 >= 64) gm_trap_shift((uint64_t)n51, "u64", gm_srcnqtpfma6qe4a, 342, 21);
            uint64_t t52 = (uint64_t)(t50 >> (int)n51);
            uint8_t t53 = (uint8_t)t52;
            GM_ST(uint8_t, (((uint8_t *)t48) + (uintptr_t)((uint64_t)6ULL) * 1), t53);
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t55, gm_srcnqtpfma6qe4a, 343, 13);
            uint64_t t56 = gm_l2;
            unsigned __int128 n57 = (unsigned __int128)((uint64_t)56ULL);
            if (n57 >= 64) gm_trap_shift((uint64_t)n57, "u64", gm_srcnqtpfma6qe4a, 343, 21);
            uint64_t t58 = (uint64_t)(t56 >> (int)n57);
            uint8_t t59 = (uint8_t)t58;
            GM_ST(uint8_t, (((uint8_t *)t54) + (uintptr_t)((uint64_t)7ULL) * 1), t59);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t61 = ((t60 == ((uint64_t)1ULL)));
        if (t61) {
            void * t62 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t63, gm_srcnqtpfma6qe4a, 347, 13);
            uint64_t t64 = gm_l2;
            uint8_t t65 = (uint8_t)t64;
            GM_ST(uint8_t, (((uint8_t *)t62) + (uintptr_t)((uint64_t)0ULL) * 1), t65);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t67 = ((t66 == ((uint64_t)4ULL)));
        if (t67) {
            void * t68 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t69)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t69, gm_srcnqtpfma6qe4a, 351, 13);
            uint64_t t70 = gm_l2;
            uint8_t t71 = (uint8_t)t70;
            GM_ST(uint8_t, (((uint8_t *)t68) + (uintptr_t)((uint64_t)0ULL) * 1), t71);
            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t73, gm_srcnqtpfma6qe4a, 352, 13);
            uint64_t t74 = gm_l2;
            unsigned __int128 n75 = (unsigned __int128)((uint64_t)8ULL);
            if (n75 >= 64) gm_trap_shift((uint64_t)n75, "u64", gm_srcnqtpfma6qe4a, 352, 21);
            uint64_t t76 = (uint64_t)(t74 >> (int)n75);
            uint8_t t77 = (uint8_t)t76;
            GM_ST(uint8_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)1ULL) * 1), t77);
            void * t78 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t79)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t79, gm_srcnqtpfma6qe4a, 353, 13);
            uint64_t t80 = gm_l2;
            unsigned __int128 n81 = (unsigned __int128)((uint64_t)16ULL);
            if (n81 >= 64) gm_trap_shift((uint64_t)n81, "u64", gm_srcnqtpfma6qe4a, 353, 21);
            uint64_t t82 = (uint64_t)(t80 >> (int)n81);
            uint8_t t83 = (uint8_t)t82;
            GM_ST(uint8_t, (((uint8_t *)t78) + (uintptr_t)((uint64_t)2ULL) * 1), t83);
            void * t84 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t85, gm_srcnqtpfma6qe4a, 354, 13);
            uint64_t t86 = gm_l2;
            unsigned __int128 n87 = (unsigned __int128)((uint64_t)24ULL);
            if (n87 >= 64) gm_trap_shift((uint64_t)n87, "u64", gm_srcnqtpfma6qe4a, 354, 21);
            uint64_t t88 = (uint64_t)(t86 >> (int)n87);
            uint8_t t89 = (uint8_t)t88;
            GM_ST(uint8_t, (((uint8_t *)t84) + (uintptr_t)((uint64_t)3ULL) * 1), t89);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t91 = ((t90 == ((uint64_t)2ULL)));
        if (t91) {
            void * t92 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t93, gm_srcnqtpfma6qe4a, 358, 13);
            uint64_t t94 = gm_l2;
            uint8_t t95 = (uint8_t)t94;
            GM_ST(uint8_t, (((uint8_t *)t92) + (uintptr_t)((uint64_t)0ULL) * 1), t95);
            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t97, gm_srcnqtpfma6qe4a, 359, 13);
            uint64_t t98 = gm_l2;
            unsigned __int128 n99 = (unsigned __int128)((uint64_t)8ULL);
            if (n99 >= 64) gm_trap_shift((uint64_t)n99, "u64", gm_srcnqtpfma6qe4a, 359, 21);
            uint64_t t100 = (uint64_t)(t98 >> (int)n99);
            uint8_t t101 = (uint8_t)t100;
            GM_ST(uint8_t, (((uint8_t *)t96) + (uintptr_t)((uint64_t)1ULL) * 1), t101);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t102 = gm_l2;
        gm_l3 = t102;
        gm_l5 = ((uint64_t)0ULL);
        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l4 = t103;
        {
            for (;;) {
                uint64_t t104 = gm_l5;
                uint64_t t105 = gm_l4;
                uint8_t t106 = (t104 < t105);
                if (!t106) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t107 = gm_l5;
                            gm_l6 = t107;
                            void * t108 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t110 = gm_l6;
                            uint64_t t111 = gm_l3;
                            uint8_t t112 = (uint8_t)t111;
                            GM_ST(uint8_t, (((uint8_t *)t108) + (uintptr_t)t110 * 1), t112);
                            uint64_t t113 = gm_l3;
                            unsigned __int128 n114 = (unsigned __int128)((uint64_t)8ULL);
                            if (n114 >= 64) gm_trap_shift((uint64_t)n114, "u64", gm_srcnqtpfma6qe4a, 365, 13);
                            uint64_t t115 = (uint64_t)(t113 >> (int)n114);
                            gm_l3 = t115;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcnqtpfma6qe4a, 363, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t116 = gm_l5;
                uint64_t t117 = (uint64_t)((uint64_t)t116 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t117;
            }
        }
gm_lb1:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t118 = gm_l2;
    gm_l7 = t118;
    uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l8 = t119;
    {
        for (;;) {
            uint64_t t120 = gm_l8;
            uint8_t t121 = (t120 > ((uint64_t)0ULL));
            if (!t121) {
                goto gm_lb6;
            }
            {
                uint64_t t122 = gm_l8;
                uint64_t x125 = t122;
                uint64_t r123 = (uint64_t)(x125 - ((uint64_t)1ULL)); bool o124 = r123 > x125;
                if (o124) gm_trap("integer overflow in `-`", gm_srcnqtpfma6qe4a, 372, 9);
                uint64_t t126 = r123;
                gm_l8 = t126;
                void * t127 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t129 = gm_l8;
                if ((uintptr_t)t129 >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)t129, t128, gm_srcnqtpfma6qe4a, 373, 9);
                uint64_t t130 = gm_l7;
                uint8_t t131 = (uint8_t)t130;
                GM_ST(uint8_t, (((uint8_t *)t127) + (uintptr_t)t129 * 1), t131);
                uint64_t t132 = gm_l7;
                unsigned __int128 n133 = (unsigned __int128)((uint64_t)8ULL);
                if (n133 >= 64) gm_trap_shift((uint64_t)n133, "u64", gm_srcnqtpfma6qe4a, 374, 9);
                uint64_t t134 = (uint64_t)(t132 >> (int)n133);
                gm_l7 = t134;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline uint64_t gm_hash1r633cskta(const uint8_t *v, uint64_t h) {
    h = gm_hashff85ac10o3(v + 0, h);
    h = gm_hash9m6mvtmgde(v + 12, h);
    return h;
}
inline uint64_t gm_hash6groq37ram(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint64_t, v));
}
inline uint64_t gm_hash9m6mvtmgde(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    return h;
}
inline uint64_t gm_hashff85ac10o3(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 8));
    return h;
}
inline uint64_t gm_hashrdgmlnt5m2(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint64_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 8));
    return h;
}
__attribute__((aligned(4))) void gm_f_cell_addr_bl2jmen(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, gm_t88rcucg1b7uk a3, uint64_t a4, uint8_t a5) {
    struct gm_fr_cell_addr_bl2jmen F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* cell */
    gm_t88rcucg1b7uk gm_l3; /* t */
    uint64_t gm_l4; /* align */
    uint8_t gm_l5; /* mutable */
    uint64_t gm_l6; /* key */
    gm_tlcm4lvu3g1a8 gm_l7; /* a */
    uint64_t gm_l8; /* n */
    uint64_t gm_l9; /* addr */
    gm_b16_8 gm_l10; /* b */
    GM_STACK_CHECK(&F, 806u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint64_t gm_l11;
    gm_tb7u19loo3j87 gm_l12;
    gm_t9qkh0rsooc8d gm_l13;
    gm_t833u93mr4iob gm_l14;
    gm_tcfa6l7reoosn gm_l15;
    {
        void * t7 = gm_l2;
        uint64_t t8 = (uintptr_t)t7;
        gm_l6 = t8;
        {
            {
                {
                    void * t9 = gm_l0;
                    void * t10 = (void *)(((uint8_t *)t9) + 816);
                    uint64_t t11 = gm_l6;
                    gm_f_get_srnes22((void *)&gm_l12, t10, t11);
                }
                uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                if (!t12) {
                    goto gm_lb3;
                }
                gm_tlcm4lvu3g1a8 t13 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l12));
                gm_l7 = t13;
                {
                    uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
                    ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
                    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t14);
                    goto gm_fdone;
                }
            }
gm_lb3:;
        }
gm_lb2:;
        void * t15 = gm_l0;
        gm_t88rcucg1b7uk t16 = gm_l3;
        uint64_t t17 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t17;
        {
            void * t18 = gm_l0;
            gm_tl874t2atnlh3 t19 = gm_l1;
            uint64_t t20 = gm_l8;
            uint64_t t21 = gm_l4;
            uint8_t t22 = gm_l5;
            if (t22) {
                gm_t9qkh0rsooc8d t23;
                GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)5ULL));
                gm_l13 = t23;
            } else {
                gm_t9qkh0rsooc8d t24;
                GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)4ULL));
                gm_l13 = t24;
            }
            gm_t9qkh0rsooc8d t25 = gm_l13;
            uint8_t t26 = gm_l5;
            gm_f_alloc_mem_0vu6kcs((void *)&gm_l14, (void *)NULL, cx, NULL, t18, t19, t20, t21, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
        if (t27) {
        } else {
            gm_t76123gfet73g t28 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l14) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t28);
            goto gm_fdone;
        }
        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
        gm_l9 = t29;
        void * t30 = gm_l0;
        void * t31 = (void *)(((uint8_t *)t30) + 816);
        uint64_t t32 = gm_l6;
        uint64_t t33 = gm_l9;
        gm_t88rcucg1b7uk t34 = gm_l3;
        gm_tlcm4lvu3g1a8 t35;
        GM_ST(uint32_t, (uint8_t *)&t35 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t35 + 0), t33);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t35 + 8), t34);
        gm_b0_1 t36 = gm_f_put_t4gfk5t((void *)NULL, cx, NULL, t31, t32, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            uint64_t t37 = gm_l8;
            uint64_t t38 = gm_f_us_cuv01fp(t37);
            gm_b16_8 t39 = gm_f_make_fill_jpvm0kc((void *)NULL, cx, NULL, t38, ((uint8_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k5m9lemc4jn)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t39;
        }
        {
            void * t40 = gm_l0;
            gm_tl874t2atnlh3 t41 = gm_l1;
            void * t42 = gm_l2;
            gm_t88rcucg1b7uk t43 = gm_l3;
            gm_b16_8 t44 = gm_l10;
            gm_t6evimt84lndq t45 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t42));
            gm_f_value_bytes_l7s126n((void *)&gm_l15, (void *)NULL, cx, NULL, t40, t41, &t45, t43, t44, ((uint64_t)0ULL));
            if (gm_unw.kind) {
                goto gm_ld6_1;
            }
        }
        uint8_t t46 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
        if (t46) {
        } else {
            gm_t76123gfet73g t47 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l15) + 8));
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t47);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
        {
            void * t48 = gm_l0;
            void * t49 = (void *)(((uint8_t *)t48) + 112);
            uint64_t t50 = gm_l9;
            gm_b16_8 t51 = gm_l10;
            gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
            gm_tgfdnufetdnfc t53;
            gm_f_init_9fuf99v((void *)&t53, t49, t50, t52);
        }
        uint64_t t54 = gm_l9;
        gm_l11 = t54;
    }
    {
        {
            gm_t2cmv53p8kr8d t57 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt55;
            }
            gm_t2cmv53p8kr8d t58 = t57;
            gm_node wn59 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t58, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            gm_b16_8 t62 = gm_l10;
            gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
            gm_b0_1 t64 = gm_f_free_rkuh2rm_sb9n84p((void *)NULL, (&wn59), NULL, t63, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kba69021uoh)));
        }
gm_lb56:;
we60:;
        goto gm_ls65;
gm_lt55:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_src8sgunk80orlb, 22, 11);
gm_ls65:;
    }
    goto gm_ls66;
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        {
            gm_t2cmv53p8kr8d t69 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt67;
            }
            gm_t2cmv53p8kr8d t70 = t69;
            gm_node wn71 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t70, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            gm_b16_8 t74 = gm_l10;
            gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
            gm_b0_1 t76 = gm_f_free_rkuh2rm_sb9n84p((void *)NULL, (&wn71), NULL, t75, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kba69021uoh)));
        }
gm_lb68:;
we72:;
        goto gm_ls77;
gm_lt67:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_src8sgunk80orlb, 22, 11);
gm_ls77:;
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls66:;
gm_lb1:;
    uint64_t t78 = gm_l11;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
    ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t78);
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
inline __attribute__((aligned(4))) void gm_f_const_addr_heqn3dl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_const_addr_heqn3dl F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* at */
    uint32_t gm_l4; /* id */
    void * gm_l5; /* cell */
    GM_STACK_CHECK(&F, 334u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l6;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_t9805qtonbsag t6 = gm_f_const_id_2mlh0og(t3, GM_CONV(gm_cseahvg8v7p0vs, t4), GM_CONV(gm_csguankko4lmhd, t5));
    gm_l6 = t6;
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l6))[4] != 0);
    if (t7) {
        uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
        gm_l4 = t8;
    } else {
        void * t9 = gm_l0;
        gm_tl874t2atnlh3 t10 = gm_l3;
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s0ggo8ek7kfrt));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(33));
        gm_t76123gfet73g t12;
        gm_f_unsupported_70vvk1e((void *)&t12, (void *)NULL, cx, NULL, t9, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t12);
        goto gm_fdone;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 2280));
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 2280) + 8));
    uint32_t t17 = gm_l4;
    uint64_t t18 = (uint64_t)t17;
    uint64_t t19 = gm_f_us_cuv01fp(t18);
    if ((uintptr_t)t19 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t19, t16, gm_src8sgunk80orlb, 8, 13);
    uint8_t t20 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t15) + (uintptr_t)t19 * 88) + 80)) != 0);
    if (t20) {
        void * t21 = GM_LD(void *, ((((uint8_t *)t15) + (uintptr_t)t19 * 88) + 80));
        gm_l5 = t21;
    } else {
        void * t22 = gm_l0;
        gm_tl874t2atnlh3 t23 = gm_l3;
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_s3js9g3l46oiv));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(39));
        gm_t76123gfet73g t25;
        gm_f_unsupported_70vvk1e((void *)&t25, (void *)NULL, cx, NULL, t22, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t25);
        goto gm_fdone;
    }
    void * t26 = gm_l0;
    gm_tl874t2atnlh3 t27 = gm_l3;
    void * t28 = gm_l5;
    gm_t88rcucg1b7uk t29 = gm_l2;
    void * t30 = gm_l0;
    gm_t88rcucg1b7uk t31 = gm_l2;
    uint64_t t32 = gm_f_align_15fjgq1((void *)NULL, cx, NULL, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_cell_addr_bl2jmen((void *)&(*(gm_t833u93mr4iob *)gm_out), (void *)NULL, cx, NULL, t26, t27, t28, t29, t32, ((uint8_t)0));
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
__attribute__((aligned(4))) void gm_f_const_bits_1of8c6t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_const_bits_1of8c6t F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l3; /* t */
    uint8_t gm_l4; /* b */
    unsigned __int128 gm_l5; /* bits */
    uint32_t gm_l6; /* w */
    uint32_t gm_l7; /* index */
    gm_tcmkompbl09il gm_l8; /* u */
    void * gm_l9; /* a */
    unsigned __int128 gm_l10; /* raw */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    gm_tplpbqf3duvn3 gm_l15; /* bf */
    GM_STACK_CHECK(&F, 1231u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_tdlro53ljvkl0 gm_l16;
    gm_tdlro53ljvkl0 gm_l17;
    gm_tdlro53ljvkl0 gm_l18;
    gm_t57euh612ligr gm_l19;
    gm_thf8as07kj3uj gm_l20;
    gm_tdlro53ljvkl0 gm_l21;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)2ULL));
            if (!t14) {
                goto gm_lb2;
            }
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 16));
            gm_l4 = t15;
            uint8_t t16 = gm_l4;
            if (t16) {
                GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 40, 0);
                ((uint8_t *)&gm_l17)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l17 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
            } else {
                GM_ST(uint8_t, (uint8_t *)&gm_l17 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l17 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l17 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l17 + 40, 0);
                ((uint8_t *)&gm_l17)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l17 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            }
            memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l17), 48);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
            if (!t18) {
                goto gm_lb3;
            }
            unsigned __int128 t19 = GM_LD(unsigned __int128, (((uint8_t *)&F.l2) + 16));
            gm_l5 = t19;
            void * t20 = gm_l0;
            gm_t88rcucg1b7uk t21 = gm_l3;
            uint32_t t22 = gm_f_bit_width_0fd5f52((void *)NULL, cx, NULL, t20, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t22;
            uint32_t t23 = gm_l6;
            uint8_t t24 = (t23 >= ((uint32_t)128ULL));
            if (t24) {
                unsigned __int128 t25 = gm_l5;
                GM_ST(uint8_t, (uint8_t *)&gm_l18 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l18 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l18 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l18 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l18 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l18 + 40, 0);
                ((uint8_t *)&gm_l18)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l18 + 16), t25);
            } else {
                unsigned __int128 t26 = gm_l5;
                uint32_t t27 = gm_l6;
                unsigned __int128 t28 = (unsigned __int128)t27;
                unsigned __int128 n29 = (unsigned __int128)t28;
                if (n29 >= 128) gm_trap_shift((uint64_t)n29, "u128", gm_src8sgunk80orlb, 174, 43);
                unsigned __int128 r30 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n29);
                bool o31 = (unsigned __int128)(r30 >> (int)n29) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                if (o31) gm_trap("integer overflow in `<<`", gm_src8sgunk80orlb, 174, 43);
                unsigned __int128 t32 = r30;
                unsigned __int128 x35 = t32;
                unsigned __int128 r33 = (unsigned __int128)(x35 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o34 = r33 > x35;
                if (o34) gm_trap("integer overflow in `-`", gm_src8sgunk80orlb, 174, 42);
                unsigned __int128 t36 = r33;
                unsigned __int128 t37 = (unsigned __int128)(t26 & t36);
                GM_ST(uint8_t, (uint8_t *)&gm_l18 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l18 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l18 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l18 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l18 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l18 + 40, 0);
                ((uint8_t *)&gm_l18)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l18 + 16), t37);
            }
            memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l18), 48);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)10ULL));
            if (!t39) {
                goto gm_lb4;
            }
            uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
            gm_l7 = t40;
            {
                void * t41 = gm_l0;
                gm_t88rcucg1b7uk t42 = gm_l3;
                gm_f_union_def_h8mvf4t((void *)&gm_l19, t41, GM_CONV(gm_csguankko4lmhd, t42));
            }
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l19))[24] != 0);
            if (t43) {
                memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l19), 24);
            } else {
                void * t44 = gm_l0;
                gm_tl874t2atnlh3 t45 = gm_l1;
                gm_b16_8 t46;
                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_sfali8nl85hc9));
                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(24));
                gm_t76123gfet73g t47;
                gm_f_unsupported_70vvk1e((void *)&t47, (void *)NULL, cx, NULL, t44, t45, t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out) + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out) + 16), t47);
                goto gm_fdone;
            }
            {
                void * t48 = gm_l0;
                gm_tl874t2atnlh3 t49 = gm_l1;
                void * t50 = GM_LD(void *, (((uint8_t *)&gm_l8) + 8));
                uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)&gm_l8) + 8) + 8));
                uint32_t t52 = gm_l7;
                uint64_t t53 = (uint64_t)t52;
                uint64_t t54 = gm_f_us_cuv01fp(t53);
                if ((uintptr_t)t54 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t54, t51, gm_src8sgunk80orlb, 178, 48);
                unsigned __int128 t55 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((((uint8_t *)t50) + (uintptr_t)t54 * 72) + 24)));
                gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
                gm_t6evimt84lndq t57;
                GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t57 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t57 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t57 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)0ULL));
                GM_ST(unsigned __int128, ((uint8_t *)&t57 + 16), t55);
                gm_f_const_bits_1of8c6t((void *)&gm_l16, (void *)NULL, cx, NULL, t48, t49, &t57, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)3ULL));
            if (!t59) {
                goto gm_lb5;
            }
            void * t60 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
            gm_l9 = t60;
            gm_l10 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            void * t61 = gm_l9;
            gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)t61));
            gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
            gm_l11 = t63;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t64 = gm_l12;
                    uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t66 = (t64 < t65);
                    if (!t66) {
                        goto gm_lb6;
                    }
                    {
                        {
                            uint64_t t67 = gm_l12;
                            void * t68 = GM_LD(void *, ((uint8_t *)&gm_l11));
                            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                            uint64_t t70 = gm_l12;
                            gm_t6evimt84lndq t71 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t68) + (uintptr_t)t70 * 48));
                            GM_ST(uint64_t, (uint8_t *)&gm_l20 + 8, 0);
                            GM_ST(uint64_t, ((uint8_t *)&gm_l20 + 0), t67);
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l20 + 16), t71);
                        }
                        {
                            {
                                uint64_t t72 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
                                gm_l13 = t72;
                                {
                                    memmove(((uint8_t *)&F.l14), (((uint8_t *)&gm_l20) + 16), 48);
                                }
                                void * t73 = gm_l0;
                                gm_t88rcucg1b7uk t74 = gm_l3;
                                uint64_t t75 = gm_l13;
                                if (!((uint64_t)(t75) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src8sgunk80orlb, 183, 35);
                                uint32_t t76 = (uint32_t)t75;
                                gm_tplpbqf3duvn3 t77 = gm_f_bits_field_vqua3kd((void *)NULL, cx, NULL, t73, t74, t76);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l15 = t77;
                                {
                                    unsigned __int128 t78 = gm_l10;
                                    void * t79 = gm_l0;
                                    gm_tl874t2atnlh3 t80 = gm_l1;
                                    gm_t88rcucg1b7uk t81 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l15) + 4));
                                    gm_t6evimt84lndq t82 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l14));
                                    gm_f_const_bits_1of8c6t((void *)&gm_l21, (void *)NULL, cx, NULL, t79, t80, &t82, t81);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t83 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                                    if (t83) {
                                    } else {
                                        gm_t76123gfet73g t84 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l21) + 16));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out) + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out) + 40, 0);
                                        ((uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out))[0] = 1;
                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tdlro53ljvkl0 *)gm_out) + 16), t84);
                                        goto gm_fdone;
                                    }
                                    unsigned __int128 t85 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l21) + 16));
                                    uint32_t t86 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
                                    unsigned __int128 t87 = (unsigned __int128)t86;
                                    unsigned __int128 n88 = (unsigned __int128)t87;
                                    if (n88 >= 128) gm_trap_shift((uint64_t)n88, "u128", gm_src8sgunk80orlb, 184, 20);
                                    unsigned __int128 r89 = (unsigned __int128)((unsigned __int128)t85 << (int)n88);
                                    bool o90 = (unsigned __int128)(r89 >> (int)n88) != t85;
                                    if (o90) gm_trap("integer overflow in `<<`", gm_src8sgunk80orlb, 184, 20);
                                    unsigned __int128 t91 = r89;
                                    unsigned __int128 t92 = (unsigned __int128)(t78 | t91);
                                    gm_l10 = t92;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 182, 9);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t93 = gm_l12;
                    uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t94;
                }
            }
gm_lb6:;
            unsigned __int128 t95 = gm_l10;
            GM_ST(uint8_t, (uint8_t *)&gm_l16 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l16 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l16 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l16 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l16 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l16 + 40, 0);
            ((uint8_t *)&gm_l16)[0] = 0;
            GM_ST(unsigned __int128, ((uint8_t *)&gm_l16 + 16), t95);
            goto gm_lb1;
        }
gm_lb5:;
        {
            {
                void * t96 = gm_l0;
                gm_tl874t2atnlh3 t97 = gm_l1;
                gm_b16_8 t98;
                GM_ST(void *, (uint8_t *)&t98, (void *)(gm_sfali8nl85hc9));
                GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(24));
                gm_t76123gfet73g t99;
                gm_f_unsupported_70vvk1e((void *)&t99, (void *)NULL, cx, NULL, t96, t97, t98);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l16 + 40, 0);
                ((uint8_t *)&gm_l16)[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l16 + 16), t99);
            }
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 170, 97);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l16), 48);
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
__attribute__((aligned(4))) void gm_f_global_addr_9an4270(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2) {
    struct gm_fr_global_addr_9an4270 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    uint64_t gm_l2; /* decl */
    uint64_t gm_l3; /* i */
    gm_tn68el8d14vku gm_l5; /* key */
    uint64_t gm_l6; /* a */
    uint64_t gm_l7; /* al */
    uint64_t gm_l8; /* addr */
    void * gm_l9; /* cell */
    void * gm_l10; /* cell */
    gm_b16_8 gm_l11; /* b */
    GM_STACK_CHECK(&F, 1516u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l12;
    uint32_t gm_l13;
    gm_tf5srh4mp4b3i gm_l14;
    uint8_t gm_l15;
    uint64_t gm_l16;
    gm_t833u93mr4iob gm_l17;
    gm_t833u93mr4iob gm_l18;
    gm_tcfa6l7reoosn gm_l19;
    gm_t833u93mr4iob gm_l20;
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    uint64_t t15 = gm_l2;
    gm_tf5srh4mp4b3i t16 = gm_f_global_index_q3mtqph(t14, t15);
    gm_l12 = t16;
    uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
    if (t17) {
        uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
        gm_l3 = t18;
    } else {
        void * t19 = gm_l0;
        gm_tl874t2atnlh3 t20 = gm_l1;
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sct0vr0h329vl));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(42));
        gm_t76123gfet73g t22;
        gm_f_trap_qh84l9d((void *)&t22, (void *)NULL, cx, NULL, t19, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t22);
        goto gm_fdone;
    }
    {
        void * t23 = gm_l0;
        void * t24 = GM_LD(void *, (((uint8_t *)t23) + 8));
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 1752));
        uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 1752) + 8));
        uint64_t t27 = gm_l3;
        if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_src8sgunk80orlb, 31, 11);
        memmove(((uint8_t *)&F.l4), (((uint8_t *)t25) + (uintptr_t)t27 * 104), 104);
    }
    uint64_t t28 = gm_l3;
    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 48));
    if (t29) {
        void * t30 = gm_l0;
        uint32_t t31 = GM_LD(uint32_t, ((((uint8_t *)t30) + 1680) + 40));
        gm_l13 = t31;
    } else {
        gm_l13 = ((uint32_t)0ULL);
    }
    uint32_t t32 = gm_l13;
    gm_tn68el8d14vku t33;
    GM_ST(uint32_t, (uint8_t *)&t33 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t33 + 0), t28);
    GM_ST(uint32_t, ((uint8_t *)&t33 + 8), t32);
    gm_l5 = t33;
    uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 48));
    if (t34) {
        {
            {
                void * t35 = gm_l0;
                void * t36 = (void *)(((uint8_t *)t35) + 920);
                gm_tn68el8d14vku t37 = gm_l5;
                gm_tf5srh4mp4b3i t38 = gm_f_get_ftjmcbc(t36, t37);
                gm_l14 = t38;
                uint8_t t39 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
                if (!t39) {
                    goto gm_lb2;
                }
                uint64_t t40 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                gm_l6 = t40;
                uint64_t t41 = gm_l6;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
                ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
                GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t41);
                goto gm_fdone;
            }
gm_lb2:;
        }
gm_lb1:;
    } else {
        void * t42 = gm_l0;
        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 880));
        uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 880) + 8));
        uint64_t t45 = gm_l3;
        if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_src8sgunk80orlb, 36, 15);
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t43) + (uintptr_t)t45 * 8));
        uint8_t t47 = (!(t46 == ((uint64_t)0ULL)));
        if (t47) {
            void * t48 = gm_l0;
            void * t49 = GM_LD(void *, (((uint8_t *)t48) + 880));
            uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)t48) + 880) + 8));
            uint64_t t51 = gm_l3;
            if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_src8sgunk80orlb, 37, 16);
            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)t49) + (uintptr_t)t51 * 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
            GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t52);
            goto gm_fdone;
        }
    }
    {
        {
            uint8_t t53 = (uint8_t)(((((uint8_t *)&F.l4) + 56))[16] != 0);
            if (t53) {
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
        gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 39, 8);
    }
gm_lb3:;
    uint8_t t54 = gm_l15;
    if (t54) {
        void * t55 = gm_l0;
        gm_tl874t2atnlh3 t56 = gm_l1;
        gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 8));
        gm_tnpifv20irnph t58;
        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t57);
        gm_b16_8 t59 = gm_f_format_3tqcmdm((void *)NULL, cx, NULL, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&t59));
        gm_t76123gfet73g t61;
        gm_f_unsupported_70vvk1e((void *)&t61, (void *)NULL, cx, NULL, t55, t56, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t61);
        goto gm_fdone;
    }
    void * t62 = gm_l0;
    gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 24));
    uint64_t t64 = gm_f_align_15fjgq1((void *)NULL, cx, NULL, t62, t63);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t65 = (uint8_t)(((((uint8_t *)&F.l4) + 80))[8] != 0);
    if (t65) {
        uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 80));
        gm_l16 = t66;
    } else {
        gm_l16 = ((uint64_t)1ULL);
    }
    uint64_t t67 = gm_l16;
    uint64_t t68 = (t64 > t67 ? t64 : t67);
    gm_l7 = t68;
    gm_l8 = ((uint64_t)0ULL);
    {
        {
            uint8_t t70 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l4) + 96)) != 0);
            if (!t70) {
                goto gm_lb7;
            }
            void * t71 = GM_LD(void *, (((uint8_t *)&F.l4) + 96));
            gm_l9 = t71;
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 48));
            uint8_t t73 = (uint8_t)!t72;
            if (!t73) {
                goto gm_lb7;
            }
            void * t74 = gm_l0;
            gm_tl874t2atnlh3 t75 = gm_l1;
            void * t76 = gm_l9;
            gm_t88rcucg1b7uk t77 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 24));
            uint64_t t78 = gm_l7;
            gm_f_cell_addr_bl2jmen((void *)&gm_l17, (void *)NULL, cx, NULL, t74, t75, t76, t77, t78, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_ll69;
            }
            uint8_t t79 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
            if (t79) {
            } else {
                gm_t76123gfet73g t80 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l17) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t80);
                goto gm_fdone;
            }
            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            gm_l8 = t81;
            goto gm_lb6;
        }
gm_lb7:;
        {
            {
                uint8_t t84 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l4) + 96)) != 0);
                if (!t84) {
                    goto gm_lb9;
                }
                void * t85 = GM_LD(void *, (((uint8_t *)&F.l4) + 96));
                gm_l10 = t85;
                {
                    {
                        void * t87 = gm_l0;
                        gm_tl874t2atnlh3 t88 = gm_l1;
                        void * t89 = gm_l0;
                        gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 24));
                        uint64_t t91 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t89, t90);
                        if (gm_unw.kind) {
                            goto gm_ll83;
                        }
                        uint64_t t92 = gm_l7;
                        gm_t9qkh0rsooc8d t93;
                        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)5ULL));
                        gm_f_alloc_mem_0vu6kcs((void *)&gm_l18, (void *)NULL, cx, NULL, t87, t88, t91, t92, t93, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_ll83;
                        }
                    }
                    uint8_t t94 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                    if (t94) {
                    } else {
                        gm_t76123gfet73g t95 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l18) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t95);
                        goto gm_fdone;
                    }
                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    gm_l8 = t96;
                    {
                        void * t97 = gm_l0;
                        gm_t88rcucg1b7uk t98 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 24));
                        uint64_t t99 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t97, t98);
                        if (gm_unw.kind) {
                            goto gm_ll83;
                        }
                        uint64_t t100 = gm_f_us_cuv01fp(t99);
                        gm_b16_8 t101 = gm_f_make_fill_jpvm0kc((void *)NULL, cx, NULL, t100, ((uint8_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_koedfqu36hd)));
                        if (gm_unw.kind) {
                            goto gm_ll83;
                        }
                        gm_l11 = t101;
                    }
                    {
                        void * t102 = gm_l0;
                        gm_tl874t2atnlh3 t103 = gm_l1;
                        void * t104 = gm_l10;
                        gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 24));
                        gm_b16_8 t106 = gm_l11;
                        gm_t6evimt84lndq t107 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t104));
                        gm_f_value_bytes_l7s126n((void *)&gm_l19, (void *)NULL, cx, NULL, t102, t103, &t107, t105, t106, ((uint64_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_ld86_1;
                        }
                    }
                    uint8_t t108 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                    if (t108) {
                    } else {
                        gm_t76123gfet73g t109 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l19) + 8));
                        GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t109);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld86_1;
                    }
                    {
                        void * t110 = gm_l0;
                        void * t111 = (void *)(((uint8_t *)t110) + 112);
                        uint64_t t112 = gm_l8;
                        gm_b16_8 t113 = gm_l11;
                        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&t113));
                        gm_tgfdnufetdnfc t115;
                        gm_f_init_9fuf99v((void *)&t115, t111, t112, t114);
                    }
                }
                {
                    {
                        gm_t2cmv53p8kr8d t118 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lt116;
                        }
                        gm_t2cmv53p8kr8d t119 = t118;
                        gm_node wn120 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t119, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
                        gm_b16_8 t123 = gm_l11;
                        gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                        gm_b0_1 t125 = gm_f_free_rkuh2rm_sb9n84p((void *)NULL, (&wn120), NULL, t124, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjqpf95jhcm)));
                    }
gm_lb117:;
we121:;
                    goto gm_ls126;
gm_lt116:;
                    gm_trap("an exit left a deferred statement (§8.8)", gm_src8sgunk80orlb, 48, 15);
gm_ls126:;
                }
                goto gm_ls127;
gm_ld86_1:;
                {
                    gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                    {
                        gm_t2cmv53p8kr8d t130 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lt128;
                        }
                        gm_t2cmv53p8kr8d t131 = t130;
                        gm_node wn132 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t131, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
                        gm_b16_8 t135 = gm_l11;
                        gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&t135));
                        gm_b0_1 t137 = gm_f_free_rkuh2rm_sb9n84p((void *)NULL, (&wn132), NULL, t136, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjqpf95jhcm)));
                    }
gm_lb129:;
we133:;
                    goto gm_ls138;
gm_lt128:;
                    gm_trap("an exit left a deferred statement (§8.8)", gm_src8sgunk80orlb, 48, 15);
gm_ls138:;
                    gm_unw = gm_saved;
                }
                goto gm_ll83;
gm_ls127:;
gm_lb10:;
                goto gm_lb8;
            }
            goto gm_ls139;
gm_ll83:;
            if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741832) {
            gm_unw.kind = GM_NONE; goto gm_lb9; }
            goto gm_ll82;
gm_ls139:;
gm_lb9:;
            void * t140 = gm_l0;
            gm_tl874t2atnlh3 t141 = gm_l1;
            void * t142 = gm_l0;
            gm_t88rcucg1b7uk t143 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 24));
            uint64_t t144 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t142, t143);
            if (gm_unw.kind) {
                goto gm_ll82;
            }
            uint64_t t145 = gm_l7;
            gm_t9qkh0rsooc8d t146;
            GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)5ULL));
            gm_f_alloc_mem_0vu6kcs((void *)&gm_l20, (void *)NULL, cx, NULL, t140, t141, t144, t145, t146, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_ll82;
            }
            uint8_t t147 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
            if (t147) {
            } else {
                gm_t76123gfet73g t148 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l20) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t148);
                goto gm_fdone;
            }
            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
            gm_l8 = t149;
        }
        goto gm_ls150;
gm_ll82:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741831) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        goto gm_ll69;
gm_ls150:;
gm_lb8:;
    }
    goto gm_ls151;
gm_ll69:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741829) {
    gm_unw.kind = GM_NONE; goto gm_lb6; }
    goto gm_lad;
gm_ls151:;
gm_lb6:;
    uint8_t t152 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 48));
    if (t152) {
        void * t153 = gm_l0;
        void * t154 = (void *)(((uint8_t *)t153) + 920);
        gm_tn68el8d14vku t155 = gm_l5;
        uint64_t t156 = gm_l8;
        gm_b0_1 t157 = gm_f_put_f99phma((void *)NULL, cx, NULL, t154, t155, t156);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t158 = gm_l0;
        void * t159 = GM_LD(void *, (((uint8_t *)t158) + 880));
        uint64_t t160 = GM_LD(uint64_t, ((((uint8_t *)t158) + 880) + 8));
        uint64_t t161 = gm_l3;
        if ((uintptr_t)t161 >= (uintptr_t)(t160)) gm_trap_index((uintptr_t)t161, t160, gm_src8sgunk80orlb, 54, 67);
        uint64_t t162 = gm_l8;
        GM_ST(uint64_t, (((uint8_t *)t159) + (uintptr_t)t161 * 8), t162);
    }
    {
        uint64_t t163 = gm_l8;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t163);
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
__attribute__((aligned(4))) void gm_f_place_addr_m751en7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_place_addr_m751en7 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_tkaapcii86udk gm_l2; /* pl */
    gm_t88rcucg1b7uk gm_l3; /* pointee */
    gm_t88rcucg1b7uk gm_l4; /* root */
    gm_tlcm4lvu3g1a8 gm_l5; /* known */
    void * gm_l6; /* a */
    uint64_t gm_l7; /* base */
    uint64_t gm_l8; /* addend */
    gm_t88rcucg1b7uk gm_l9; /* cur */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    uint64_t gm_l13; /* len */
    gm_t88rcucg1b7uk gm_l14; /* elem */
    gm_b16_8 gm_l15; /* elems */
    uint32_t gm_l16; /* id */
    GM_STACK_CHECK(&F, 1254u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_tb7u19loo3j87 gm_l18;
    gm_t833u93mr4iob gm_l19;
    gm_tlehlk3mrhb8h gm_l20;
    gm_b16_8 gm_l21;
    gm_b16_8 gm_l22;
    gm_t88rcucg1b7uk t18 = gm_l3;
    gm_l4 = t18;
    {
        {
            void * t19 = gm_l0;
            void * t20 = (void *)(((uint8_t *)t19) + 816);
            void * t21 = GM_LD(void *, ((uint8_t *)a2));
            uint64_t t22 = (uintptr_t)t21;
            gm_f_get_srnes22((void *)&gm_l18, t20, t22);
            uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
            if (!t23) {
                goto gm_lb2;
            }
            gm_tlcm4lvu3g1a8 t24 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l18));
            gm_l5 = t24;
            gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
            gm_l4 = t25;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
                uint8_t t27 = ((t26 == ((uint64_t)1ULL)));
                if (!t27) {
                    goto gm_lb4;
                }
                void * t28 = GM_LD(void *, ((uint8_t *)a2));
                uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t28) + 0));
                uint8_t t30 = (uint8_t)(t29 == ((uint8_t)3ULL));
                if (!t30) {
                    goto gm_lb4;
                }
                void * t31 = GM_LD(void *, (((uint8_t *)t28) + 16));
                gm_l6 = t31;
                void * t32 = gm_l0;
                void * t33 = GM_LD(void *, (((uint8_t *)t32) + 8));
                void * t34 = (void *)(((uint8_t *)t33) + 8);
                void * t35 = gm_l6;
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)t35) + 8));
                uint64_t t37 = (uint64_t)t36;
                gm_t88rcucg1b7uk t38 = gm_l3;
                gm_t88rcucg1b7uk t39 = gm_f_array_th8sdi3((void *)NULL, cx, NULL, t34, t37, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t39;
                goto gm_lb3;
            }
gm_lb4:;
            uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
            uint8_t t41 = (t40 > ((uint64_t)0ULL));
            if (t41) {
                void * t42 = gm_l0;
                gm_tl874t2atnlh3 t43 = gm_l1;
                gm_b16_8 t44;
                GM_ST(void *, (uint8_t *)&t44, (void *)(gm_sqrl3kgomorsv));
                GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(38));
                gm_t76123gfet73g t45;
                gm_f_unsupported_70vvk1e((void *)&t45, (void *)NULL, cx, NULL, t42, t43, t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t45);
                goto gm_fdone;
            }
        }
gm_lb3:;
    }
gm_lb1:;
    {
        void * t46 = gm_l0;
        gm_tl874t2atnlh3 t47 = gm_l1;
        void * t48 = GM_LD(void *, ((uint8_t *)a2));
        gm_t88rcucg1b7uk t49 = gm_l4;
        void * t50 = gm_l0;
        gm_t88rcucg1b7uk t51 = gm_l4;
        uint64_t t52 = gm_f_align_15fjgq1((void *)NULL, cx, NULL, t50, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t53 = GM_LD(void *, ((uint8_t *)a2));
        uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t53) + 48));
        uint8_t t55 = (uint8_t)!t54;
        gm_f_cell_addr_bl2jmen((void *)&gm_l19, (void *)NULL, cx, NULL, t46, t47, t48, t49, t52, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t56 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
    if (t56) {
    } else {
        gm_t76123gfet73g t57 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l19) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t57);
        goto gm_fdone;
    }
    uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
    gm_l7 = t58;
    gm_l8 = ((uint64_t)0ULL);
    gm_t88rcucg1b7uk t59 = gm_l4;
    gm_l9 = t59;
    gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)a2) + 8));
    gm_l10 = t60;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t61 = gm_l11;
            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t63 = (t61 < t62);
            if (!t63) {
                goto gm_lb5;
            }
            {
                void * t64 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t66 = gm_l11;
                {
                    {
                        uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)t64) + (uintptr_t)t66 * 8));
                        gm_l12 = t67;
                        void * t68 = gm_l0;
                        gm_t88rcucg1b7uk t69 = gm_l9;
                        gm_f_kind_htv6093((void *)&gm_l20, t68, GM_CONV(gm_csguankko4lmhd, t69));
                        {
                            {
                                uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                uint8_t t71 = (uint8_t)(t70 == ((uint8_t)11ULL));
                                if (!t71) {
                                    goto gm_lb11;
                                }
                                uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                gm_l13 = t72;
                                gm_t88rcucg1b7uk t73 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l20) + 8) + 8));
                                gm_l14 = t73;
                                uint64_t t74 = gm_l8;
                                uint64_t t75 = gm_l12;
                                void * t76 = gm_l0;
                                gm_t88rcucg1b7uk t77 = gm_l14;
                                uint64_t t78 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t76, t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t r79; bool o80 = __builtin_mul_overflow(t75, t78, &r79);
                                if (o80) gm_trap("integer overflow in `*`", gm_src8sgunk80orlb, 151, 27);
                                uint64_t t81 = r79;
                                uint64_t r82; bool o83 = __builtin_add_overflow(t74, t81, &r82);
                                if (o83) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 151, 17);
                                uint64_t t84 = r82;
                                gm_l8 = t84;
                                uint64_t t85 = gm_l12;
                                uint64_t t86 = gm_l13;
                                uint8_t t87 = (t85 < t86);
                                if (t87) {
                                    gm_t88rcucg1b7uk t88 = gm_l14;
                                    gm_l9 = t88;
                                }
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                uint8_t t90 = (uint8_t)(t89 == ((uint8_t)12ULL));
                                if (!t90) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t91 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 8));
                                gm_l15 = t91;
                                uint64_t t92 = gm_l8;
                                void * t93 = gm_l0;
                                gm_t88rcucg1b7uk t94 = gm_l9;
                                gm_b16_8 t95 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t93, t94);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l21 = t95;
                                void * t96 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                uint64_t t98 = gm_l12;
                                uint64_t t99 = gm_f_us_cuv01fp(t98);
                                if ((uintptr_t)t99 >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)t99, t97, gm_src8sgunk80orlb, 155, 27);
                                uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)t96) + (uintptr_t)t99 * 8));
                                uint64_t r101; bool o102 = __builtin_add_overflow(t92, t100, &r101);
                                if (o102) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 155, 17);
                                uint64_t t103 = r101;
                                gm_l8 = t103;
                                void * t104 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t106 = gm_l12;
                                uint64_t t107 = gm_f_us_cuv01fp(t106);
                                if ((uintptr_t)t107 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t107, t105, gm_src8sgunk80orlb, 156, 23);
                                gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t104) + (uintptr_t)t107 * 4));
                                gm_l9 = t108;
                                goto gm_lb10;
                            }
gm_lb12:;
                            {
                                uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                uint8_t t110 = (uint8_t)(t109 == ((uint8_t)17ULL));
                                if (!t110) {
                                    goto gm_lb13;
                                }
                                uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)&gm_l20) + 8));
                                gm_l16 = t111;
                                {
                                    {
                                        void * t112 = gm_l0;
                                        void * t113 = GM_LD(void *, (((uint8_t *)t112) + 8));
                                        void * t114 = GM_LD(void *, (((uint8_t *)t113) + 1200));
                                        uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t113) + 1200) + 8));
                                        uint32_t t116 = gm_l16;
                                        uint64_t t117 = (uint64_t)t116;
                                        uint64_t t118 = gm_f_us_cuv01fp(t117);
                                        if ((uintptr_t)t118 >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)t118, t115, gm_src8sgunk80orlb, 159, 31);
                                        uint8_t t119 = GM_LD(uint8_t, (((((uint8_t *)t114) + (uintptr_t)t118 * 208) + 24) + 0));
                                        uint8_t t120 = (uint8_t)(t119 == ((uint8_t)0ULL));
                                        if (!t120) {
                                            goto gm_lb15;
                                        }
                                        memmove(((uint8_t *)&F.l17), (((((uint8_t *)t114) + (uintptr_t)t118 * 208) + 24) + 8), 48);
                                        uint64_t t121 = gm_l8;
                                        void * t122 = gm_l0;
                                        gm_t88rcucg1b7uk t123 = gm_l9;
                                        gm_b16_8 t124 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t122, t123);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l22 = t124;
                                        void * t125 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                        uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                        uint64_t t127 = gm_l12;
                                        uint64_t t128 = gm_f_us_cuv01fp(t127);
                                        if ((uintptr_t)t128 >= (uintptr_t)(t126)) gm_trap_index((uintptr_t)t128, t126, gm_src8sgunk80orlb, 160, 27);
                                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t125) + (uintptr_t)t128 * 8));
                                        uint64_t r130; bool o131 = __builtin_add_overflow(t121, t129, &r130);
                                        if (o131) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 160, 17);
                                        uint64_t t132 = r130;
                                        gm_l8 = t132;
                                        void * t133 = GM_LD(void *, ((uint8_t *)&F.l17));
                                        uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                                        uint64_t t135 = gm_l12;
                                        uint64_t t136 = gm_f_us_cuv01fp(t135);
                                        if ((uintptr_t)t136 >= (uintptr_t)(t134)) gm_trap_index((uintptr_t)t136, t134, gm_src8sgunk80orlb, 161, 23);
                                        gm_t88rcucg1b7uk t137 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t133) + (uintptr_t)t136 * 40) + 16));
                                        gm_l9 = t137;
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    {
                                        void * t138 = gm_l0;
                                        gm_tl874t2atnlh3 t139 = gm_l1;
                                        gm_b16_8 t140;
                                        GM_ST(void *, (uint8_t *)&t140, (void *)(gm_sqrl3kgomorsv));
                                        GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(38));
                                        gm_t76123gfet73g t141;
                                        gm_f_unsupported_70vvk1e((void *)&t141, (void *)NULL, cx, NULL, t138, t139, t140);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t141);
                                        goto gm_fdone;
                                    }
                                }
gm_lb14:;
                                goto gm_lb10;
                            }
gm_lb13:;
                            {
                                void * t142 = gm_l0;
                                gm_tl874t2atnlh3 t143 = gm_l1;
                                gm_b16_8 t144;
                                GM_ST(void *, (uint8_t *)&t144, (void *)(gm_sqrl3kgomorsv));
                                GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(38));
                                gm_t76123gfet73g t145;
                                gm_f_unsupported_70vvk1e((void *)&t145, (void *)NULL, cx, NULL, t142, t143, t144);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t145);
                                goto gm_fdone;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 149, 9);
                        }
gm_lb10:;
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 148, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t146 = gm_l11;
            uint64_t t147 = (uint64_t)((uint64_t)t146 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t147;
        }
    }
gm_lb5:;
    {
        uint64_t t148 = gm_l7;
        uint64_t t149 = gm_l8;
        uint64_t r150; bool o151 = __builtin_add_overflow(t148, t149, &r150);
        if (o151) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 166, 5);
        uint64_t t152 = r150;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t152);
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
__attribute__((aligned(4))) void gm_f_value_bytes_l7s126n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, uint64_t a5) {
    struct gm_fr_value_bytes_l7s126n F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* out */
    uint64_t gm_l5; /* off */
    uint64_t gm_l6; /* o */
    unsigned __int128 gm_l7; /* bits */
    double gm_l8; /* x */
    uint8_t gm_l9; /* b */
    void * gm_l10; /* x */
    gm_t88rcucg1b7uk gm_l11; /* inner */
    void * gm_l12; /* x */
    void * gm_l13; /* x */
    gm_b16_8 gm_l14; /* offs */
    uint32_t gm_l15; /* index */
    void * gm_l16; /* payload */
    gm_tcmkompbl09il gm_l17; /* u */
    uint64_t gm_l19; /* n */
    void * gm_l20; /* x */
    gm_t88rcucg1b7uk gm_l21; /* pt */
    void * gm_l22; /* a */
    gm_t88rcucg1b7uk gm_l23; /* elem */
    uint64_t gm_l24; /* esz */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* k */
    gm_b16_8 gm_l29; /* elems */
    gm_b16_8 gm_l30; /* offs */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* k */
    uint32_t gm_l35; /* id */
    gm_t88rcucg1b7uk gm_l37; /* u */
    unsigned __int128 gm_l38; /* raw */
    gm_b16_8 gm_l39; /* offs */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* k */
    gm_tkaapcii86udk gm_l44; /* pl */
    gm_t88rcucg1b7uk gm_l45; /* p */
    gm_t88rcucg1b7uk gm_l46; /* p */
    gm_t88rcucg1b7uk gm_l47; /* inner */
    gm_t88rcucg1b7uk gm_l48; /* p */
    gm_t88rcucg1b7uk gm_l49; /* p */
    gm_t88rcucg1b7uk gm_l50; /* pointee */
    gm_tkaapcii86udk gm_l51; /* start */
    uint64_t gm_l52; /* len */
    gm_t88rcucg1b7uk gm_l53; /* elem */
    uint64_t gm_l54; /* p */
    uint64_t gm_l55; /* addr */
    uint32_t gm_l56; /* f */
    GM_STACK_CHECK(&F, 5380u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tcfa6l7reoosn gm_l57;
    uint8_t gm_l58;
    gm_tcfa6l7reoosn gm_l59;
    gm_b16_8 gm_l60;
    gm_tgglga8ro3isc gm_l61;
    gm_b16_8 gm_l62;
    gm_tcfa6l7reoosn gm_l63;
    gm_tgglga8ro3isc gm_l64;
    gm_tcfa6l7reoosn gm_l65;
    gm_t57euh612ligr gm_l66;
    gm_tcfa6l7reoosn gm_l67;
    gm_tcfa6l7reoosn gm_l68;
    gm_tlehlk3mrhb8h gm_l69;
    gm_thf8as07kj3uj gm_l70;
    gm_tcfa6l7reoosn gm_l71;
    gm_thf8as07kj3uj gm_l72;
    gm_tcfa6l7reoosn gm_l73;
    gm_tcfa6l7reoosn gm_l74;
    gm_tdlro53ljvkl0 gm_l75;
    gm_thf8as07kj3uj gm_l76;
    gm_tcfa6l7reoosn gm_l77;
    gm_tlehlk3mrhb8h gm_l78;
    gm_t88rcucg1b7uk gm_l79;
    gm_tlehlk3mrhb8h gm_l80;
    gm_t833u93mr4iob gm_l81;
    gm_tcfa6l7reoosn gm_l82;
    gm_tlehlk3mrhb8h gm_l83;
    uint8_t gm_l84;
    gm_t833u93mr4iob gm_l85;
    {
        uint64_t t61 = gm_l5;
        uint64_t t62 = gm_f_us_cuv01fp(t61);
        gm_l6 = t62;
        {
            {
                {
                    uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t64 = (uint8_t)(t63 == ((uint8_t)0ULL));
                    if (!t64) {
                        goto gm_lb2;
                    }
                    unsigned __int128 t65 = GM_LD(unsigned __int128, (((uint8_t *)&F.l2) + 16));
                    gm_l7 = t65;
                    void * t66 = gm_l0;
                    void * t67 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t69 = gm_l6;
                    uint64_t t70 = gm_l6;
                    void * t71 = gm_l0;
                    gm_t88rcucg1b7uk t72 = gm_l3;
                    uint64_t t73 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t71, t72);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t74 = gm_f_us_cuv01fp(t73);
                    uint64_t r75; bool o76 = __builtin_add_overflow(t70, t74, &r75);
                    if (o76) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 62, 41);
                    uint64_t t77 = r75;
                    uint64_t t78 = (uintptr_t)t69;
                    uint64_t t79 = (uintptr_t)t77;
                    if (t78 > t79 || t79 > (uintptr_t)t68) gm_trap_slice(t78, t79, t68, gm_src8sgunk80orlb, 62, 34);
                    uint64_t t80 = ((uintptr_t)t77) - (uintptr_t)t69;
                    gm_b16_8 t81;
                    GM_ST(void *, (uint8_t *)&t81, (void *)(((uint8_t *)t67 + (uintptr_t)t69 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(t80));
                    unsigned __int128 t82 = gm_l7;
                    gm_f_put_uint_cddin99(t66, t81, t82);
                    GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 24, 0);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)1ULL));
                    if (!t84) {
                        goto gm_lb3;
                    }
                    double t85 = GM_LD(double, (((uint8_t *)&F.l2) + 16));
                    gm_l8 = t85;
                    void * t86 = gm_l0;
                    gm_t88rcucg1b7uk t87 = gm_l3;
                    double t88 = gm_l8;
                    void * t89 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t91 = gm_l6;
                    uint64_t t92 = gm_l6;
                    void * t93 = gm_l0;
                    gm_t88rcucg1b7uk t94 = gm_l3;
                    uint64_t t95 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t93, t94);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t96 = gm_f_us_cuv01fp(t95);
                    uint64_t r97; bool o98 = __builtin_add_overflow(t92, t96, &r97);
                    if (o98) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 63, 47);
                    uint64_t t99 = r97;
                    uint64_t t100 = (uintptr_t)t91;
                    uint64_t t101 = (uintptr_t)t99;
                    if (t100 > t101 || t101 > (uintptr_t)t90) gm_trap_slice(t100, t101, t90, gm_src8sgunk80orlb, 63, 40);
                    uint64_t t102 = ((uintptr_t)t99) - (uintptr_t)t91;
                    gm_b16_8 t103;
                    GM_ST(void *, (uint8_t *)&t103, (void *)(((uint8_t *)t89 + (uintptr_t)t91 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(t102));
                    gm_f_put_float_fiad72d(t86, GM_CONV(gm_csguankko4lmhd, t87), t88, t103);
                    GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 24, 0);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t105 = (uint8_t)(t104 == ((uint8_t)2ULL));
                    if (!t105) {
                        goto gm_lb4;
                    }
                    uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 16));
                    gm_l9 = t106;
                    void * t107 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t109 = gm_l6;
                    if ((uintptr_t)t109 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t109, t108, gm_src8sgunk80orlb, 64, 23);
                    uint8_t t110 = gm_l9;
                    if (t110) {
                        gm_l58 = ((uint8_t)1ULL);
                    } else {
                        gm_l58 = ((uint8_t)0ULL);
                    }
                    uint8_t t111 = gm_l58;
                    GM_ST(uint8_t, (((uint8_t *)t107) + (uintptr_t)t109 * 1), t111);
                    GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 24, 0);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb4:;
            }
            {
                {
                    uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t113 = (uint8_t)(t112 == ((uint8_t)6ULL));
                    if (!t113) {
                        goto gm_lb5;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 24, 0);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t115 = (uint8_t)(t114 == ((uint8_t)7ULL));
                    if (!t115) {
                        goto gm_lb6;
                    }
                    void * t116 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                    gm_l10 = t116;
                    void * t117 = gm_l0;
                    gm_t88rcucg1b7uk t118 = gm_l3;
                    gm_t88rcucg1b7uk t119 = GM_CONV(gm_t88rcucg1b7uk, gm_f_opt_inner_q4ga84u(t117, GM_CONV(gm_csguankko4lmhd, t118)));
                    gm_l11 = t119;
                    {
                        void * t120 = gm_l0;
                        gm_tl874t2atnlh3 t121 = gm_l1;
                        void * t122 = gm_l10;
                        gm_t88rcucg1b7uk t123 = gm_l11;
                        gm_b16_8 t124 = gm_l4;
                        uint64_t t125 = gm_l5;
                        gm_t6evimt84lndq t126 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t122));
                        gm_f_value_bytes_l7s126n((void *)&gm_l59, (void *)NULL, cx, NULL, t120, t121, &t126, t123, t124, t125);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t127 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
                    if (t127) {
                    } else {
                        gm_t76123gfet73g t128 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l59) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t128);
                        goto gm_fdone;
                    }
                    void * t129 = gm_l0;
                    void * t130 = GM_LD(void *, (((uint8_t *)t129) + 8));
                    gm_t88rcucg1b7uk t131 = gm_l11;
                    uint8_t t132 = gm_f_is_nullable_pointer_nkie06s(t130, GM_CONV(gm_csguankko4lmhd, t131));
                    uint8_t t133 = (uint8_t)!t132;
                    if (t133) {
                        void * t134 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t136 = gm_l5;
                        void * t137 = gm_l0;
                        gm_t88rcucg1b7uk t138 = gm_l3;
                        gm_b16_8 t139 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t137, t138);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l60 = t139;
                        void * t140 = GM_LD(void *, ((uint8_t *)&gm_l60));
                        uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t141, gm_src8sgunk80orlb, 69, 66);
                        uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)t140) + (uintptr_t)((uint64_t)1ULL) * 8));
                        uint64_t r143; bool o144 = __builtin_add_overflow(t136, t142, &r143);
                        if (o144) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 69, 60);
                        uint64_t t145 = r143;
                        uint64_t t146 = gm_f_us_cuv01fp(t145);
                        if ((uintptr_t)t146 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t146, t135, gm_src8sgunk80orlb, 69, 53);
                        GM_ST(uint8_t, (((uint8_t *)t134) + (uintptr_t)t146 * 1), ((uint8_t)1ULL));
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 24, 0);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t148 = (uint8_t)(t147 == ((uint8_t)8ULL));
                    if (!t148) {
                        goto gm_lb7;
                    }
                    void * t149 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                    gm_l12 = t149;
                    {
                        void * t150 = gm_l0;
                        gm_tl874t2atnlh3 t151 = gm_l1;
                        void * t152 = gm_l12;
                        void * t153 = gm_l0;
                        gm_t88rcucg1b7uk t154 = gm_l3;
                        gm_t6evimt84lndq t155 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t152));
                        gm_tgglga8ro3isc t156 = gm_f_res_types_pg7rvck(t153, GM_CONV(gm_csguankko4lmhd, t154));
                        gm_l61 = t156;
                        gm_t88rcucg1b7uk t157 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l61) + 4));
                        gm_b16_8 t158 = gm_l4;
                        uint64_t t159 = gm_l5;
                        void * t160 = gm_l0;
                        gm_t88rcucg1b7uk t161 = gm_l3;
                        gm_b16_8 t162 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t160, t161);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l62 = t162;
                        void * t163 = GM_LD(void *, ((uint8_t *)&gm_l62));
                        uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t164)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t164, gm_src8sgunk80orlb, 71, 77);
                        uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)t163) + (uintptr_t)((uint64_t)1ULL) * 8));
                        uint64_t r166; bool o167 = __builtin_add_overflow(t159, t165, &r166);
                        if (o167) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 71, 71);
                        uint64_t t168 = r166;
                        gm_f_value_bytes_l7s126n((void *)&gm_l63, (void *)NULL, cx, NULL, t150, t151, &t155, t157, t158, t168);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t169 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                    if (t169) {
                    } else {
                        gm_t76123gfet73g t170 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l63) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t170);
                        goto gm_fdone;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 24, 0);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t171 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t172 = (uint8_t)(t171 == ((uint8_t)9ULL));
                    if (!t172) {
                        goto gm_lb8;
                    }
                    void * t173 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                    gm_l13 = t173;
                    void * t174 = gm_l0;
                    gm_t88rcucg1b7uk t175 = gm_l3;
                    gm_b16_8 t176 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t174, t175);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t176;
                    void * t177 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t179 = gm_l5;
                    void * t180 = GM_LD(void *, ((uint8_t *)&gm_l14));
                    uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t181)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t181, gm_src8sgunk80orlb, 74, 26);
                    uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)t180) + (uintptr_t)((uint64_t)0ULL) * 8));
                    uint64_t r183; bool o184 = __builtin_add_overflow(t179, t182, &r183);
                    if (o184) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 74, 20);
                    uint64_t t185 = r183;
                    uint64_t t186 = gm_f_us_cuv01fp(t185);
                    if ((uintptr_t)t186 >= (uintptr_t)(t178)) gm_trap_index((uintptr_t)t186, t178, gm_src8sgunk80orlb, 74, 13);
                    GM_ST(uint8_t, (((uint8_t *)t177) + (uintptr_t)t186 * 1), ((uint8_t)1ULL));
                    {
                        void * t187 = gm_l0;
                        gm_tl874t2atnlh3 t188 = gm_l1;
                        void * t189 = gm_l13;
                        void * t190 = gm_l0;
                        gm_t88rcucg1b7uk t191 = gm_l3;
                        gm_t6evimt84lndq t192 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t189));
                        gm_tgglga8ro3isc t193 = gm_f_res_types_pg7rvck(t190, GM_CONV(gm_csguankko4lmhd, t191));
                        gm_l64 = t193;
                        gm_t88rcucg1b7uk t194 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l64));
                        gm_b16_8 t195 = gm_l4;
                        uint64_t t196 = gm_l5;
                        void * t197 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t198)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t198, gm_src8sgunk80orlb, 75, 72);
                        uint64_t t199 = GM_LD(uint64_t, (((uint8_t *)t197) + (uintptr_t)((uint64_t)1ULL) * 8));
                        uint64_t r200; bool o201 = __builtin_add_overflow(t196, t199, &r200);
                        if (o201) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 75, 66);
                        uint64_t t202 = r200;
                        gm_f_value_bytes_l7s126n((void *)&gm_l65, (void *)NULL, cx, NULL, t187, t188, &t192, t194, t195, t202);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t203 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                    if (t203) {
                    } else {
                        gm_t76123gfet73g t204 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l65) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t204);
                        goto gm_fdone;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 24, 0);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb8:;
                {
                    uint8_t t205 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t206 = (uint8_t)(t205 == ((uint8_t)10ULL));
                    if (!t206) {
                        goto gm_lb9;
                    }
                    uint32_t t207 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
                    gm_l15 = t207;
                    void * t208 = GM_LD(void *, ((((uint8_t *)&F.l2) + 16) + 8));
                    gm_l16 = t208;
                    {
                        void * t209 = gm_l0;
                        gm_t88rcucg1b7uk t210 = gm_l3;
                        gm_f_union_def_h8mvf4t((void *)&gm_l66, t209, GM_CONV(gm_csguankko4lmhd, t210));
                    }
                    uint8_t t211 = (uint8_t)((((uint8_t *)&gm_l66))[24] != 0);
                    if (t211) {
                        memmove(((uint8_t *)&gm_l17), ((uint8_t *)&gm_l66), 24);
                    } else {
                        void * t212 = gm_l0;
                        gm_tl874t2atnlh3 t213 = gm_l1;
                        gm_b16_8 t214;
                        GM_ST(void *, (uint8_t *)&t214, (void *)(gm_sa6mes8ijqmmk));
                        GM_ST(uintptr_t, (uint8_t *)&t214 + 8, (uintptr_t)(29));
                        gm_t76123gfet73g t215;
                        gm_f_unsupported_70vvk1e((void *)&t215, (void *)NULL, cx, NULL, t212, t213, t214);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t215);
                        goto gm_fdone;
                    }
                    {
                        void * t216 = GM_LD(void *, (((uint8_t *)&gm_l17) + 8));
                        uint64_t t217 = GM_LD(uint64_t, ((((uint8_t *)&gm_l17) + 8) + 8));
                        uint32_t t218 = gm_l15;
                        uint64_t t219 = (uint64_t)t218;
                        uint64_t t220 = gm_f_us_cuv01fp(t219);
                        if ((uintptr_t)t220 >= (uintptr_t)(t217)) gm_trap_index((uintptr_t)t220, t217, gm_src8sgunk80orlb, 79, 19);
                        memmove(((uint8_t *)&F.l18), (((uint8_t *)t216) + (uintptr_t)t220 * 72), 72);
                    }
                    void * t221 = gm_l0;
                    gm_t88rcucg1b7uk t222 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
                    uint64_t t223 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t221, t222);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t224 = gm_f_us_cuv01fp(t223);
                    gm_l19 = t224;
                    {
                        void * t225 = gm_l0;
                        void * t226 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t228 = gm_l6;
                        uint64_t t229 = gm_l6;
                        uint64_t t230 = gm_l19;
                        uint64_t r231; bool o232 = __builtin_add_overflow(t229, t230, &r231);
                        if (o232) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 81, 31);
                        uint64_t t233 = r231;
                        uint64_t t234 = (uintptr_t)t228;
                        uint64_t t235 = (uintptr_t)t233;
                        if (t234 > t235 || t235 > (uintptr_t)t227) gm_trap_slice(t234, t235, t227, gm_src8sgunk80orlb, 81, 24);
                        uint64_t t236 = ((uintptr_t)t233) - (uintptr_t)t228;
                        gm_b16_8 t237;
                        GM_ST(void *, (uint8_t *)&t237, (void *)(((uint8_t *)t226 + (uintptr_t)t228 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(t236));
                        unsigned __int128 t238 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l18) + 24)));
                        gm_f_put_uint_cddin99(t225, t237, t238);
                    }
                    {
                        {
                            uint8_t t239 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
                            if (!t239) {
                                goto gm_lb11;
                            }
                            void * t240 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            gm_l20 = t240;
                            uint8_t t241 = (uint8_t)(((((uint8_t *)&F.l18) + 16))[4] != 0);
                            if (t241) {
                                gm_t88rcucg1b7uk t242 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l18) + 16));
                                gm_l21 = t242;
                            } else {
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                void * t243 = gm_l0;
                                gm_tl874t2atnlh3 t244 = gm_l1;
                                void * t245 = gm_l20;
                                gm_t88rcucg1b7uk t246 = gm_l21;
                                gm_b16_8 t247 = gm_l4;
                                uint64_t t248 = gm_l5;
                                void * t249 = gm_l0;
                                gm_t88rcucg1b7uk t250 = gm_l3;
                                gm_t6evimt84lndq t251 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t245));
                                uint64_t t252 = gm_f_payload_offset_la0c8ft((void *)NULL, cx, NULL, t249, t250);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t r253; bool o254 = __builtin_add_overflow(t248, t252, &r253);
                                if (o254) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 84, 54);
                                uint64_t t255 = r253;
                                gm_f_value_bytes_l7s126n((void *)&gm_l67, (void *)NULL, cx, NULL, t243, t244, &t251, t246, t247, t255);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t256 = (uint8_t)!((((uint8_t *)&gm_l67))[0] != 0);
                            if (t256) {
                            } else {
                                gm_t76123gfet73g t257 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l67) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t257);
                                goto gm_fdone;
                            }
                            goto gm_lb10;
                        }
gm_lb11:;
                    }
gm_lb10:;
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 24, 0);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb9:;
            }
            {
                {
                    {
                        uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                        uint8_t t259 = (uint8_t)(t258 == ((uint8_t)3ULL));
                        if (!t259) {
                            goto gm_lb12;
                        }
                        void * t260 = GM_LD(void *, (((uint8_t *)&F.l2) + 16));
                        gm_l22 = t260;
                        void * t261 = gm_l0;
                        gm_t88rcucg1b7uk t262 = gm_l3;
                        gm_f_kind_htv6093((void *)&gm_l69, t261, GM_CONV(gm_csguankko4lmhd, t262));
                        {
                            {
                                {
                                    uint8_t t263 = GM_LD(uint8_t, (((uint8_t *)&gm_l69) + 0));
                                    uint8_t t264 = (uint8_t)(t263 == ((uint8_t)11ULL));
                                    if (!t264) {
                                        goto gm_lb14;
                                    }
                                    gm_t88rcucg1b7uk t265 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l69) + 8) + 8));
                                    gm_l23 = t265;
                                    void * t266 = gm_l0;
                                    gm_t88rcucg1b7uk t267 = gm_l23;
                                    uint64_t t268 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t266, t267);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l24 = t268;
                                    void * t269 = gm_l22;
                                    gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)t269));
                                    gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                                    gm_l25 = t271;
                                    gm_l26 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t272 = gm_l26;
                                            uint64_t t273 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                            uint8_t t274 = (t272 < t273);
                                            if (!t274) {
                                                goto gm_lb15;
                                            }
                                            {
                                                {
                                                    uint64_t t275 = gm_l26;
                                                    void * t276 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                    uint64_t t277 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                    uint64_t t278 = gm_l26;
                                                    gm_t6evimt84lndq t279 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t276) + (uintptr_t)t278 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l70 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l70 + 0), t275);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l70 + 16), t279);
                                                }
                                                {
                                                    {
                                                        uint64_t t280 = GM_LD(uint64_t, ((uint8_t *)&gm_l70));
                                                        gm_l27 = t280;
                                                        {
                                                            memmove(((uint8_t *)&F.l28), (((uint8_t *)&gm_l70) + 16), 48);
                                                        }
                                                        {
                                                            void * t281 = gm_l0;
                                                            gm_tl874t2atnlh3 t282 = gm_l1;
                                                            gm_t88rcucg1b7uk t283 = gm_l23;
                                                            gm_b16_8 t284 = gm_l4;
                                                            uint64_t t285 = gm_l5;
                                                            uint64_t t286 = gm_l27;
                                                            gm_t6evimt84lndq t287 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l28));
                                                            uint64_t t288 = (uint64_t)t286;
                                                            uint64_t t289 = gm_l24;
                                                            uint64_t r290; bool o291 = __builtin_mul_overflow(t288, t289, &r290);
                                                            if (o291) gm_trap("integer overflow in `*`", gm_src8sgunk80orlb, 90, 94);
                                                            uint64_t t292 = r290;
                                                            uint64_t r293; bool o294 = __builtin_add_overflow(t285, t292, &r293);
                                                            if (o294) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 90, 88);
                                                            uint64_t t295 = r293;
                                                            gm_f_value_bytes_l7s126n((void *)&gm_l71, (void *)NULL, cx, NULL, t281, t282, &t287, t283, t284, t295);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t296 = (uint8_t)!((((uint8_t *)&gm_l71))[0] != 0);
                                                        if (t296) {
                                                        } else {
                                                            gm_t76123gfet73g t297 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l71) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t297);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb18;
                                                    }
gm_lb19:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 90, 17);
                                                }
gm_lb18:;
                                            }
gm_lb17:;
                                            uint64_t t298 = gm_l26;
                                            uint64_t t299 = (uint64_t)((uint64_t)t298 + (uint64_t)((uint64_t)1ULL));
                                            gm_l26 = t299;
                                        }
                                    }
gm_lb15:;
                                    GM_ST(uint8_t, (uint8_t *)&gm_l68 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l68 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l68 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l68 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l68 + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l68 + 24, 0);
                                    ((uint8_t *)&gm_l68)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l68 + 8), GM_ZERO(gm_b0_1));
                                    goto gm_lb13;
                                }
gm_lb14:;
                                {
                                    uint8_t t300 = GM_LD(uint8_t, (((uint8_t *)&gm_l69) + 0));
                                    uint8_t t301 = (uint8_t)(t300 == ((uint8_t)12ULL));
                                    if (!t301) {
                                        goto gm_lb20;
                                    }
                                    gm_b16_8 t302 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l69) + 8));
                                    gm_l29 = t302;
                                    void * t303 = gm_l0;
                                    gm_t88rcucg1b7uk t304 = gm_l3;
                                    gm_b16_8 t305 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t303, t304);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l30 = t305;
                                    void * t306 = gm_l22;
                                    gm_b16_8 t307 = GM_LD(gm_b16_8, ((uint8_t *)t306));
                                    gm_b16_8 t308 = GM_LD(gm_b16_8, ((uint8_t *)&t307));
                                    gm_l31 = t308;
                                    gm_l32 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t309 = gm_l32;
                                            uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                            uint8_t t311 = (t309 < t310);
                                            if (!t311) {
                                                goto gm_lb21;
                                            }
                                            {
                                                {
                                                    uint64_t t312 = gm_l32;
                                                    void * t313 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                                    uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                    uint64_t t315 = gm_l32;
                                                    gm_t6evimt84lndq t316 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t313) + (uintptr_t)t315 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l72 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l72 + 0), t312);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l72 + 16), t316);
                                                }
                                                {
                                                    {
                                                        uint64_t t317 = GM_LD(uint64_t, ((uint8_t *)&gm_l72));
                                                        gm_l33 = t317;
                                                        {
                                                            memmove(((uint8_t *)&F.l34), (((uint8_t *)&gm_l72) + 16), 48);
                                                        }
                                                        {
                                                            void * t318 = gm_l0;
                                                            gm_tl874t2atnlh3 t319 = gm_l1;
                                                            void * t320 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                            uint64_t t321 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                                            uint64_t t322 = gm_l33;
                                                            if ((uintptr_t)t322 >= (uintptr_t)(t321)) gm_trap_index((uintptr_t)t322, t321, gm_src8sgunk80orlb, 94, 77);
                                                            gm_t88rcucg1b7uk t323 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t320) + (uintptr_t)t322 * 4));
                                                            gm_b16_8 t324 = gm_l4;
                                                            uint64_t t325 = gm_l5;
                                                            void * t326 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                                            uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                                            uint64_t t328 = gm_l33;
                                                            if ((uintptr_t)t328 >= (uintptr_t)(t327)) gm_trap_index((uintptr_t)t328, t327, gm_src8sgunk80orlb, 94, 98);
                                                            uint64_t t329 = GM_LD(uint64_t, (((uint8_t *)t326) + (uintptr_t)t328 * 8));
                                                            uint64_t r330; bool o331 = __builtin_add_overflow(t325, t329, &r330);
                                                            if (o331) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 94, 92);
                                                            uint64_t t332 = r330;
                                                            gm_t6evimt84lndq t333 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l34));
                                                            gm_f_value_bytes_l7s126n((void *)&gm_l73, (void *)NULL, cx, NULL, t318, t319, &t333, t323, t324, t332);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t334 = (uint8_t)!((((uint8_t *)&gm_l73))[0] != 0);
                                                        if (t334) {
                                                        } else {
                                                            gm_t76123gfet73g t335 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l73) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t335);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb24;
                                                    }
gm_lb25:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 94, 17);
                                                }
gm_lb24:;
                                            }
gm_lb23:;
                                            uint64_t t336 = gm_l32;
                                            uint64_t t337 = (uint64_t)((uint64_t)t336 + (uint64_t)((uint64_t)1ULL));
                                            gm_l32 = t337;
                                        }
                                    }
gm_lb21:;
                                    GM_ST(uint8_t, (uint8_t *)&gm_l68 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l68 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l68 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l68 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l68 + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l68 + 24, 0);
                                    ((uint8_t *)&gm_l68)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l68 + 8), GM_ZERO(gm_b0_1));
                                    goto gm_lb13;
                                }
gm_lb20:;
                            }
                            {
                                {
                                    uint8_t t338 = GM_LD(uint8_t, (((uint8_t *)&gm_l69) + 0));
                                    uint8_t t339 = (uint8_t)(t338 == ((uint8_t)17ULL));
                                    if (!t339) {
                                        goto gm_lb26;
                                    }
                                    uint32_t t340 = GM_LD(uint32_t, (((uint8_t *)&gm_l69) + 8));
                                    gm_l35 = t340;
                                    void * t341 = gm_l0;
                                    void * t342 = GM_LD(void *, (((uint8_t *)t341) + 8));
                                    void * t343 = GM_LD(void *, (((uint8_t *)t342) + 1200));
                                    uint64_t t344 = GM_LD(uint64_t, ((((uint8_t *)t342) + 1200) + 8));
                                    uint32_t t345 = gm_l35;
                                    uint64_t t346 = (uint64_t)t345;
                                    uint64_t t347 = gm_f_us_cuv01fp(t346);
                                    if ((uintptr_t)t347 >= (uintptr_t)(t344)) gm_trap_index((uintptr_t)t347, t344, gm_src8sgunk80orlb, 96, 34);
                                    {
                                        {
                                            uint8_t t348 = GM_LD(uint8_t, (((((uint8_t *)t343) + (uintptr_t)t347 * 208) + 24) + 0));
                                            uint8_t t349 = (uint8_t)(t348 == ((uint8_t)0ULL));
                                            if (!t349) {
                                                goto gm_lb28;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l36), (((((uint8_t *)t343) + (uintptr_t)t347 * 208) + 24) + 8), 48);
                                            }
                                            {
                                                {
                                                    uint8_t t350 = (uint8_t)(((((uint8_t *)&F.l36) + 40))[4] != 0);
                                                    if (!t350) {
                                                        goto gm_lb30;
                                                    }
                                                    gm_t88rcucg1b7uk t351 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l36) + 40));
                                                    gm_l37 = t351;
                                                    {
                                                        void * t352 = gm_l0;
                                                        gm_tl874t2atnlh3 t353 = gm_l1;
                                                        gm_t88rcucg1b7uk t354 = gm_l3;
                                                        gm_t6evimt84lndq t355 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l2));
                                                        gm_f_const_bits_1of8c6t((void *)&gm_l75, (void *)NULL, cx, NULL, t352, t353, &t355, t354);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t356 = (uint8_t)!((((uint8_t *)&gm_l75))[0] != 0);
                                                    if (t356) {
                                                    } else {
                                                        gm_t76123gfet73g t357 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l75) + 16));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t357);
                                                        goto gm_fdone;
                                                    }
                                                    unsigned __int128 t358 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l75) + 16));
                                                    gm_l38 = t358;
                                                    void * t359 = gm_l0;
                                                    void * t360 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                    uint64_t t361 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                    uint64_t t362 = gm_l6;
                                                    uint64_t t363 = gm_l6;
                                                    void * t364 = gm_l0;
                                                    gm_t88rcucg1b7uk t365 = gm_l37;
                                                    uint64_t t366 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t364, t365);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint64_t t367 = gm_f_us_cuv01fp(t366);
                                                    uint64_t r368; bool o369 = __builtin_add_overflow(t363, t367, &r368);
                                                    if (o369) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 100, 43);
                                                    uint64_t t370 = r368;
                                                    uint64_t t371 = (uintptr_t)t362;
                                                    uint64_t t372 = (uintptr_t)t370;
                                                    if (t371 > t372 || t372 > (uintptr_t)t361) gm_trap_slice(t371, t372, t361, gm_src8sgunk80orlb, 100, 36);
                                                    uint64_t t373 = ((uintptr_t)t370) - (uintptr_t)t362;
                                                    gm_b16_8 t374;
                                                    GM_ST(void *, (uint8_t *)&t374, (void *)(((uint8_t *)t360 + (uintptr_t)t362 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t374 + 8, (uintptr_t)(t373));
                                                    unsigned __int128 t375 = gm_l38;
                                                    gm_f_put_uint_cddin99(t359, t374, t375);
                                                    {
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                                                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb30:;
                                            }
gm_lb29:;
                                            void * t376 = gm_l0;
                                            gm_t88rcucg1b7uk t377 = gm_l3;
                                            gm_b16_8 t378 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t376, t377);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l39 = t378;
                                            void * t379 = gm_l22;
                                            gm_b16_8 t380 = GM_LD(gm_b16_8, ((uint8_t *)t379));
                                            gm_b16_8 t381 = GM_LD(gm_b16_8, ((uint8_t *)&t380));
                                            gm_l40 = t381;
                                            gm_l41 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t382 = gm_l41;
                                                    uint64_t t383 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                                    uint8_t t384 = (t382 < t383);
                                                    if (!t384) {
                                                        goto gm_lb31;
                                                    }
                                                    {
                                                        {
                                                            uint64_t t385 = gm_l41;
                                                            void * t386 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                                            uint64_t t387 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                                            uint64_t t388 = gm_l41;
                                                            gm_t6evimt84lndq t389 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t386) + (uintptr_t)t388 * 48));
                                                            GM_ST(uint64_t, (uint8_t *)&gm_l76 + 8, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&gm_l76 + 0), t385);
                                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l76 + 16), t389);
                                                        }
                                                        {
                                                            {
                                                                uint64_t t390 = GM_LD(uint64_t, ((uint8_t *)&gm_l76));
                                                                gm_l42 = t390;
                                                                {
                                                                    memmove(((uint8_t *)&F.l43), (((uint8_t *)&gm_l76) + 16), 48);
                                                                }
                                                                {
                                                                    void * t391 = gm_l0;
                                                                    gm_tl874t2atnlh3 t392 = gm_l1;
                                                                    void * t393 = GM_LD(void *, ((uint8_t *)&F.l36));
                                                                    uint64_t t394 = GM_LD(uint64_t, (((uint8_t *)&F.l36) + 8));
                                                                    uint64_t t395 = gm_l42;
                                                                    if ((uintptr_t)t395 >= (uintptr_t)(t394)) gm_trap_index((uintptr_t)t395, t394, gm_src8sgunk80orlb, 104, 81);
                                                                    gm_t88rcucg1b7uk t396 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t393) + (uintptr_t)t395 * 40) + 16));
                                                                    gm_b16_8 t397 = gm_l4;
                                                                    uint64_t t398 = gm_l5;
                                                                    void * t399 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                                                    uint64_t t400 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                                    uint64_t t401 = gm_l42;
                                                                    if ((uintptr_t)t401 >= (uintptr_t)(t400)) gm_trap_index((uintptr_t)t401, t400, gm_src8sgunk80orlb, 104, 109);
                                                                    uint64_t t402 = GM_LD(uint64_t, (((uint8_t *)t399) + (uintptr_t)t401 * 8));
                                                                    uint64_t r403; bool o404 = __builtin_add_overflow(t398, t402, &r403);
                                                                    if (o404) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 104, 103);
                                                                    uint64_t t405 = r403;
                                                                    gm_t6evimt84lndq t406 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l43));
                                                                    gm_f_value_bytes_l7s126n((void *)&gm_l77, (void *)NULL, cx, NULL, t391, t392, &t406, t396, t397, t405);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                uint8_t t407 = (uint8_t)!((((uint8_t *)&gm_l77))[0] != 0);
                                                                if (t407) {
                                                                } else {
                                                                    gm_t76123gfet73g t408 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l77) + 8));
                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t408);
                                                                    goto gm_fdone;
                                                                }
                                                                goto gm_lb34;
                                                            }
gm_lb35:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 104, 21);
                                                        }
gm_lb34:;
                                                    }
gm_lb33:;
                                                    uint64_t t409 = gm_l41;
                                                    uint64_t t410 = (uint64_t)((uint64_t)t409 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l41 = t410;
                                                }
                                            }
gm_lb31:;
                                            {
                                                GM_ST(uint8_t, (uint8_t *)&gm_l74 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&gm_l74 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&gm_l74 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&gm_l74 + 8, 0);
                                                GM_ST(uint64_t, (uint8_t *)&gm_l74 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&gm_l74 + 24, 0);
                                                ((uint8_t *)&gm_l74)[0] = 0;
                                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l74 + 8), GM_ZERO(gm_b0_1));
                                            }
                                            goto gm_lb27;
                                        }
gm_lb28:;
                                        {
                                            {
                                                void * t411 = gm_l0;
                                                gm_tl874t2atnlh3 t412 = gm_l1;
                                                gm_b16_8 t413;
                                                GM_ST(void *, (uint8_t *)&t413, (void *)(gm_s67fd8s6hf84e));
                                                GM_ST(uintptr_t, (uint8_t *)&t413 + 8, (uintptr_t)(23));
                                                gm_t76123gfet73g t414;
                                                gm_f_unsupported_70vvk1e((void *)&t414, (void *)NULL, cx, NULL, t411, t412, t413);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                GM_ST(uint8_t, (uint8_t *)&gm_l74 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&gm_l74 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&gm_l74 + 4, 0);
                                                ((uint8_t *)&gm_l74)[0] = 1;
                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l74 + 8), t414);
                                            }
                                            goto gm_lb27;
                                        }
gm_lb36:;
                                        gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 96, 28);
                                    }
gm_lb27:;
                                    memmove(((uint8_t *)&gm_l68), ((uint8_t *)&gm_l74), 32);
                                    goto gm_lb13;
                                }
gm_lb26:;
                            }
                            {
                                {
                                    {
                                        void * t415 = gm_l0;
                                        gm_tl874t2atnlh3 t416 = gm_l1;
                                        gm_b16_8 t417;
                                        GM_ST(void *, (uint8_t *)&t417, (void *)(gm_s67fd8s6hf84e));
                                        GM_ST(uintptr_t, (uint8_t *)&t417 + 8, (uintptr_t)(23));
                                        gm_t76123gfet73g t418;
                                        gm_f_unsupported_70vvk1e((void *)&t418, (void *)NULL, cx, NULL, t415, t416, t417);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&gm_l68 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l68 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l68 + 4, 0);
                                        ((uint8_t *)&gm_l68)[0] = 1;
                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l68 + 8), t418);
                                    }
                                    goto gm_lb13;
                                }
gm_lb37:;
                                gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 87, 20);
                            }
                        }
gm_lb13:;
                    }
                    {
                        memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l68), 32);
                        goto gm_lb1;
                    }
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t419 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t420 = (uint8_t)(t419 == ((uint8_t)4ULL));
                    if (!t420) {
                        goto gm_lb38;
                    }
                    {
                        memmove(((uint8_t *)&gm_l44), (((uint8_t *)&F.l2) + 16), 24);
                    }
                    {
                        void * t421 = gm_l0;
                        gm_t88rcucg1b7uk t422 = gm_l3;
                        gm_f_kind_htv6093((void *)&gm_l78, t421, GM_CONV(gm_csguankko4lmhd, t422));
                    }
                    {
                        {
                            {
                                {
                                    uint8_t t423 = GM_LD(uint8_t, (((uint8_t *)&gm_l78) + 0));
                                    uint8_t t424 = (uint8_t)(t423 == ((uint8_t)8ULL));
                                    if (!t424) {
                                        goto gm_lb42;
                                    }
                                    gm_t88rcucg1b7uk t425 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l78) + 8) + 4));
                                    gm_l45 = t425;
                                    goto gm_lb41;
                                }
gm_lb42:;
                                {
                                    uint8_t t426 = GM_LD(uint8_t, (((uint8_t *)&gm_l78) + 0));
                                    uint8_t t427 = (uint8_t)(t426 == ((uint8_t)9ULL));
                                    if (!t427) {
                                        goto gm_lb43;
                                    }
                                    gm_t88rcucg1b7uk t428 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l78) + 8) + 4));
                                    gm_l45 = t428;
                                    goto gm_lb41;
                                }
gm_lb43:;
                                goto gm_lb40;
                            }
gm_lb41:;
                            gm_t88rcucg1b7uk t429 = gm_l45;
                            gm_l50 = t429;
                            goto gm_lb39;
                        }
gm_lb40:;
                        {
                            uint8_t t430 = GM_LD(uint8_t, (((uint8_t *)&gm_l78) + 0));
                            uint8_t t431 = (uint8_t)(t430 == ((uint8_t)13ULL));
                            if (!t431) {
                                goto gm_lb44;
                            }
                            gm_t88rcucg1b7uk t432 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l78) + 8));
                            gm_l47 = t432;
                            void * t433 = gm_l0;
                            gm_t88rcucg1b7uk t434 = gm_l47;
                            gm_f_kind_htv6093((void *)&gm_l80, t433, GM_CONV(gm_csguankko4lmhd, t434));
                            {
                                {
                                    {
                                        {
                                            uint8_t t435 = GM_LD(uint8_t, (((uint8_t *)&gm_l80) + 0));
                                            uint8_t t436 = (uint8_t)(t435 == ((uint8_t)8ULL));
                                            if (!t436) {
                                                goto gm_lb48;
                                            }
                                            gm_t88rcucg1b7uk t437 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l80) + 8) + 4));
                                            gm_l48 = t437;
                                            goto gm_lb47;
                                        }
gm_lb48:;
                                        {
                                            uint8_t t438 = GM_LD(uint8_t, (((uint8_t *)&gm_l80) + 0));
                                            uint8_t t439 = (uint8_t)(t438 == ((uint8_t)9ULL));
                                            if (!t439) {
                                                goto gm_lb49;
                                            }
                                            gm_t88rcucg1b7uk t440 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l80) + 8) + 4));
                                            gm_l48 = t440;
                                            goto gm_lb47;
                                        }
gm_lb49:;
                                        goto gm_lb46;
                                    }
gm_lb47:;
                                    gm_t88rcucg1b7uk t441 = gm_l48;
                                    gm_l79 = t441;
                                    goto gm_lb45;
                                }
gm_lb46:;
                                {
                                    void * t442 = gm_l0;
                                    gm_tl874t2atnlh3 t443 = gm_l1;
                                    gm_b16_8 t444;
                                    GM_ST(void *, (uint8_t *)&t444, (void *)(gm_sgiqpj781s1a9));
                                    GM_ST(uintptr_t, (uint8_t *)&t444 + 8, (uintptr_t)(35));
                                    gm_t76123gfet73g t445;
                                    gm_f_unsupported_70vvk1e((void *)&t445, (void *)NULL, cx, NULL, t442, t443, t444);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t445);
                                    goto gm_fdone;
                                }
gm_lb50:;
                                gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 113, 37);
                            }
gm_lb45:;
                            gm_t88rcucg1b7uk t446 = gm_l79;
                            gm_l50 = t446;
                            goto gm_lb39;
                        }
gm_lb44:;
                        {
                            void * t447 = gm_l0;
                            gm_tl874t2atnlh3 t448 = gm_l1;
                            gm_b16_8 t449;
                            GM_ST(void *, (uint8_t *)&t449, (void *)(gm_sgiqpj781s1a9));
                            GM_ST(uintptr_t, (uint8_t *)&t449 + 8, (uintptr_t)(35));
                            gm_t76123gfet73g t450;
                            gm_f_unsupported_70vvk1e((void *)&t450, (void *)NULL, cx, NULL, t447, t448, t449);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t450);
                            goto gm_fdone;
                        }
gm_lb51:;
                        gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 111, 27);
                    }
gm_lb39:;
                    {
                        void * t451 = gm_l0;
                        void * t452 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t453 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t454 = gm_l6;
                        uint64_t t455 = (uintptr_t)t454;
                        uint64_t t456 = (uintptr_t)t453;
                        if (t455 > t456 || t456 > (uintptr_t)t453) gm_trap_slice(t455, t456, t453, gm_src8sgunk80orlb, 119, 23);
                        uint64_t t457 = ((uintptr_t)t453) - (uintptr_t)t454;
                        gm_b16_8 t458;
                        GM_ST(void *, (uint8_t *)&t458, (void *)(((uint8_t *)t452 + (uintptr_t)t454 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t458 + 8, (uintptr_t)(t457));
                        void * t459 = gm_l0;
                        gm_tl874t2atnlh3 t460 = gm_l1;
                        gm_t88rcucg1b7uk t461 = gm_l50;
                        gm_tkaapcii86udk t462 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&gm_l44));
                        gm_f_place_addr_m751en7((void *)&gm_l81, (void *)NULL, cx, NULL, t459, t460, &t462, t461);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t463 = (uint8_t)!((((uint8_t *)&gm_l81))[0] != 0);
                        if (t463) {
                        } else {
                            gm_t76123gfet73g t464 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l81) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t464);
                            goto gm_fdone;
                        }
                        uint64_t t465 = GM_LD(uint64_t, (((uint8_t *)&gm_l81) + 8));
                        gm_f_put_ptr_188p3mm(t451, t458, t465);
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l57 + 24, 0);
                        ((uint8_t *)&gm_l57)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb38:;
            }
            {
                {
                    uint8_t t466 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t467 = (uint8_t)(t466 == ((uint8_t)5ULL));
                    if (!t467) {
                        goto gm_lb52;
                    }
                    {
                        memmove(((uint8_t *)&gm_l51), (((uint8_t *)&F.l2) + 16), 24);
                    }
                    uint64_t t468 = GM_LD(uint64_t, ((((uint8_t *)&F.l2) + 16) + 24));
                    gm_l52 = t468;
                    {
                        {
                            {
                                void * t469 = gm_l0;
                                gm_t88rcucg1b7uk t470 = gm_l3;
                                gm_f_kind_htv6093((void *)&gm_l83, t469, GM_CONV(gm_csguankko4lmhd, t470));
                            }
                            uint8_t t471 = GM_LD(uint8_t, (((uint8_t *)&gm_l83) + 0));
                            uint8_t t472 = (uint8_t)(t471 == ((uint8_t)10ULL));
                            if (!t472) {
                                goto gm_lb54;
                            }
                            gm_t88rcucg1b7uk t473 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l83) + 8) + 4));
                            gm_l53 = t473;
                            void * t474 = gm_l0;
                            uint64_t t475 = GM_LD(uint64_t, (((uint8_t *)t474) + 104));
                            uint64_t t476 = gm_f_us_cuv01fp(t475);
                            gm_l54 = t476;
                            gm_l55 = ((uint64_t)0ULL);
                            uint64_t t477 = gm_l52;
                            uint8_t t478 = (t477 > ((uint64_t)0ULL));
                            if (t478) {
                                gm_l84 = ((uint8_t)1);
                            } else {
                                uint64_t t479 = GM_LD(uint64_t, ((((uint8_t *)&gm_l51) + 8) + 8));
                                uint8_t t480 = (t479 > ((uint64_t)0ULL));
                                gm_l84 = t480;
                            }
                            uint8_t t481 = gm_l84;
                            if (t481) {
                                {
                                    void * t482 = gm_l0;
                                    gm_tl874t2atnlh3 t483 = gm_l1;
                                    gm_t88rcucg1b7uk t484 = gm_l53;
                                    gm_tkaapcii86udk t485 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&gm_l51));
                                    gm_f_place_addr_m751en7((void *)&gm_l85, (void *)NULL, cx, NULL, t482, t483, &t485, t484);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t486 = (uint8_t)!((((uint8_t *)&gm_l85))[0] != 0);
                                if (t486) {
                                } else {
                                    gm_t76123gfet73g t487 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l85) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t487);
                                    goto gm_fdone;
                                }
                                uint64_t t488 = GM_LD(uint64_t, (((uint8_t *)&gm_l85) + 8));
                                gm_l55 = t488;
                            }
                            void * t489 = gm_l0;
                            void * t490 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t491 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t492 = gm_l6;
                            uint64_t t493 = gm_l6;
                            uint64_t t494 = gm_l54;
                            uint64_t r495; bool o496 = __builtin_mul_overflow(((uint64_t)2ULL), t494, &r495);
                            if (o496) gm_trap("integer overflow in `*`", gm_src8sgunk80orlb, 126, 36);
                            uint64_t t497 = r495;
                            uint64_t r498; bool o499 = __builtin_add_overflow(t493, t497, &r498);
                            if (o499) gm_trap("integer overflow in `+`", gm_src8sgunk80orlb, 126, 32);
                            uint64_t t500 = r498;
                            uint64_t t501 = (uintptr_t)t492;
                            uint64_t t502 = (uintptr_t)t500;
                            if (t501 > t502 || t502 > (uintptr_t)t491) gm_trap_slice(t501, t502, t491, gm_src8sgunk80orlb, 126, 25);
                            uint64_t t503 = ((uintptr_t)t500) - (uintptr_t)t492;
                            gm_b16_8 t504;
                            GM_ST(void *, (uint8_t *)&t504, (void *)(((uint8_t *)t490 + (uintptr_t)t492 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t504 + 8, (uintptr_t)(t503));
                            uint64_t t505 = gm_l55;
                            uint64_t t506 = gm_l52;
                            gm_f_put_slice_ko14loi(t489, t504, t505, t506);
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l82 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l82 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l82 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l82 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l82 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l82 + 24, 0);
                                ((uint8_t *)&gm_l82)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l82 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb53;
                        }
gm_lb54:;
                        {
                            void * t507 = gm_l0;
                            gm_tl874t2atnlh3 t508 = gm_l1;
                            gm_b16_8 t509;
                            GM_ST(void *, (uint8_t *)&t509, (void *)(gm_svlcdvcv2bp94));
                            GM_ST(uintptr_t, (uint8_t *)&t509 + 8, (uintptr_t)(23));
                            gm_t76123gfet73g t510;
                            gm_f_unsupported_70vvk1e((void *)&t510, (void *)NULL, cx, NULL, t507, t508, t509);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t510);
                            goto gm_fdone;
                        }
                        gm_l82 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb53:;
                    {
                        memmove(((uint8_t *)&gm_l57), ((uint8_t *)&gm_l82), 32);
                    }
                    goto gm_lb1;
                }
gm_lb52:;
            }
            {
                {
                    uint8_t t511 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t512 = (uint8_t)(t511 == ((uint8_t)11ULL));
                    if (!t512) {
                        goto gm_lb55;
                    }
                    uint32_t t513 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
                    gm_l56 = t513;
                    void * t514 = gm_l0;
                    void * t515 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t516 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t517 = gm_l6;
                    uint64_t t518 = (uintptr_t)t517;
                    uint64_t t519 = (uintptr_t)t516;
                    if (t518 > t519 || t519 > (uintptr_t)t516) gm_trap_slice(t518, t519, t516, gm_src8sgunk80orlb, 128, 29);
                    uint64_t t520 = ((uintptr_t)t516) - (uintptr_t)t517;
                    gm_b16_8 t521;
                    GM_ST(void *, (uint8_t *)&t521, (void *)(((uint8_t *)t515 + (uintptr_t)t517 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t521 + 8, (uintptr_t)(t520));
                    void * t522 = gm_l0;
                    uint32_t t523 = gm_l56;
                    uint64_t t524 = gm_f_fn_addr_odbbf6a(t522, t523);
                    gm_f_put_ptr_188p3mm(t514, t521, t524);
                    GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l57 + 24, 0);
                    ((uint8_t *)&gm_l57)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l57 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb55:;
                {
                    {
                        {
                            uint8_t t525 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t526 = (uint8_t)(t525 == ((uint8_t)12ULL));
                            if (!t526) {
                                goto gm_lb58;
                            }
                            goto gm_lb57;
                        }
gm_lb58:;
                        {
                            uint8_t t527 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                            uint8_t t528 = (uint8_t)(t527 == ((uint8_t)13ULL));
                            if (!t528) {
                                goto gm_lb59;
                            }
                            goto gm_lb57;
                        }
gm_lb59:;
                        goto gm_lb56;
                    }
gm_lb57:;
                    {
                        void * t529 = gm_l0;
                        gm_tl874t2atnlh3 t530 = gm_l1;
                        gm_b16_8 t531;
                        GM_ST(void *, (uint8_t *)&t531, (void *)(gm_sbbavs945cjhp));
                        GM_ST(uintptr_t, (uint8_t *)&t531 + 8, (uintptr_t)(31));
                        gm_t76123gfet73g t532;
                        gm_f_unsupported_70vvk1e((void *)&t532, (void *)NULL, cx, NULL, t529, t530, t531);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l57 + 4, 0);
                        ((uint8_t *)&gm_l57)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l57 + 8), t532);
                    }
                    goto gm_lb1;
                }
gm_lb56:;
                gm_trap("no match arm matched the scrutinee", gm_src8sgunk80orlb, 61, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l57), 32);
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
