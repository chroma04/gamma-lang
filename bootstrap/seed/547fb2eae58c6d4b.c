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
typedef struct { const void *f0; uint8_t f1[8]; } gm_ch3g3buh6cp_t;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3iblj1j3pp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ka5jrrkpb0m_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kf24ji180ne_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kq9hk6r9m7a_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ks8uc9groec_t;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t p5[4]; void * f5; } gm_t04llc5uen0qo;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; void * f3; } gm_t08gccnt508jo;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; void * f4; } gm_t0m68qtp7uj1u;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint64_t f4; uint32_t f5; uint32_t f6; void * f7; } gm_t1lvkimu9u0hv;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[3]; void * f2; } gm_t3hcdie243ee3;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; } gm_t4h1llua034m2;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint32_t f2; uint32_t f3; } gm_t51d05oujnurh;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; void * f2; } gm_t5r2drn9pjqkt;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t f3; uint8_t p4[3]; void * f4; } gm_t6cngq8lhim84;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t f5; uint8_t f6; uint8_t p7[2]; uint64_t f7; void * f8; } gm_td7fbab3thbb2;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; uint64_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_tdi0t3ilv4peg;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; uint32_t f3; uint32_t f4; uint32_t f5; uint8_t p6[4]; void * f6; } gm_tdqpbd1b4j0lu;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; uint32_t f4; uint32_t f5; uint32_t f6; uint8_t p7[4]; void * f7; } gm_te4o1hd8337m3;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; uint64_t f3; uint32_t f4; uint32_t f5; uint32_t f6; uint8_t p7[4]; void * f7; } gm_thbsr19fadfjo;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; } gm_thpdbp3q7rdrc;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_ti4ei62u4i1d9;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; uint32_t v1; } f1; } gm_tj2m9dbh1ekv6;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_tn3qmqcq7vsk9;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint32_t f0; uint32_t f1; void * f2; } gm_to8e1ootf3q7f;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
typedef struct { uint16_t f0; uint16_t f1; } gm_tuqvtbj0p3v9c;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
_Static_assert(sizeof(gm_t04llc5uen0qo) == 32 && _Alignof(gm_t04llc5uen0qo) == 8 && offsetof(gm_t04llc5uen0qo, f0) == 0 && offsetof(gm_t04llc5uen0qo, f1) == 4 && offsetof(gm_t04llc5uen0qo, f2) == 8 && offsetof(gm_t04llc5uen0qo, f3) == 12 && offsetof(gm_t04llc5uen0qo, f4) == 16 && offsetof(gm_t04llc5uen0qo, f5) == 24, "layout of `(base: u32, off: u32, size: u32, align: u32, v: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t08gccnt508jo) == 24 && _Alignof(gm_t08gccnt508jo) == 8 && offsetof(gm_t08gccnt508jo, f0) == 0 && offsetof(gm_t08gccnt508jo, f1) == 4 && offsetof(gm_t08gccnt508jo, f2) == 8 && offsetof(gm_t08gccnt508jo, f3) == 16, "layout of `(r: u32, levels: u32, local: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t0m68qtp7uj1u) == 24 && _Alignof(gm_t0m68qtp7uj1u) == 8 && offsetof(gm_t0m68qtp7uj1u, f0) == 0 && offsetof(gm_t0m68qtp7uj1u, f1) == 4 && offsetof(gm_t0m68qtp7uj1u, f2) == 8 && offsetof(gm_t0m68qtp7uj1u, f3) == 12 && offsetof(gm_t0m68qtp7uj1u, f4) == 16, "layout of `(local: u32, off: u32, size: u32, r: u32, n: ^Node)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t1lvkimu9u0hv) == 40 && _Alignof(gm_t1lvkimu9u0hv) == 8 && offsetof(gm_t1lvkimu9u0hv, f0) == 0 && offsetof(gm_t1lvkimu9u0hv, f1) == 4 && offsetof(gm_t1lvkimu9u0hv, f2) == 8 && offsetof(gm_t1lvkimu9u0hv, f3) == 12 && offsetof(gm_t1lvkimu9u0hv, f4) == 16 && offsetof(gm_t1lvkimu9u0hv, f5) == 24 && offsetof(gm_t1lvkimu9u0hv, f6) == 28 && offsetof(gm_t1lvkimu9u0hv, f7) == 32, "layout of `(r: u32, p: u32, len: u32, i: u32, esz: u64, size: u32, align: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3hcdie243ee3) == 16 && _Alignof(gm_t3hcdie243ee3) == 8 && offsetof(gm_t3hcdie243ee3, f0) == 0 && offsetof(gm_t3hcdie243ee3, f1) == 4 && offsetof(gm_t3hcdie243ee3, f2) == 8, "layout of `(at: u32, has_msg: bool, n: ^Node)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4h1llua034m2) == 16 && _Alignof(gm_t4h1llua034m2) == 8 && offsetof(gm_t4h1llua034m2, f0) == 0 && offsetof(gm_t4h1llua034m2, f1) == 4 && offsetof(gm_t4h1llua034m2, f2) == 8, "layout of `(u32, u32, usize)`");
typedef struct { gm_ttovhfee8mf28 f0; uint32_t f1; uint32_t f2; } gm_t4t5k7ie8q2ib;
_Static_assert(sizeof(gm_t51d05oujnurh) == 16 && _Alignof(gm_t51d05oujnurh) == 4 && offsetof(gm_t51d05oujnurh, f0) == 0 && offsetof(gm_t51d05oujnurh, f1) == 4 && offsetof(gm_t51d05oujnurh, f2) == 8 && offsetof(gm_t51d05oujnurh, f3) == 12, "layout of `Move`");
_Static_assert(sizeof(gm_t5r2drn9pjqkt) == 24 && _Alignof(gm_t5r2drn9pjqkt) == 8 && offsetof(gm_t5r2drn9pjqkt, f0) == 0 && offsetof(gm_t5r2drn9pjqkt, f1) == 8 && offsetof(gm_t5r2drn9pjqkt, f2) == 16, "layout of `PendingBody`");
_Static_assert(sizeof(gm_t6cngq8lhim84) == 24 && _Alignof(gm_t6cngq8lhim84) == 8 && offsetof(gm_t6cngq8lhim84, f0) == 0 && offsetof(gm_t6cngq8lhim84, f1) == 4 && offsetof(gm_t6cngq8lhim84, f2) == 8 && offsetof(gm_t6cngq8lhim84, f3) == 12 && offsetof(gm_t6cngq8lhim84, f4) == 16, "layout of `(lo: u32, hi: u32, len: u32, inclusive: bool, n: ^Node)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint8_t f2; uint8_t p3[7]; uint64_t f3; gm_b16_8 f4; void * f5; gm_b16_8 f6; uint32_t f7; uint8_t p8[4]; uint64_t f8; uint64_t f9; gm_b16_8 f10; gm_b16_8 f11; gm_b16_8 f12; uint8_t f13; uint8_t pe[7]; } gm_t6dju0a5d2j73;
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; void * f2; } gm_t6f9getr6gcpr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
typedef struct { gm_tqs5p4n2tq19v f0; uint8_t f1; } gm_t9av822btjq16;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t9htsnnn66pn9;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; gm_b16_8 f2; gm_tj2m9dbh1ekv6 f3; void * f4; } gm_t9ka92sj5labh;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; uint32_t f3; uint8_t pe[4]; } gm_taohonfcrgrgb;
typedef struct { uint8_t f0; uint8_t f1; uint8_t p2[2]; gm_ttovhfee8mf28 f2; } gm_tb2ddmnht4nfu;
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { gm_b16_8 f0; gm_tj2m9dbh1ekv6 f1; void * f2; } gm_tbeu0qv6bbs2s;
typedef struct { gm_tmn7n0n9raou5 f0; uint8_t f1; uint8_t pe[3]; } gm_tbgiuvo2j5vcs;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_ttovhfee8mf28 f1; gm_ttovhfee8mf28 f2; } gm_td3v5o1fjd2dj;
_Static_assert(sizeof(gm_td7fbab3thbb2) == 40 && _Alignof(gm_td7fbab3thbb2) == 8 && offsetof(gm_td7fbab3thbb2, f0) == 0 && offsetof(gm_td7fbab3thbb2, f1) == 4 && offsetof(gm_td7fbab3thbb2, f2) == 8 && offsetof(gm_td7fbab3thbb2, f3) == 12 && offsetof(gm_td7fbab3thbb2, f4) == 16 && offsetof(gm_td7fbab3thbb2, f5) == 20 && offsetof(gm_td7fbab3thbb2, f6) == 21 && offsetof(gm_td7fbab3thbb2, f7) == 24 && offsetof(gm_td7fbab3thbb2, f8) == 32, "layout of `(at: u32, p: u32, len: u32, lo: u32, hi: u32, has_len: bool, inclusive: bool, esz: u64, n: ^Node)`");
_Static_assert(sizeof(gm_tdi0t3ilv4peg) == 40 && _Alignof(gm_tdi0t3ilv4peg) == 8 && offsetof(gm_tdi0t3ilv4peg, f0) == 0 && offsetof(gm_tdi0t3ilv4peg, f1) == 4 && offsetof(gm_tdi0t3ilv4peg, f2) == 8 && offsetof(gm_tdi0t3ilv4peg, f3) == 16 && offsetof(gm_tdi0t3ilv4peg, f4) == 24 && offsetof(gm_tdi0t3ilv4peg, f5) == 28 && offsetof(gm_tdi0t3ilv4peg, f6) == 32, "layout of `(r: u32, p: u32, i: u32, esz: u64, size: u32, align: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tdqpbd1b4j0lu) == 40 && _Alignof(gm_tdqpbd1b4j0lu) == 8 && offsetof(gm_tdqpbd1b4j0lu, f0) == 0 && offsetof(gm_tdqpbd1b4j0lu, f1) == 4 && offsetof(gm_tdqpbd1b4j0lu, f2) == 8 && offsetof(gm_tdqpbd1b4j0lu, f3) == 16 && offsetof(gm_tdqpbd1b4j0lu, f4) == 20 && offsetof(gm_tdqpbd1b4j0lu, f5) == 24 && offsetof(gm_tdqpbd1b4j0lu, f6) == 32, "layout of `(p: u32, i: u32, esz: u64, size: u32, align: u32, v: u32, n: ^Node)`");
_Static_assert(sizeof(gm_te4o1hd8337m3) == 32 && _Alignof(gm_te4o1hd8337m3) == 8 && offsetof(gm_te4o1hd8337m3, f0) == 0 && offsetof(gm_te4o1hd8337m3, f1) == 1 && offsetof(gm_te4o1hd8337m3, f2) == 2 && offsetof(gm_te4o1hd8337m3, f3) == 4 && offsetof(gm_te4o1hd8337m3, f4) == 8 && offsetof(gm_te4o1hd8337m3, f5) == 12 && offsetof(gm_te4o1hd8337m3, f6) == 16 && offsetof(gm_te4o1hd8337m3, f7) == 24, "layout of `(op: u8, signed: bool, wrap: bool, bits: u32, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_ttovhfee8mf28 f0; uint8_t f1; uint8_t pe[3]; } gm_tg5lql6itufk7;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tj2m9dbh1ekv6 f2; void * f3; } gm_thaddei6om6bp;
_Static_assert(sizeof(gm_thbsr19fadfjo) == 48 && _Alignof(gm_thbsr19fadfjo) == 8 && offsetof(gm_thbsr19fadfjo, f0) == 0 && offsetof(gm_thbsr19fadfjo, f1) == 4 && offsetof(gm_thbsr19fadfjo, f2) == 8 && offsetof(gm_thbsr19fadfjo, f3) == 16 && offsetof(gm_thbsr19fadfjo, f4) == 24 && offsetof(gm_thbsr19fadfjo, f5) == 28 && offsetof(gm_thbsr19fadfjo, f6) == 32 && offsetof(gm_thbsr19fadfjo, f7) == 40, "layout of `(p: u32, len: u32, i: u32, esz: u64, size: u32, align: u32, v: u32, n: ^Node)`");
typedef struct { gm_ttovhfee8mf28 f0; gm_ttovhfee8mf28 f1; uint8_t f2; uint8_t p3[3]; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_thji9nptko1bl;
_Static_assert(sizeof(gm_thpdbp3q7rdrc) == 16 && _Alignof(gm_thpdbp3q7rdrc) == 4 && offsetof(gm_thpdbp3q7rdrc, f0) == 0 && offsetof(gm_thpdbp3q7rdrc, f1) == 4 && offsetof(gm_thpdbp3q7rdrc, f2) == 8 && offsetof(gm_thpdbp3q7rdrc, f3) == 12, "layout of `(u32, u32, u32, u32)`");
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
_Static_assert(sizeof(gm_ti4ei62u4i1d9) == 24 && _Alignof(gm_ti4ei62u4i1d9) == 8 && offsetof(gm_ti4ei62u4i1d9, f0) == 0 && offsetof(gm_ti4ei62u4i1d9, f1) == 1 && offsetof(gm_ti4ei62u4i1d9, f2) == 2 && offsetof(gm_ti4ei62u4i1d9, f3) == 4 && offsetof(gm_ti4ei62u4i1d9, f4) == 8 && offsetof(gm_ti4ei62u4i1d9, f5) == 12 && offsetof(gm_ti4ei62u4i1d9, f6) == 16, "layout of `(op: u8, signed: bool, wrap: bool, r: u32, a: u32, b: u32, n: ^Node)`");
typedef struct { gm_ttovhfee8mf28 f0; gm_ttovhfee8mf28 f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t p5[4]; void * f5; } gm_tiag95i83438g;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tj2m9dbh1ekv6) == 8 && _Alignof(gm_tj2m9dbh1ekv6) == 4 && offsetof(gm_tj2m9dbh1ekv6, f0) == 0 && offsetof(gm_tj2m9dbh1ekv6, f1) == 4, "layout of `IntSuffix`");
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[12]; unsigned __int128 f1; } gm_tl5jbgvjjt15g;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn3qmqcq7vsk9) == 32 && _Alignof(gm_tn3qmqcq7vsk9) == 8 && offsetof(gm_tn3qmqcq7vsk9, f0) == 0 && offsetof(gm_tn3qmqcq7vsk9, f1) == 4 && offsetof(gm_tn3qmqcq7vsk9, f2) == 8 && offsetof(gm_tn3qmqcq7vsk9, f3) == 12 && offsetof(gm_tn3qmqcq7vsk9, f4) == 16 && offsetof(gm_tn3qmqcq7vsk9, f5) == 20 && offsetof(gm_tn3qmqcq7vsk9, f6) == 24, "layout of `(r: u32, levels: u32, local: u32, rel: u32, size: u32, align: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { gm_tmn7n0n9raou5 f0; gm_tmn7n0n9raou5 f1; gm_tmn7n0n9raou5 f2; } gm_tnj2fm376v8gd;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; gm_t88rcucg1b7uk f3; uint8_t p4[4]; gm_b16_8 f4; uint32_t f5; uint8_t p6[4]; gm_b16_8 f6; uint32_t f7; uint32_t f8; } gm_tnqqhluv9c9pn;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_ttovhfee8mf28 f1; uint32_t f2; uint32_t f3; uint8_t p4[4]; void * f4; } gm_to7n9gnqtgp47;
_Static_assert(sizeof(gm_to8e1ootf3q7f) == 16 && _Alignof(gm_to8e1ootf3q7f) == 8 && offsetof(gm_to8e1ootf3q7f, f0) == 0 && offsetof(gm_to8e1ootf3q7f, f1) == 4 && offsetof(gm_to8e1ootf3q7f, f2) == 8, "layout of `(i: u32, len: u32, n: ^Node)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[7]; void * f3; } gm_tpbd74u9dfumj;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; } gm_tpfol4ocdvoij;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
typedef struct { gm_tmn7n0n9raou5 f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tufm7evi61pnh;
_Static_assert(sizeof(gm_tuqvtbj0p3v9c) == 4 && _Alignof(gm_tuqvtbj0p3v9c) == 2 && offsetof(gm_tuqvtbj0p3v9c, f0) == 0 && offsetof(gm_tuqvtbj0p3v9c, f1) == 2, "layout of `(u16, u16)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[2]; gm_ttovhfee8mf28 f1; gm_ttovhfee8mf28 f2; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_t06kd2nmcgb3u;
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t4t5k7ie8q2ib) == 16 && _Alignof(gm_t4t5k7ie8q2ib) == 4 && offsetof(gm_t4t5k7ie8q2ib, f0) == 0 && offsetof(gm_t4t5k7ie8q2ib, f1) == 8 && offsetof(gm_t4t5k7ie8q2ib, f2) == 12, "layout of `(from: IntW, r: u32, a: u32)`");
typedef struct { gm_tcmkompbl09il f0; uint8_t f1; uint8_t pe[7]; } gm_t57euh612ligr;
_Static_assert(sizeof(gm_t6dju0a5d2j73) == 168 && _Alignof(gm_t6dju0a5d2j73) == 8 && offsetof(gm_t6dju0a5d2j73, f0) == 0 && offsetof(gm_t6dju0a5d2j73, f1) == 16 && offsetof(gm_t6dju0a5d2j73, f2) == 32 && offsetof(gm_t6dju0a5d2j73, f3) == 40 && offsetof(gm_t6dju0a5d2j73, f4) == 48 && offsetof(gm_t6dju0a5d2j73, f5) == 64 && offsetof(gm_t6dju0a5d2j73, f6) == 72 && offsetof(gm_t6dju0a5d2j73, f7) == 88 && offsetof(gm_t6dju0a5d2j73, f8) == 96 && offsetof(gm_t6dju0a5d2j73, f9) == 104 && offsetof(gm_t6dju0a5d2j73, f10) == 112 && offsetof(gm_t6dju0a5d2j73, f11) == 128 && offsetof(gm_t6dju0a5d2j73, f12) == 144 && offsetof(gm_t6dju0a5d2j73, f13) == 160, "layout of `Code`");
_Static_assert(sizeof(gm_t6f9getr6gcpr) == 24 && _Alignof(gm_t6f9getr6gcpr) == 8 && offsetof(gm_t6f9getr6gcpr, f0) == 0 && offsetof(gm_t6f9getr6gcpr, f1) == 4 && offsetof(gm_t6f9getr6gcpr, f2) == 16, "layout of `Prechecked`");
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; gm_ts6oqppjh0ba3 f2; gm_ts6oqppjh0ba3 f3; } gm_t6htphat2tk14;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tfbnciphf3261 v1; gm_tl5jbgvjjt15g v2; gm_t88rcucg1b7uk v3; gm_t88rcucg1b7uk v4; } f1; } gm_t7b7esi3n9r90;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_td3v5o1fjd2dj f0; uint8_t f1; uint8_t pe[3]; } gm_t99cgm9i6kk0v;
_Static_assert(sizeof(gm_t9av822btjq16) == 3 && _Alignof(gm_t9av822btjq16) == 1 && offsetof(gm_t9av822btjq16, f0) == 0 && offsetof(gm_t9av822btjq16, f1) == 2, "layout of `?(op: u8, wrap: bool)`");
_Static_assert(sizeof(gm_t9htsnnn66pn9) == 32 && _Alignof(gm_t9htsnnn66pn9) == 8 && offsetof(gm_t9htsnnn66pn9, f0) == 0 && offsetof(gm_t9htsnnn66pn9, f1) == 8 && offsetof(gm_t9htsnnn66pn9, f2) == 16, "layout of `(is_err: bool, code: ^Code, span: Span)`");
_Static_assert(sizeof(gm_t9ka92sj5labh) == 48 && _Alignof(gm_t9ka92sj5labh) == 8 && offsetof(gm_t9ka92sj5labh, f0) == 0 && offsetof(gm_t9ka92sj5labh, f1) == 8 && offsetof(gm_t9ka92sj5labh, f2) == 16 && offsetof(gm_t9ka92sj5labh, f3) == 32 && offsetof(gm_t9ka92sj5labh, f4) == 40, "layout of `(at: u32, callee: ^Node, args: []Arg, dst: Dest, node: ^Node)`");
_Static_assert(sizeof(gm_taohonfcrgrgb) == 32 && _Alignof(gm_taohonfcrgrgb) == 8 && offsetof(gm_taohonfcrgrgb, f0) == 0 && offsetof(gm_taohonfcrgrgb, f1) == 16 && offsetof(gm_taohonfcrgrgb, f2) == 20 && offsetof(gm_taohonfcrgrgb, f3) == 24, "layout of `(decls: []const u32, at: u32, size: u32, label: u32)`");
_Static_assert(sizeof(gm_tb2ddmnht4nfu) == 12 && _Alignof(gm_tb2ddmnht4nfu) == 4 && offsetof(gm_tb2ddmnht4nfu, f0) == 0 && offsetof(gm_tb2ddmnht4nfu, f1) == 1 && offsetof(gm_tb2ddmnht4nfu, f2) == 4, "layout of `(op: u8, wrap: bool, t: IntW)`");
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; uint32_t f7; uint8_t p8[4]; gm_trqfvmjtt4sij f8; gm_trqfvmjtt4sij f9; gm_trqfvmjtt4sij f10; gm_trqfvmjtt4sij f11; uint64_t f12; uint8_t f13; uint8_t f14; uint8_t pe[6]; } gm_tb2uemm6mc0b8;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbeu0qv6bbs2s) == 32 && _Alignof(gm_tbeu0qv6bbs2s) == 8 && offsetof(gm_tbeu0qv6bbs2s, f0) == 0 && offsetof(gm_tbeu0qv6bbs2s, f1) == 16 && offsetof(gm_tbeu0qv6bbs2s, f2) == 24, "layout of `(args: []Arg, dst: Dest, node: ^Node)`");
_Static_assert(sizeof(gm_tbgiuvo2j5vcs) == 12 && _Alignof(gm_tbgiuvo2j5vcs) == 4 && offsetof(gm_tbgiuvo2j5vcs, f0) == 0 && offsetof(gm_tbgiuvo2j5vcs, f1) == 8, "layout of `?Coercion`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_td3v5o1fjd2dj) == 20 && _Alignof(gm_td3v5o1fjd2dj) == 4 && offsetof(gm_td3v5o1fjd2dj, f0) == 0 && offsetof(gm_td3v5o1fjd2dj, f1) == 4 && offsetof(gm_td3v5o1fjd2dj, f2) == 12, "layout of `(same: bool, from: IntW, to: IntW)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t f1; uint8_t p2[1]; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tfd1kqjeh4les;
typedef struct { void * f0; void * f1; void * f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; void * f6; gm_trqfvmjtt4sij f7; uint32_t f8; uint32_t f9; gm_ti1pf1a08scv7 f10; gm_trqfvmjtt4sij f11; uint32_t f12; uint32_t f13; uint32_t f14; uint32_t f15; uint32_t f16; uint8_t p17[4]; gm_trqfvmjtt4sij f17; gm_trqfvmjtt4sij f18; gm_trqfvmjtt4sij f19; } gm_tft6hal30snsh;
_Static_assert(sizeof(gm_tg5lql6itufk7) == 12 && _Alignof(gm_tg5lql6itufk7) == 4 && offsetof(gm_tg5lql6itufk7, f0) == 0 && offsetof(gm_tg5lql6itufk7, f1) == 8, "layout of `?(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_trqfvmjtt4sij f1; } gm_tha5675rv512q;
_Static_assert(sizeof(gm_thaddei6om6bp) == 40 && _Alignof(gm_thaddei6om6bp) == 8 && offsetof(gm_thaddei6om6bp, f0) == 0 && offsetof(gm_thaddei6om6bp, f1) == 8 && offsetof(gm_thaddei6om6bp, f2) == 24 && offsetof(gm_thaddei6om6bp, f3) == 32, "layout of `(f: u32, args: []Arg, dst: Dest, node: ^Node)`");
_Static_assert(sizeof(gm_thji9nptko1bl) == 40 && _Alignof(gm_thji9nptko1bl) == 8 && offsetof(gm_thji9nptko1bl, f0) == 0 && offsetof(gm_thji9nptko1bl, f1) == 8 && offsetof(gm_thji9nptko1bl, f2) == 16 && offsetof(gm_thji9nptko1bl, f3) == 20 && offsetof(gm_thji9nptko1bl, f4) == 24 && offsetof(gm_thji9nptko1bl, f5) == 28 && offsetof(gm_thji9nptko1bl, f6) == 32, "layout of `(t: IntW, shift: IntW, wrap: bool, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tiag95i83438g) == 40 && _Alignof(gm_tiag95i83438g) == 8 && offsetof(gm_tiag95i83438g, f0) == 0 && offsetof(gm_tiag95i83438g, f1) == 8 && offsetof(gm_tiag95i83438g, f2) == 16 && offsetof(gm_tiag95i83438g, f3) == 20 && offsetof(gm_tiag95i83438g, f4) == 24 && offsetof(gm_tiag95i83438g, f5) == 32, "layout of `(t: IntW, shift: IntW, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; gm_ttovhfee8mf28 f1; gm_ttovhfee8mf28 f2; uint32_t f3; uint32_t f4; } gm_tknqtkodnrrqf;
typedef struct { void * f0; gm_trqfvmjtt4sij f1; uint8_t f2; uint8_t pe[7]; } gm_tl1d56p42ehrq;
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; gm_ts6oqppjh0ba3 f2; } gm_tl2e7spmb4osd;
_Static_assert(sizeof(gm_tl5jbgvjjt15g) == 32 && _Alignof(gm_tl5jbgvjjt15g) == 16 && offsetof(gm_tl5jbgvjjt15g, f0) == 0 && offsetof(gm_tl5jbgvjjt15g, f1) == 16, "layout of `(ty: Ty, bits: u128)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnj2fm376v8gd) == 24 && _Alignof(gm_tnj2fm376v8gd) == 4 && offsetof(gm_tnj2fm376v8gd, f0) == 0 && offsetof(gm_tnj2fm376v8gd, f1) == 8 && offsetof(gm_tnj2fm376v8gd, f2) == 16, "layout of `(Coercion, Coercion, Coercion)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[2]; gm_tmn7n0n9raou5 f1; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tnkql1rjn1vbj;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tnqqhluv9c9pn) == 96 && _Alignof(gm_tnqqhluv9c9pn) == 8 && offsetof(gm_tnqqhluv9c9pn, f0) == 0 && offsetof(gm_tnqqhluv9c9pn, f1) == 8 && offsetof(gm_tnqqhluv9c9pn, f2) == 24 && offsetof(gm_tnqqhluv9c9pn, f3) == 40 && offsetof(gm_tnqqhluv9c9pn, f4) == 48 && offsetof(gm_tnqqhluv9c9pn, f5) == 64 && offsetof(gm_tnqqhluv9c9pn, f6) == 72 && offsetof(gm_tnqqhluv9c9pn, f7) == 88 && offsetof(gm_tnqqhluv9c9pn, f8) == 92, "layout of `Func`");
_Static_assert(sizeof(gm_to7n9gnqtgp47) == 32 && _Alignof(gm_to7n9gnqtgp47) == 8 && offsetof(gm_to7n9gnqtgp47, f0) == 0 && offsetof(gm_to7n9gnqtgp47, f1) == 4 && offsetof(gm_to7n9gnqtgp47, f2) == 12 && offsetof(gm_to7n9gnqtgp47, f3) == 16 && offsetof(gm_to7n9gnqtgp47, f4) == 24, "layout of `(op: UnOp, t: IntW, r: u32, a: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tpbd74u9dfumj) == 24 && _Alignof(gm_tpbd74u9dfumj) == 8 && offsetof(gm_tpbd74u9dfumj, f0) == 0 && offsetof(gm_tpbd74u9dfumj, f1) == 4 && offsetof(gm_tpbd74u9dfumj, f2) == 8 && offsetof(gm_tpbd74u9dfumj, f3) == 16, "layout of `(at: u32, ty: Ty, is_result: bool, n: ^Node)`");
_Static_assert(sizeof(gm_tpfol4ocdvoij) == 32 && _Alignof(gm_tpfol4ocdvoij) == 8 && offsetof(gm_tpfol4ocdvoij, f0) == 0 && offsetof(gm_tpfol4ocdvoij, f1) == 16 && offsetof(gm_tpfol4ocdvoij, f2) == 28, "layout of `(name: string, span: Span, ty: Ty)`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tb2ddmnht4nfu v0; gm_ttovhfee8mf28 v1; gm_tmn7n0n9raou5 v2; uint8_t v3; } f1; } gm_ts9v2d95l5o0u;
typedef struct { gm_t15hmfia7l7vj f0; gm_ttovhfee8mf28 f1; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tsgq22mtkrem9;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; uint64_t v2; gm_tpfol4ocdvoij v3; uint32_t v4; } f1; } gm_tu78tssgij60g;
_Static_assert(sizeof(gm_tufm7evi61pnh) == 24 && _Alignof(gm_tufm7evi61pnh) == 4 && offsetof(gm_tufm7evi61pnh, f0) == 0 && offsetof(gm_tufm7evi61pnh, f1) == 8 && offsetof(gm_tufm7evi61pnh, f2) == 12 && offsetof(gm_tufm7evi61pnh, f3) == 16 && offsetof(gm_tufm7evi61pnh, f4) == 20, "layout of `(how: WordCmp, negated: bool, r: u32, a: u32, b: u32)`");
typedef struct { gm_ts9v2d95l5o0u f0; uint8_t f1; uint8_t pe[3]; } gm_t0257tk6e3t7h;
_Static_assert(sizeof(gm_t06kd2nmcgb3u) == 40 && _Alignof(gm_t06kd2nmcgb3u) == 8 && offsetof(gm_t06kd2nmcgb3u, f0) == 0 && offsetof(gm_t06kd2nmcgb3u, f1) == 4 && offsetof(gm_t06kd2nmcgb3u, f2) == 12 && offsetof(gm_t06kd2nmcgb3u, f3) == 20 && offsetof(gm_t06kd2nmcgb3u, f4) == 24 && offsetof(gm_t06kd2nmcgb3u, f5) == 28 && offsetof(gm_t06kd2nmcgb3u, f6) == 32, "layout of `(op: BinOp, t: IntW, shift: IntW, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t57euh612ligr) == 32 && _Alignof(gm_t57euh612ligr) == 8 && offsetof(gm_t57euh612ligr, f0) == 0 && offsetof(gm_t57euh612ligr, f1) == 24, "layout of `?BitsLayout`");
_Static_assert(sizeof(gm_t6htphat2tk14) == 8 && _Alignof(gm_t6htphat2tk14) == 1 && offsetof(gm_t6htphat2tk14, f0) == 0 && offsetof(gm_t6htphat2tk14, f1) == 2 && offsetof(gm_t6htphat2tk14, f2) == 4 && offsetof(gm_t6htphat2tk14, f3) == 6, "layout of `(BinOp, BinOp, BinOp, BinOp)`");
_Static_assert(sizeof(gm_t7b7esi3n9r90) == 48 && _Alignof(gm_t7b7esi3n9r90) == 16 && offsetof(gm_t7b7esi3n9r90, f0) == 0 && offsetof(gm_t7b7esi3n9r90, f1) == 16, "layout of `Value`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tb31k5l794t7p v0; gm_thpdbp3q7rdrc v1; gm_t0m68qtp7uj1u v2; gm_tl874t2atnlh3 v3; gm_tl874t2atnlh3 v4; gm_tn3qmqcq7vsk9 v5; gm_thpdbp3q7rdrc v6; gm_thpdbp3q7rdrc v7; gm_t51d05oujnurh v8; gm_tiag95i83438g v9; gm_thji9nptko1bl v10; gm_tn3qmqcq7vsk9 v11; gm_t04llc5uen0qo v12; gm_t04llc5uen0qo v13; gm_t1lvkimu9u0hv v14; gm_thbsr19fadfjo v15; gm_tdi0t3ilv4peg v16; gm_tdqpbd1b4j0lu v17; gm_t4h1llua034m2 v18; gm_tb31k5l794t7p v19; gm_t06kd2nmcgb3u v20; gm_ti4ei62u4i1d9 v21; gm_te4o1hd8337m3 v22; gm_to8e1ootf3q7f v23; gm_tnkql1rjn1vbj v24; gm_tufm7evi61pnh v25; gm_tnkql1rjn1vbj v26; gm_tufm7evi61pnh v27; gm_tcc1rq4n1avb2 v28; gm_to7n9gnqtgp47 v29; gm_tknqtkodnrrqf v30; gm_t4t5k7ie8q2ib v31; gm_tsgq22mtkrem9 v32; gm_tfd1kqjeh4les v33; uint32_t v34; gm_tcc1rq4n1avb2 v35; gm_tcc1rq4n1avb2 v36; gm_t04llc5uen0qo v37; gm_t04llc5uen0qo v38; gm_t5r2drn9pjqkt v39; void * v40; void * v41; void * v42; void * v43; gm_t9htsnnn66pn9 v44; gm_thpdbp3q7rdrc v45; gm_thpdbp3q7rdrc v46; gm_tn3qmqcq7vsk9 v47; gm_tn3qmqcq7vsk9 v48; gm_t08gccnt508jo v49; gm_t6cngq8lhim84 v50; gm_t5r2drn9pjqkt v51; gm_t6f9getr6gcpr v52; gm_tpbd74u9dfumj v53; gm_tbeu0qv6bbs2s v54; gm_ttggq7ng4kp3p v55; gm_thaddei6om6bp v56; gm_t9ka92sj5labh v57; gm_t3hcdie243ee3 v58; gm_tbeu0qv6bbs2s v59; gm_tl874t2atnlh3 v60; gm_tl874t2atnlh3 v61; gm_tl874t2atnlh3 v62; gm_tiilmfd16v3fc v63; gm_tcc1rq4n1avb2 v64; gm_td7fbab3thbb2 v65; gm_to8e1ootf3q7f v66; gm_tcc1rq4n1avb2 v67; uint32_t v68; uint32_t v69; void * v70; uint32_t v71; gm_tcc1rq4n1avb2 v72; uint32_t v73; uint32_t v74; uint32_t v75; gm_tl874t2atnlh3 v76; gm_taohonfcrgrgb v77; gm_tcc1rq4n1avb2 v78; } f1; } gm_t8bie9dvdanmj;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t99cgm9i6kk0v) == 24 && _Alignof(gm_t99cgm9i6kk0v) == 4 && offsetof(gm_t99cgm9i6kk0v, f0) == 0 && offsetof(gm_t99cgm9i6kk0v, f1) == 20, "layout of `?(same: bool, from: IntW, to: IntW)`");
_Static_assert(sizeof(gm_tb2uemm6mc0b8) == 464 && _Alignof(gm_tb2uemm6mc0b8) == 8 && offsetof(gm_tb2uemm6mc0b8, f0) == 0 && offsetof(gm_tb2uemm6mc0b8, f1) == 40 && offsetof(gm_tb2uemm6mc0b8, f2) == 80 && offsetof(gm_tb2uemm6mc0b8, f3) == 120 && offsetof(gm_tb2uemm6mc0b8, f4) == 160 && offsetof(gm_tb2uemm6mc0b8, f5) == 200 && offsetof(gm_tb2uemm6mc0b8, f6) == 240 && offsetof(gm_tb2uemm6mc0b8, f7) == 280 && offsetof(gm_tb2uemm6mc0b8, f8) == 288 && offsetof(gm_tb2uemm6mc0b8, f9) == 328 && offsetof(gm_tb2uemm6mc0b8, f10) == 368 && offsetof(gm_tb2uemm6mc0b8, f11) == 408 && offsetof(gm_tb2uemm6mc0b8, f12) == 448 && offsetof(gm_tb2uemm6mc0b8, f13) == 456 && offsetof(gm_tb2uemm6mc0b8, f14) == 457, "layout of `LirAnalysis`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t pe[15]; } gm_tf8kfhcnval78;
_Static_assert(sizeof(gm_tfd1kqjeh4les) == 16 && _Alignof(gm_tfd1kqjeh4les) == 4 && offsetof(gm_tfd1kqjeh4les, f0) == 0 && offsetof(gm_tfd1kqjeh4les, f1) == 2 && offsetof(gm_tfd1kqjeh4les, f2) == 4 && offsetof(gm_tfd1kqjeh4les, f3) == 8 && offsetof(gm_tfd1kqjeh4les, f4) == 12, "layout of `(op: BinOp, wide: bool, r: u32, a: u32, b: u32)`");
_Static_assert(sizeof(gm_tft6hal30snsh) == 448 && _Alignof(gm_tft6hal30snsh) == 8 && offsetof(gm_tft6hal30snsh, f0) == 0 && offsetof(gm_tft6hal30snsh, f1) == 8 && offsetof(gm_tft6hal30snsh, f2) == 16 && offsetof(gm_tft6hal30snsh, f3) == 24 && offsetof(gm_tft6hal30snsh, f4) == 64 && offsetof(gm_tft6hal30snsh, f5) == 104 && offsetof(gm_tft6hal30snsh, f6) == 144 && offsetof(gm_tft6hal30snsh, f7) == 152 && offsetof(gm_tft6hal30snsh, f8) == 192 && offsetof(gm_tft6hal30snsh, f9) == 196 && offsetof(gm_tft6hal30snsh, f10) == 200 && offsetof(gm_tft6hal30snsh, f11) == 264 && offsetof(gm_tft6hal30snsh, f12) == 304 && offsetof(gm_tft6hal30snsh, f13) == 308 && offsetof(gm_tft6hal30snsh, f14) == 312 && offsetof(gm_tft6hal30snsh, f15) == 316 && offsetof(gm_tft6hal30snsh, f16) == 320 && offsetof(gm_tft6hal30snsh, f17) == 328 && offsetof(gm_tft6hal30snsh, f18) == 368 && offsetof(gm_tft6hal30snsh, f19) == 408, "layout of `Lc`");
_Static_assert(sizeof(gm_tha5675rv512q) == 48 && _Alignof(gm_tha5675rv512q) == 8 && offsetof(gm_tha5675rv512q, f0) == 0 && offsetof(gm_tha5675rv512q, f1) == 8, "layout of `SafeViews`");
typedef struct { gm_tha5675rv512q f0; uint8_t f1; uint8_t pe[7]; } gm_tijr008e33o2m;
_Static_assert(sizeof(gm_tknqtkodnrrqf) == 36 && _Alignof(gm_tknqtkodnrrqf) == 4 && offsetof(gm_tknqtkodnrrqf, f0) == 0 && offsetof(gm_tknqtkodnrrqf, f1) == 12 && offsetof(gm_tknqtkodnrrqf, f2) == 20 && offsetof(gm_tknqtkodnrrqf, f3) == 28 && offsetof(gm_tknqtkodnrrqf, f4) == 32, "layout of `(op: Builtin, from: IntW, to: IntW, r: u32, a: u32)`");
_Static_assert(sizeof(gm_tl1d56p42ehrq) == 56 && _Alignof(gm_tl1d56p42ehrq) == 8 && offsetof(gm_tl1d56p42ehrq, f0) == 0 && offsetof(gm_tl1d56p42ehrq, f1) == 8 && offsetof(gm_tl1d56p42ehrq, f2) == 48, "layout of `Ctx`");
_Static_assert(sizeof(gm_tl2e7spmb4osd) == 6 && _Alignof(gm_tl2e7spmb4osd) == 1 && offsetof(gm_tl2e7spmb4osd, f0) == 0 && offsetof(gm_tl2e7spmb4osd, f1) == 2 && offsetof(gm_tl2e7spmb4osd, f2) == 4, "layout of `(BinOp, BinOp, BinOp)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { gm_tu78tssgij60g f0; gm_b16_8 f1; } gm_tlg23kb3oj23s;
_Static_assert(sizeof(gm_tnkql1rjn1vbj) == 24 && _Alignof(gm_tnkql1rjn1vbj) == 4 && offsetof(gm_tnkql1rjn1vbj, f0) == 0 && offsetof(gm_tnkql1rjn1vbj, f1) == 4 && offsetof(gm_tnkql1rjn1vbj, f2) == 12 && offsetof(gm_tnkql1rjn1vbj, f3) == 16 && offsetof(gm_tnkql1rjn1vbj, f4) == 20, "layout of `(op: BinOp, how: WordCmp, r: u32, a: u32, b: u32)`");
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
_Static_assert(sizeof(gm_ts9v2d95l5o0u) == 16 && _Alignof(gm_ts9v2d95l5o0u) == 4 && offsetof(gm_ts9v2d95l5o0u, f0) == 0 && offsetof(gm_ts9v2d95l5o0u, f1) == 4, "layout of `LirBin`");
_Static_assert(sizeof(gm_tsgq22mtkrem9) == 32 && _Alignof(gm_tsgq22mtkrem9) == 4 && offsetof(gm_tsgq22mtkrem9, f0) == 0 && offsetof(gm_tsgq22mtkrem9, f1) == 12 && offsetof(gm_tsgq22mtkrem9, f2) == 20 && offsetof(gm_tsgq22mtkrem9, f3) == 24 && offsetof(gm_tsgq22mtkrem9, f4) == 28, "layout of `(op: Builtin, t: IntW, r: u32, a: u32, b: u32)`");
_Static_assert(sizeof(gm_tu78tssgij60g) == 40 && _Alignof(gm_tu78tssgij60g) == 8 && offsetof(gm_tu78tssgij60g, f0) == 0 && offsetof(gm_tu78tssgij60g, f1) == 8, "layout of `Base`");
_Static_assert(sizeof(gm_t0257tk6e3t7h) == 20 && _Alignof(gm_t0257tk6e3t7h) == 4 && offsetof(gm_t0257tk6e3t7h, f0) == 0 && offsetof(gm_t0257tk6e3t7h, f1) == 16, "layout of `?LirBin`");
_Static_assert(sizeof(gm_t8bie9dvdanmj) == 56 && _Alignof(gm_t8bie9dvdanmj) == 8 && offsetof(gm_t8bie9dvdanmj, f0) == 0 && offsetof(gm_t8bie9dvdanmj, f1) == 8, "layout of `Ins`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tf8kfhcnval78) == 64 && _Alignof(gm_tf8kfhcnval78) == 16 && offsetof(gm_tf8kfhcnval78, f0) == 0 && offsetof(gm_tf8kfhcnval78, f1) == 48, "layout of `?Value`");
_Static_assert(sizeof(gm_tijr008e33o2m) == 56 && _Alignof(gm_tijr008e33o2m) == 8 && offsetof(gm_tijr008e33o2m, f0) == 0 && offsetof(gm_tijr008e33o2m, f1) == 48, "layout of `?StackFrame`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tlg23kb3oj23s) == 56 && _Alignof(gm_tlg23kb3oj23s) == 8 && offsetof(gm_tlg23kb3oj23s, f0) == 0 && offsetof(gm_tlg23kb3oj23s, f1) == 40, "layout of `Place`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
struct gm_fr_align_15fjgq1 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_bits128_jigkui4 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    unsigned __int128 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8nfeia6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dg6bggq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dt40a1a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_i0ticdn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_j41rrvu_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lts2vj6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_m2f8gtr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n5v5lop {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_p8k8bo9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_q3rmnr0 {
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
struct gm_fr_entry_hdqloaj {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_extend_07kdnvi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_ll5819n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_hashed_ckcppsd {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_3okt3uk {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* v */
    gm_b0_1 ret;
};
struct gm_fr_fn_b1hf3tu_59 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_eh7175f {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* v */
    gm_b0_1 ret;
};
struct gm_fr_fn_ggtr7l4 {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* v */
    gm_b0_1 ret;
};
struct gm_fr_fn_i7p391n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_m1d2utp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_ubgu4ku {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* v */
    gm_b0_1 ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_nfvspqq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_key_eq_l22e6mq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_hebjkbg {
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
struct gm_fr_lc_list_23jf0oo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lir_analyze_b3jo93k {
    gm_frame h;
    gm_trqfvmjtt4sij l8; /* loops */
    gm_trqfvmjtt4sij l9; /* withs */
    void * ret;
};
struct gm_fr_lir_assemble_subs_om4sm0a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lir_bin_vdmrrg1 {
    gm_frame h;
    gm_t0257tk6e3t7h ret;
};
struct gm_fr_lir_coerce_src_rh20c9r {
    gm_frame h;
    gm_t7b7esi3n9r90 l2; /* v */
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_lir_coerce_t7sb5ak {
    gm_frame h;
    gm_t99cgm9i6kk0v ret;
};
struct gm_fr_lir_compile_f0ticvq {
    gm_frame h;
    gm_ti1pf1a08scv7 l17; /* const_at */
    gm_tft6hal30snsh l23; /* c */
    void * ret;
};
struct gm_fr_lir_extend_s4uocr8 {
    gm_frame h;
    gm_trqfvmjtt4sij l7; /* marked */
    gm_trqfvmjtt4sij l14; /* offs */
    gm_trqfvmjtt4sij l15; /* sizes */
    gm_trqfvmjtt4sij l16; /* aligns */
    gm_trqfvmjtt4sij l17; /* addressed */
    gm_b0_1 ret;
};
struct gm_fr_lir_list_positions_gndlngu {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_lir_of_svqkbov {
    gm_frame h;
    gm_tnqqhluv9c9pn ret;
};
struct gm_fr_lir_op_consts_q5gvbi3 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_tlg23kb3oj23s l4; /* p */
    gm_tlg23kb3oj23s l12; /* p */
    gm_b16_8 ret;
};
struct gm_fr_lir_operands_viru7f4 {
    gm_frame h;
    gm_closure l1; /* f */
    gm_tlg23kb3oj23s l2; /* p */
    gm_tlg23kb3oj23s l3; /* p */
    gm_tlg23kb3oj23s l4; /* p */
    gm_tlg23kb3oj23s l5; /* p */
    gm_tlg23kb3oj23s l6; /* p */
    gm_tlg23kb3oj23s l8; /* p */
    gm_b0_1 ret;
};
struct gm_fr_lir_positions_lu662as {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_lir_prepare_7h2rd0v {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_lir_ret_only_52g0aee {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_lir_scratch_need_ra9tfje {
    gm_frame h;
    void * l0; /* m */
    void * l1; /* func */
    uint64_t l3; /* n */
    gm_tlg23kb3oj23s l4; /* p */
    gm_tlg23kb3oj23s l6; /* p */
    uint32_t ret;
};
struct gm_fr_lir_slots_2oh0ie5 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* born */
    gm_trqfvmjtt4sij l9; /* free */
    uint64_t l10; /* top */
    gm_trqfvmjtt4sij l14; /* later */
    gm_b0_1 ret;
};
struct gm_fr_lir_tag_hspeung {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* vals */
    gm_tn8h8p6g79tcs l7; /* v */
    gm_tqu3m2l3n8mnc ret;
};
struct gm_fr_lir_walk_7q2hhlb {
    gm_frame h;
    void * l0; /* m */
    void * l3; /* an */
    void * l4; /* loops */
    void * l5; /* withs */
    uint32_t l11; /* p */
    uint64_t l12; /* top */
    gm_tlg23kb3oj23s l17; /* pl */
    gm_tha5675rv512q l22; /* lp */
    gm_tf8kfhcnval78 l31; /* on */
    gm_trqfvmjtt4sij l35; /* kept */
    gm_b0_1 ret;
};
struct gm_fr_lir_wrap_word_flag_t4ajfts {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_list_b3cfnn8 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_bf8dj7f {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_f47t5vg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_m6i5ef0_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_p79q9bc {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_pfnl54c {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_rpfnuph {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s83jn2q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_urufktd {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mask64_vvoc1f6 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_offsets_qpt7c30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_pop_n3198fp {
    gm_frame h;
    gm_tha5675rv512q l2; /* x */
    gm_tijr008e33o2m ret;
};
struct gm_fr_pop_vk36som {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* x */
    gm_tqetrgo0q24b5 ret;
};
struct gm_fr_push_07k5jlh {
    gm_frame h;
    gm_tha5675rv512q l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7g6eqp6_2 {
    gm_frame h;
    gm_t8bie9dvdanmj l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7o6oubd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_e8rs6vf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_u46i39f {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_vd1290p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_6j13ahd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_80s6ctu_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hvk9f35 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_n3ks266 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_q7kpg21 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_timk5fn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_take_80eji1e {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_uninit_word_mahth3v {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_word_bits_28rat0h {
    gm_frame h;
    uint64_t ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92_2(const uint8_t *a, const uint8_t *b);
inline bool gm_eqcmo75g2ssd(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) uint64_t gm_f_align_15fjgq1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t9av822btjq16 gm_f_arith_kind_muj23pr(gm_ts6oqppjh0ba3 a0);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0);
__attribute__((aligned(4))) void gm_f_context_l4fgtfp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_dst_of_c0rv8d0(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8nfeia6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dg6bggq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dt40a1a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_i0ticdn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lts2vj6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_m2f8gtr(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n5v5lop(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_p8k8bo9(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_q3rmnr0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_hdqloaj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_07kdnvi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_ckcppsd(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_3okt3uk(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_59(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_eh7175f(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_ggtr7l4(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_i7p391n(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_m1d2utp(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_ubgu4ku(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_for_each_value_j9v56m8(void * a0, gm_closure a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_nfvspqq(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) void gm_f_hash_map_7dqhv02(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_tg5lql6itufk7 gm_f_int_w_a8oe7le(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_float_op_6co8naj(gm_ts6oqppjh0ba3 a0);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_l22e6mq(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hebjkbg(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint64_t gm_f_lc_inst_t10upan(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_list_23jf0oo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_lir_analyze_b3jo93k(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lir_assemble_subs_om4sm0a(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_lir_bin_vdmrrg1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3);
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_lir_coerce_src_rh20c9r(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_lir_coerce_t7sb5ak(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tmn7n0n9raou5 a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_lir_compile_f0ticvq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t3mf58gv9kf3n a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lir_extend_s4uocr8(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) uint32_t gm_f_lir_list_positions_gndlngu(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_lir_of_svqkbov(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_lir_op_consts_q5gvbi3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_lir_operands_viru7f4(void * a0, gm_closure a1);
__attribute__((aligned(4))) uint32_t gm_f_lir_positions_lu662as(void * a0);
__attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_lir_prepare_7h2rd0v(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lir_ret_only_52g0aee(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_lir_scratch_need_ra9tfje(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lir_slots_2oh0ie5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_lir_tag_hspeung(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lir_walk_7q2hhlb(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, void * a4, void * a5, gm_b16_8 a6);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lir_wrap_word_flag_t4ajfts(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_list_b3cfnn8(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_bf8dj7f(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_f47t5vg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_m6i5ef0_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p79q9bc(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pfnl54c(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rpfnuph(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_urufktd(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_lower_rh7s5j6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_mask64_vvoc1f6(uint32_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) void * gm_f_new_0biev0o_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_h958fsk(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_po647gr(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_uiusob6(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_qpt7c30(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_place_type_5jm3hnm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_n3198fp(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_vk36som(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_07k5jlh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e8rs6vf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u46i39f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_6j13ahd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_n3ks266(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q7kpg21(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_timk5fn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_swap_remove_2a59hfv(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) uint64_t gm_f_take_80eji1e(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint64_t gm_f_uninit_word_mahth3v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_union_def_h8mvf4t(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_value_type_p69quvj(void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_vm_assemble_k5irtcr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) uint64_t gm_f_word_bits_28rat0h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
__attribute__((aligned(4))) gm_tbgiuvo2j5vcs gm_f_word_cmp_s2rbdbn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf(const void * a0);
inline uint64_t gm_hashb2nno7n67r(const uint8_t *v, uint64_t h);
extern const gm_ch3g3buh6cp_t gm_ch3g3buh6cp[1] __attribute__((aligned(8)));
extern const gm_k3iblj1j3pp_t gm_k3iblj1j3pp[1] __attribute__((aligned(8)));
extern const gm_ka5jrrkpb0m_t gm_ka5jrrkpb0m[1] __attribute__((aligned(8)));
extern const gm_kf24ji180ne_t gm_kf24ji180ne[1] __attribute__((aligned(8)));
extern const gm_kq9hk6r9m7a_t gm_kq9hk6r9m7a[1] __attribute__((aligned(8)));
extern const gm_ks8uc9groec_t gm_ks8uc9groec[1] __attribute__((aligned(8)));
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcbu4asq8trfta[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srch12rfrebvus5[];
extern const char gm_srcib2fud1eu3hn[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srct8vis9r8b4d9[];
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint16_t, a) == GM_LD(uint16_t, b);
}
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eqbqb4gb1d92_2(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)1) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)2) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)3) return gm_eqehhdtpeti1(a + 1, b + 1);
    return true;
}
inline bool gm_eqcmo75g2ssd(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)4) return gm_eq467d5cm1d5(a + 4, b + 4);
    return true;
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8nfeia6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8nfeia6 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dg6bggq(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dg6bggq F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 136)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dt40a1a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dt40a1a F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_i0ticdn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_i0ticdn F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_j41rrvu_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lts2vj6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lts2vj6 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_m2f8gtr(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_m2f8gtr F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n5v5lop(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_n5v5lop F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 20)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_p8k8bo9(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_p8k8bo9 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_q3rmnr0(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_q3rmnr0 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_hdqloaj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2) {
    struct gm_fr_entry_hdqloaj F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    uint32_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 533u);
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
    uint64_t t7 = gm_f_key_hash_hebjkbg(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_ckcppsd(t8, t9, t10);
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
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 16) + 8);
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
        gm_b0_1 t29 = gm_f_grow_nfvspqq((void *)NULL, cx, NULL, t28);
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
    uint64_t t63 = gm_l1;
    uint32_t t64 = gm_l2;
    gm_tn68el8d14vku t65;
    GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_tn68el8d14vku, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_07kdnvi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_07kdnvi F;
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
        gm_b0_1 t16 = gm_f_regrow_hkmvuvc((void *)NULL, cx, NULL, t13, t14, t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ll5819n F;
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 8);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_ckcppsd(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_ckcppsd F;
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
                            uint8_t t62 = gm_f_key_eq_l22e6mq(t60, t61);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_59(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_59 F;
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
    uint64_t t6 = gm_f_key_hash_hebjkbg(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_eh7175f(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_fn_eh7175f F;
    uint32_t gm_l1; /* t */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&F.l0) + 16));
            gm_l1 = t6;
            gm_closure t7 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_lir_operands_viru7f4 *)((&F.h)->up))->l1));
            uint32_t t8 = gm_l1;
            gm_closure t9 = t7;
            gm_node *ccx10 = t9.cx;
            void * t11 = t9.code;
            gm_b0_1 t12;
            if (GM_PTR_TAGGED(t11)) {
                ((void (*)(uint32_t))GM_PTR_UNTAG(t11))(t8);
            } else {
                t12 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t11)(t9.env, ccx10, NULL, t8);
            }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_m1d2utp(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_m1d2utp F;
    uint32_t gm_l0; /* t */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l5));
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l12));
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcbu4asq8trfta, 299, 53);
    void * t6 = (void *)(((uint8_t *)t3) + (uintptr_t)t5 * 40);
    uint32_t t7 = gm_l0;
    gm_b0_1 t8 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_nfvspqq(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_nfvspqq F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_59));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_l22e6mq(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_l22e6mq F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_hebjkbg(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_hebjkbg F;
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
    uint64_t t14 = gm_hashb2nno7n67r(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_list_23jf0oo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_list_23jf0oo F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t5 = gm_l2;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t7 = (t5 < t6);
            if (!t7) {
                goto gm_lb1;
            }
            {
                uint64_t t8 = gm_l2;
                void * t9 = gm_l0;
                gm_b16_8 t10 = gm_l1;
                uint64_t t11 = gm_l2;
                uint64_t t12 = gm_f_lc_inst_t10upan((void *)NULL, cx, NULL, t9, t10, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t r13; bool o14 = __builtin_add_overflow(t8, t12, &r13);
                if (o14) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 277, 9);
                uint64_t t15 = r13;
                gm_l2 = t15;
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
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_lir_coerce_src_rh20c9r(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lir_coerce_src_rh20c9r F;
    void * gm_l0; /* func */
    void * gm_l1; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 58u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk gm_l3;
    void * t5 = gm_l1;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)6ULL));
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((((uint8_t *)t5) + 16) + 16), 48);
            }
            {
                void * t8 = gm_l0;
                gm_t88rcucg1b7uk t9 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t8, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l2))));
                gm_l3 = t9;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_t88rcucg1b7uk t10;
            GM_ST(uint32_t, ((uint8_t *)&t10 + 0), ((uint32_t)0ULL));
            gm_l3 = t10;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 494, 73);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lir_ret_only_52g0aee(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lir_ret_only_52g0aee F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_m6i5ef0_2((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_t8bie9dvdanmj t4;
        memset(&t4, 0, sizeof t4);
        GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)73ULL));
        gm_b0_1 t5 = gm_f_push_7g6eqp6_2((void *)NULL, cx, NULL, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) void gm_f_list_b3cfnn8(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_b3cfnn8 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dt40a1a();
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
inline __attribute__((aligned(4))) void gm_f_list_bf8dj7f(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_bf8dj7f F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_m2f8gtr();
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
inline __attribute__((aligned(4))) void gm_f_list_f47t5vg(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_f47t5vg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_p8k8bo9();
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
inline __attribute__((aligned(4))) void gm_f_list_m6i5ef0_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_m6i5ef0_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_j41rrvu_2();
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
inline __attribute__((aligned(4))) void gm_f_list_p79q9bc(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p79q9bc F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lts2vj6();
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
inline __attribute__((aligned(4))) void gm_f_list_pfnl54c(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pfnl54c F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n5v5lop();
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
inline __attribute__((aligned(4))) void gm_f_list_rpfnuph(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rpfnuph F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_q3rmnr0();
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
inline __attribute__((aligned(4))) void gm_f_list_urufktd(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_urufktd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_i0ticdn();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_mask64_vvoc1f6(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mask64_vvoc1f6 F;
    uint32_t gm_l0; /* bits */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l1;
    uint32_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint32_t)64ULL));
    if (t3) {
        uint64_t t4 = (uint64_t)~((uint64_t)0ULL);
        gm_l1 = t4;
    } else {
        uint32_t t5 = gm_l0;
        uint64_t t6 = (uint64_t)t5;
        unsigned __int128 n7 = (unsigned __int128)t6;
        if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_srch12rfrebvus5, 7, 66);
        uint64_t t8 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n7);
        uint64_t t9 = (uint64_t)((uint64_t)t8 - (uint64_t)((uint64_t)1ULL));
        gm_l1 = t9;
    }
    uint64_t t10 = gm_l1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_n3198fp(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_n3198fp F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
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
        memset(&(*(gm_tijr008e33o2m *)gm_out), 0, sizeof (*(gm_tijr008e33o2m *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t x12 = t9;
        uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t13 = r10;
        if ((uintptr_t)t13 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t13, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 48), 48);
    }
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t15) + 8));
    uint64_t t18 = gm_l1;
    uint64_t x21 = t18;
    uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
    if (o20) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t22 = r19;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t17) gm_trap_slice(t23, t24, t17, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t25 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_tha5675rv512q t27 = GM_LD(gm_tha5675rv512q, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tijr008e33o2m *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tijr008e33o2m *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tijr008e33o2m *)gm_out) + 52, 0);
        GM_ST(gm_tha5675rv512q, ((uint8_t *)&(*(gm_tijr008e33o2m *)gm_out)), t27);
        ((uint8_t *)&(*(gm_tijr008e33o2m *)gm_out))[48] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_vk36som(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_vk36som F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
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
        memset(&(*(gm_tqetrgo0q24b5 *)gm_out), 0, sizeof (*(gm_tqetrgo0q24b5 *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t x12 = t9;
        uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t13 = r10;
        if ((uintptr_t)t13 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t13, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 40), 40);
    }
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t15) + 8));
    uint64_t t18 = gm_l1;
    uint64_t x21 = t18;
    uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
    if (o20) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t22 = r19;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t17) gm_trap_slice(t23, t24, t17, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t25 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_trqfvmjtt4sij t27 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out)), t27);
        ((uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out))[40] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_07k5jlh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_07k5jlh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_p8k8bo9();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_timk5fn((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)a1), 48);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)&F.l1), 56);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_7o6oubd F;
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
        gm_b16_8 t9 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hvk9f35((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e8rs6vf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_push_e8rs6vf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lts2vj6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_n3ks266((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u46i39f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_u46i39f F;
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
        gm_b16_8 t9 = gm_f_empty_slice_i0ticdn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_q7kpg21((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_6j13ahd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2) {
    struct gm_fr_put_6j13ahd F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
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
    uint64_t t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_hdqloaj((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hvk9f35 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_n3ks266(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_n3ks266 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q7kpg21(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_q7kpg21 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_timk5fn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_timk5fn F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_uninit_word_mahth3v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_uninit_word_mahth3v F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t2) + 16));
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t5 = (uint8_t)(!(t4 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    if (t5) {
        F.ret = ((uint64_t)0ULL);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    uint64_t t9 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t r10; bool o11 = __builtin_mul_overflow(((uint64_t)8ULL), t9, &r10);
    if (o11) gm_trap("integer overflow in `*`", gm_srcib2fud1eu3hn, 363, 37);
    uint64_t t12 = r10;
    uint64_t t13 = (t12 < ((uint64_t)64ULL) ? t12 : ((uint64_t)64ULL));
    uint32_t t14 = (uint32_t)t13;
    uint64_t t15 = gm_f_mask64_vvoc1f6(t14);
    uint64_t t16 = (uint64_t)(((uint64_t)12297829382473034410ULL) & t15);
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
inline __attribute__((aligned(4))) uint64_t gm_f_word_bits_28rat0h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2) {
    struct gm_fr_word_bits_28rat0h F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* bits */
    GM_STACK_CHECK(&F, 100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l2;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t r6; bool o7 = __builtin_mul_overflow(((uint64_t)8ULL), t5, &r6);
    if (o7) gm_trap("integer overflow in `*`", gm_srcib2fud1eu3hn, 357, 85);
    uint64_t t8 = r6;
    uint64_t t9 = (t8 < ((uint64_t)64ULL) ? t8 : ((uint64_t)64ULL));
    uint32_t t10 = (uint32_t)t9;
    uint64_t t11 = gm_f_mask64_vvoc1f6(t10);
    uint64_t t12 = (uint64_t)(t2 & t11);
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
inline uint64_t gm_hashb2nno7n67r(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint64_t, v));
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_3okt3uk(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_fn_3okt3uk F;
    gm_t88rcucg1b7uk gm_l1; /* ty */
    uint64_t gm_l2; /* bits */
    uint64_t gm_l3; /* k */
    gm_t88rcucg1b7uk gm_l4; /* t */
    uint64_t gm_l5; /* bits */
    GM_STACK_CHECK(&F, 289u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)1ULL));
            if (!t8) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t9 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l0) + 16));
            gm_l1 = t9;
            uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)&F.l0) + 16) + 8));
            gm_l2 = t10;
            void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t12 = gm_l1;
            uint64_t t13 = gm_l2;
            uint64_t t14 = gm_f_word_bits_28rat0h((void *)NULL, cx, NULL, t11, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t14;
            uint64_t t15 = gm_l3;
            void * t16 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l3));
            gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 240));
            uint8_t t18 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t17) + 8)); i++) if (gm_eqb2nno7n67r(((uint8_t *)GM_LD(void *, ((uint8_t *)&t17))) + i * 8, ((uint8_t *)&t15))) { t18 = 1; break; }
            uint8_t t19 = (uint8_t)(!t18);
            if (t19) {
                void * t20 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l3));
                void * t21 = (void *)(((uint8_t *)t20) + 240);
                uint64_t t22 = gm_l3;
                gm_b0_1 t23 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t21, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)3ULL));
            if (!t25) {
                goto gm_lb3;
            }
            void * t26 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l3));
            gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t26) + 240));
            uint8_t t28 = 0;
            uint64_t t29 = ((uint64_t)0ULL);
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t27) + 8)); i++) if (gm_eqb2nno7n67r(((uint8_t *)GM_LD(void *, ((uint8_t *)&t27))) + i * 8, ((uint8_t *)&t29))) { t28 = 1; break; }
            uint8_t t30 = (uint8_t)(!t28);
            if (t30) {
                void * t31 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l3));
                void * t32 = (void *)(((uint8_t *)t31) + 240);
                gm_b0_1 t33 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t32, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)4ULL));
            if (!t35) {
                goto gm_lb4;
            }
            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l0) + 16));
            gm_l4 = t36;
            void * t37 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t38 = gm_l4;
            uint64_t t39 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t37, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t40 = (t39 <= ((uint64_t)8ULL));
            if (t40) {
                void * t41 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l0));
                gm_t88rcucg1b7uk t42 = gm_l4;
                uint64_t t43 = gm_f_uninit_word_mahth3v((void *)NULL, cx, NULL, t41, t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l5 = t43;
                uint64_t t44 = gm_l5;
                void * t45 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l3));
                gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t45) + 240));
                uint8_t t47 = 0;
                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t46) + 8)); i++) if (gm_eqb2nno7n67r(((uint8_t *)GM_LD(void *, ((uint8_t *)&t46))) + i * 8, ((uint8_t *)&t44))) { t47 = 1; break; }
                uint8_t t48 = (uint8_t)(!t47);
                if (t48) {
                    void * t49 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l3));
                    void * t50 = (void *)(((uint8_t *)t49) + 240);
                    uint64_t t51 = gm_l5;
                    gm_b0_1 t52 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t50, t51);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 305, 13);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_eh7175f(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ggtr7l4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_fn_ggtr7l4 F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)2ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l0) + 16));
            gm_l1 = t8;
            uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_lir_scratch_need_ra9tfje *)((&F.h)->up))->l3));
            void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_scratch_need_ra9tfje *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t11 = gm_l1;
            uint64_t t12 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t r13; bool o14 = __builtin_add_overflow(t12, ((uint64_t)7ULL), &r13);
            if (o14) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 438, 35);
            uint64_t t15 = r13;
            if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcbu4asq8trfta, 438, 34);
            uint64_t t16 = (uint64_t)(t15 / ((uint64_t)8ULL));
            uint64_t r17; bool o18 = __builtin_mul_overflow(t16, ((uint64_t)8ULL), &r17);
            if (o18) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 438, 34);
            uint64_t t19 = r17;
            uint64_t r20; bool o21 = __builtin_add_overflow(t9, t19, &r20);
            if (o21) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 438, 29);
            uint64_t t22 = r20;
            GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_lir_scratch_need_ra9tfje *)((&F.h)->up))->l3), t22);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)4ULL));
            if (!t24) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l0) + 16));
            gm_l2 = t25;
            void * t26 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_scratch_need_ra9tfje *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t27 = gm_l2;
            uint64_t t28 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t26, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t29 = (t28 > ((uint64_t)8ULL));
            if (t29) {
                uint64_t t30 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_lir_scratch_need_ra9tfje *)((&F.h)->up))->l3));
                void * t31 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_scratch_need_ra9tfje *)((&F.h)->up))->l0));
                gm_t88rcucg1b7uk t32 = gm_l2;
                uint64_t t33 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t31, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)7ULL), &r34);
                if (o35) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 439, 52);
                uint64_t t36 = r34;
                if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcbu4asq8trfta, 439, 51);
                uint64_t t37 = (uint64_t)(t36 / ((uint64_t)8ULL));
                uint64_t r38; bool o39 = __builtin_mul_overflow(t37, ((uint64_t)8ULL), &r38);
                if (o39) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 439, 51);
                uint64_t t40 = r38;
                uint64_t r41; bool o42 = __builtin_add_overflow(t30, t40, &r41);
                if (o42) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 439, 46);
                uint64_t t43 = r41;
                GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_lir_scratch_need_ra9tfje *)((&F.h)->up))->l3), t43);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 437, 9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_i7p391n(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_i7p391n F;
    uint32_t gm_l0; /* t */
    void * gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* k */
    GM_STACK_CHECK(&F, 327u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t7 = gm_l0;
    uint64_t t8 = (uint64_t)t7;
    void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l3));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 40) + 8));
    uint8_t t11 = (t8 >= t10);
    if (t11) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l3));
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 40));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 40) + 8));
    uint32_t t15 = gm_l0;
    if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcbu4asq8trfta, 286, 13);
    void * t16 = (void *)(((uint8_t *)t13) + (uintptr_t)t15 * 4);
    gm_l1 = t16;
    void * t17 = gm_l1;
    void * t18 = gm_l1;
    uint32_t t19 = GM_LD(uint32_t, ((uint8_t *)t18));
    uint32_t r20; bool o21 = __builtin_add_overflow(t19, ((uint32_t)1ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 286, 13);
    uint32_t t22 = r20;
    GM_ST(uint32_t, ((uint8_t *)t17), t22);
    void * t23 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l3));
    void * t24 = GM_LD(void *, (((uint8_t *)t23) + 80));
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 80) + 8));
    uint32_t t26 = gm_l0;
    if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srcbu4asq8trfta, 287, 13);
    uint32_t t27 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l11));
    GM_ST(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4), t27);
    gm_l3 = ((uint64_t)0ULL);
    void * t28 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l4));
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 8));
    gm_l2 = t29;
    {
        for (;;) {
            uint64_t t30 = gm_l3;
            uint64_t t31 = gm_l2;
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t33 = gm_l3;
                        gm_l4 = t33;
                        void * t34 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l4));
                        void * t35 = GM_LD(void *, ((uint8_t *)t34));
                        uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)t34) + 8));
                        uint64_t t37 = gm_l4;
                        if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srcbu4asq8trfta, 290, 20);
                        uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)t35) + (uintptr_t)t37 * 48));
                        void * t39 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l3));
                        void * t40 = GM_LD(void *, ((uint8_t *)t39));
                        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)t39) + 8));
                        uint32_t t42 = gm_l0;
                        if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcbu4asq8trfta, 290, 37);
                        uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)t40) + (uintptr_t)t42 * 4));
                        uint8_t t44 = (t38 > t43);
                        if (t44) {
                            void * t45 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_walk_7q2hhlb *)((&F.h)->up))->l4));
                            void * t46 = GM_LD(void *, ((uint8_t *)t45));
                            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)t45) + 8));
                            uint64_t t48 = gm_l4;
                            if ((uintptr_t)t48 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t48, t47, gm_srcbu4asq8trfta, 291, 21);
                            void * t49 = (void *)((((uint8_t *)t46) + (uintptr_t)t48 * 48) + 8);
                            uint32_t t50 = gm_l0;
                            gm_b0_1 t51 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t49, t50);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb1;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 289, 13);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t52 = gm_l3;
            uint64_t t53 = (uint64_t)((uint64_t)t52 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t53;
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_m1d2utp(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ubgu4ku(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_fn_ubgu4ku F;
    uint64_t gm_l1; /* k */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_scratch_need_ra9tfje *)((&F.h)->up))->l0));
    void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_scratch_need_ra9tfje *)((&F.h)->up))->l1));
    gm_t88rcucg1b7uk t6 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t5, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l0))));
    uint64_t t7 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t4, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t7;
    {
        {
            uint64_t t8 = gm_l1;
            uint8_t t9 = (t8 > ((uint64_t)0ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint64_t t10 = gm_l1;
            uint8_t t11 = (t10 <= ((uint64_t)8ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_lir_scratch_need_ra9tfje *)((&F.h)->up))->l3));
            uint64_t r13; bool o14 = __builtin_add_overflow(t12, ((uint64_t)8ULL), &r13);
            if (o14) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 447, 35);
            uint64_t t15 = r13;
            GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_lir_scratch_need_ra9tfje *)((&F.h)->up))->l3), t15);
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
__attribute__((aligned(4))) void * gm_f_lir_analyze_b3jo93k(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_lir_analyze_b3jo93k F;
    void * gm_l0; /* m */
    void * gm_l1; /* info */
    void * gm_l2; /* func */
    void * gm_l3; /* an */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l10; /* <tmp> */
    uint32_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* t */
    uint32_t gm_l15; /* r */
    GM_STACK_CHECK(&F, 1808u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t22;
        gm_f_list_go2qg0b((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t23;
        gm_f_list_go2qg0b((void *)&t23, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t24;
        gm_f_list_go2qg0b((void *)&t24, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t25;
        gm_f_list_go2qg0b((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t26;
        gm_f_list_urufktd((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t27;
        gm_f_list_urufktd((void *)&t27, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t28;
        gm_f_list_kl0t9m0((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t29;
        gm_f_list_go2qg0b((void *)&t29, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t30;
        gm_f_list_go2qg0b((void *)&t30, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t31;
        gm_f_list_go2qg0b((void *)&t31, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t32;
        gm_f_list_go2qg0b((void *)&t32, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tb2uemm6mc0b8 t33;
        GM_ST(uint32_t, (uint8_t *)&t33 + 284, 0);
        GM_ST(uint16_t, (uint8_t *)&t33 + 458, 0);
        GM_ST(uint32_t, (uint8_t *)&t33 + 460, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 0), t22);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 40), t23);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 80), t24);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 120), t25);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 160), t26);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 200), t27);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 240), t28);
        GM_ST(uint32_t, ((uint8_t *)&t33 + 280), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 288), t29);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 328), t30);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 368), t31);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 408), t32);
        GM_ST(uint64_t, ((uint8_t *)&t33 + 448), ((uint64_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t33 + 456), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t33 + 457), ((uint8_t)0));
        void * t34 = gm_f_new_h958fsk((void *)NULL, cx, NULL, &t33, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3iblj1j3pp)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t34;
    }
    void * t35 = gm_l2;
    gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t35) + 24));
    gm_l4 = t36;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t37 = gm_l5;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t39 = (t37 < t38);
            if (!t39) {
                goto gm_lb1;
            }
            {
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t42 = gm_l5;
                {
                    {
                        void * t43 = gm_l3;
                        void * t44 = (void *)((uint8_t *)t43);
                        gm_b0_1 t45 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t44, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t46 = gm_l3;
                        void * t47 = (void *)(((uint8_t *)t46) + 40);
                        gm_b0_1 t48 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t47, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t49 = gm_l3;
                        void * t50 = (void *)(((uint8_t *)t49) + 80);
                        gm_b0_1 t51 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t50, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t52 = gm_l3;
                        void * t53 = (void *)(((uint8_t *)t52) + 120);
                        gm_b0_1 t54 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t53, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t55 = gm_l3;
                        void * t56 = (void *)(((uint8_t *)t55) + 288);
                        gm_b0_1 t57 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t56, ((uint32_t)4294967295ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 247, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t58 = gm_l5;
            uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t59;
        }
    }
gm_lb1:;
    void * t60 = gm_l2;
    gm_b16_8 t61 = GM_LD(gm_b16_8, (((uint8_t *)t60) + 8));
    gm_l6 = t61;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t62 = gm_l7;
            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t64 = (t62 < t63);
            if (!t64) {
                goto gm_lb6;
            }
            {
                void * t65 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t67 = gm_l7;
                {
                    {
                        void * t68 = gm_l3;
                        void * t69 = (void *)(((uint8_t *)t68) + 200);
                        gm_trqfvmjtt4sij t70;
                        gm_f_list_go2qg0b((void *)&t70, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t71 = gm_f_push_u46i39f((void *)NULL, cx, NULL, t69, &t70);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 254, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t72 = gm_l7;
            uint64_t t73 = (uint64_t)((uint64_t)t72 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t73;
        }
    }
gm_lb6:;
    {
        gm_trqfvmjtt4sij t74;
        gm_f_list_f47t5vg((void *)&t74, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t74;
    }
    {
        gm_trqfvmjtt4sij t75;
        gm_f_list_urufktd((void *)&t75, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t75;
    }
    void * t76 = gm_l0;
    void * t77 = gm_l1;
    void * t78 = gm_l2;
    void * t79 = gm_l3;
    void * t80 = (void *)((uint8_t *)&F.l8);
    void * t81 = (void *)((uint8_t *)&F.l9);
    void * t82 = gm_l2;
    gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)t82) + 48));
    gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
    gm_b0_1 t85 = gm_f_lir_walk_7q2hhlb((void *)NULL, cx, NULL, t76, t77, t78, t79, t80, t81, t84);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = ((uint32_t)0ULL);
    void * t86 = gm_l3;
    uint32_t t87 = GM_LD(uint32_t, (((uint8_t *)t86) + 280));
    uint32_t r88; bool o89 = __builtin_add_overflow(t87, ((uint32_t)1ULL), &r88);
    if (o89) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 258, 17);
    uint32_t t90 = r88;
    gm_l10 = t90;
    {
        for (;;) {
            uint32_t t91 = gm_l11;
            uint32_t t92 = gm_l10;
            uint8_t t93 = (t91 < t92);
            if (!t93) {
                goto gm_lb11;
            }
            {
                {
                    {
                        void * t94 = gm_l3;
                        void * t95 = (void *)(((uint8_t *)t94) + 160);
                        gm_trqfvmjtt4sij t96;
                        gm_f_list_go2qg0b((void *)&t96, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t97 = gm_f_push_u46i39f((void *)NULL, cx, NULL, t95, &t96);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 258, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint32_t t98 = gm_l11;
            uint32_t t99 = (uint32_t)((uint32_t)t98 + (uint32_t)((uint32_t)1ULL));
            gm_l11 = t99;
        }
    }
gm_lb11:;
    gm_l13 = ((uint64_t)0ULL);
    void * t100 = gm_l2;
    uint64_t t101 = GM_LD(uint64_t, ((((uint8_t *)t100) + 24) + 8));
    gm_l12 = t101;
    {
        for (;;) {
            uint64_t t102 = gm_l13;
            uint64_t t103 = gm_l12;
            uint8_t t104 = (t102 < t103);
            if (!t104) {
                goto gm_lb16;
            }
            {
                {
                    {
                        uint64_t t105 = gm_l13;
                        gm_l14 = t105;
                        void * t106 = gm_l3;
                        void * t107 = GM_LD(void *, (((uint8_t *)t106) + 80));
                        uint64_t t108 = GM_LD(uint64_t, ((((uint8_t *)t106) + 80) + 8));
                        uint64_t t109 = gm_l14;
                        if ((uintptr_t)t109 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t109, t108, gm_srcbu4asq8trfta, 260, 14);
                        uint32_t t110 = GM_LD(uint32_t, (((uint8_t *)t107) + (uintptr_t)t109 * 4));
                        gm_l15 = t110;
                        void * t111 = gm_l3;
                        void * t112 = GM_LD(void *, (((uint8_t *)t111) + 120));
                        uint64_t t113 = GM_LD(uint64_t, ((((uint8_t *)t111) + 120) + 8));
                        uint64_t t114 = gm_l14;
                        if ((uintptr_t)t114 >= (uintptr_t)(t113)) gm_trap_index((uintptr_t)t114, t113, gm_srcbu4asq8trfta, 261, 9);
                        uint32_t t115 = gm_l15;
                        GM_ST(uint32_t, (((uint8_t *)t112) + (uintptr_t)t114 * 4), t115);
                        void * t116 = gm_l3;
                        void * t117 = GM_LD(void *, (((uint8_t *)t116) + 160));
                        uint64_t t118 = GM_LD(uint64_t, ((((uint8_t *)t116) + 160) + 8));
                        uint32_t t119 = gm_l15;
                        if ((uintptr_t)t119 >= (uintptr_t)(t118)) gm_trap_index((uintptr_t)t119, t118, gm_srcbu4asq8trfta, 262, 9);
                        void * t120 = (void *)(((uint8_t *)t117) + (uintptr_t)t119 * 40);
                        uint64_t t121 = gm_l14;
                        if (!((uint64_t)(t121) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbu4asq8trfta, 262, 26);
                        uint32_t t122 = (uint32_t)t121;
                        gm_b0_1 t123 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t120, t122);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb19;
                    }
gm_lb20:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 259, 5);
                }
gm_lb19:;
            }
gm_lb18:;
            uint64_t t124 = gm_l13;
            uint64_t t125 = (uint64_t)((uint64_t)t124 + (uint64_t)((uint64_t)1ULL));
            gm_l13 = t125;
        }
    }
gm_lb16:;
    void * t126 = gm_l0;
    void * t127 = gm_l2;
    void * t128 = gm_l3;
    gm_b0_1 t129 = gm_f_lir_slots_2oh0ie5((void *)NULL, cx, NULL, t126, t127, t128);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t130 = gm_l3;
    F.ret = t130;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lir_assemble_subs_om4sm0a(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_lir_assemble_subs_om4sm0a F;
    void * gm_l0; /* m */
    void * gm_l1; /* info */
    void * gm_l2; /* code */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    void * gm_l5; /* s */
    GM_STACK_CHECK(&F, 221u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t7 = gm_l2;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 144));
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
                        void * t15 = GM_LD(void *, (((uint8_t *)t12) + (uintptr_t)t14 * 8));
                        gm_l5 = t15;
                        void * t16 = gm_l0;
                        void * t17 = gm_l1;
                        void * t18 = gm_l5;
                        gm_b0_1 t19 = gm_f_vm_assemble_k5irtcr((void *)NULL, cx, NULL, t16, t17, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t20 = gm_l5;
                        void * t21 = gm_l2;
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 104));
                        GM_ST(uint64_t, (((uint8_t *)t20) + 104), t22);
                        void * t23 = gm_l5;
                        void * t24 = gm_l2;
                        uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)t24) + 88));
                        GM_ST(uint32_t, (((uint8_t *)t23) + 88), t25);
                        void * t26 = gm_l5;
                        GM_ST(uint8_t, (((uint8_t *)t26) + 32), ((uint8_t)0));
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 231, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t27 = gm_l4;
            uint64_t t28 = (uint64_t)((uint64_t)t27 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t28;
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
__attribute__((aligned(4))) void gm_f_lir_bin_vdmrrg1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3) {
    struct gm_fr_lir_bin_vdmrrg1 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* rt */
    gm_ts6oqppjh0ba3 gm_l3; /* op */
    gm_tmn7n0n9raou5 gm_l4; /* how */
    gm_ttovhfee8mf28 gm_l5; /* w */
    gm_tqs5p4n2tq19v gm_l6; /* k */
    uint16_t gm_l7; /* width */
    GM_STACK_CHECK(&F, 420u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tbgiuvo2j5vcs gm_l8;
    gm_tg5lql6itufk7 gm_l9;
    uint8_t gm_l10;
    gm_tg5lql6itufk7 gm_l11;
    gm_t9av822btjq16 gm_l12;
    gm_tlehlk3mrhb8h gm_l13;
    gm_ts6oqppjh0ba3 t15 = gm_l3;
    gm_ts6oqppjh0ba3 t16;
    GM_ST(uint8_t, (uint8_t *)&t16 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)10ULL));
    gm_ts6oqppjh0ba3 t17;
    GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)11ULL));
    gm_ts6oqppjh0ba3 t18;
    GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)12ULL));
    gm_ts6oqppjh0ba3 t19;
    GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)13ULL));
    gm_t6htphat2tk14 t20;
    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t20 + 0), t16);
    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t20 + 2), t17);
    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t20 + 4), t18);
    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t20 + 6), t19);
    uint8_t t21 = 0;
    if (gm_eqbqb4gb1d92_2(((uint8_t *)&t20) + 0, ((uint8_t *)&t15))) t21 = 1;
    if (gm_eqbqb4gb1d92_2(((uint8_t *)&t20) + 2, ((uint8_t *)&t15))) t21 = 1;
    if (gm_eqbqb4gb1d92_2(((uint8_t *)&t20) + 4, ((uint8_t *)&t15))) t21 = 1;
    if (gm_eqbqb4gb1d92_2(((uint8_t *)&t20) + 6, ((uint8_t *)&t15))) t21 = 1;
    uint8_t t22 = (uint8_t)(t21);
    if (t22) {
        void * t23 = gm_l0;
        gm_t88rcucg1b7uk t24 = gm_l1;
        gm_tbgiuvo2j5vcs t25 = gm_f_word_cmp_s2rbdbn((void *)NULL, cx, NULL, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t25;
        uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
        if (t26) {
            gm_tmn7n0n9raou5 t27 = GM_LD(gm_tmn7n0n9raou5, ((uint8_t *)&gm_l8));
            gm_l4 = t27;
        } else {
            memset(&(*(gm_t0257tk6e3t7h *)gm_out), 0, sizeof (*(gm_t0257tk6e3t7h *)gm_out));
            goto gm_fdone;
        }
        gm_tmn7n0n9raou5 t28 = gm_l4;
        gm_ts9v2d95l5o0u t29;
        GM_ST(uint8_t, (uint8_t *)&t29 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t29 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 12, 0);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)2ULL));
        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t29 + 4), t28);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out) + 18, 0);
        GM_ST(gm_ts9v2d95l5o0u, ((uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out)), t29);
        ((uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    {
        {
            void * t30 = gm_l0;
            gm_t88rcucg1b7uk t31 = gm_l1;
            gm_tg5lql6itufk7 t32 = gm_f_int_w_a8oe7le((void *)NULL, cx, NULL, t30, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t32;
            uint8_t t33 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
            if (!t33) {
                goto gm_lb2;
            }
            gm_ttovhfee8mf28 t34 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l9));
            gm_l5 = t34;
            void * t35 = gm_l0;
            gm_t88rcucg1b7uk t36 = gm_l2;
            gm_tg5lql6itufk7 t37 = gm_f_int_w_a8oe7le((void *)NULL, cx, NULL, t35, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t37;
            {
                {
                    uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                    if (t38) {
                        goto gm_lb4;
                    }
                    gm_l10 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l10 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 565, 12);
            }
gm_lb3:;
            uint8_t t39 = gm_l10;
            if (t39) {
                memset(&(*(gm_t0257tk6e3t7h *)gm_out), 0, sizeof (*(gm_t0257tk6e3t7h *)gm_out));
                goto gm_fdone;
            }
            {
                {
                    gm_ts6oqppjh0ba3 t40 = gm_l3;
                    gm_t9av822btjq16 t41 = gm_f_arith_kind_muj23pr(t40);
                    gm_l12 = t41;
                    uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l12))[2] != 0);
                    if (!t42) {
                        goto gm_lb7;
                    }
                    gm_tqs5p4n2tq19v t43 = GM_LD(gm_tqs5p4n2tq19v, ((uint8_t *)&gm_l12));
                    gm_l6 = t43;
                    uint8_t t44 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 1));
                    gm_ttovhfee8mf28 t46 = gm_l5;
                    gm_tb2ddmnht4nfu t47;
                    GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t47 + 0), t44);
                    GM_ST(uint8_t, ((uint8_t *)&t47 + 1), t45);
                    GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t47 + 4), t46);
                    gm_ts9v2d95l5o0u t48;
                    GM_ST(uint8_t, (uint8_t *)&t48 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t48 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_tb2ddmnht4nfu, ((uint8_t *)&t48 + 4), t47);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out) + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out) + 18, 0);
                    GM_ST(gm_ts9v2d95l5o0u, ((uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out)), t48);
                    ((uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out))[16] = 1;
                    goto gm_fdone;
                }
gm_lb7:;
            }
gm_lb6:;
            gm_ttovhfee8mf28 t49 = gm_l5;
            gm_ts9v2d95l5o0u t50;
            GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t50 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t50 + 12, 0);
            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t50 + 4), t49);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out) + 18, 0);
            GM_ST(gm_ts9v2d95l5o0u, ((uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out)), t50);
            ((uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out))[16] = 1;
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t51 = gm_l0;
        gm_t88rcucg1b7uk t52 = gm_l1;
        gm_f_kind_htv6093((void *)&gm_l13, t51, GM_CONV(gm_csguankko4lmhd, t52));
    }
    {
        {
            uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)3ULL));
            if (!t54) {
                goto gm_lb9;
            }
            uint16_t t55 = GM_LD(uint16_t, (((uint8_t *)&gm_l13) + 8));
            gm_l7 = t55;
            {
                {
                    gm_ts6oqppjh0ba3 t56 = gm_l3;
                    uint8_t t57 = gm_f_is_float_op_6co8naj(t56);
                    if (!t57) {
                        goto gm_lb11;
                    }
                    uint16_t t58 = gm_l7;
                    gm_tuqvtbj0p3v9c t59;
                    GM_ST(uint16_t, ((uint8_t *)&t59 + 0), ((uint16_t)32ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t59 + 2), ((uint16_t)64ULL));
                    uint8_t t60 = 0;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t59) + 0, ((uint8_t *)&t58))) t60 = 1;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t59) + 2, ((uint8_t *)&t58))) t60 = 1;
                    uint8_t t61 = (uint8_t)(t60);
                    if (!t61) {
                        goto gm_lb11;
                    }
                    uint16_t t62 = gm_l7;
                    uint8_t t63 = ((t62 == ((uint16_t)64ULL)));
                    gm_ts9v2d95l5o0u t64;
                    GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t64 + 2, 0);
                    GM_ST(uint8_t, (uint8_t *)&t64 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t64 + 6, 0);
                    GM_ST(uint64_t, (uint8_t *)&t64 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)3ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t64 + 4), t63);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out) + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out) + 18, 0);
                    GM_ST(gm_ts9v2d95l5o0u, ((uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out)), t64);
                    ((uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out))[16] = 1;
                    goto gm_fdone;
                }
gm_lb11:;
            }
gm_lb10:;
            goto gm_lb8;
        }
gm_lb9:;
        {
            uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)4ULL));
            if (!t66) {
                goto gm_lb12;
            }
            gm_ts6oqppjh0ba3 t67 = gm_l3;
            gm_ts6oqppjh0ba3 t68;
            GM_ST(uint8_t, (uint8_t *)&t68 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)7ULL));
            gm_ts6oqppjh0ba3 t69;
            GM_ST(uint8_t, (uint8_t *)&t69 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)8ULL));
            gm_ts6oqppjh0ba3 t70;
            GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)9ULL));
            gm_tl2e7spmb4osd t71;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t71 + 0), t68);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t71 + 2), t69);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t71 + 4), t70);
            uint8_t t72 = 0;
            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t71) + 0, ((uint8_t *)&t67))) t72 = 1;
            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t71) + 2, ((uint8_t *)&t67))) t72 = 1;
            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t71) + 4, ((uint8_t *)&t67))) t72 = 1;
            uint8_t t73 = (uint8_t)(t72);
            if (t73) {
                gm_ts9v2d95l5o0u t74;
                GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t74 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)4ULL));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out) + 18, 0);
                GM_ST(gm_ts9v2d95l5o0u, ((uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out)), t74);
                ((uint8_t *)&(*(gm_t0257tk6e3t7h *)gm_out))[16] = 1;
                goto gm_fdone;
            }
            goto gm_lb8;
        }
gm_lb12:;
        {
            goto gm_lb8;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 569, 5);
    }
gm_lb8:;
    {
        memset(&(*(gm_t0257tk6e3t7h *)gm_out), 0, sizeof (*(gm_t0257tk6e3t7h *)gm_out));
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
extern __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_lir_coerce_src_rh20c9r(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_lir_coerce_t7sb5ak(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tmn7n0n9raou5 a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_lir_coerce_t7sb5ak F;
    void * gm_l0; /* m */
    gm_tmn7n0n9raou5 gm_l1; /* kind */
    gm_t88rcucg1b7uk gm_l2; /* from */
    gm_t88rcucg1b7uk gm_l3; /* to */
    gm_ttovhfee8mf28 gm_l4; /* a */
    gm_ttovhfee8mf28 gm_l5; /* b */
    gm_ttovhfee8mf28 gm_l6; /* w */
    GM_STACK_CHECK(&F, 356u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tg5lql6itufk7 gm_l7;
    gm_tg5lql6itufk7 gm_l8;
    gm_tmn7n0n9raou5 t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)((t5 == ((uint8_t)0ULL)));
    gm_tmn7n0n9raou5 t7;
    GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)0ULL));
    if (t6) {
        void * t8 = gm_l0;
        gm_t88rcucg1b7uk t9 = gm_l2;
        gm_tg5lql6itufk7 t10 = gm_f_int_w_a8oe7le((void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t10;
        uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
        if (t11) {
            gm_ttovhfee8mf28 t12 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l7));
            gm_l4 = t12;
        } else {
            memset(&(*(gm_t99cgm9i6kk0v *)gm_out), 0, sizeof (*(gm_t99cgm9i6kk0v *)gm_out));
            goto gm_fdone;
        }
        void * t13 = gm_l0;
        gm_t88rcucg1b7uk t14 = gm_l3;
        gm_tg5lql6itufk7 t15 = gm_f_int_w_a8oe7le((void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t15;
        uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
        if (t16) {
            gm_ttovhfee8mf28 t17 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l8));
            gm_l5 = t17;
        } else {
            memset(&(*(gm_t99cgm9i6kk0v *)gm_out), 0, sizeof (*(gm_t99cgm9i6kk0v *)gm_out));
            goto gm_fdone;
        }
        {
            gm_ttovhfee8mf28 t18 = gm_l4;
            gm_ttovhfee8mf28 t19 = gm_l5;
            gm_td3v5o1fjd2dj t20;
            GM_ST(uint8_t, (uint8_t *)&t20 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t20 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)0));
            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t20 + 4), t18);
            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t20 + 12), t19);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t99cgm9i6kk0v *)gm_out) + 21, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t99cgm9i6kk0v *)gm_out) + 22, 0);
            GM_ST(gm_td3v5o1fjd2dj, ((uint8_t *)&(*(gm_t99cgm9i6kk0v *)gm_out)), t20);
            ((uint8_t *)&(*(gm_t99cgm9i6kk0v *)gm_out))[20] = 1;
            goto gm_fdone;
        }
    }
    {
        {
            {
                gm_tmn7n0n9raou5 t21 = gm_l1;
                gm_tmn7n0n9raou5 t22;
                GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)9ULL));
                gm_tmn7n0n9raou5 t23;
                GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t23 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t23 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)11ULL));
                gm_tmn7n0n9raou5 t24;
                GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)13ULL));
                gm_tnj2fm376v8gd t25;
                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t25 + 0), t22);
                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t25 + 8), t23);
                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t25 + 16), t24);
                uint8_t t26 = 0;
                if (gm_eqcmo75g2ssd(((uint8_t *)&t25) + 0, ((uint8_t *)&t21))) t26 = 1;
                if (gm_eqcmo75g2ssd(((uint8_t *)&t25) + 8, ((uint8_t *)&t21))) t26 = 1;
                if (gm_eqcmo75g2ssd(((uint8_t *)&t25) + 16, ((uint8_t *)&t21))) t26 = 1;
                uint8_t t27 = (uint8_t)(t26);
                if (!t27) {
                    goto gm_lb2;
                }
            }
            void * t28 = gm_l0;
            gm_t88rcucg1b7uk t29 = gm_l2;
            uint64_t t30 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t31 = gm_l0;
            gm_t88rcucg1b7uk t32 = gm_l3;
            uint64_t t33 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t31, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t34 = ((t30 == t33));
            if (!t34) {
                goto gm_lb2;
            }
            void * t35 = gm_l0;
            gm_t88rcucg1b7uk t36 = gm_l3;
            uint64_t t37 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t35, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t38 = (t37 <= ((uint64_t)8ULL));
            if (!t38) {
                goto gm_lb2;
            }
            gm_ttovhfee8mf28 t39;
            GM_ST(uint8_t, (uint8_t *)&t39 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t39 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t39 + 4), ((uint32_t)64ULL));
            gm_l6 = t39;
            {
                gm_ttovhfee8mf28 t40 = gm_l6;
                gm_ttovhfee8mf28 t41 = gm_l6;
                gm_td3v5o1fjd2dj t42;
                GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t42 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)1));
                GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t42 + 4), t40);
                GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t42 + 12), t41);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t99cgm9i6kk0v *)gm_out) + 21, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t99cgm9i6kk0v *)gm_out) + 22, 0);
                GM_ST(gm_td3v5o1fjd2dj, ((uint8_t *)&(*(gm_t99cgm9i6kk0v *)gm_out)), t42);
                ((uint8_t *)&(*(gm_t99cgm9i6kk0v *)gm_out))[20] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    memset(&(*(gm_t99cgm9i6kk0v *)gm_out), 0, sizeof (*(gm_t99cgm9i6kk0v *)gm_out));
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
__attribute__((aligned(4))) void * gm_f_lir_compile_f0ticvq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t3mf58gv9kf3n a2) {
    struct gm_fr_lir_compile_f0ticvq F;
    void * gm_l0; /* m */
    void * gm_l1; /* info */
    gm_t3mf58gv9kf3n gm_l2; /* lb */
    void * gm_l3; /* func */
    void * gm_l4; /* an */
    gm_b16_8 gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l8; /* <tmp> */
    void * gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l13; /* <tmp> */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* sbase */
    uint32_t gm_l16; /* rbase */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    uint64_t gm_l21; /* v */
    uint32_t gm_l22; /* first */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* regs_off */
    uint64_t gm_l27; /* nregs */
    uint64_t gm_l28; /* size */
    gm_b16_8 gm_l29; /* <tmp> */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    gm_b16_8 gm_l32; /* <tmp> */
    void * gm_l33; /* <tmp> */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    gm_b16_8 gm_l37; /* <tmp> */
    gm_b16_8 gm_l38; /* <tmp> */
    gm_b16_8 gm_l39; /* <tmp> */
    void * gm_l40; /* code */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    void * gm_l43; /* s */
    GM_STACK_CHECK(&F, 3112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t2lqu8jsj511d gm_l44;
    void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
    gm_l3 = t17;
    void * t18 = GM_LD(void *, (((uint8_t *)&gm_l2) + 8));
    gm_l4 = t18;
    void * t19 = gm_l1;
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t19) + 136));
    uint8_t t21 = (t20 > ((uint64_t)1073741824ULL));
    if (t21) {
        void * t22 = gm_l0;
        gm_b16_8 t23 = gm_f_lir_ret_only_52g0aee((void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t23;
        gm_b16_8 t24 = gm_f_empty_slice_8nfeia6();
        gm_l6 = t24;
        gm_l7 = ((uint64_t)0ULL);
        gm_b16_8 t25 = gm_f_empty_slice_d914i5u();
        gm_l8 = t25;
        void * t26 = gm_l1;
        gm_l9 = t26;
        gm_b16_8 t27 = gm_f_empty_slice_dg6bggq();
        gm_l10 = t27;
        gm_l11 = ((uint64_t)0ULL);
        gm_l12 = ((uint64_t)8ULL);
        gm_b16_8 t28 = gm_f_empty_slice_m2f8gtr();
        gm_l13 = t28;
        gm_b16_8 t29 = gm_f_empty_slice_84b0b46();
        gm_l14 = t29;
        {
            gm_b16_8 t30 = gm_l5;
            gm_b16_8 t31 = gm_l6;
            uint64_t t32 = gm_l7;
            gm_b16_8 t33 = gm_l8;
            void * t34 = gm_l9;
            gm_b16_8 t35 = gm_l10;
            uint64_t t36 = gm_l11;
            uint64_t t37 = gm_l12;
            gm_b16_8 t38 = gm_l14;
            gm_b16_8 t39 = gm_l13;
            gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)gm_ch3g3buh6cp));
            gm_t6dju0a5d2j73 t41;
            GM_ST(uint8_t, (uint8_t *)&t41 + 33, 0);
            GM_ST(uint16_t, (uint8_t *)&t41 + 34, 0);
            GM_ST(uint32_t, (uint8_t *)&t41 + 36, 0);
            GM_ST(uint32_t, (uint8_t *)&t41 + 92, 0);
            GM_ST(uint8_t, (uint8_t *)&t41 + 161, 0);
            GM_ST(uint16_t, (uint8_t *)&t41 + 162, 0);
            GM_ST(uint32_t, (uint8_t *)&t41 + 164, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t30);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 16), t31);
            GM_ST(uint8_t, ((uint8_t *)&t41 + 32), ((uint8_t)0));
            GM_ST(uint64_t, ((uint8_t *)&t41 + 40), t32);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 48), t33);
            GM_ST(void *, ((uint8_t *)&t41 + 64), t34);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 72), t35);
            GM_ST(uint32_t, ((uint8_t *)&t41 + 88), ((uint32_t)4294967295ULL));
            GM_ST(uint64_t, ((uint8_t *)&t41 + 96), t36);
            GM_ST(uint64_t, ((uint8_t *)&t41 + 104), t37);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 112), t38);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 128), t39);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 144), t40);
            GM_ST(uint8_t, ((uint8_t *)&t41 + 160), ((uint8_t)0));
            void * t42 = gm_f_new_uiusob6((void *)NULL, cx, NULL, &t41, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kf24ji180ne)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t42;
            goto gm_fret;
        }
    }
    void * t43 = gm_l1;
    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)t43) + 128));
    uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)7ULL), &r45);
    if (o46) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 196, 15);
    uint64_t t47 = r45;
    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcbu4asq8trfta, 196, 14);
    uint64_t t48 = (uint64_t)(t47 / ((uint64_t)8ULL));
    uint64_t r49; bool o50 = __builtin_mul_overflow(t48, ((uint64_t)8ULL), &r49);
    if (o50) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 196, 14);
    uint64_t t51 = r49;
    gm_l15 = t51;
    uint64_t t52 = gm_l15;
    void * t53 = gm_l4;
    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 448));
    uint64_t r55; bool o56 = __builtin_add_overflow(t52, t54, &r55);
    if (o56) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 197, 16);
    uint64_t t57 = r55;
    uint64_t r58; bool o59 = __builtin_add_overflow(t57, ((uint64_t)7ULL), &r58);
    if (o59) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 197, 16);
    uint64_t t60 = r58;
    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcbu4asq8trfta, 197, 15);
    uint64_t t61 = (uint64_t)(t60 / ((uint64_t)8ULL));
    if (!((uint64_t)(t61) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbu4asq8trfta, 197, 14);
    uint32_t t62 = (uint32_t)t61;
    gm_l16 = t62;
    {
        gm_ti1pf1a08scv7 t63;
        gm_f_hash_map_7dqhv02((void *)&t63, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t63;
    }
    void * t64 = gm_l4;
    gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)t64) + 240));
    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
    gm_l18 = t66;
    gm_l19 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t67 = gm_l19;
            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
            uint8_t t69 = (t67 < t68);
            if (!t69) {
                goto gm_lb1;
            }
            {
                uint64_t t70 = gm_l19;
                void * t71 = GM_LD(void *, ((uint8_t *)&gm_l18));
                uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint64_t t73 = gm_l19;
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)t71) + (uintptr_t)t73 * 8));
                gm_t2lqu8jsj511d t75;
                GM_ST(uint64_t, ((uint8_t *)&t75 + 0), t70);
                GM_ST(uint64_t, ((uint8_t *)&t75 + 8), t74);
                gm_l44 = t75;
                {
                    {
                        uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)&gm_l44));
                        gm_l20 = t76;
                        uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                        gm_l21 = t77;
                        void * t78 = (void *)((uint8_t *)&F.l17);
                        uint64_t t79 = gm_l21;
                        uint32_t t80 = gm_l16;
                        uint64_t t81 = gm_l20;
                        if (!((uint64_t)(t81) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbu4asq8trfta, 199, 70);
                        uint32_t t82 = (uint32_t)t81;
                        uint32_t r83; bool o84 = __builtin_add_overflow(t80, t82, &r83);
                        if (o84) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 199, 62);
                        uint32_t t85 = r83;
                        gm_b0_1 t86 = gm_f_put_6j13ahd((void *)NULL, cx, NULL, t78, t79, t85);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 199, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t87 = gm_l19;
            uint64_t t88 = (uint64_t)((uint64_t)t87 + (uint64_t)((uint64_t)1ULL));
            gm_l19 = t88;
        }
    }
gm_lb1:;
    uint32_t t89 = gm_l16;
    void * t90 = gm_l4;
    uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t90) + 240) + 8));
    if (!((uint64_t)(t91) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbu4asq8trfta, 200, 22);
    uint32_t t92 = (uint32_t)t91;
    uint32_t r93; bool o94 = __builtin_add_overflow(t89, t92, &r93);
    if (o94) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 200, 14);
    uint32_t t95 = r93;
    gm_l22 = t95;
    {
        void * t96 = gm_l0;
        void * t97 = gm_l1;
        void * t98 = gm_l3;
        gm_trqfvmjtt4sij t99;
        gm_f_list_m6i5ef0_2((void *)&t99, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t100;
        gm_f_list_go2qg0b((void *)&t100, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t101;
        gm_f_list_s83jn2q((void *)&t101, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t102 = gm_l4;
        gm_trqfvmjtt4sij t103;
        gm_f_list_go2qg0b((void *)&t103, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t104 = gm_l22;
        uint32_t t105 = gm_l22;
        gm_ti1pf1a08scv7 t106 = GM_LD(gm_ti1pf1a08scv7, ((uint8_t *)&F.l17));
        gm_trqfvmjtt4sij t107;
        gm_f_list_b3cfnn8((void *)&t107, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t108 = gm_l15;
        if (!((uint64_t)(t108) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbu4asq8trfta, 201, 239);
        uint32_t t109 = (uint32_t)t108;
        gm_trqfvmjtt4sij t110;
        gm_f_list_pfnl54c((void *)&t110, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t111;
        gm_f_list_bf8dj7f((void *)&t111, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t112;
        gm_f_list_rpfnuph((void *)&t112, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tft6hal30snsh t113;
        GM_ST(uint32_t, (uint8_t *)&t113 + 324, 0);
        GM_ST(void *, ((uint8_t *)&t113 + 0), t96);
        GM_ST(void *, ((uint8_t *)&t113 + 8), t97);
        GM_ST(void *, ((uint8_t *)&t113 + 16), t98);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t113 + 24), t99);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t113 + 64), t100);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t113 + 104), t101);
        GM_ST(void *, ((uint8_t *)&t113 + 144), t102);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t113 + 152), t103);
        GM_ST(uint32_t, ((uint8_t *)&t113 + 192), t104);
        GM_ST(uint32_t, ((uint8_t *)&t113 + 196), t105);
        GM_ST(gm_ti1pf1a08scv7, ((uint8_t *)&t113 + 200), t106);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t113 + 264), t107);
        GM_ST(uint32_t, ((uint8_t *)&t113 + 304), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t113 + 308), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t113 + 312), t109);
        GM_ST(uint32_t, ((uint8_t *)&t113 + 316), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t113 + 320), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t113 + 328), t110);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t113 + 368), t111);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t113 + 408), t112);
        F.l23 = t113;
    }
    gm_l25 = ((uint64_t)0ULL);
    void * t114 = gm_l3;
    uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t114) + 24) + 8));
    gm_l24 = t115;
    {
        for (;;) {
            uint64_t t116 = gm_l25;
            uint64_t t117 = gm_l24;
            uint8_t t118 = (t116 < t117);
            if (!t118) {
                goto gm_lb6;
            }
            {
                {
                    {
                        void * t119 = (void *)(((uint8_t *)&F.l23) + 64);
                        gm_b0_1 t120 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t119, ((uint32_t)4294967295ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t121 = (void *)(((uint8_t *)&F.l23) + 104);
                        gm_b0_1 t122 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t121, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 202, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t123 = gm_l25;
            uint64_t t124 = (uint64_t)((uint64_t)t123 + (uint64_t)((uint64_t)1ULL));
            gm_l25 = t124;
        }
    }
gm_lb6:;
    void * t125 = (void *)((uint8_t *)&F.l23);
    void * t126 = gm_l3;
    gm_b16_8 t127 = GM_LD(gm_b16_8, (((uint8_t *)t126) + 48));
    gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
    gm_b0_1 t129 = gm_f_lc_list_23jf0oo((void *)NULL, cx, NULL, t125, t128);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t130 = (void *)(((uint8_t *)&F.l23) + 24);
        gm_t8bie9dvdanmj t131;
        memset(&t131, 0, sizeof t131);
        GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)73ULL));
        gm_b0_1 t132 = gm_f_push_7g6eqp6_2((void *)NULL, cx, NULL, t130, &t131);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t133 = gm_l16;
    uint64_t t134 = (uint64_t)t133;
    uint64_t r135; bool o136 = __builtin_mul_overflow(t134, ((uint64_t)8ULL), &r135);
    if (o136) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 208, 17);
    uint64_t t137 = r135;
    gm_l26 = t137;
    uint32_t t138 = GM_LD(uint32_t, (((uint8_t *)&F.l23) + 196));
    uint32_t t139 = gm_l16;
    uint32_t x142 = t138;
    uint32_t r140 = (uint32_t)(x142 - t139); bool o141 = r140 > x142;
    if (o141) gm_trap("integer overflow in `-`", gm_srcbu4asq8trfta, 209, 19);
    uint32_t t143 = r140;
    uint32_t t144 = (t143 > ((uint32_t)1ULL) ? t143 : ((uint32_t)1ULL));
    uint64_t t145 = (uint64_t)t144;
    gm_l27 = t145;
    uint64_t t146 = gm_l26;
    uint64_t t147 = gm_l27;
    uint64_t r148; bool o149 = __builtin_mul_overflow(((uint64_t)8ULL), t147, &r148);
    if (o149) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 210, 24);
    uint64_t t150 = r148;
    uint64_t r151; bool o152 = __builtin_add_overflow(t146, t150, &r151);
    if (o152) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 210, 13);
    uint64_t t153 = r151;
    gm_l28 = t153;
    gm_b16_8 t154 = GM_LD(gm_b16_8, (((uint8_t *)&F.l23) + 24));
    gm_l29 = t154;
    gm_b16_8 t155 = gm_f_empty_slice_8nfeia6();
    gm_l30 = t155;
    void * t156 = gm_l1;
    uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)t156) + 128));
    gm_l31 = t157;
    gm_b16_8 t158 = gm_f_empty_slice_d914i5u();
    gm_l32 = t158;
    void * t159 = gm_l1;
    gm_l33 = t159;
    gm_b16_8 t160 = gm_f_empty_slice_dg6bggq();
    gm_l34 = t160;
    uint64_t t161 = gm_l26;
    gm_l35 = t161;
    uint64_t t162 = gm_l28;
    gm_l36 = t162;
    gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)&F.l23) + 368));
    gm_l37 = t163;
    void * t164 = gm_l4;
    gm_b16_8 t165 = GM_LD(gm_b16_8, (((uint8_t *)t164) + 240));
    gm_l38 = t165;
    gm_b16_8 t166 = GM_LD(gm_b16_8, (((uint8_t *)&F.l23) + 408));
    gm_l39 = t166;
    {
        gm_b16_8 t167 = gm_l29;
        gm_b16_8 t168 = gm_l30;
        uint64_t t169 = gm_l31;
        gm_b16_8 t170 = gm_l32;
        void * t171 = gm_l33;
        gm_b16_8 t172 = gm_l34;
        uint64_t t173 = gm_l35;
        uint64_t t174 = gm_l36;
        gm_b16_8 t175 = gm_l38;
        gm_b16_8 t176 = gm_l37;
        gm_b16_8 t177 = gm_l39;
        gm_t6dju0a5d2j73 t178;
        GM_ST(uint8_t, (uint8_t *)&t178 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t178 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t178 + 36, 0);
        GM_ST(uint32_t, (uint8_t *)&t178 + 92, 0);
        GM_ST(uint8_t, (uint8_t *)&t178 + 161, 0);
        GM_ST(uint16_t, (uint8_t *)&t178 + 162, 0);
        GM_ST(uint32_t, (uint8_t *)&t178 + 164, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t178 + 0), t167);
        GM_ST(gm_b16_8, ((uint8_t *)&t178 + 16), t168);
        GM_ST(uint8_t, ((uint8_t *)&t178 + 32), ((uint8_t)0));
        GM_ST(uint64_t, ((uint8_t *)&t178 + 40), t169);
        GM_ST(gm_b16_8, ((uint8_t *)&t178 + 48), t170);
        GM_ST(void *, ((uint8_t *)&t178 + 64), t171);
        GM_ST(gm_b16_8, ((uint8_t *)&t178 + 72), t172);
        GM_ST(uint32_t, ((uint8_t *)&t178 + 88), ((uint32_t)4294967295ULL));
        GM_ST(uint64_t, ((uint8_t *)&t178 + 96), t173);
        GM_ST(uint64_t, ((uint8_t *)&t178 + 104), t174);
        GM_ST(gm_b16_8, ((uint8_t *)&t178 + 112), t175);
        GM_ST(gm_b16_8, ((uint8_t *)&t178 + 128), t176);
        GM_ST(gm_b16_8, ((uint8_t *)&t178 + 144), t177);
        GM_ST(uint8_t, ((uint8_t *)&t178 + 160), ((uint8_t)0));
        void * t179 = gm_f_new_uiusob6((void *)NULL, cx, NULL, &t178, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ks8uc9groec)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l40 = t179;
    }
    gm_b16_8 t180 = GM_LD(gm_b16_8, (((uint8_t *)&F.l23) + 408));
    gm_l41 = t180;
    gm_l42 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t181 = gm_l42;
            uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
            uint8_t t183 = (t181 < t182);
            if (!t183) {
                goto gm_lb11;
            }
            {
                void * t184 = GM_LD(void *, ((uint8_t *)&gm_l41));
                uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                uint64_t t186 = gm_l42;
                {
                    {
                        void * t187 = GM_LD(void *, (((uint8_t *)t184) + (uintptr_t)t186 * 8));
                        gm_l43 = t187;
                        void * t188 = gm_l43;
                        uint64_t t189 = gm_l26;
                        GM_ST(uint64_t, (((uint8_t *)t188) + 96), t189);
                        void * t190 = gm_l43;
                        uint64_t t191 = gm_l28;
                        GM_ST(uint64_t, (((uint8_t *)t190) + 104), t191);
                        void * t192 = gm_l43;
                        void * t193 = gm_l4;
                        gm_b16_8 t194 = GM_LD(gm_b16_8, (((uint8_t *)t193) + 240));
                        GM_ST(gm_b16_8, (((uint8_t *)t192) + 112), t194);
                        void * t195 = gm_l43;
                        void * t196 = gm_l1;
                        uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)t196) + 128));
                        GM_ST(uint64_t, (((uint8_t *)t195) + 40), t197);
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 212, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t198 = gm_l42;
            uint64_t t199 = (uint64_t)((uint64_t)t198 + (uint64_t)((uint64_t)1ULL));
            gm_l42 = t199;
        }
    }
gm_lb11:;
    void * t200 = gm_l40;
    F.ret = t200;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_lir_extend_s4uocr8(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_lir_extend_s4uocr8 F;
    void * gm_l0; /* m */
    void * gm_l1; /* info */
    void * gm_l2; /* func */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* j */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint32_t gm_l13; /* q */
    uint64_t gm_l18; /* top */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* i */
    void * gm_l22; /* l */
    uint64_t gm_l23; /* sz */
    uint64_t gm_l24; /* a */
    uint8_t gm_l25; /* word */
    GM_STACK_CHECK(&F, 1625u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint64_t gm_l29;
    {
        void * t24 = gm_l1;
        uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t24) + 64) + 8));
        gm_l3 = t25;
        gm_l5 = ((uint64_t)0ULL);
        uint64_t t26 = gm_l3;
        void * t27 = gm_l2;
        uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
        uint64_t t29 = (t26 < t28 ? t26 : t28);
        gm_l4 = t29;
        {
            for (;;) {
                uint64_t t30 = gm_l5;
                uint64_t t31 = gm_l4;
                uint8_t t32 = (t30 < t31);
                if (!t32) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t33 = gm_l5;
                            gm_l6 = t33;
                            {
                                {
                                    void * t34 = gm_l2;
                                    void * t35 = GM_LD(void *, (((uint8_t *)t34) + 8));
                                    uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
                                    uint64_t t37 = gm_l6;
                                    if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srcbu4asq8trfta, 147, 12);
                                    uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t35) + (uintptr_t)t37 * 32) + 25));
                                    if (!t38) {
                                        goto gm_lb7;
                                    }
                                    void * t39 = gm_l1;
                                    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 112));
                                    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 112) + 8));
                                    uint64_t t42 = gm_l6;
                                    if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcbu4asq8trfta, 147, 45);
                                    uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)t40) + (uintptr_t)t42 * 1));
                                    uint8_t t44 = (uint8_t)!t43;
                                    if (!t44) {
                                        goto gm_lb7;
                                    }
                                    gm_trqfvmjtt4sij t45;
                                    gm_f_list_s83jn2q((void *)&t45, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l7 = t45;
                                    void * t46 = (void *)((uint8_t *)&F.l7);
                                    void * t47 = gm_l1;
                                    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)t47) + 112));
                                    gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
                                    gm_b0_1 t50 = gm_f_extend_07kdnvi((void *)NULL, cx, NULL, t46, t49);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l9 = ((uint64_t)0ULL);
                                    uint64_t t51 = gm_l3;
                                    void * t52 = gm_l2;
                                    uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t52) + 8) + 8));
                                    uint64_t t54 = (t51 < t53 ? t51 : t53);
                                    gm_l8 = t54;
                                    {
                                        for (;;) {
                                            uint64_t t55 = gm_l9;
                                            uint64_t t56 = gm_l8;
                                            uint8_t t57 = (t55 < t56);
                                            if (!t57) {
                                                goto gm_lb8;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t58 = gm_l9;
                                                        gm_l10 = t58;
                                                        void * t59 = GM_LD(void *, ((uint8_t *)&F.l7));
                                                        uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                                        uint64_t t61 = gm_l10;
                                                        if ((uintptr_t)t61 >= (uintptr_t)(t60)) gm_trap_index((uintptr_t)t61, t60, gm_srcbu4asq8trfta, 150, 50);
                                                        void * t62 = GM_LD(void *, ((uint8_t *)&F.l7));
                                                        uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                                        uint64_t t64 = gm_l10;
                                                        if ((uintptr_t)t64 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t64, t63, gm_srcbu4asq8trfta, 150, 62);
                                                        uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)t62) + (uintptr_t)t64 * 1));
                                                        if (t65) {
                                                            gm_l26 = ((uint8_t)1);
                                                        } else {
                                                            void * t66 = gm_l2;
                                                            void * t67 = GM_LD(void *, (((uint8_t *)t66) + 8));
                                                            uint64_t t68 = GM_LD(uint64_t, ((((uint8_t *)t66) + 8) + 8));
                                                            uint64_t t69 = gm_l10;
                                                            if ((uintptr_t)t69 >= (uintptr_t)(t68)) gm_trap_index((uintptr_t)t69, t68, gm_srcbu4asq8trfta, 150, 75);
                                                            uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t67) + (uintptr_t)t69 * 32) + 25));
                                                            gm_l26 = t70;
                                                        }
                                                        uint8_t t71 = gm_l26;
                                                        GM_ST(uint8_t, (((uint8_t *)t59) + (uintptr_t)t61 * 1), t71);
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 150, 13);
                                                }
gm_lb11:;
                                            }
gm_lb10:;
                                            uint64_t t72 = gm_l9;
                                            uint64_t t73 = (uint64_t)((uint64_t)t72 + (uint64_t)((uint64_t)1ULL));
                                            gm_l9 = t73;
                                        }
                                    }
gm_lb8:;
                                    void * t74 = gm_l1;
                                    gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                    GM_ST(gm_b16_8, (((uint8_t *)t74) + 112), t75);
                                    void * t76 = gm_l1;
                                    gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)t76));
                                    gm_l11 = t77;
                                    gm_l12 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t78 = gm_l12;
                                            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                            uint8_t t80 = (t78 < t79);
                                            if (!t80) {
                                                goto gm_lb13;
                                            }
                                            {
                                                void * t81 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                uint64_t t83 = gm_l12;
                                                {
                                                    {
                                                        uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)t81) + (uintptr_t)t83 * 4));
                                                        gm_l13 = t84;
                                                        void * t85 = gm_l1;
                                                        void * t86 = GM_LD(void *, (((uint8_t *)t85) + 112));
                                                        uint64_t t87 = GM_LD(uint64_t, ((((uint8_t *)t85) + 112) + 8));
                                                        uint32_t t88 = gm_l13;
                                                        if ((uintptr_t)t88 >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)t88, t87, gm_srcbu4asq8trfta, 153, 20);
                                                        uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)t86) + (uintptr_t)t88 * 1));
                                                        if (t89) {
                                                            void * t90 = gm_l1;
                                                            GM_ST(uint8_t, (((uint8_t *)t90) + 16), ((uint8_t)1));
                                                        }
                                                        goto gm_lb16;
                                                    }
gm_lb17:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 152, 13);
                                                }
gm_lb16:;
                                            }
gm_lb15:;
                                            uint64_t t91 = gm_l12;
                                            uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
                                            gm_l12 = t92;
                                        }
                                    }
gm_lb13:;
                                    goto gm_lb1;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 146, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t93 = gm_l5;
                uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t94;
            }
        }
gm_lb1:;
    }
    {
        void * t95 = gm_l2;
        uint64_t t96 = GM_LD(uint64_t, ((((uint8_t *)t95) + 8) + 8));
        uint64_t t97 = gm_l3;
        uint8_t t98 = ((t96 == t97));
        if (t98) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        gm_trqfvmjtt4sij t99;
        gm_f_list_kl0t9m0((void *)&t99, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t99;
        gm_trqfvmjtt4sij t100;
        gm_f_list_kl0t9m0((void *)&t100, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t100;
        gm_trqfvmjtt4sij t101;
        gm_f_list_kl0t9m0((void *)&t101, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t101;
        gm_trqfvmjtt4sij t102;
        gm_f_list_s83jn2q((void *)&t102, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t102;
        void * t103 = (void *)((uint8_t *)&F.l14);
        void * t104 = gm_l1;
        gm_b16_8 t105 = GM_LD(gm_b16_8, (((uint8_t *)t104) + 64));
        gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&t105));
        gm_b0_1 t107 = gm_f_extend_ll5819n((void *)NULL, cx, NULL, t103, t106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t108 = (void *)((uint8_t *)&F.l15);
        void * t109 = gm_l1;
        gm_b16_8 t110 = GM_LD(gm_b16_8, (((uint8_t *)t109) + 80));
        gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
        gm_b0_1 t112 = gm_f_extend_ll5819n((void *)NULL, cx, NULL, t108, t111);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t113 = (void *)((uint8_t *)&F.l16);
        void * t114 = gm_l1;
        gm_b16_8 t115 = GM_LD(gm_b16_8, (((uint8_t *)t114) + 96));
        gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
        gm_b0_1 t117 = gm_f_extend_ll5819n((void *)NULL, cx, NULL, t113, t116);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t118 = (void *)((uint8_t *)&F.l17);
        void * t119 = gm_l1;
        gm_b16_8 t120 = GM_LD(gm_b16_8, (((uint8_t *)t119) + 112));
        gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
        gm_b0_1 t122 = gm_f_extend_07kdnvi((void *)NULL, cx, NULL, t118, t121);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t123 = gm_l1;
        uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)t123) + 128));
        gm_l18 = t124;
        uint64_t t125 = gm_l3;
        gm_l20 = t125;
        void * t126 = gm_l2;
        uint64_t t127 = GM_LD(uint64_t, ((((uint8_t *)t126) + 8) + 8));
        gm_l19 = t127;
        {
            for (;;) {
                uint64_t t128 = gm_l20;
                uint64_t t129 = gm_l19;
                uint8_t t130 = (t128 < t129);
                if (!t130) {
                    goto gm_lb18;
                }
                {
                    {
                        {
                            uint64_t t131 = gm_l20;
                            gm_l21 = t131;
                            void * t132 = gm_l2;
                            void * t133 = GM_LD(void *, (((uint8_t *)t132) + 8));
                            uint64_t t134 = GM_LD(uint64_t, ((((uint8_t *)t132) + 8) + 8));
                            uint64_t t135 = gm_l21;
                            if ((uintptr_t)t135 >= (uintptr_t)(t134)) gm_trap_index((uintptr_t)t135, t134, gm_srcbu4asq8trfta, 169, 15);
                            void * t136 = (void *)(((uint8_t *)t133) + (uintptr_t)t135 * 32);
                            gm_l22 = t136;
                            void * t137 = gm_l0;
                            void * t138 = gm_l22;
                            gm_t88rcucg1b7uk t139 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t138));
                            uint64_t t140 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t137, t139);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l23 = t140;
                            void * t141 = gm_l0;
                            void * t142 = gm_l22;
                            gm_t88rcucg1b7uk t143 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t142));
                            uint64_t t144 = gm_f_align_15fjgq1((void *)NULL, cx, NULL, t141, t143);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t145 = (t144 > ((uint64_t)1ULL) ? t144 : ((uint64_t)1ULL));
                            uint64_t t146 = (t145 < ((uint64_t)8ULL) ? t145 : ((uint64_t)8ULL));
                            gm_l24 = t146;
                            uint64_t t147 = gm_l23;
                            uint8_t t148 = (t147 > ((uint64_t)0ULL));
                            if (t148) {
                                uint64_t t149 = gm_l23;
                                uint8_t t150 = (t149 <= ((uint64_t)8ULL));
                                gm_l28 = t150;
                            } else {
                                gm_l28 = ((uint8_t)0);
                            }
                            uint8_t t151 = gm_l28;
                            if (t151) {
                                void * t152 = gm_l22;
                                uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)t152) + 25));
                                uint8_t t154 = (uint8_t)!t153;
                                gm_l27 = t154;
                            } else {
                                gm_l27 = ((uint8_t)0);
                            }
                            uint8_t t155 = gm_l27;
                            gm_l25 = t155;
                            uint8_t t156 = gm_l25;
                            if (t156) {
                                gm_l24 = ((uint64_t)8ULL);
                            }
                            uint64_t t157 = gm_l18;
                            uint64_t t158 = gm_l24;
                            uint64_t r159; bool o160 = __builtin_add_overflow(t157, t158, &r159);
                            if (o160) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 174, 16);
                            uint64_t t161 = r159;
                            uint64_t x164 = t161;
                            uint64_t r162 = (uint64_t)(x164 - ((uint64_t)1ULL)); bool o163 = r162 > x164;
                            if (o163) gm_trap("integer overflow in `-`", gm_srcbu4asq8trfta, 174, 16);
                            uint64_t t165 = r162;
                            uint64_t t166 = gm_l24;
                            if (t166 == 0) gm_trap("division by zero", gm_srcbu4asq8trfta, 174, 15);
                            uint64_t t167 = (uint64_t)(t165 / t166);
                            uint64_t t168 = gm_l24;
                            uint64_t r169; bool o170 = __builtin_mul_overflow(t167, t168, &r169);
                            if (o170) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 174, 15);
                            uint64_t t171 = r169;
                            gm_l18 = t171;
                            void * t172 = (void *)((uint8_t *)&F.l14);
                            uint64_t t173 = gm_l18;
                            gm_b0_1 t174 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t172, t173);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t175 = (void *)((uint8_t *)&F.l15);
                            uint64_t t176 = gm_l23;
                            gm_b0_1 t177 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t175, t176);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t178 = (void *)((uint8_t *)&F.l16);
                            void * t179 = gm_l0;
                            void * t180 = gm_l22;
                            gm_t88rcucg1b7uk t181 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t180));
                            uint64_t t182 = gm_f_align_15fjgq1((void *)NULL, cx, NULL, t179, t181);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t183 = (t182 > ((uint64_t)1ULL) ? t182 : ((uint64_t)1ULL));
                            gm_b0_1 t184 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t178, t183);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t185 = (void *)((uint8_t *)&F.l17);
                            void * t186 = gm_l22;
                            uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)t186) + 25));
                            gm_b0_1 t188 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t185, t187);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t189 = gm_l18;
                            uint8_t t190 = gm_l25;
                            if (t190) {
                                gm_l29 = ((uint64_t)8ULL);
                            } else {
                                uint64_t t191 = gm_l23;
                                gm_l29 = t191;
                            }
                            uint64_t t192 = gm_l29;
                            uint64_t r193; bool o194 = __builtin_add_overflow(t189, t192, &r193);
                            if (o194) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 179, 9);
                            uint64_t t195 = r193;
                            gm_l18 = t195;
                            goto gm_lb21;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 168, 5);
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t196 = gm_l20;
                uint64_t t197 = (uint64_t)((uint64_t)t196 + (uint64_t)((uint64_t)1ULL));
                gm_l20 = t197;
            }
        }
gm_lb18:;
    }
    {
        void * t198 = gm_l1;
        gm_b16_8 t199 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        GM_ST(gm_b16_8, (((uint8_t *)t198) + 64), t199);
        void * t200 = gm_l1;
        gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
        GM_ST(gm_b16_8, (((uint8_t *)t200) + 80), t201);
        void * t202 = gm_l1;
        gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        GM_ST(gm_b16_8, (((uint8_t *)t202) + 96), t203);
        void * t204 = gm_l1;
        gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
        GM_ST(gm_b16_8, (((uint8_t *)t204) + 112), t205);
        void * t206 = gm_l1;
        uint64_t t207 = gm_l18;
        GM_ST(uint64_t, (((uint8_t *)t206) + 128), t207);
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
inline __attribute__((aligned(4))) uint32_t gm_f_lir_list_positions_gndlngu(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lir_list_positions_gndlngu F;
    gm_b16_8 gm_l0; /* insts */
    uint32_t gm_l1; /* n */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* k */
    GM_STACK_CHECK(&F, 149u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint32_t)0ULL);
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l3;
            uint64_t t9 = gm_l2;
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t11 = gm_l3;
                        gm_l4 = t11;
                        uint32_t t12 = gm_l1;
                        void * t13 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t15 = gm_l4;
                        void * t16 = (void *)(((uint8_t *)t13) + (uintptr_t)t15 * 224);
                        uint32_t t17 = gm_f_lir_positions_lu662as(t16);
                        uint32_t r18; bool o19 = __builtin_add_overflow(t12, t17, &r18);
                        if (o19) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 529, 29);
                        uint32_t t20 = r18;
                        gm_l1 = t20;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 529, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l3;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t22;
        }
    }
gm_lb1:;
    uint32_t t23 = gm_l1;
    F.ret = t23;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_lir_of_svqkbov(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_lir_of_svqkbov F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* f */
    uint64_t gm_l2; /* n */
    void * gm_l3; /* cx */
    GM_STACK_CHECK(&F, 223u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 496) + 8));
    gm_l2 = t7;
    void * t8 = gm_l0;
    {
        {
            uint8_t t9 = (uint8_t)(GM_LD(void *, (((uint8_t *)t8) + 648)) != 0);
            if (t9) {
                goto gm_lb2;
            }
            gm_l5 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l5 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 118, 8);
    }
gm_lb1:;
    uint8_t t10 = gm_l5;
    if (t10) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t11 = gm_l0;
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 656));
        uint64_t t13 = gm_l2;
        uint8_t t14 = (!(t12 == t13));
        gm_l4 = t14;
    }
    uint8_t t15 = gm_l4;
    if (t15) {
        {
            void * t16 = gm_l0;
            void * t17 = gm_l0;
            void * t18 = GM_LD(void *, (((uint8_t *)t17) + 8));
            gm_tl1d56p42ehrq t19;
            gm_f_context_l4fgtfp((void *)&t19, (void *)NULL, cx, NULL, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t20 = gm_f_new_po647gr((void *)NULL, cx, NULL, &t19, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ka5jrrkpb0m)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(void *, (((uint8_t *)t16) + 648), t20);
        }
        void * t21 = gm_l0;
        uint64_t t22 = gm_l2;
        GM_ST(uint64_t, (((uint8_t *)t21) + 656), t22);
    }
    void * t23 = gm_l0;
    uint8_t t24 = (uint8_t)(GM_LD(void *, (((uint8_t *)t23) + 648)) != 0);
    if (t24) {
        void * t25 = GM_LD(void *, (((uint8_t *)t23) + 648));
        gm_l3 = t25;
    } else {
        gm_trap("reached `@unreachable()`", gm_srcbu4asq8trfta, 122, 23);
    }
    void * t26 = gm_l3;
    uint32_t t27 = gm_l1;
    gm_f_lower_rh7s5j6((void *)&(*(gm_tnqqhluv9c9pn *)gm_out), (void *)NULL, cx, NULL, t26, t27);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_lir_op_consts_q5gvbi3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_lir_op_consts_q5gvbi3 F;
    void * gm_l0; /* m */
    void * gm_l1; /* func */
    void * gm_l2; /* op */
    uint32_t gm_l5; /* d */
    uint64_t gm_l6; /* k */
    uint32_t gm_l7; /* d */
    gm_tmn7n0n9raou5 gm_l8; /* kind */
    uint64_t gm_l9; /* k */
    gm_t88rcucg1b7uk gm_l10; /* pt */
    uint64_t gm_l11; /* n */
    uint32_t gm_l13; /* v */
    gm_t88rcucg1b7uk gm_l14; /* t */
    gm_tiilmfd16v3fc gm_l15; /* tg */
    GM_STACK_CHECK(&F, 955u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    gm_tlehlk3mrhb8h gm_l19;
    gm_tlehlk3mrhb8h gm_l20;
    gm_tkn42u7na3t81 gm_l21;
    gm_tqu3m2l3n8mnc gm_l22;
    gm_trqfvmjtt4sij t22;
    gm_f_list_kl0t9m0((void *)&t22, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t22;
    void * t23 = gm_l2;
    {
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)23ULL));
            if (!t25) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l4), ((((uint8_t *)t23) + 16) + 8), 56);
            uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t23) + 16) + 64));
            uint8_t t27 = ((t26 == ((uint8_t)0)));
            if (!t27) {
                goto gm_lb2;
            }
            void * t28 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t29 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t28, ((uint64_t)0ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)15ULL));
            if (!t31) {
                goto gm_lb3;
            }
            uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)t23) + 16));
            gm_l5 = t32;
            void * t33 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t34 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t33, ((uint64_t)1ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t35 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t36 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t35, ((uint64_t)0ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    void * t37 = gm_l0;
                    void * t38 = gm_l1;
                    void * t39 = GM_LD(void *, (((uint8_t *)t38) + 24));
                    uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t38) + 24) + 8));
                    uint32_t t41 = gm_l5;
                    if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcbu4asq8trfta, 471, 43);
                    gm_t88rcucg1b7uk t42 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t39) + (uintptr_t)t41 * 4));
                    gm_tf5srh4mp4b3i t43 = gm_f_lir_wrap_word_flag_t4ajfts((void *)NULL, cx, NULL, t37, t42);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l16 = t43;
                    uint8_t t44 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
                    if (!t44) {
                        goto gm_lb5;
                    }
                    uint64_t t45 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                    gm_l6 = t45;
                    void * t46 = (void *)((uint8_t *)&F.l3);
                    uint64_t t47 = gm_l6;
                    gm_b0_1 t48 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t46, t47);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
            }
gm_lb4:;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)6ULL));
            if (!t50) {
                goto gm_lb6;
            }
            uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)t23) + 16));
            gm_l7 = t51;
            gm_tmn7n0n9raou5 t52 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t23) + 16) + 4));
            gm_l8 = t52;
            gm_tmn7n0n9raou5 t53 = gm_l8;
            gm_tmn7n0n9raou5 t54;
            GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)2ULL));
            gm_tmn7n0n9raou5 t55;
            GM_ST(uint8_t, (uint8_t *)&t55 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t55 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t55 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)3ULL));
            gm_tmn7n0n9raou5 t56;
            GM_ST(uint8_t, (uint8_t *)&t56 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t56 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t56 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)10ULL));
            gm_tnj2fm376v8gd t57;
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t57 + 0), t54);
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t57 + 8), t55);
            GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t57 + 16), t56);
            uint8_t t58 = 0;
            if (gm_eqcmo75g2ssd(((uint8_t *)&t57) + 0, ((uint8_t *)&t53))) t58 = 1;
            if (gm_eqcmo75g2ssd(((uint8_t *)&t57) + 8, ((uint8_t *)&t53))) t58 = 1;
            if (gm_eqcmo75g2ssd(((uint8_t *)&t57) + 16, ((uint8_t *)&t53))) t58 = 1;
            uint8_t t59 = (uint8_t)(t58);
            if (t59) {
                void * t60 = (void *)((uint8_t *)&F.l3);
                gm_b0_1 t61 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t60, ((uint64_t)1ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t62 = (void *)((uint8_t *)&F.l3);
                gm_b0_1 t63 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t62, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        void * t64 = gm_l0;
                        void * t65 = gm_l1;
                        void * t66 = GM_LD(void *, (((uint8_t *)t65) + 24));
                        uint64_t t67 = GM_LD(uint64_t, ((((uint8_t *)t65) + 24) + 8));
                        uint32_t t68 = gm_l7;
                        if ((uintptr_t)t68 >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)t68, t67, gm_srcbu4asq8trfta, 476, 43);
                        gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t66) + (uintptr_t)t68 * 4));
                        gm_tf5srh4mp4b3i t70 = gm_f_lir_wrap_word_flag_t4ajfts((void *)NULL, cx, NULL, t64, t69);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t70;
                        uint8_t t71 = (uint8_t)((((uint8_t *)&gm_l17))[8] != 0);
                        if (!t71) {
                            goto gm_lb8;
                        }
                        uint64_t t72 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                        gm_l9 = t72;
                        void * t73 = (void *)((uint8_t *)&F.l3);
                        uint64_t t74 = gm_l9;
                        gm_b0_1 t75 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t73, t74);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                {
                    {
                        void * t76 = gm_l0;
                        void * t77 = gm_l1;
                        void * t78 = GM_LD(void *, (((uint8_t *)t77) + 24));
                        uint64_t t79 = GM_LD(uint64_t, ((((uint8_t *)t77) + 24) + 8));
                        uint32_t t80 = gm_l7;
                        if ((uintptr_t)t80 >= (uintptr_t)(t79)) gm_trap_index((uintptr_t)t80, t79, gm_srcbu4asq8trfta, 477, 38);
                        gm_t88rcucg1b7uk t81 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t78) + (uintptr_t)t80 * 4));
                        gm_f_kind_htv6093((void *)&gm_l18, t76, GM_CONV(gm_csguankko4lmhd, t81));
                        uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                        uint8_t t83 = (uint8_t)(t82 == ((uint8_t)10ULL));
                        if (!t83) {
                            goto gm_lb10;
                        }
                        {
                            {
                                void * t84 = gm_l0;
                                void * t85 = gm_l1;
                                void * t86 = gm_l2;
                                gm_t88rcucg1b7uk t87 = GM_CONV(gm_t88rcucg1b7uk, gm_f_lir_coerce_src_rh20c9r(t85, t86));
                                gm_f_kind_htv6093((void *)&gm_l19, t84, GM_CONV(gm_csguankko4lmhd, t87));
                                uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                uint8_t t89 = (uint8_t)(t88 == ((uint8_t)8ULL));
                                if (!t89) {
                                    goto gm_lb12;
                                }
                                gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l19) + 8) + 4));
                                gm_l10 = t90;
                                {
                                    {
                                        void * t91 = gm_l0;
                                        gm_t88rcucg1b7uk t92 = gm_l10;
                                        gm_f_kind_htv6093((void *)&gm_l20, t91, GM_CONV(gm_csguankko4lmhd, t92));
                                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                        uint8_t t94 = (uint8_t)(t93 == ((uint8_t)11ULL));
                                        if (!t94) {
                                            goto gm_lb14;
                                        }
                                        uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                        gm_l11 = t95;
                                        void * t96 = (void *)((uint8_t *)&F.l3);
                                        uint64_t t97 = gm_l11;
                                        gm_b0_1 t98 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t96, t97);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                }
gm_lb9:;
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)t23) + 0));
            uint8_t t100 = (uint8_t)(t99 == ((uint8_t)24ULL));
            if (!t100) {
                goto gm_lb15;
            }
            memmove(((uint8_t *)&F.l12), ((((uint8_t *)t23) + 16) + 8), 56);
            uint32_t t101 = GM_LD(uint32_t, ((((uint8_t *)t23) + 16) + 64));
            gm_l13 = t101;
            {
                {
                    void * t102 = gm_l0;
                    void * t103 = GM_LD(void *, (((uint8_t *)t102) + 8));
                    void * t104 = gm_l1;
                    void * t105 = (void *)((uint8_t *)&F.l12);
                    gm_tkn42u7na3t81 t106 = gm_f_place_type_5jm3hnm((void *)NULL, cx, NULL, t103, t104, t105);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l21 = t106;
                    uint8_t t107 = (uint8_t)((((uint8_t *)&gm_l21))[4] != 0);
                    if (!t107) {
                        goto gm_lb17;
                    }
                    gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l21));
                    gm_l14 = t108;
                    {
                        {
                            {
                                void * t109 = gm_l0;
                                gm_t88rcucg1b7uk t110 = gm_l14;
                                gm_f_lir_tag_hspeung((void *)&gm_l22, (void *)NULL, cx, NULL, t109, t110);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t111 = (uint8_t)((((uint8_t *)&gm_l22))[24] != 0);
                            if (!t111) {
                                goto gm_lb19;
                            }
                            {
                                memmove(((uint8_t *)&gm_l15), ((uint8_t *)&gm_l22), 24);
                            }
                            uint32_t t112 = gm_l13;
                            uint64_t t113 = (uint64_t)t112;
                            uint64_t t114 = GM_LD(uint64_t, ((((uint8_t *)&gm_l15) + 8) + 8));
                            uint8_t t115 = (t113 < t114);
                            if (t115) {
                                void * t116 = (void *)((uint8_t *)&F.l3);
                                void * t117 = GM_LD(void *, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t118 = GM_LD(uint64_t, ((((uint8_t *)&gm_l15) + 8) + 8));
                                uint32_t t119 = gm_l13;
                                if ((uintptr_t)t119 >= (uintptr_t)(t118)) gm_trap_index((uintptr_t)t119, t118, gm_srcbu4asq8trfta, 485, 56);
                                uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)t117) + (uintptr_t)t119 * 8));
                                gm_b0_1 t121 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t116, t120);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb18;
                        }
gm_lb19:;
                    }
gm_lb18:;
                    goto gm_lb16;
                }
gm_lb17:;
            }
gm_lb16:;
            goto gm_lb1;
        }
gm_lb15:;
        {
            goto gm_lb1;
        }
gm_lb20:;
        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 466, 5);
    }
gm_lb1:;
    gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    F.ret = t122;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_lir_operands_viru7f4(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lir_operands_viru7f4 F;
    void * gm_l0; /* op */
    uint32_t gm_l7; /* t */
    uint32_t gm_l9; /* t */
    GM_STACK_CHECK(&F, 202u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    void * t16 = gm_l0;
    gm_closure t17 = ((gm_closure){(void *)gm_f_fn_eh7175f, (void *)&F.h, cx});
    gm_f_for_each_value_j9v56m8(t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = gm_l0;
    {
        {
            {
                {
                    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t18) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
                    if (!t20) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&F.l2), ((((uint8_t *)t18) + 16) + 8), 56);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)2ULL));
                    if (!t22) {
                        goto gm_lb5;
                    }
                    memmove(((uint8_t *)&F.l2), ((((uint8_t *)t18) + 16) + 8), 56);
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t18) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)25ULL));
                    if (!t24) {
                        goto gm_lb6;
                    }
                    memmove(((uint8_t *)&F.l2), (((uint8_t *)t18) + 16), 56);
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t18) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)23ULL));
                    if (!t26) {
                        goto gm_lb7;
                    }
                    memmove(((uint8_t *)&F.l2), ((((uint8_t *)t18) + 16) + 8), 56);
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)t18) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)24ULL));
                    if (!t28) {
                        goto gm_lb8;
                    }
                    memmove(((uint8_t *)&F.l2), ((((uint8_t *)t18) + 16) + 8), 56);
                    goto gm_lb3;
                }
gm_lb8:;
                goto gm_lb2;
            }
gm_lb3:;
            {
                {
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)4ULL));
                    if (!t30) {
                        goto gm_lb10;
                    }
                    uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
                    gm_l7 = t31;
                    gm_closure t32 = F.l1;
                    uint32_t t33 = gm_l7;
                    gm_closure t34 = t32;
                    gm_node *ccx35 = t34.cx;
                    void * t36 = t34.code;
                    gm_b0_1 t37;
                    if (GM_PTR_TAGGED(t36)) {
                        ((void (*)(uint32_t))GM_PTR_UNTAG(t36))(t33);
                    } else {
                        t37 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t36)(t34.env, ccx35, NULL, t33);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
            }
gm_lb9:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t18) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)26ULL));
            if (!t39) {
                goto gm_lb11;
            }
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t18) + 16) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)2ULL));
            if (!t41) {
                goto gm_lb11;
            }
            memmove(((uint8_t *)&F.l8), (((((uint8_t *)t18) + 16) + 16) + 48), 56);
            {
                {
                    uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)4ULL));
                    if (!t43) {
                        goto gm_lb13;
                    }
                    uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 8));
                    gm_l9 = t44;
                    gm_closure t45 = F.l1;
                    uint32_t t46 = gm_l9;
                    gm_closure t47 = t45;
                    gm_node *ccx48 = t47.cx;
                    void * t49 = t47.code;
                    gm_b0_1 t50;
                    if (GM_PTR_TAGGED(t49)) {
                        ((void (*)(uint32_t))GM_PTR_UNTAG(t49))(t46);
                    } else {
                        t50 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))t49)(t47.env, ccx48, NULL, t46);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb12;
                }
gm_lb13:;
            }
gm_lb12:;
            goto gm_lb1;
        }
gm_lb11:;
        {
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 538, 5);
    }
gm_lb1:;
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
inline __attribute__((aligned(4))) uint32_t gm_f_lir_positions_lu662as(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lir_positions_lu662as F;
    void * gm_l0; /* i */
    gm_b16_8 gm_l1; /* body */
    gm_b16_8 gm_l2; /* body */
    gm_b16_8 gm_l3; /* body */
    gm_b16_8 gm_l4; /* body */
    gm_b16_8 gm_l5; /* then */
    gm_b16_8 gm_l6; /* else_ */
    gm_b16_8 gm_l7; /* install */
    gm_b16_8 gm_l8; /* body */
    GM_STACK_CHECK(&F, 500u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t gm_l9;
    void * t12 = gm_l0;
    {
        {
            {
                {
                    uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
                    uint8_t t14 = (uint8_t)(t13 == ((uint8_t)27ULL));
                    if (!t14) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t15 = GM_LD(gm_b16_8, ((((uint8_t *)t12) + 16) + 8));
                    gm_l1 = t15;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)28ULL));
                    if (!t17) {
                        goto gm_lb5;
                    }
                    gm_b16_8 t18 = GM_LD(gm_b16_8, ((((uint8_t *)t12) + 16) + 8));
                    gm_l1 = t18;
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)33ULL));
                    if (!t20) {
                        goto gm_lb6;
                    }
                    gm_b16_8 t21 = GM_LD(gm_b16_8, ((((uint8_t *)t12) + 16) + 8));
                    gm_l1 = t21;
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)36ULL));
                    if (!t23) {
                        goto gm_lb7;
                    }
                    gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 16));
                    gm_l1 = t24;
                    goto gm_lb3;
                }
gm_lb7:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_b16_8 t25 = gm_l1;
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
            uint32_t t27 = gm_f_lir_list_positions_gndlngu(t26);
            uint32_t r28; bool o29 = __builtin_add_overflow(((uint32_t)2ULL), t27, &r28);
            if (o29) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 521, 81);
            uint32_t t30 = r28;
            gm_l9 = t30;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)29ULL));
            if (!t32) {
                goto gm_lb8;
            }
            gm_b16_8 t33 = GM_LD(gm_b16_8, ((((uint8_t *)t12) + 16) + 48));
            gm_l5 = t33;
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((((uint8_t *)t12) + 16) + 64));
            gm_l6 = t34;
            gm_b16_8 t35 = gm_l5;
            gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
            uint32_t t37 = gm_f_lir_list_positions_gndlngu(t36);
            uint32_t r38; bool o39 = __builtin_add_overflow(((uint32_t)2ULL), t37, &r38);
            if (o39) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 522, 28);
            uint32_t t40 = r38;
            gm_b16_8 t41 = gm_l6;
            gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
            uint32_t t43 = gm_f_lir_list_positions_gndlngu(t42);
            uint32_t r44; bool o45 = __builtin_add_overflow(t40, t43, &r44);
            if (o45) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 522, 28);
            uint32_t t46 = r44;
            gm_l9 = t46;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t12) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)37ULL));
            if (!t48) {
                goto gm_lb9;
            }
            gm_b16_8 t49 = GM_LD(gm_b16_8, ((((uint8_t *)t12) + 16) + 8));
            gm_l7 = t49;
            gm_b16_8 t50 = GM_LD(gm_b16_8, ((((uint8_t *)t12) + 16) + 96));
            gm_l8 = t50;
            gm_b16_8 t51 = gm_l7;
            gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
            uint32_t t53 = gm_f_lir_list_positions_gndlngu(t52);
            uint32_t r54; bool o55 = __builtin_add_overflow(((uint32_t)2ULL), t53, &r54);
            if (o55) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 523, 38);
            uint32_t t56 = r54;
            gm_b16_8 t57 = gm_l8;
            gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
            uint32_t t59 = gm_f_lir_list_positions_gndlngu(t58);
            uint32_t r60; bool o61 = __builtin_add_overflow(t56, t59, &r60);
            if (o61) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 523, 38);
            uint32_t t62 = r60;
            gm_l9 = t62;
            goto gm_lb1;
        }
gm_lb9:;
        {
            gm_l9 = ((uint32_t)1ULL);
            goto gm_lb1;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 520, 51);
    }
gm_lb1:;
    uint32_t t63 = gm_l9;
    F.ret = t63;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_lir_prepare_7h2rd0v(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_lir_prepare_7h2rd0v F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* info */
    void * gm_l3; /* func */
    void * gm_l4; /* an */
    GM_STACK_CHECK(&F, 272u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        uint32_t t3 = gm_l1;
        gm_tnqqhluv9c9pn t4;
        gm_f_lir_of_svqkbov((void *)&t4, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t5 = gm_f_new_0biev0o_2((void *)NULL, cx, NULL, &t4, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kq9hk6r9m7a)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t5;
    }
    void * t6 = gm_l0;
    void * t7 = gm_l2;
    void * t8 = gm_l3;
    void * t9 = gm_f_lir_analyze_b3jo93k((void *)NULL, cx, NULL, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t9;
    void * t10 = gm_l0;
    void * t11 = gm_l2;
    void * t12 = gm_l3;
    gm_b0_1 t13 = gm_f_lir_extend_s4uocr8((void *)NULL, cx, NULL, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t14 = gm_l3;
    void * t15 = gm_l4;
    gm_t3mf58gv9kf3n t16;
    GM_ST(void *, ((uint8_t *)&t16 + 0), t14);
    GM_ST(void *, ((uint8_t *)&t16 + 8), t15);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_lir_ret_only_52g0aee(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_lir_scratch_need_ra9tfje(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_lir_scratch_need_ra9tfje F;
    void * gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l5; /* t */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 413u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    gm_tkn42u7na3t81 gm_l8;
    gm_tkn42u7na3t81 gm_l9;
    uint8_t gm_l10;
    gm_tqu3m2l3n8mnc gm_l11;
    F.l3 = ((uint64_t)0ULL);
    void * t13 = gm_l2;
    gm_closure t14 = ((gm_closure){(void *)gm_f_fn_ggtr7l4, (void *)&F.h, cx});
    gm_f_for_each_value_j9v56m8(t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t15 = F.l0;
    uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t15) + 18));
    uint8_t t17 = (uint8_t)!t16;
    if (t17) {
        void * t18 = gm_l2;
        gm_closure t19 = ((gm_closure){(void *)gm_f_fn_ubgu4ku, (void *)&F.h, cx});
        gm_f_for_each_value_j9v56m8(t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t20 = F.l3;
        uint64_t r21; bool o22 = __builtin_add_overflow(t20, ((uint64_t)8ULL), &r21);
        if (o22) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 449, 9);
        uint64_t t23 = r21;
        F.l3 = t23;
    }
    void * t24 = gm_l2;
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t24) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)26ULL));
            if (!t26) {
                goto gm_lb2;
            }
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t24) + 16) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)2ULL));
            if (!t28) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l4), (((((uint8_t *)t24) + 16) + 16) + 48), 56);
            {
                {
                    void * t29 = F.l0;
                    void * t30 = GM_LD(void *, (((uint8_t *)t29) + 8));
                    void * t31 = F.l1;
                    void * t32 = (void *)((uint8_t *)&F.l4);
                    gm_tkn42u7na3t81 t33 = gm_f_place_type_5jm3hnm((void *)NULL, cx, NULL, t30, t31, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l8 = t33;
                    uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
                    if (!t34) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
                    gm_l5 = t35;
                    uint64_t t36 = F.l3;
                    void * t37 = F.l0;
                    gm_t88rcucg1b7uk t38 = gm_l5;
                    uint64_t t39 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t37, t38);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)7ULL), &r40);
                    if (o41) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 452, 83);
                    uint64_t t42 = r40;
                    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcbu4asq8trfta, 452, 82);
                    uint64_t t43 = (uint64_t)(t42 / ((uint64_t)8ULL));
                    uint64_t r44; bool o45 = __builtin_mul_overflow(t43, ((uint64_t)8ULL), &r44);
                    if (o45) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 452, 82);
                    uint64_t t46 = r44;
                    uint64_t r47; bool o48 = __builtin_add_overflow(t36, t46, &r47);
                    if (o48) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 452, 77);
                    uint64_t t49 = r47;
                    F.l3 = t49;
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t24) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)24ULL));
            if (!t51) {
                goto gm_lb5;
            }
            memmove(((uint8_t *)&F.l6), ((((uint8_t *)t24) + 16) + 8), 56);
            {
                {
                    void * t52 = F.l0;
                    void * t53 = GM_LD(void *, (((uint8_t *)t52) + 8));
                    void * t54 = F.l1;
                    void * t55 = (void *)((uint8_t *)&F.l6);
                    gm_tkn42u7na3t81 t56 = gm_f_place_type_5jm3hnm((void *)NULL, cx, NULL, t53, t54, t55);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l9 = t56;
                    uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
                    if (!t57) {
                        goto gm_lb7;
                    }
                    gm_t88rcucg1b7uk t58 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l9));
                    gm_l7 = t58;
                    void * t59 = F.l0;
                    gm_t88rcucg1b7uk t60 = gm_l7;
                    gm_f_lir_tag_hspeung((void *)&gm_l11, (void *)NULL, cx, NULL, t59, t60);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l11))[24] != 0);
                            if (t61) {
                                goto gm_lb9;
                            }
                            gm_l10 = ((uint8_t)1);
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            gm_l10 = ((uint8_t)0);
                            goto gm_lb8;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 454, 16);
                    }
gm_lb8:;
                    uint8_t t62 = gm_l10;
                    if (t62) {
                        uint64_t t63 = F.l3;
                        void * t64 = F.l0;
                        gm_t88rcucg1b7uk t65 = gm_l7;
                        uint64_t t66 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t64, t65);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)7ULL), &r67);
                        if (o68) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 454, 46);
                        uint64_t t69 = r67;
                        if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcbu4asq8trfta, 454, 45);
                        uint64_t t70 = (uint64_t)(t69 / ((uint64_t)8ULL));
                        uint64_t r71; bool o72 = __builtin_mul_overflow(t70, ((uint64_t)8ULL), &r71);
                        if (o72) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 454, 45);
                        uint64_t t73 = r71;
                        uint64_t r74; bool o75 = __builtin_add_overflow(t63, t73, &r74);
                        if (o75) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 454, 40);
                        uint64_t t76 = r74;
                        F.l3 = t76;
                    }
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
            goto gm_lb1;
        }
gm_lb5:;
        {
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 451, 5);
    }
gm_lb1:;
    uint64_t t77 = F.l3;
    uint32_t t78 = ((unsigned __int128)(t77) <= (((unsigned __int128)0ULL << 64) | 4294967295ULL)) ? (uint32_t)t77 : (0 ? ((uint32_t)0ULL) : ((uint32_t)4294967295ULL));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lir_slots_2oh0ie5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_lir_slots_2oh0ie5 F;
    void * gm_l0; /* m */
    void * gm_l1; /* func */
    void * gm_l2; /* an */
    uint32_t gm_l4; /* <tmp> */
    uint32_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* t */
    gm_closure gm_l11; /* take */
    uint32_t gm_l12; /* <tmp> */
    uint32_t gm_l13; /* <tmp> */
    uint32_t gm_l15; /* <tmp> */
    uint32_t gm_l16; /* <tmp> */
    uint32_t gm_l17; /* <tmp> */
    uint32_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* p */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint32_t gm_l22; /* t */
    uint32_t gm_l23; /* need */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint32_t gm_l26; /* t */
    uint32_t gm_l27; /* s */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint32_t gm_l30; /* q */
    GM_STACK_CHECK(&F, 1712u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t42;
        gm_f_list_urufktd((void *)&t42, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t42;
        gm_l5 = ((uint32_t)0ULL);
        void * t43 = gm_l2;
        uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t43) + 280));
        uint32_t r45; bool o46 = __builtin_add_overflow(t44, ((uint32_t)1ULL), &r45);
        if (o46) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 394, 17);
        uint32_t t47 = r45;
        gm_l4 = t47;
        {
            for (;;) {
                uint32_t t49 = gm_l5;
                uint32_t t50 = gm_l4;
                uint8_t t51 = (t49 < t50);
                if (!t51) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            void * t52 = (void *)((uint8_t *)&F.l3);
                            gm_trqfvmjtt4sij t53;
                            gm_f_list_go2qg0b((void *)&t53, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll48;
                            }
                            gm_b0_1 t54 = gm_f_push_u46i39f((void *)NULL, cx, NULL, t52, &t53);
                            if (gm_unw.kind) {
                                goto gm_ll48;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 394, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint32_t t55 = gm_l5;
                uint32_t t56 = (uint32_t)((uint32_t)t55 + (uint32_t)((uint32_t)1ULL));
                gm_l5 = t56;
            }
        }
        goto gm_ls57;
gm_ll48:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls57:;
gm_lb1:;
        gm_l7 = ((uint64_t)0ULL);
        void * t58 = gm_l1;
        uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)t58) + 24) + 8));
        gm_l6 = t59;
        {
            for (;;) {
                uint64_t t61 = gm_l7;
                uint64_t t62 = gm_l6;
                uint8_t t63 = (t61 < t62);
                if (!t63) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t64 = gm_l7;
                            gm_l8 = t64;
                            void * t65 = gm_l0;
                            void * t66 = gm_l1;
                            void * t67 = GM_LD(void *, (((uint8_t *)t66) + 24));
                            uint64_t t68 = GM_LD(uint64_t, ((((uint8_t *)t66) + 24) + 8));
                            uint64_t t69 = gm_l8;
                            if ((uintptr_t)t69 >= (uintptr_t)(t68)) gm_trap_index((uintptr_t)t69, t68, gm_srcbu4asq8trfta, 396, 19);
                            gm_t88rcucg1b7uk t70 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t67) + (uintptr_t)t69 * 4));
                            uint64_t t71 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t65, t70);
                            if (gm_unw.kind) {
                                goto gm_ll60;
                            }
                            uint8_t t72 = (t71 > ((uint64_t)8ULL));
                            if (t72) {
                                void * t73 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                void * t75 = gm_l2;
                                void * t76 = GM_LD(void *, ((uint8_t *)t75));
                                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)t75) + 8));
                                uint64_t t78 = gm_l8;
                                if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srcbu4asq8trfta, 396, 45);
                                uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)t76) + (uintptr_t)t78 * 4));
                                if ((uintptr_t)t79 >= (uintptr_t)(t74)) gm_trap_index((uintptr_t)t79, t74, gm_srcbu4asq8trfta, 396, 40);
                                void * t80 = (void *)(((uint8_t *)t73) + (uintptr_t)t79 * 40);
                                uint64_t t81 = gm_l8;
                                if (!((uint64_t)(t81) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbu4asq8trfta, 396, 61);
                                uint32_t t82 = (uint32_t)t81;
                                gm_b0_1 t83 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t80, t82);
                                if (gm_unw.kind) {
                                    goto gm_ll60;
                                }
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 395, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t84 = gm_l7;
                uint64_t t85 = (uint64_t)((uint64_t)t84 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t85;
            }
        }
        goto gm_ls86;
gm_ll60:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls86:;
gm_lb6:;
    }
    {
        gm_trqfvmjtt4sij t87;
        gm_f_list_p79q9bc((void *)&t87, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t87;
        F.l10 = ((uint64_t)0ULL);
        gm_closure t88 = ((gm_closure){(void *)gm_f_take_80eji1e, (void *)&F.h, cx});
        gm_l11 = t88;
        gm_l13 = ((uint32_t)0ULL);
        void * t89 = gm_l2;
        uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)t89) + 280));
        uint32_t r91; bool o92 = __builtin_add_overflow(t90, ((uint32_t)1ULL), &r91);
        if (o92) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 413, 17);
        uint32_t t93 = r91;
        gm_l12 = t93;
        {
            for (;;) {
                uint32_t t95 = gm_l13;
                uint32_t t96 = gm_l12;
                uint8_t t97 = (t95 < t96);
                if (!t97) {
                    goto gm_lb11;
                }
                {
                    {
                        {
                            void * t98 = gm_l2;
                            void * t99 = (void *)(((uint8_t *)t98) + 408);
                            gm_b0_1 t100 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t99, ((uint32_t)4294967295ULL));
                            if (gm_unw.kind) {
                                goto gm_ll94;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 413, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint32_t t101 = gm_l13;
                uint32_t t102 = (uint32_t)((uint32_t)t101 + (uint32_t)((uint32_t)1ULL));
                gm_l13 = t102;
            }
        }
        goto gm_ls103;
gm_ll94:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb11; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb13; }
        }
        goto gm_lad;
gm_ls103:;
gm_lb11:;
        gm_trqfvmjtt4sij t104;
        gm_f_list_urufktd((void *)&t104, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t104;
        gm_l16 = ((uint32_t)0ULL);
        void * t105 = gm_l2;
        uint32_t t106 = GM_LD(uint32_t, (((uint8_t *)t105) + 280));
        uint32_t r107; bool o108 = __builtin_add_overflow(t106, ((uint32_t)1ULL), &r107);
        if (o108) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 416, 17);
        uint32_t t109 = r107;
        gm_l15 = t109;
        {
            for (;;) {
                uint32_t t111 = gm_l16;
                uint32_t t112 = gm_l15;
                uint8_t t113 = (t111 < t112);
                if (!t113) {
                    goto gm_lb16;
                }
                {
                    {
                        {
                            void * t114 = (void *)((uint8_t *)&F.l14);
                            gm_trqfvmjtt4sij t115;
                            gm_f_list_go2qg0b((void *)&t115, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll110;
                            }
                            gm_b0_1 t116 = gm_f_push_u46i39f((void *)NULL, cx, NULL, t114, &t115);
                            if (gm_unw.kind) {
                                goto gm_ll110;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 416, 5);
                    }
gm_lb19:;
                }
gm_lb18:;
                uint32_t t117 = gm_l16;
                uint32_t t118 = (uint32_t)((uint32_t)t117 + (uint32_t)((uint32_t)1ULL));
                gm_l16 = t118;
            }
        }
        goto gm_ls119;
gm_ll110:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb16; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb18; }
        }
        goto gm_lad;
gm_ls119:;
gm_lb16:;
        gm_l18 = ((uint32_t)0ULL);
        void * t120 = gm_l2;
        uint32_t t121 = GM_LD(uint32_t, (((uint8_t *)t120) + 280));
        gm_l17 = t121;
        {
            for (;;) {
                uint32_t t123 = gm_l18;
                uint32_t t124 = gm_l17;
                uint8_t t125 = (t123 < t124);
                if (!t125) {
                    goto gm_lb21;
                }
                {
                    {
                        {
                            uint32_t t126 = gm_l18;
                            gm_l19 = t126;
                            void * t127 = GM_LD(void *, ((uint8_t *)&F.l3));
                            uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                            uint32_t t129 = gm_l19;
                            if ((uintptr_t)t129 >= (uintptr_t)(t128)) gm_trap_index((uintptr_t)t129, t128, gm_srcbu4asq8trfta, 418, 18);
                            gm_b16_8 t130 = GM_LD(gm_b16_8, (((uint8_t *)t127) + (uintptr_t)t129 * 40));
                            gm_l20 = t130;
                            gm_l21 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t132 = gm_l21;
                                    uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                    uint8_t t134 = (t132 < t133);
                                    if (!t134) {
                                        goto gm_lb26;
                                    }
                                    {
                                        void * t135 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                        uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                        uint64_t t137 = gm_l21;
                                        {
                                            {
                                                uint32_t t138 = GM_LD(uint32_t, (((uint8_t *)t135) + (uintptr_t)t137 * 4));
                                                gm_l22 = t138;
                                                void * t139 = gm_l2;
                                                void * t140 = GM_LD(void *, (((uint8_t *)t139) + 288));
                                                uint64_t t141 = GM_LD(uint64_t, ((((uint8_t *)t139) + 288) + 8));
                                                uint32_t t142 = gm_l22;
                                                if ((uintptr_t)t142 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t142, t141, gm_srcbu4asq8trfta, 418, 28);
                                                gm_closure t143 = gm_l11;
                                                void * t144 = gm_l0;
                                                void * t145 = gm_l1;
                                                void * t146 = GM_LD(void *, (((uint8_t *)t145) + 24));
                                                uint64_t t147 = GM_LD(uint64_t, ((((uint8_t *)t145) + 24) + 8));
                                                uint32_t t148 = gm_l22;
                                                if ((uintptr_t)t148 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t148, t147, gm_srcbu4asq8trfta, 418, 53);
                                                gm_t88rcucg1b7uk t149 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t146) + (uintptr_t)t148 * 4));
                                                uint64_t t150 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t144, t149);
                                                if (gm_unw.kind) {
                                                    goto gm_ll131;
                                                }
                                                gm_closure t151 = t143;
                                                gm_node *ccx152 = t151.cx;
                                                void * t153 = t151.code;
                                                uint64_t t154;
                                                if (GM_PTR_TAGGED(t153)) {
                                                    t154 = ((uint64_t (*)(uint64_t))GM_PTR_UNTAG(t153))(t150);
                                                } else {
                                                    t154 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint64_t))t153)(t151.env, ccx152, NULL, t150);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll131;
                                                }
                                                if (!((uint64_t)(t154) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbu4asq8trfta, 418, 41);
                                                uint32_t t155 = (uint32_t)t154;
                                                GM_ST(uint32_t, (((uint8_t *)t140) + (uintptr_t)t142 * 4), t155);
                                                goto gm_lb29;
                                            }
gm_lb30:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 418, 9);
                                        }
gm_lb29:;
                                    }
gm_lb28:;
                                    uint64_t t156 = gm_l21;
                                    uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                                    gm_l21 = t157;
                                }
                            }
                            goto gm_ls158;
gm_ll131:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb26; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb28; }
                            }
                            goto gm_ll122;
gm_ls158:;
gm_lb26:;
                            void * t159 = gm_l2;
                            void * t160 = GM_LD(void *, (((uint8_t *)t159) + 328));
                            uint64_t t161 = GM_LD(uint64_t, ((((uint8_t *)t159) + 328) + 8));
                            uint32_t t162 = gm_l19;
                            if ((uintptr_t)t162 >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)t162, t161, gm_srcbu4asq8trfta, 419, 17);
                            uint32_t t163 = GM_LD(uint32_t, (((uint8_t *)t160) + (uintptr_t)t162 * 4));
                            gm_l23 = t163;
                            uint32_t t164 = gm_l23;
                            uint8_t t165 = (t164 > ((uint32_t)0ULL));
                            if (t165) {
                                void * t166 = gm_l2;
                                void * t167 = GM_LD(void *, (((uint8_t *)t166) + 408));
                                uint64_t t168 = GM_LD(uint64_t, ((((uint8_t *)t166) + 408) + 8));
                                uint32_t t169 = gm_l19;
                                if ((uintptr_t)t169 >= (uintptr_t)(t168)) gm_trap_index((uintptr_t)t169, t168, gm_srcbu4asq8trfta, 420, 23);
                                gm_closure t170 = gm_l11;
                                uint32_t t171 = gm_l23;
                                uint64_t t172 = (uint64_t)t171;
                                gm_closure t173 = t170;
                                gm_node *ccx174 = t173.cx;
                                void * t175 = t173.code;
                                uint64_t t176;
                                if (GM_PTR_TAGGED(t175)) {
                                    t176 = ((uint64_t (*)(uint64_t))GM_PTR_UNTAG(t175))(t172);
                                } else {
                                    t176 = ((uint64_t (*)(void *, gm_node *, gm_node *, uint64_t))t175)(t173.env, ccx174, NULL, t172);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll122;
                                }
                                if (!((uint64_t)(t176) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbu4asq8trfta, 420, 39);
                                uint32_t t177 = (uint32_t)t176;
                                GM_ST(uint32_t, (((uint8_t *)t167) + (uintptr_t)t169 * 4), t177);
                            }
                            void * t178 = gm_l2;
                            void * t179 = GM_LD(void *, (((uint8_t *)t178) + 160));
                            uint64_t t180 = GM_LD(uint64_t, ((((uint8_t *)t178) + 160) + 8));
                            uint32_t t181 = gm_l19;
                            if ((uintptr_t)t181 >= (uintptr_t)(t180)) gm_trap_index((uintptr_t)t181, t180, gm_srcbu4asq8trfta, 421, 18);
                            gm_b16_8 t182 = GM_LD(gm_b16_8, (((uint8_t *)t179) + (uintptr_t)t181 * 40));
                            gm_l24 = t182;
                            gm_l25 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t184 = gm_l25;
                                    uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                    uint8_t t186 = (t184 < t185);
                                    if (!t186) {
                                        goto gm_lb31;
                                    }
                                    {
                                        void * t187 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                        uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                        uint64_t t189 = gm_l25;
                                        {
                                            {
                                                uint32_t t190 = GM_LD(uint32_t, (((uint8_t *)t187) + (uintptr_t)t189 * 4));
                                                gm_l26 = t190;
                                                void * t191 = gm_l2;
                                                void * t192 = GM_LD(void *, (((uint8_t *)t191) + 288));
                                                uint64_t t193 = GM_LD(uint64_t, ((((uint8_t *)t191) + 288) + 8));
                                                uint32_t t194 = gm_l26;
                                                if ((uintptr_t)t194 >= (uintptr_t)(t193)) gm_trap_index((uintptr_t)t194, t193, gm_srcbu4asq8trfta, 422, 18);
                                                uint32_t t195 = GM_LD(uint32_t, (((uint8_t *)t192) + (uintptr_t)t194 * 4));
                                                gm_l27 = t195;
                                                uint32_t t196 = gm_l27;
                                                uint8_t t197 = (!(t196 == ((uint32_t)4294967295ULL)));
                                                if (t197) {
                                                    void * t198 = (void *)((uint8_t *)&F.l9);
                                                    uint32_t t199 = gm_l27;
                                                    uint64_t t200 = (uint64_t)t199;
                                                    void * t201 = gm_l0;
                                                    void * t202 = gm_l1;
                                                    void * t203 = GM_LD(void *, (((uint8_t *)t202) + 24));
                                                    uint64_t t204 = GM_LD(uint64_t, ((((uint8_t *)t202) + 24) + 8));
                                                    uint32_t t205 = gm_l26;
                                                    if ((uintptr_t)t205 >= (uintptr_t)(t204)) gm_trap_index((uintptr_t)t205, t204, gm_srcbu4asq8trfta, 423, 71);
                                                    gm_t88rcucg1b7uk t206 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t203) + (uintptr_t)t205 * 4));
                                                    uint64_t t207 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t201, t206);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll183;
                                                    }
                                                    uint64_t r208; bool o209 = __builtin_add_overflow(t207, ((uint64_t)7ULL), &r208);
                                                    if (o209) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 423, 64);
                                                    uint64_t t210 = r208;
                                                    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcbu4asq8trfta, 423, 63);
                                                    uint64_t t211 = (uint64_t)(t210 / ((uint64_t)8ULL));
                                                    uint64_t r212; bool o213 = __builtin_mul_overflow(t211, ((uint64_t)8ULL), &r212);
                                                    if (o213) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 423, 63);
                                                    uint64_t t214 = r212;
                                                    gm_t2lqu8jsj511d t215;
                                                    GM_ST(uint64_t, ((uint8_t *)&t215 + 0), t200);
                                                    GM_ST(uint64_t, ((uint8_t *)&t215 + 8), t214);
                                                    gm_b0_1 t216 = gm_f_push_e8rs6vf((void *)NULL, cx, NULL, t198, t215);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll183;
                                                    }
                                                }
                                                goto gm_lb34;
                                            }
gm_lb35:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 421, 9);
                                        }
gm_lb34:;
                                    }
gm_lb33:;
                                    uint64_t t217 = gm_l25;
                                    uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)1ULL));
                                    gm_l25 = t218;
                                }
                            }
                            goto gm_ls219;
gm_ll183:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb31; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb33; }
                            }
                            goto gm_ll122;
gm_ls219:;
gm_lb31:;
                            uint32_t t220 = gm_l23;
                            uint8_t t221 = (t220 > ((uint32_t)0ULL));
                            if (t221) {
                                void * t222 = GM_LD(void *, ((uint8_t *)&F.l14));
                                uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                void * t224 = gm_l2;
                                void * t225 = GM_LD(void *, (((uint8_t *)t224) + 368));
                                uint64_t t226 = GM_LD(uint64_t, ((((uint8_t *)t224) + 368) + 8));
                                uint32_t t227 = gm_l19;
                                if ((uintptr_t)t227 >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)t227, t226, gm_srcbu4asq8trfta, 425, 29);
                                uint32_t t228 = GM_LD(uint32_t, (((uint8_t *)t225) + (uintptr_t)t227 * 4));
                                if ((uintptr_t)t228 >= (uintptr_t)(t223)) gm_trap_index((uintptr_t)t228, t223, gm_srcbu4asq8trfta, 425, 23);
                                void * t229 = (void *)(((uint8_t *)t222) + (uintptr_t)t228 * 40);
                                uint32_t t230 = gm_l19;
                                gm_b0_1 t231 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t229, t230);
                                if (gm_unw.kind) {
                                    goto gm_ll122;
                                }
                            }
                            void * t232 = GM_LD(void *, ((uint8_t *)&F.l14));
                            uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                            uint32_t t234 = gm_l19;
                            if ((uintptr_t)t234 >= (uintptr_t)(t233)) gm_trap_index((uintptr_t)t234, t233, gm_srcbu4asq8trfta, 426, 18);
                            gm_b16_8 t235 = GM_LD(gm_b16_8, (((uint8_t *)t232) + (uintptr_t)t234 * 40));
                            gm_l28 = t235;
                            gm_l29 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t237 = gm_l29;
                                    uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                    uint8_t t239 = (t237 < t238);
                                    if (!t239) {
                                        goto gm_lb36;
                                    }
                                    {
                                        void * t240 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                        uint64_t t241 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                        uint64_t t242 = gm_l29;
                                        {
                                            {
                                                uint32_t t243 = GM_LD(uint32_t, (((uint8_t *)t240) + (uintptr_t)t242 * 4));
                                                gm_l30 = t243;
                                                void * t244 = (void *)((uint8_t *)&F.l9);
                                                void * t245 = gm_l2;
                                                void * t246 = GM_LD(void *, (((uint8_t *)t245) + 408));
                                                uint64_t t247 = GM_LD(uint64_t, ((((uint8_t *)t245) + 408) + 8));
                                                uint32_t t248 = gm_l30;
                                                if ((uintptr_t)t248 >= (uintptr_t)(t247)) gm_trap_index((uintptr_t)t248, t247, gm_srcbu4asq8trfta, 426, 48);
                                                uint32_t t249 = GM_LD(uint32_t, (((uint8_t *)t246) + (uintptr_t)t248 * 4));
                                                uint64_t t250 = (uint64_t)t249;
                                                void * t251 = gm_l2;
                                                void * t252 = GM_LD(void *, (((uint8_t *)t251) + 328));
                                                uint64_t t253 = GM_LD(uint64_t, ((((uint8_t *)t251) + 328) + 8));
                                                uint32_t t254 = gm_l30;
                                                if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srcbu4asq8trfta, 426, 75);
                                                uint32_t t255 = GM_LD(uint32_t, (((uint8_t *)t252) + (uintptr_t)t254 * 4));
                                                uint64_t t256 = (uint64_t)t255;
                                                uint64_t r257; bool o258 = __builtin_add_overflow(t256, ((uint64_t)7ULL), &r257);
                                                if (o258) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 426, 71);
                                                uint64_t t259 = r257;
                                                if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcbu4asq8trfta, 426, 70);
                                                uint64_t t260 = (uint64_t)(t259 / ((uint64_t)8ULL));
                                                uint64_t r261; bool o262 = __builtin_mul_overflow(t260, ((uint64_t)8ULL), &r261);
                                                if (o262) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 426, 70);
                                                uint64_t t263 = r261;
                                                gm_t2lqu8jsj511d t264;
                                                GM_ST(uint64_t, ((uint8_t *)&t264 + 0), t250);
                                                GM_ST(uint64_t, ((uint8_t *)&t264 + 8), t263);
                                                gm_b0_1 t265 = gm_f_push_e8rs6vf((void *)NULL, cx, NULL, t244, t264);
                                                if (gm_unw.kind) {
                                                    goto gm_ll236;
                                                }
                                                goto gm_lb39;
                                            }
gm_lb40:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 426, 9);
                                        }
gm_lb39:;
                                    }
gm_lb38:;
                                    uint64_t t266 = gm_l29;
                                    uint64_t t267 = (uint64_t)((uint64_t)t266 + (uint64_t)((uint64_t)1ULL));
                                    gm_l29 = t267;
                                }
                            }
                            goto gm_ls268;
gm_ll236:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb36; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb38; }
                            }
                            goto gm_ll122;
gm_ls268:;
gm_lb36:;
                            goto gm_lb24;
                        }
gm_lb25:;
                        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 417, 5);
                    }
gm_lb24:;
                }
gm_lb23:;
                uint32_t t269 = gm_l18;
                uint32_t t270 = (uint32_t)((uint32_t)t269 + (uint32_t)((uint32_t)1ULL));
                gm_l18 = t270;
            }
        }
        goto gm_ls271;
gm_ll122:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb21; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        }
        goto gm_lad;
gm_ls271:;
gm_lb21:;
    }
    {
        void * t272 = gm_l2;
        uint64_t t273 = F.l10;
        GM_ST(uint64_t, (((uint8_t *)t272) + 448), t273);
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
inline __attribute__((aligned(4))) void gm_f_lir_tag_hspeung(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_lir_tag_hspeung F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tcmkompbl09il gm_l2; /* u */
    uint64_t gm_l3; /* ts */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 386u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t57euh612ligr gm_l8;
    uint8_t gm_l9;
    {
        void * t7 = gm_l0;
        gm_t88rcucg1b7uk t8 = gm_l1;
        gm_f_union_def_h8mvf4t((void *)&gm_l8, t7, GM_CONV(gm_csguankko4lmhd, t8));
    }
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l8))[24] != 0);
    if (t9) {
        memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l8), 24);
    } else {
        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
        goto gm_fdone;
    }
    void * t10 = gm_l0;
    gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l2));
    uint64_t t12 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t12;
    uint64_t t13 = gm_l3;
    uint8_t t14 = (t13 > ((uint64_t)8ULL));
    if (t14) {
        gm_l9 = ((uint8_t)1);
    } else {
        uint64_t t15 = gm_l3;
        uint8_t t16 = ((t15 == ((uint64_t)0ULL)));
        gm_l9 = t16;
    }
    uint8_t t17 = gm_l9;
    if (t17) {
        memset(&(*(gm_tqu3m2l3n8mnc *)gm_out), 0, sizeof (*(gm_tqu3m2l3n8mnc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t18;
        gm_f_list_kl0t9m0((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t18;
    }
    gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 8));
    gm_l5 = t19;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l6;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t25 = gm_l6;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t23) + (uintptr_t)t25 * 72), 72);
                        }
                        {
                            void * t26 = (void *)((uint8_t *)&F.l4);
                            unsigned __int128 t27 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l7) + 24)));
                            uint64_t t28 = (uint64_t)t27;
                            uint64_t t29 = gm_l3;
                            uint64_t r30; bool o31 = __builtin_mul_overflow(((uint64_t)8ULL), t29, &r30);
                            if (o31) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 514, 79);
                            uint64_t t32 = r30;
                            uint32_t t33 = (uint32_t)t32;
                            uint64_t t34 = gm_f_mask64_vvoc1f6(t33);
                            uint64_t t35 = (uint64_t)(t28 & t34);
                            gm_b0_1 t36 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t26, t35);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 514, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t37 = gm_l6;
            uint64_t t38 = (uint64_t)((uint64_t)t37 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t38;
        }
    }
gm_lb1:;
    {
        uint64_t t39 = gm_l3;
        uint32_t t40 = (uint32_t)t39;
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_tiilmfd16v3fc t42;
        GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t42 + 0), t40);
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 8), t41);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out) + 28, 0);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out)), t42);
        ((uint8_t *)&(*(gm_tqu3m2l3n8mnc *)gm_out))[24] = 1;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lir_walk_7q2hhlb(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, void * a4, void * a5, gm_b16_8 a6) {
    struct gm_fr_lir_walk_7q2hhlb F;
    void * gm_l1; /* info */
    void * gm_l2; /* func */
    gm_b16_8 gm_l6; /* insts */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    void * gm_l10; /* inst */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* k */
    uint32_t gm_l16; /* d */
    uint32_t gm_l18; /* l */
    gm_b16_8 gm_l19; /* body */
    gm_b16_8 gm_l20; /* body */
    uint32_t gm_l21; /* end */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint32_t gm_l25; /* t */
    gm_b16_8 gm_l26; /* then */
    gm_b16_8 gm_l27; /* else_ */
    gm_b16_8 gm_l28; /* body */
    gm_b16_8 gm_l29; /* body */
    gm_b16_8 gm_l30; /* install */
    gm_b16_8 gm_l32; /* body */
    uint32_t gm_l33; /* t */
    uint32_t gm_l34; /* end */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint32_t gm_l38; /* t */
    GM_STACK_CHECK(&F, 3010u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    F.l4 = a4;
    F.l5 = a5;
    gm_l6 = a6;
    uint8_t gm_l39;
    gm_t9805qtonbsag gm_l40;
    gm_tijr008e33o2m gm_l41;
    uint8_t gm_l42;
    gm_t7b7esi3n9r90 gm_l43;
    gm_t7b7esi3n9r90 gm_l44;
    gm_tqetrgo0q24b5 gm_l45;
    {
        gm_l8 = ((uint64_t)0ULL);
        uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        gm_l7 = t45;
        {
            for (;;) {
                {
                    uint64_t t47 = gm_l8;
                    uint64_t t48 = gm_l7;
                    uint8_t t49 = (t47 < t48);
                    if (!t49) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t50 = gm_l8;
                                        gm_l9 = t50;
                                        void * t51 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t53 = gm_l9;
                                        void * t54 = (void *)(((uint8_t *)t51) + (uintptr_t)t53 * 224);
                                        gm_l10 = t54;
                                        void * t55 = F.l3;
                                        uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)t55) + 280));
                                        F.l11 = t56;
                                        void * t57 = F.l3;
                                        void * t58 = F.l3;
                                        uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)t58) + 280));
                                        uint32_t r60; bool o61 = __builtin_add_overflow(t59, ((uint32_t)1ULL), &r60);
                                        if (o61) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 281, 9);
                                        uint32_t t62 = r60;
                                        GM_ST(uint32_t, (((uint8_t *)t57) + 280), t62);
                                        void * t63 = F.l3;
                                        void * t64 = (void *)(((uint8_t *)t63) + 328);
                                        void * t65 = F.l0;
                                        void * t66 = gm_l2;
                                        void * t67 = gm_l10;
                                        void * t68 = (void *)((uint8_t *)t67);
                                        uint32_t t69 = gm_f_lir_scratch_need_ra9tfje((void *)NULL, cx, NULL, t65, t66, t68);
                                        if (gm_unw.kind) {
                                            goto gm_ll46;
                                        }
                                        gm_b0_1 t70 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t64, t69);
                                        if (gm_unw.kind) {
                                            goto gm_ll46;
                                        }
                                        void * t71 = F.l3;
                                        void * t72 = (void *)(((uint8_t *)t71) + 368);
                                        uint32_t t73 = F.l11;
                                        gm_b0_1 t74 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t72, t73);
                                        if (gm_unw.kind) {
                                            goto gm_ll46;
                                        }
                                        void * t75 = gm_l10;
                                        void * t76 = (void *)((uint8_t *)t75);
                                        gm_closure t77 = ((gm_closure){(void *)gm_f_fn_i7p391n, (void *)&F.h, cx});
                                        gm_f_lir_operands_viru7f4(t76, t77);
                                        if (gm_unw.kind) {
                                            goto gm_ll46;
                                        }
                                        void * t78 = gm_l10;
                                        {
                                            {
                                                uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)t78) + 0));
                                                uint8_t t80 = (uint8_t)(t79 == ((uint8_t)38ULL));
                                                if (!t80) {
                                                    goto gm_lb7;
                                                }
                                                gm_l39 = ((uint8_t)1);
                                                goto gm_lb6;
                                            }
gm_lb7:;
                                            {
                                                gm_l39 = ((uint8_t)0);
                                                goto gm_lb6;
                                            }
gm_lb8:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 296, 12);
                                        }
gm_lb6:;
                                        uint8_t t81 = gm_l39;
                                        if (t81) {
                                            void * t82 = F.l5;
                                            uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)t82) + 8));
                                            uint8_t t84 = (t83 > ((uint64_t)0ULL));
                                            if (t84) {
                                                void * t85 = F.l5;
                                                uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)t85) + 8));
                                                uint64_t x89 = t86;
                                                uint64_t r87 = (uint64_t)(x89 - ((uint64_t)1ULL)); bool o88 = r87 > x89;
                                                if (o88) gm_trap("integer overflow in `-`", gm_srcbu4asq8trfta, 298, 24);
                                                uint64_t t90 = r87;
                                                F.l12 = t90;
                                                void * t91 = gm_l10;
                                                void * t92 = (void *)((uint8_t *)t91);
                                                gm_closure t93 = ((gm_closure){(void *)gm_f_fn_m1d2utp, (void *)&F.h, cx});
                                                gm_f_lir_operands_viru7f4(t92, t93);
                                                if (gm_unw.kind) {
                                                    goto gm_ll46;
                                                }
                                                void * t94 = F.l5;
                                                void * t95 = GM_LD(void *, ((uint8_t *)t94));
                                                uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)t94) + 8));
                                                uint64_t t97 = F.l12;
                                                if ((uintptr_t)t97 >= (uintptr_t)(t96)) gm_trap_index((uintptr_t)t97, t96, gm_srcbu4asq8trfta, 301, 17);
                                                void * t98 = (void *)(((uint8_t *)t95) + (uintptr_t)t97 * 40);
                                                uint32_t x101 = ((uint32_t)4294967295ULL);
                                                uint32_t r99 = (uint32_t)(x101 - ((uint32_t)1ULL)); bool o100 = r99 > x101;
                                                if (o100) gm_trap("integer overflow in `-`", gm_srcbu4asq8trfta, 301, 33);
                                                uint32_t t102 = r99;
                                                uint32_t t103 = F.l11;
                                                uint32_t x106 = t102;
                                                uint32_t r104 = (uint32_t)(x106 - t103); bool o105 = r104 > x106;
                                                if (o105) gm_trap("integer overflow in `-`", gm_srcbu4asq8trfta, 301, 33);
                                                uint32_t t107 = r104;
                                                gm_b0_1 t108 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t98, t107);
                                                if (gm_unw.kind) {
                                                    goto gm_ll46;
                                                }
                                            }
                                        }
                                    }
                                    {
                                        void * t109 = gm_l10;
                                        void * t110 = (void *)((uint8_t *)t109);
                                        gm_closure t111 = ((gm_closure){(void *)gm_f_fn_3okt3uk, (void *)&F.h, cx});
                                        gm_f_for_each_value_j9v56m8(t110, t111);
                                        if (gm_unw.kind) {
                                            goto gm_ll46;
                                        }
                                        void * t112 = F.l0;
                                        void * t113 = gm_l2;
                                        void * t114 = gm_l10;
                                        void * t115 = (void *)((uint8_t *)t114);
                                        gm_b16_8 t116 = gm_f_lir_op_consts_q5gvbi3((void *)NULL, cx, NULL, t112, t113, t115);
                                        if (gm_unw.kind) {
                                            goto gm_ll46;
                                        }
                                        gm_l13 = t116;
                                        gm_l14 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t118 = gm_l14;
                                                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                                uint8_t t120 = (t118 < t119);
                                                if (!t120) {
                                                    goto gm_lb9;
                                                }
                                                {
                                                    void * t121 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                                    uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                                    uint64_t t123 = gm_l14;
                                                    {
                                                        {
                                                            uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)t121) + (uintptr_t)t123 * 8));
                                                            gm_l15 = t124;
                                                            uint64_t t125 = gm_l15;
                                                            void * t126 = F.l3;
                                                            gm_b16_8 t127 = GM_LD(gm_b16_8, (((uint8_t *)t126) + 240));
                                                            uint8_t t128 = 0;
                                                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t127) + 8)); i++) if (gm_eqb2nno7n67r(((uint8_t *)GM_LD(void *, ((uint8_t *)&t127))) + i * 8, ((uint8_t *)&t125))) { t128 = 1; break; }
                                                            uint8_t t129 = (uint8_t)(!t128);
                                                            if (t129) {
                                                                void * t130 = F.l3;
                                                                void * t131 = (void *)(((uint8_t *)t130) + 240);
                                                                uint64_t t132 = gm_l15;
                                                                gm_b0_1 t133 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t131, t132);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll117;
                                                                }
                                                            }
                                                            goto gm_lb12;
                                                        }
gm_lb13:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 319, 9);
                                                    }
gm_lb12:;
                                                }
gm_lb11:;
                                                uint64_t t134 = gm_l14;
                                                uint64_t t135 = (uint64_t)((uint64_t)t134 + (uint64_t)((uint64_t)1ULL));
                                                gm_l14 = t135;
                                            }
                                        }
                                        goto gm_ls136;
gm_ll117:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                        if (gm_unw.kind == GM_BREAK) {
                                        gm_unw.kind = GM_NONE; goto gm_lb9; }
                                        if (gm_unw.kind == GM_CONTINUE) {
                                        gm_unw.kind = GM_NONE; goto gm_lb11; }
                                        }
                                        goto gm_ll46;
gm_ls136:;
gm_lb9:;
                                        {
                                            {
                                                void * t137 = gm_l10;
                                                void * t138 = (void *)((uint8_t *)t137);
                                                gm_t9805qtonbsag t139 = gm_f_dst_of_c0rv8d0(t138);
                                                gm_l40 = t139;
                                                uint8_t t140 = (uint8_t)((((uint8_t *)&gm_l40))[4] != 0);
                                                if (!t140) {
                                                    goto gm_lb15;
                                                }
                                                uint32_t t141 = GM_LD(uint32_t, ((uint8_t *)&gm_l40));
                                                gm_l16 = t141;
                                                uint32_t t142 = gm_l16;
                                                uint64_t t143 = (uint64_t)t142;
                                                void * t144 = F.l3;
                                                uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)t144) + 8));
                                                uint8_t t146 = (t143 < t145);
                                                if (t146) {
                                                    void * t147 = F.l3;
                                                    void * t148 = GM_LD(void *, ((uint8_t *)t147));
                                                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)t147) + 8));
                                                    uint32_t t150 = gm_l16;
                                                    if ((uintptr_t)t150 >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)t150, t149, gm_srcbu4asq8trfta, 324, 17);
                                                    uint32_t t151 = F.l11;
                                                    GM_ST(uint32_t, (((uint8_t *)t148) + (uintptr_t)t150 * 4), t151);
                                                    void * t152 = F.l3;
                                                    void * t153 = GM_LD(void *, (((uint8_t *)t152) + 80));
                                                    uint64_t t154 = GM_LD(uint64_t, ((((uint8_t *)t152) + 80) + 8));
                                                    uint32_t t155 = gm_l16;
                                                    if ((uintptr_t)t155 >= (uintptr_t)(t154)) gm_trap_index((uintptr_t)t155, t154, gm_srcbu4asq8trfta, 325, 17);
                                                    uint32_t t156 = F.l11;
                                                    GM_ST(uint32_t, (((uint8_t *)t153) + (uintptr_t)t155 * 4), t156);
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                        }
gm_lb14:;
                                    }
                                    {
                                        void * t157 = gm_l10;
                                        {
                                            {
                                                {
                                                    uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)t157) + 0));
                                                    uint8_t t159 = (uint8_t)(t158 == ((uint8_t)25ULL));
                                                    if (!t159) {
                                                        goto gm_lb17;
                                                    }
                                                    memmove(((uint8_t *)&F.l17), (((uint8_t *)t157) + 16), 56);
                                                    {
                                                        {
                                                            uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&F.l17) + 0));
                                                            uint8_t t161 = (uint8_t)(t160 == ((uint8_t)0ULL));
                                                            if (!t161) {
                                                                goto gm_lb19;
                                                            }
                                                            uint32_t t162 = GM_LD(uint32_t, (((uint8_t *)&F.l17) + 8));
                                                            gm_l18 = t162;
                                                            uint32_t t163 = gm_l18;
                                                            uint64_t t164 = (uint64_t)t163;
                                                            void * t165 = F.l3;
                                                            uint64_t t166 = GM_LD(uint64_t, ((((uint8_t *)t165) + 200) + 8));
                                                            uint8_t t167 = (t164 < t166);
                                                            if (t167) {
                                                                void * t168 = F.l3;
                                                                void * t169 = GM_LD(void *, (((uint8_t *)t168) + 200));
                                                                uint64_t t170 = GM_LD(uint64_t, ((((uint8_t *)t168) + 200) + 8));
                                                                uint32_t t171 = gm_l18;
                                                                if ((uintptr_t)t171 >= (uintptr_t)(t170)) gm_trap_index((uintptr_t)t171, t170, gm_srcbu4asq8trfta, 330, 47);
                                                                void * t172 = (void *)(((uint8_t *)t169) + (uintptr_t)t171 * 40);
                                                                uint32_t t173 = F.l11;
                                                                gm_b0_1 t174 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t172, t173);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll46;
                                                                }
                                                            }
                                                            goto gm_lb18;
                                                        }
gm_lb19:;
                                                    }
gm_lb18:;
                                                    goto gm_lb16;
                                                }
gm_lb17:;
                                                {
                                                    uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)t157) + 0));
                                                    uint8_t t176 = (uint8_t)(t175 == ((uint8_t)27ULL));
                                                    if (!t176) {
                                                        goto gm_lb20;
                                                    }
                                                    gm_b16_8 t177 = GM_LD(gm_b16_8, ((((uint8_t *)t157) + 16) + 8));
                                                    gm_l19 = t177;
                                                    void * t178 = F.l0;
                                                    void * t179 = gm_l1;
                                                    void * t180 = gm_l2;
                                                    void * t181 = F.l3;
                                                    void * t182 = F.l4;
                                                    void * t183 = F.l5;
                                                    gm_b16_8 t184 = gm_l19;
                                                    gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&t184));
                                                    gm_b0_1 t186 = gm_f_lir_walk_7q2hhlb((void *)NULL, cx, NULL, t178, t179, t180, t181, t182, t183, t185);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    void * t187 = F.l3;
                                                    void * t188 = (void *)(((uint8_t *)t187) + 368);
                                                    void * t189 = F.l3;
                                                    uint32_t t190 = GM_LD(uint32_t, (((uint8_t *)t189) + 280));
                                                    gm_b0_1 t191 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t188, t190);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    void * t192 = F.l3;
                                                    void * t193 = F.l3;
                                                    uint32_t t194 = GM_LD(uint32_t, (((uint8_t *)t193) + 280));
                                                    uint32_t r195; bool o196 = __builtin_add_overflow(t194, ((uint32_t)1ULL), &r195);
                                                    if (o196) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 335, 17);
                                                    uint32_t t197 = r195;
                                                    GM_ST(uint32_t, (((uint8_t *)t192) + 280), t197);
                                                    void * t198 = F.l3;
                                                    void * t199 = (void *)(((uint8_t *)t198) + 328);
                                                    gm_b0_1 t200 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t199, ((uint32_t)0ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    goto gm_lb16;
                                                }
gm_lb20:;
                                                {
                                                    uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)t157) + 0));
                                                    uint8_t t202 = (uint8_t)(t201 == ((uint8_t)28ULL));
                                                    if (!t202) {
                                                        goto gm_lb21;
                                                    }
                                                    gm_b16_8 t203 = GM_LD(gm_b16_8, ((((uint8_t *)t157) + 16) + 8));
                                                    gm_l20 = t203;
                                                    {
                                                        void * t204 = F.l4;
                                                        uint32_t t205 = F.l11;
                                                        gm_trqfvmjtt4sij t206;
                                                        gm_f_list_go2qg0b((void *)&t206, (void *)NULL, cx, NULL);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll46;
                                                        }
                                                        gm_tha5675rv512q t207;
                                                        GM_ST(uint32_t, (uint8_t *)&t207 + 4, 0);
                                                        GM_ST(uint32_t, ((uint8_t *)&t207 + 0), t205);
                                                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t207 + 8), t206);
                                                        gm_b0_1 t208 = gm_f_push_07k5jlh((void *)NULL, cx, NULL, t204, &t207);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll46;
                                                        }
                                                    }
                                                    void * t209 = F.l0;
                                                    void * t210 = gm_l1;
                                                    void * t211 = gm_l2;
                                                    void * t212 = F.l3;
                                                    void * t213 = F.l4;
                                                    void * t214 = F.l5;
                                                    gm_b16_8 t215 = gm_l20;
                                                    gm_b16_8 t216 = GM_LD(gm_b16_8, ((uint8_t *)&t215));
                                                    gm_b0_1 t217 = gm_f_lir_walk_7q2hhlb((void *)NULL, cx, NULL, t209, t210, t211, t212, t213, t214, t216);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    void * t218 = F.l3;
                                                    uint32_t t219 = GM_LD(uint32_t, (((uint8_t *)t218) + 280));
                                                    gm_l21 = t219;
                                                    void * t220 = F.l3;
                                                    void * t221 = (void *)(((uint8_t *)t220) + 368);
                                                    void * t222 = F.l3;
                                                    uint32_t t223 = GM_LD(uint32_t, (((uint8_t *)t222) + 280));
                                                    gm_b0_1 t224 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t221, t223);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    void * t225 = F.l3;
                                                    void * t226 = F.l3;
                                                    uint32_t t227 = GM_LD(uint32_t, (((uint8_t *)t226) + 280));
                                                    uint32_t r228; bool o229 = __builtin_add_overflow(t227, ((uint32_t)1ULL), &r228);
                                                    if (o229) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 343, 17);
                                                    uint32_t t230 = r228;
                                                    GM_ST(uint32_t, (((uint8_t *)t225) + 280), t230);
                                                    void * t231 = F.l3;
                                                    void * t232 = (void *)(((uint8_t *)t231) + 328);
                                                    gm_b0_1 t233 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t232, ((uint32_t)0ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    {
                                                        void * t234 = F.l4;
                                                        gm_f_pop_n3198fp((void *)&gm_l41, t234);
                                                    }
                                                    uint8_t t235 = (uint8_t)((((uint8_t *)&gm_l41))[48] != 0);
                                                    if (t235) {
                                                        memmove(((uint8_t *)&F.l22), ((uint8_t *)&gm_l41), 48);
                                                    } else {
                                                        gm_trap("reached `@unreachable()`", gm_srcbu4asq8trfta, 345, 38);
                                                    }
                                                    gm_b16_8 t236 = GM_LD(gm_b16_8, (((uint8_t *)&F.l22) + 8));
                                                    gm_l23 = t236;
                                                    gm_l24 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t238 = gm_l24;
                                                            uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                            uint8_t t240 = (t238 < t239);
                                                            if (!t240) {
                                                                goto gm_lb22;
                                                            }
                                                            {
                                                                void * t241 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                                uint64_t t242 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                                uint64_t t243 = gm_l24;
                                                                {
                                                                    {
                                                                        uint32_t t244 = GM_LD(uint32_t, (((uint8_t *)t241) + (uintptr_t)t243 * 4));
                                                                        gm_l25 = t244;
                                                                        void * t245 = F.l3;
                                                                        void * t246 = GM_LD(void *, (((uint8_t *)t245) + 80));
                                                                        uint64_t t247 = GM_LD(uint64_t, ((((uint8_t *)t245) + 80) + 8));
                                                                        uint32_t t248 = gm_l25;
                                                                        if ((uintptr_t)t248 >= (uintptr_t)(t247)) gm_trap_index((uintptr_t)t248, t247, gm_srcbu4asq8trfta, 347, 24);
                                                                        uint32_t t249 = GM_LD(uint32_t, (((uint8_t *)t246) + (uintptr_t)t248 * 4));
                                                                        uint32_t t250 = gm_l21;
                                                                        uint8_t t251 = (t249 < t250);
                                                                        if (t251) {
                                                                            void * t252 = F.l3;
                                                                            void * t253 = GM_LD(void *, (((uint8_t *)t252) + 80));
                                                                            uint64_t t254 = GM_LD(uint64_t, ((((uint8_t *)t252) + 80) + 8));
                                                                            uint32_t t255 = gm_l25;
                                                                            if ((uintptr_t)t255 >= (uintptr_t)(t254)) gm_trap_index((uintptr_t)t255, t254, gm_srcbu4asq8trfta, 347, 43);
                                                                            uint32_t t256 = gm_l21;
                                                                            GM_ST(uint32_t, (((uint8_t *)t253) + (uintptr_t)t255 * 4), t256);
                                                                        }
                                                                        goto gm_lb25;
                                                                    }
gm_lb26:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 346, 17);
                                                                }
gm_lb25:;
                                                            }
gm_lb24:;
                                                            uint64_t t257 = gm_l24;
                                                            uint64_t t258 = (uint64_t)((uint64_t)t257 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l24 = t258;
                                                        }
                                                    }
gm_lb22:;
                                                    goto gm_lb16;
                                                }
gm_lb21:;
                                            }
                                            {
                                                {
                                                    uint8_t t259 = GM_LD(uint8_t, (((uint8_t *)t157) + 0));
                                                    uint8_t t260 = (uint8_t)(t259 == ((uint8_t)29ULL));
                                                    if (!t260) {
                                                        goto gm_lb27;
                                                    }
                                                    gm_b16_8 t261 = GM_LD(gm_b16_8, ((((uint8_t *)t157) + 16) + 48));
                                                    gm_l26 = t261;
                                                    gm_b16_8 t262 = GM_LD(gm_b16_8, ((((uint8_t *)t157) + 16) + 64));
                                                    gm_l27 = t262;
                                                    void * t263 = F.l0;
                                                    void * t264 = gm_l1;
                                                    void * t265 = gm_l2;
                                                    void * t266 = F.l3;
                                                    void * t267 = F.l4;
                                                    void * t268 = F.l5;
                                                    gm_b16_8 t269 = gm_l26;
                                                    gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&t269));
                                                    gm_b0_1 t271 = gm_f_lir_walk_7q2hhlb((void *)NULL, cx, NULL, t263, t264, t265, t266, t267, t268, t270);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    void * t272 = F.l0;
                                                    void * t273 = gm_l1;
                                                    void * t274 = gm_l2;
                                                    void * t275 = F.l3;
                                                    void * t276 = F.l4;
                                                    void * t277 = F.l5;
                                                    gm_b16_8 t278 = gm_l27;
                                                    gm_b16_8 t279 = GM_LD(gm_b16_8, ((uint8_t *)&t278));
                                                    gm_b0_1 t280 = gm_f_lir_walk_7q2hhlb((void *)NULL, cx, NULL, t272, t273, t274, t275, t276, t277, t279);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    void * t281 = F.l3;
                                                    void * t282 = (void *)(((uint8_t *)t281) + 368);
                                                    void * t283 = F.l3;
                                                    uint32_t t284 = GM_LD(uint32_t, (((uint8_t *)t283) + 280));
                                                    gm_b0_1 t285 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t282, t284);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    void * t286 = F.l3;
                                                    void * t287 = F.l3;
                                                    uint32_t t288 = GM_LD(uint32_t, (((uint8_t *)t287) + 280));
                                                    uint32_t r289; bool o290 = __builtin_add_overflow(t288, ((uint32_t)1ULL), &r289);
                                                    if (o290) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 354, 17);
                                                    uint32_t t291 = r289;
                                                    GM_ST(uint32_t, (((uint8_t *)t286) + 280), t291);
                                                    void * t292 = F.l3;
                                                    void * t293 = (void *)(((uint8_t *)t292) + 328);
                                                    gm_b0_1 t294 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t293, ((uint32_t)0ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    goto gm_lb16;
                                                }
gm_lb27:;
                                                {
                                                    {
                                                        {
                                                            uint8_t t295 = GM_LD(uint8_t, (((uint8_t *)t157) + 0));
                                                            uint8_t t296 = (uint8_t)(t295 == ((uint8_t)33ULL));
                                                            if (!t296) {
                                                                goto gm_lb30;
                                                            }
                                                            gm_b16_8 t297 = GM_LD(gm_b16_8, ((((uint8_t *)t157) + 16) + 8));
                                                            gm_l28 = t297;
                                                            goto gm_lb29;
                                                        }
gm_lb30:;
                                                        {
                                                            uint8_t t298 = GM_LD(uint8_t, (((uint8_t *)t157) + 0));
                                                            uint8_t t299 = (uint8_t)(t298 == ((uint8_t)36ULL));
                                                            if (!t299) {
                                                                goto gm_lb31;
                                                            }
                                                            gm_b16_8 t300 = GM_LD(gm_b16_8, (((uint8_t *)t157) + 16));
                                                            gm_l28 = t300;
                                                            goto gm_lb29;
                                                        }
gm_lb31:;
                                                        goto gm_lb28;
                                                    }
gm_lb29:;
                                                    void * t301 = gm_l10;
                                                    {
                                                        {
                                                            uint8_t t302 = GM_LD(uint8_t, (((uint8_t *)t301) + 0));
                                                            uint8_t t303 = (uint8_t)(t302 == ((uint8_t)33ULL));
                                                            if (!t303) {
                                                                goto gm_lb33;
                                                            }
                                                            gm_l42 = ((uint8_t)1);
                                                            goto gm_lb32;
                                                        }
gm_lb33:;
                                                        {
                                                            gm_l42 = ((uint8_t)0);
                                                            goto gm_lb32;
                                                        }
gm_lb34:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 358, 20);
                                                    }
gm_lb32:;
                                                    uint8_t t304 = gm_l42;
                                                    if (t304) {
                                                        void * t305 = F.l3;
                                                        GM_ST(uint8_t, (((uint8_t *)t305) + 456), ((uint8_t)1));
                                                    }
                                                    void * t306 = F.l0;
                                                    void * t307 = gm_l1;
                                                    void * t308 = gm_l2;
                                                    void * t309 = F.l3;
                                                    void * t310 = F.l4;
                                                    void * t311 = F.l5;
                                                    gm_b16_8 t312 = gm_l28;
                                                    gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&t312));
                                                    gm_b0_1 t314 = gm_f_lir_walk_7q2hhlb((void *)NULL, cx, NULL, t306, t307, t308, t309, t310, t311, t313);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    void * t315 = F.l3;
                                                    void * t316 = (void *)(((uint8_t *)t315) + 368);
                                                    void * t317 = F.l3;
                                                    uint32_t t318 = GM_LD(uint32_t, (((uint8_t *)t317) + 280));
                                                    gm_b0_1 t319 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t316, t318);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    void * t320 = F.l3;
                                                    void * t321 = F.l3;
                                                    uint32_t t322 = GM_LD(uint32_t, (((uint8_t *)t321) + 280));
                                                    uint32_t r323; bool o324 = __builtin_add_overflow(t322, ((uint32_t)1ULL), &r323);
                                                    if (o324) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 361, 17);
                                                    uint32_t t325 = r323;
                                                    GM_ST(uint32_t, (((uint8_t *)t320) + 280), t325);
                                                    void * t326 = F.l3;
                                                    void * t327 = (void *)(((uint8_t *)t326) + 328);
                                                    gm_b0_1 t328 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t327, ((uint32_t)0ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    goto gm_lb16;
                                                }
gm_lb28:;
                                            }
                                            {
                                                {
                                                    uint8_t t329 = GM_LD(uint8_t, (((uint8_t *)t157) + 0));
                                                    uint8_t t330 = (uint8_t)(t329 == ((uint8_t)37ULL));
                                                    if (!t330) {
                                                        goto gm_lb35;
                                                    }
                                                    gm_b16_8 t331 = GM_LD(gm_b16_8, ((((uint8_t *)t157) + 16) + 8));
                                                    gm_l30 = t331;
                                                    {
                                                        memmove(((uint8_t *)&F.l31), ((((uint8_t *)t157) + 16) + 32), 64);
                                                    }
                                                    gm_b16_8 t332 = GM_LD(gm_b16_8, ((((uint8_t *)t157) + 16) + 96));
                                                    gm_l32 = t332;
                                                    void * t333 = F.l3;
                                                    GM_ST(uint8_t, (((uint8_t *)t333) + 457), ((uint8_t)1));
                                                    {
                                                        void * t334 = F.l5;
                                                        gm_trqfvmjtt4sij t335;
                                                        gm_f_list_go2qg0b((void *)&t335, (void *)NULL, cx, NULL);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll46;
                                                        }
                                                        gm_b0_1 t336 = gm_f_push_u46i39f((void *)NULL, cx, NULL, t334, &t335);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll46;
                                                        }
                                                    }
                                                    {
                                                        {
                                                            uint8_t t337 = (uint8_t)((((uint8_t *)&F.l31))[48] != 0);
                                                            if (t337) {
                                                                memmove(((uint8_t *)&gm_l43), ((uint8_t *)&F.l31), 48);
                                                            } else {
                                                                void * t338 = F.l0;
                                                                void * t339 = GM_LD(void *, (((uint8_t *)t338) + 8));
                                                                void * t340 = (void *)(((uint8_t *)t339) + 8);
                                                                gm_t88rcucg1b7uk t341 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t340);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll46;
                                                                }
                                                                memset(&gm_l43, 0, sizeof gm_l43);
                                                                GM_ST(uint8_t, ((uint8_t *)&gm_l43 + 0), ((uint8_t)3ULL));
                                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l43 + 16), t341);
                                                            }
                                                            memmove(((uint8_t *)&gm_l44), ((uint8_t *)&gm_l43), 48);
                                                            uint8_t t342 = GM_LD(uint8_t, (((uint8_t *)&gm_l44) + 0));
                                                            uint8_t t343 = (uint8_t)(t342 == ((uint8_t)0ULL));
                                                            if (!t343) {
                                                                goto gm_lb37;
                                                            }
                                                            uint32_t t344 = GM_LD(uint32_t, (((uint8_t *)&gm_l44) + 16));
                                                            gm_l33 = t344;
                                                            void * t345 = F.l5;
                                                            void * t346 = GM_LD(void *, ((uint8_t *)t345));
                                                            uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)t345) + 8));
                                                            void * t348 = F.l5;
                                                            uint64_t t349 = GM_LD(uint64_t, (((uint8_t *)t348) + 8));
                                                            uint64_t x352 = t349;
                                                            uint64_t r350 = (uint64_t)(x352 - ((uint64_t)1ULL)); bool o351 = r350 > x352;
                                                            if (o351) gm_trap("integer overflow in `-`", gm_srcbu4asq8trfta, 368, 67);
                                                            uint64_t t353 = r350;
                                                            if ((uintptr_t)t353 >= (uintptr_t)(t347)) gm_trap_index((uintptr_t)t353, t347, gm_srcbu4asq8trfta, 368, 61);
                                                            void * t354 = (void *)(((uint8_t *)t346) + (uintptr_t)t353 * 40);
                                                            uint32_t t355 = gm_l33;
                                                            gm_b0_1 t356 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t354, t355);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll46;
                                                            }
                                                            goto gm_lb36;
                                                        }
gm_lb37:;
                                                    }
gm_lb36:;
                                                    void * t357 = F.l0;
                                                    void * t358 = gm_l1;
                                                    void * t359 = gm_l2;
                                                    void * t360 = F.l3;
                                                    void * t361 = F.l4;
                                                    void * t362 = F.l5;
                                                    gm_b16_8 t363 = gm_l30;
                                                    gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)&t363));
                                                    gm_b0_1 t365 = gm_f_lir_walk_7q2hhlb((void *)NULL, cx, NULL, t357, t358, t359, t360, t361, t362, t364);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    void * t366 = F.l0;
                                                    void * t367 = gm_l1;
                                                    void * t368 = gm_l2;
                                                    void * t369 = F.l3;
                                                    void * t370 = F.l4;
                                                    void * t371 = F.l5;
                                                    gm_b16_8 t372 = gm_l32;
                                                    gm_b16_8 t373 = GM_LD(gm_b16_8, ((uint8_t *)&t372));
                                                    gm_b0_1 t374 = gm_f_lir_walk_7q2hhlb((void *)NULL, cx, NULL, t366, t367, t368, t369, t370, t371, t373);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    void * t375 = F.l3;
                                                    uint32_t t376 = GM_LD(uint32_t, (((uint8_t *)t375) + 280));
                                                    gm_l34 = t376;
                                                    void * t377 = F.l3;
                                                    void * t378 = (void *)(((uint8_t *)t377) + 368);
                                                    void * t379 = F.l3;
                                                    uint32_t t380 = GM_LD(uint32_t, (((uint8_t *)t379) + 280));
                                                    gm_b0_1 t381 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t378, t380);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    void * t382 = F.l3;
                                                    void * t383 = F.l3;
                                                    uint32_t t384 = GM_LD(uint32_t, (((uint8_t *)t383) + 280));
                                                    uint32_t r385; bool o386 = __builtin_add_overflow(t384, ((uint32_t)1ULL), &r385);
                                                    if (o386) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 373, 17);
                                                    uint32_t t387 = r385;
                                                    GM_ST(uint32_t, (((uint8_t *)t382) + 280), t387);
                                                    void * t388 = F.l3;
                                                    void * t389 = (void *)(((uint8_t *)t388) + 328);
                                                    gm_b0_1 t390 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t389, ((uint32_t)0ULL));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll46;
                                                    }
                                                    {
                                                        void * t391 = F.l5;
                                                        gm_f_pop_vk36som((void *)&gm_l45, t391);
                                                    }
                                                    uint8_t t392 = (uint8_t)((((uint8_t *)&gm_l45))[40] != 0);
                                                    if (t392) {
                                                        memmove(((uint8_t *)&F.l35), ((uint8_t *)&gm_l45), 40);
                                                    } else {
                                                        gm_trap("reached `@unreachable()`", gm_srcbu4asq8trfta, 375, 40);
                                                    }
                                                    gm_b16_8 t393 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                                    gm_l36 = t393;
                                                    gm_l37 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t395 = gm_l37;
                                                            uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                            uint8_t t397 = (t395 < t396);
                                                            if (!t397) {
                                                                goto gm_lb38;
                                                            }
                                                            {
                                                                void * t398 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                                                uint64_t t399 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                                uint64_t t400 = gm_l37;
                                                                {
                                                                    {
                                                                        uint32_t t401 = GM_LD(uint32_t, (((uint8_t *)t398) + (uintptr_t)t400 * 4));
                                                                        gm_l38 = t401;
                                                                        uint32_t t402 = gm_l38;
                                                                        void * t403 = F.l3;
                                                                        uint64_t t404 = GM_LD(uint64_t, ((((uint8_t *)t403) + 40) + 8));
                                                                        if (!((uint64_t)(t404) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcbu4asq8trfta, 377, 29);
                                                                        uint32_t t405 = (uint32_t)t404;
                                                                        uint8_t t406 = (t402 >= t405);
                                                                        if (t406) {
                                                                            void * t407 = F.l3;
                                                                            void * t408 = GM_LD(void *, (((uint8_t *)t407) + 368));
                                                                            uint64_t t409 = GM_LD(uint64_t, ((((uint8_t *)t407) + 368) + 8));
                                                                            uint32_t x412 = ((uint32_t)4294967295ULL);
                                                                            uint32_t r410 = (uint32_t)(x412 - ((uint32_t)1ULL)); bool o411 = r410 > x412;
                                                                            if (o411) gm_trap("integer overflow in `-`", gm_srcbu4asq8trfta, 378, 34);
                                                                            uint32_t t413 = r410;
                                                                            uint32_t t414 = gm_l38;
                                                                            uint32_t x417 = t413;
                                                                            uint32_t r415 = (uint32_t)(x417 - t414); bool o416 = r415 > x417;
                                                                            if (o416) gm_trap("integer overflow in `-`", gm_srcbu4asq8trfta, 378, 34);
                                                                            uint32_t t418 = r415;
                                                                            if ((uintptr_t)t418 >= (uintptr_t)(t409)) gm_trap_index((uintptr_t)t418, t409, gm_srcbu4asq8trfta, 378, 25);
                                                                            uint32_t t419 = gm_l34;
                                                                            GM_ST(uint32_t, (((uint8_t *)t408) + (uintptr_t)t418 * 4), t419);
                                                                            goto gm_lb40;
                                                                        }
                                                                        void * t420 = F.l3;
                                                                        void * t421 = GM_LD(void *, (((uint8_t *)t420) + 80));
                                                                        uint64_t t422 = GM_LD(uint64_t, ((((uint8_t *)t420) + 80) + 8));
                                                                        uint32_t t423 = gm_l38;
                                                                        if ((uintptr_t)t423 >= (uintptr_t)(t422)) gm_trap_index((uintptr_t)t423, t422, gm_srcbu4asq8trfta, 381, 24);
                                                                        uint32_t t424 = GM_LD(uint32_t, (((uint8_t *)t421) + (uintptr_t)t423 * 4));
                                                                        uint32_t t425 = gm_l34;
                                                                        uint8_t t426 = (t424 < t425);
                                                                        if (t426) {
                                                                            void * t427 = F.l3;
                                                                            void * t428 = GM_LD(void *, (((uint8_t *)t427) + 80));
                                                                            uint64_t t429 = GM_LD(uint64_t, ((((uint8_t *)t427) + 80) + 8));
                                                                            uint32_t t430 = gm_l38;
                                                                            if ((uintptr_t)t430 >= (uintptr_t)(t429)) gm_trap_index((uintptr_t)t430, t429, gm_srcbu4asq8trfta, 381, 43);
                                                                            uint32_t t431 = gm_l34;
                                                                            GM_ST(uint32_t, (((uint8_t *)t428) + (uintptr_t)t430 * 4), t431);
                                                                        }
                                                                        goto gm_lb41;
                                                                    }
gm_lb42:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 376, 17);
                                                                }
gm_lb41:;
                                                            }
gm_lb40:;
                                                            uint64_t t432 = gm_l37;
                                                            uint64_t t433 = (uint64_t)((uint64_t)t432 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l37 = t433;
                                                        }
                                                    }
gm_lb38:;
                                                    goto gm_lb16;
                                                }
gm_lb35:;
                                            }
                                            {
                                                {
                                                    goto gm_lb16;
                                                }
gm_lb43:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 328, 9);
                                            }
                                        }
gm_lb16:;
                                    }
                                    {
                                        goto gm_lb4;
                                    }
                                }
gm_lb5:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 278, 5);
                            }
                        }
gm_lb4:;
                    }
gm_lb3:;
                }
                {
                    uint64_t t434 = gm_l8;
                    uint64_t t435 = (uint64_t)((uint64_t)t434 + (uint64_t)((uint64_t)1ULL));
                    gm_l8 = t435;
                }
            }
        }
        goto gm_ls436;
gm_ll46:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls436:;
gm_lb1:;
    }
    {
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lir_wrap_word_flag_t4ajfts(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_lir_wrap_word_flag_t4ajfts F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* inner */
    GM_STACK_CHECK(&F, 342u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    gm_b16_8 gm_l7;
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
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, (((uint8_t *)t9) + 8));
            gm_t88rcucg1b7uk t11 = gm_l2;
            uint8_t t12 = gm_f_is_nullable_pointer_nkie06s(t10, GM_CONV(gm_csguankko4lmhd, t11));
            if (t12) {
                gm_l6 = ((uint8_t)1);
            } else {
                void * t13 = gm_l0;
                gm_t88rcucg1b7uk t14 = gm_l1;
                uint64_t t15 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t13, t14);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t16 = (t15 > ((uint64_t)8ULL));
                gm_l6 = t16;
            }
            uint8_t t17 = gm_l6;
            if (t17) {
                gm_l5 = ((uint8_t)1);
            } else {
                void * t18 = gm_l0;
                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t18) + 17));
                uint8_t t20 = (uint8_t)!t19;
                gm_l5 = t20;
            }
            uint8_t t21 = gm_l5;
            if (t21) {
                gm_tf5srh4mp4b3i t22;
                memset(&t22, 0, sizeof t22);
                F.ret = t22;
                goto gm_fret;
            }
            void * t23 = gm_l0;
            gm_t88rcucg1b7uk t24 = gm_l1;
            gm_b16_8 t25 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t23, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t25;
            void * t26 = GM_LD(void *, ((uint8_t *)&gm_l7));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t27, gm_srcbu4asq8trfta, 504, 20);
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)t26) + (uintptr_t)((uint64_t)1ULL) * 8));
            uint64_t r29; bool o30 = __builtin_mul_overflow(((uint64_t)8ULL), t28, &r29);
            if (o30) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 504, 16);
            uint64_t t31 = r29;
            unsigned __int128 n32 = (unsigned __int128)t31;
            if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_srcbu4asq8trfta, 504, 5);
            uint64_t r33 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n32);
            bool o34 = (uint64_t)(r33 >> (int)n32) != ((uint64_t)1ULL);
            if (o34) gm_trap("integer overflow in `<<`", gm_srcbu4asq8trfta, 504, 5);
            uint64_t t35 = r33;
            gm_tf5srh4mp4b3i t36;
            GM_ST(uint8_t, (uint8_t *)&t36 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t36 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t36 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t36), t35);
            ((uint8_t *)&t36)[8] = 1;
            gm_l3 = t36;
            goto gm_lb1;
        }
gm_lb2:;
        gm_tf5srh4mp4b3i t37;
        memset(&t37, 0, sizeof t37);
        F.ret = t37;
        goto gm_fret;
        gm_l3 = GM_ZERO(gm_tf5srh4mp4b3i);
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t38 = gm_l3;
    F.ret = t38;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_take_80eji1e(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_take_80eji1e F;
    uint64_t gm_l0; /* size */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* k */
    uint64_t gm_l5; /* at */
    uint64_t gm_l6; /* at */
    GM_STACK_CHECK_SHALLOW(&F, 306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t7 = gm_l0;
    uint64_t r8; bool o9 = __builtin_add_overflow(t7, ((uint64_t)7ULL), &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 401, 15);
    uint64_t t10 = r8;
    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcbu4asq8trfta, 401, 14);
    uint64_t t11 = (uint64_t)(t10 / ((uint64_t)8ULL));
    uint64_t r12; bool o13 = __builtin_mul_overflow(t11, ((uint64_t)8ULL), &r12);
    if (o13) gm_trap("integer overflow in `*`", gm_srcbu4asq8trfta, 401, 14);
    uint64_t t14 = r12;
    gm_l1 = t14;
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_lir_slots_2oh0ie5 *)((&F.h)->up))->l9) + 8));
    gm_l2 = t15;
    {
        for (;;) {
            uint64_t t16 = gm_l3;
            uint64_t t17 = gm_l2;
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t19 = gm_l3;
                        gm_l4 = t19;
                        void * t20 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_slots_2oh0ie5 *)((&F.h)->up))->l9));
                        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_lir_slots_2oh0ie5 *)((&F.h)->up))->l9) + 8));
                        uint64_t t22 = gm_l4;
                        if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcbu4asq8trfta, 403, 16);
                        uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t20) + (uintptr_t)t22 * 16) + 8));
                        uint64_t t24 = gm_l1;
                        uint8_t t25 = ((t23 == t24));
                        if (t25) {
                            void * t26 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lir_slots_2oh0ie5 *)((&F.h)->up))->l9));
                            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_lir_slots_2oh0ie5 *)((&F.h)->up))->l9) + 8));
                            uint64_t t28 = gm_l4;
                            if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_srcbu4asq8trfta, 404, 23);
                            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t26) + (uintptr_t)t28 * 16));
                            gm_l5 = t29;
                            void * t30 = (void *)((uint8_t *)&((struct gm_fr_lir_slots_2oh0ie5 *)((&F.h)->up))->l9);
                            uint64_t t31 = gm_l4;
                            gm_t2lqu8jsj511d t32 = gm_f_swap_remove_2a59hfv(t30, t31);
                            uint64_t t33 = gm_l5;
                            F.ret = t33;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbu4asq8trfta, 402, 9);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t34 = gm_l3;
            uint64_t t35 = (uint64_t)((uint64_t)t34 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t35;
        }
    }
gm_lb1:;
    uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_lir_slots_2oh0ie5 *)((&F.h)->up))->l10));
    gm_l6 = t36;
    uint64_t t37 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_lir_slots_2oh0ie5 *)((&F.h)->up))->l10));
    uint64_t t38 = gm_l1;
    uint64_t r39; bool o40 = __builtin_add_overflow(t37, t38, &r39);
    if (o40) gm_trap("integer overflow in `+`", gm_srcbu4asq8trfta, 410, 9);
    uint64_t t41 = r39;
    GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_lir_slots_2oh0ie5 *)((&F.h)->up))->l10), t41);
    uint64_t t42 = gm_l6;
    F.ret = t42;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
