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
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_b16_8 v1; } f1; } gm_t3ujhu6qph7de;
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; int64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t5j14m8ru132p;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tk9n3vlila9qg;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint8_t f3; uint8_t pe[7]; } gm_ts1lka1v5g5ua;
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
_Static_assert(sizeof(gm_t3ujhu6qph7de) == 24 && _Alignof(gm_t3ujhu6qph7de) == 8 && offsetof(gm_t3ujhu6qph7de, f0) == 0 && offsetof(gm_t3ujhu6qph7de, f1) == 8, "layout of `string!string`");
_Static_assert(sizeof(gm_t5j14m8ru132p) == 32 && _Alignof(gm_t5j14m8ru132p) == 8 && offsetof(gm_t5j14m8ru132p, f0) == 0 && offsetof(gm_t5j14m8ru132p, f1) == 8 && offsetof(gm_t5j14m8ru132p, f2) == 16 && offsetof(gm_t5j14m8ru132p, f3) == 24, "layout of `FileInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_taari1s0m51a7 f0; gm_tqs5p4n2tq19v f1; uint8_t p2[4]; gm_th2lqbo77pvsc f2; gm_th2lqbo77pvsc f3; gm_th2lqbo77pvsc f4; gm_th2lqbo77pvsc f5; gm_th2lqbo77pvsc f6; gm_th2lqbo77pvsc f7; } gm_ti0g3bmheuq9o;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_t5j14m8ru132p v1; } f1; } gm_tih6h4avv5nrb;
typedef struct { gm_trqfvmjtt4sij f0; } gm_tin97tt4ud0s1;
_Static_assert(sizeof(gm_tk9n3vlila9qg) == 40 && _Alignof(gm_tk9n3vlila9qg) == 8 && offsetof(gm_tk9n3vlila9qg, f0) == 0 && offsetof(gm_tk9n3vlila9qg, f1) == 16 && offsetof(gm_tk9n3vlila9qg, f2) == 32, "layout of `(lib: string, link_name: string, variadic: bool)`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; } gm_tr8dvlu9ik4gj;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts1lka1v5g5ua) == 56 && _Alignof(gm_ts1lka1v5g5ua) == 8 && offsetof(gm_ts1lka1v5g5ua, f0) == 0 && offsetof(gm_ts1lka1v5g5ua, f1) == 16 && offsetof(gm_ts1lka1v5g5ua, f2) == 32 && offsetof(gm_ts1lka1v5g5ua, f3) == 48, "layout of `Toolchain`");
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; gm_th2lqbo77pvsc f2; } gm_tt008mgut8glb;
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_ti0g3bmheuq9o v1; } f1; } gm_t171adjpb0m86;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tr8dvlu9ik4gj v1; } f1; } gm_t5detta1b4gnk;
_Static_assert(sizeof(gm_ti0g3bmheuq9o) == 152 && _Alignof(gm_ti0g3bmheuq9o) == 8 && offsetof(gm_ti0g3bmheuq9o, f0) == 0 && offsetof(gm_ti0g3bmheuq9o, f1) == 2 && offsetof(gm_ti0g3bmheuq9o, f2) == 8 && offsetof(gm_ti0g3bmheuq9o, f3) == 32 && offsetof(gm_ti0g3bmheuq9o, f4) == 56 && offsetof(gm_ti0g3bmheuq9o, f5) == 80 && offsetof(gm_ti0g3bmheuq9o, f6) == 104 && offsetof(gm_ti0g3bmheuq9o, f7) == 128, "layout of `BuildSettings`");
_Static_assert(sizeof(gm_tih6h4avv5nrb) == 40 && _Alignof(gm_tih6h4avv5nrb) == 8 && offsetof(gm_tih6h4avv5nrb, f0) == 0 && offsetof(gm_tih6h4avv5nrb, f1) == 8, "layout of `IoError!FileInfo`");
_Static_assert(sizeof(gm_tin97tt4ud0s1) == 40 && _Alignof(gm_tin97tt4ud0s1) == 8 && offsetof(gm_tin97tt4ud0s1, f0) == 0, "layout of `SourceMap`");
typedef struct { gm_th2lqbo77pvsc f0; gm_th2lqbo77pvsc f1; gm_trqfvmjtt4sij f2; gm_ti0g3bmheuq9o f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; } gm_tm43kqe3e8b4a;
typedef struct { gm_ti0g3bmheuq9o f0; uint8_t f1; uint8_t pe[7]; } gm_tmktnt0k5ner6;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tin97tt4ud0s1 v0; gm_b16_8 v1; gm_b16_8 v2; gm_b16_8 v3; } f1; } gm_toq2f2q4opoa3;
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_tr8dvlu9ik4gj) == 120 && _Alignof(gm_tr8dvlu9ik4gj) == 8 && offsetof(gm_tr8dvlu9ik4gj, f0) == 0 && offsetof(gm_tr8dvlu9ik4gj, f1) == 40 && offsetof(gm_tr8dvlu9ik4gj, f2) == 80, "layout of `Extras`");
_Static_assert(sizeof(gm_tt008mgut8glb) == 64 && _Alignof(gm_tt008mgut8glb) == 8 && offsetof(gm_tt008mgut8glb, f0) == 0 && offsetof(gm_tt008mgut8glb, f1) == 16 && offsetof(gm_tt008mgut8glb, f2) == 40, "layout of `UrlSource`");
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
typedef struct { gm_tin97tt4ud0s1 f0; uint8_t f1; uint8_t pe[7]; } gm_tv37d3dpt2opu;
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_tv37d3dpt2opu f2; gm_trqfvmjtt4sij f3; gm_tr8dvlu9ik4gj f4; } gm_t0mtdklbvlbd4;
_Static_assert(sizeof(gm_t171adjpb0m86) == 160 && _Alignof(gm_t171adjpb0m86) == 8 && offsetof(gm_t171adjpb0m86, f0) == 0 && offsetof(gm_t171adjpb0m86, f1) == 8, "layout of `string!BuildSettings`");
_Static_assert(sizeof(gm_t5detta1b4gnk) == 128 && _Alignof(gm_t5detta1b4gnk) == 8 && offsetof(gm_t5detta1b4gnk, f0) == 0 && offsetof(gm_t5detta1b4gnk, f1) == 8, "layout of `string!Extras`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tmktnt0k5ner6 v1; } f1; } gm_t9h00sl1nspi5;
typedef struct { gm_b16_8 f0; gm_toq2f2q4opoa3 f1; gm_th2lqbo77pvsc f2; } gm_te5jk64pjl28k;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tm43kqe3e8b4a v1; } f1; } gm_tikairc198460;
_Static_assert(sizeof(gm_tm43kqe3e8b4a) == 320 && _Alignof(gm_tm43kqe3e8b4a) == 8 && offsetof(gm_tm43kqe3e8b4a, f0) == 0 && offsetof(gm_tm43kqe3e8b4a, f1) == 24 && offsetof(gm_tm43kqe3e8b4a, f2) == 48 && offsetof(gm_tm43kqe3e8b4a, f3) == 88 && offsetof(gm_tm43kqe3e8b4a, f4) == 240 && offsetof(gm_tm43kqe3e8b4a, f5) == 280, "layout of `Manifest`");
_Static_assert(sizeof(gm_tmktnt0k5ner6) == 160 && _Alignof(gm_tmktnt0k5ner6) == 8 && offsetof(gm_tmktnt0k5ner6, f0) == 0 && offsetof(gm_tmktnt0k5ner6, f1) == 152, "layout of `?BuildSettings`");
_Static_assert(sizeof(gm_toq2f2q4opoa3) == 48 && _Alignof(gm_toq2f2q4opoa3) == 8 && offsetof(gm_toq2f2q4opoa3, f0) == 0 && offsetof(gm_toq2f2q4opoa3, f1) == 8, "layout of `GitSpec`");
_Static_assert(sizeof(gm_tv37d3dpt2opu) == 48 && _Alignof(gm_tv37d3dpt2opu) == 8 && offsetof(gm_tv37d3dpt2opu, f0) == 0 && offsetof(gm_tv37d3dpt2opu, f1) == 40, "layout of `?Resolution`");
_Static_assert(sizeof(gm_t0mtdklbvlbd4) == 288 && _Alignof(gm_t0mtdklbvlbd4) == 8 && offsetof(gm_t0mtdklbvlbd4, f0) == 0 && offsetof(gm_t0mtdklbvlbd4, f1) == 40 && offsetof(gm_t0mtdklbvlbd4, f2) == 80 && offsetof(gm_t0mtdklbvlbd4, f3) == 128 && offsetof(gm_t0mtdklbvlbd4, f4) == 168, "layout of `Collector`");
_Static_assert(sizeof(gm_t9h00sl1nspi5) == 168 && _Alignof(gm_t9h00sl1nspi5) == 8 && offsetof(gm_t9h00sl1nspi5, f0) == 0 && offsetof(gm_t9h00sl1nspi5, f1) == 8, "layout of `string!?BuildSettings`");
_Static_assert(sizeof(gm_te5jk64pjl28k) == 88 && _Alignof(gm_te5jk64pjl28k) == 8 && offsetof(gm_te5jk64pjl28k, f0) == 0 && offsetof(gm_te5jk64pjl28k, f1) == 16 && offsetof(gm_te5jk64pjl28k, f2) == 64, "layout of `GitSource`");
_Static_assert(sizeof(gm_tikairc198460) == 328 && _Alignof(gm_tikairc198460) == 8 && offsetof(gm_tikairc198460, f0) == 0 && offsetof(gm_tikairc198460, f1) == 8, "layout of `string!Manifest`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_te5jk64pjl28k v1; gm_tt008mgut8glb v2; } f1; } gm_tnlfbo6r4vlhg;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_tnlfbo6r4vlhg f2; uint8_t f3; uint8_t pe[7]; } gm_t26avjnecktqo;
_Static_assert(sizeof(gm_tnlfbo6r4vlhg) == 96 && _Alignof(gm_tnlfbo6r4vlhg) == 8 && offsetof(gm_tnlfbo6r4vlhg, f0) == 0 && offsetof(gm_tnlfbo6r4vlhg, f1) == 8, "layout of `Source`");
_Static_assert(sizeof(gm_t26avjnecktqo) == 128 && _Alignof(gm_t26avjnecktqo) == 8 && offsetof(gm_t26avjnecktqo, f0) == 0 && offsetof(gm_t26avjnecktqo, f1) == 16 && offsetof(gm_t26avjnecktqo, f2) == 24 && offsetof(gm_t26avjnecktqo, f3) == 120, "layout of `Dependency`");
struct gm_fr_canonicalize_epo7cln {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_collect_0f0qu2r {
    gm_frame h;
    gm_tv37d3dpt2opu l1; /* resolution */
    gm_tm43kqe3e8b4a l4; /* manifest */
    gm_ti0g3bmheuq9o l6; /* settings */
    gm_t0mtdklbvlbd4 l7; /* c */
    gm_t5detta1b4gnk ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_dep_path_h9fcj1s {
    gm_frame h;
    gm_t3ujhu6qph7de ret;
};
struct gm_fr_empty_slice_1fj09pl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8hr1cmm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fklmfmo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extras_joquqpb {
    gm_frame h;
    gm_tr8dvlu9ik4gj ret;
};
struct gm_fr_format_f6rro2t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_icvpspa {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_j5dplbp {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_u6l3ek2 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_vmb8nb9 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_is_absolute_8fbem8j {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_empty_8l7niee {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_file_0k0up67 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_file_tcuv9rv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_join_sb1m5es {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_list_7h11c55 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_d4kqqop {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nn63e5l {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_native_key_8c0hc3h {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_74u2lbs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_86t0l9s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_st6fd97 {
    gm_frame h;
    gm_ts1lka1v5g5ua l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_1igubl9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_mgis1jm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_sakflba {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_resolve_path_kpnoes9 {
    gm_frame h;
    gm_t3ujhu6qph7de ret;
};
struct gm_fr_root_settings_cs4jjnk {
    gm_frame h;
    gm_tm43kqe3e8b4a l4; /* manifest */
    gm_ti0g3bmheuq9o l7; /* settings */
    gm_t9h00sl1nspi5 ret;
};
struct gm_fr_same_strings_0sh4jt2 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_split_root_len_eksvdj7 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_starts_with_ahdikpt {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_visit_n1kqfoj {
    gm_frame h;
    gm_ti0g3bmheuq9o l4; /* settings */
    gm_trqfvmjtt4sij l7; /* include_dirs */
    gm_t26avjnecktqo l36; /* dep */
    gm_tin97tt4ud0s1 l39; /* res */
    gm_trqfvmjtt4sij l40; /* deps */
    gm_tk9n3vlila9qg l43; /* d */
    gm_tm43kqe3e8b4a l51; /* m */
    gm_tl572d7579hns ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void gm_f_build_settings_brkieib(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_build_settings_brkieib_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_canonicalize_epo7cln(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_canonicalize_epo7cln_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_canonicalize_n3e3qri(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_canonicalize_n3e3qri_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_collect_0f0qu2r(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_collect_0f0qu2r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, const void * a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_dep_path_h9fcj1s(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_dep_path_h9fcj1s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_deps_of_i4no6j9(void *gm_out, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1fj09pl(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8hr1cmm(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fklmfmo(void);
inline __attribute__((aligned(4))) void gm_f_extras_joquqpb(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_extras_joquqpb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_find_root_kjnm6hf(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_find_root_kjnm6hf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_icvpspa(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j5dplbp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j5dplbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u6l3ek2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u6l3ek2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vmb8nb9(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vmb8nb9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_absolute_8fbem8j(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_empty_8l7niee(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_0k0up67(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_tcuv9rv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_list_7h11c55(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7h11c55_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_d4kqqop(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_d4kqqop_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nn63e5l(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nn63e5l_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_native_key_8c0hc3h(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_native_key_8c0hc3h_c(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_normalize_bch4n2l(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_normalize_bch4n2l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_74u2lbs(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_74u2lbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_86t0l9s(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_86t0l9s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_st6fd97(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_st6fd97_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_read_manifest_u9uajvn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_manifest_u9uajvn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_refusal_i20k9a8(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_refusal_i20k9a8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1igubl9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1igubl9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mgis1jm(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mgis1jm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sakflba(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sakflba_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_resolve_path_kpnoes9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, uint8_t a4);
__attribute__((aligned(4))) void gm_f_resolve_path_kpnoes9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, uint8_t a4);
__attribute__((aligned(4))) void gm_f_root_settings_cs4jjnk(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_same_strings_0sh4jt2(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint64_t gm_f_split_root_len_eksvdj7(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_ahdikpt(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_ahdikpt_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_strip_prefix_vl3t0h4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_strip_prefix_vl3t0h4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_visit_n1kqfoj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_b16_8 a3, const void * a4, uint8_t a5);
__attribute__((aligned(4))) void gm_f_visit_n1kqfoj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_b16_8 a3, const void * a4, uint8_t a5);
extern const uint8_t gm_s4t1alq7juu7a[67];
extern const uint8_t gm_s60n1k0cqjuaq[144];
extern const uint8_t gm_s6ac0uac1dtsl[62];
extern const uint8_t gm_s8gf7bnv27fi9[7];
extern const uint8_t gm_sdbqk29a3n8jm[13];
extern const uint8_t gm_se24c7hpp401n[11];
extern const uint8_t gm_sl21v08egpmih[119];
extern const uint8_t gm_spec9er6f839v[17];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src9gqs06mvt4n2[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcf5u59b6eh8ac[];
extern const uint8_t gm_srcf8l485c5uq[10];
extern const char gm_srcne58m9cqp42d[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_sufp89bevlq87[5];
extern const uint8_t gm_svkmjs6p8bhtg[9];
extern const gm_tmpl gm_tpl24fci6dm83eo;
extern const gm_tmpl gm_tpl4476c5bksft1;
extern const gm_tmpl gm_tpl7u908v0idbhi;
extern const gm_tmpl gm_tploik9nhlf98dm;
extern const gm_tmpl gm_tpltpd3ap2ql1ip;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) void gm_f_canonicalize_epo7cln(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_canonicalize_epo7cln F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_f_canonicalize_n3e3qri((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_canonicalize_epo7cln_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_canonicalize_epo7cln F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_f_canonicalize_n3e3qri_sso7d0d((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1fj09pl(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_1fj09pl F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8hr1cmm(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8hr1cmm F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fklmfmo(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fklmfmo F;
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
inline __attribute__((aligned(4))) void gm_f_extras_joquqpb(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_extras_joquqpb F;
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_7h11c55((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_epvducg((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_epvducg((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 40), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 80), t4);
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
inline __attribute__((aligned(4))) void gm_f_extras_joquqpb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_extras_joquqpb F;
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_7h11c55_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_epvducg_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_epvducg_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 40), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 80), t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f6rro2t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8gf7bnv27fi9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4476c5bksft1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f6rro2t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8gf7bnv27fi9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4476c5bksft1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_icvpspa(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_icvpspa F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4t1alq7juu7a));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(66));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpltpd3ap2ql1ip), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j5dplbp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_j5dplbp F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl21v08egpmih));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(118));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl7u908v0idbhi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j5dplbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_j5dplbp F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl21v08egpmih));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(118));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl7u908v0idbhi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u6l3ek2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_u6l3ek2 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6ac0uac1dtsl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(61));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl24fci6dm83eo), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u6l3ek2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_u6l3ek2 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6ac0uac1dtsl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(61));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl24fci6dm83eo), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vmb8nb9(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vmb8nb9 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s60n1k0cqjuaq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(143));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tploik9nhlf98dm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vmb8nb9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vmb8nb9 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s60n1k0cqjuaq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(143));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tploik9nhlf98dm), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_absolute_8fbem8j(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_absolute_8fbem8j F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = gm_f_split_root_len_eksvdj7(t2);
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_empty_8l7niee(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_empty_8l7niee F;
    void * gm_l0; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint8_t t4 = ((t3 == ((uint64_t)0ULL)));
    if (t4) {
        void * t5 = gm_l0;
        uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 40) + 8));
        uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
        gm_l2 = t7;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t8 = gm_l2;
    if (t8) {
        void * t9 = gm_l0;
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 80) + 8));
        uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
        gm_l1 = t11;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t12 = gm_l1;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_0k0up67(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_file_0k0up67 F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 35u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    uint8_t t3 = gm_f_is_file_tcuv9rv((void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_tcuv9rv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_file_tcuv9rv F;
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
    if (!pn3) gm_trap("no handler installed for effect `Fs`", gm_srcc2qutubarto1, 242, 13);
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
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_sb1m5es F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_sb1m5es F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_list_7h11c55(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7h11c55 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fklmfmo();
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
inline __attribute__((aligned(4))) void gm_f_list_7h11c55_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7h11c55 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fklmfmo();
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
inline __attribute__((aligned(4))) void gm_f_list_d4kqqop(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_d4kqqop F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8hr1cmm();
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
inline __attribute__((aligned(4))) void gm_f_list_d4kqqop_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_d4kqqop F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8hr1cmm();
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
inline __attribute__((aligned(4))) void gm_f_list_nn63e5l(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nn63e5l F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1fj09pl();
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
inline __attribute__((aligned(4))) void gm_f_list_nn63e5l_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nn63e5l F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1fj09pl();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_74u2lbs(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_74u2lbs F;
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
        gm_b16_8 t9 = gm_f_empty_slice_8hr1cmm();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1igubl9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_74u2lbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_74u2lbs F;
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
        gm_b16_8 t9 = gm_f_empty_slice_8hr1cmm();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1igubl9_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_86t0l9s(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_86t0l9s F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fklmfmo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_mgis1jm((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_86t0l9s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_86t0l9s F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fklmfmo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_mgis1jm_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_st6fd97(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_st6fd97 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1fj09pl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_sakflba((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_st6fd97_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_st6fd97 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_1fj09pl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_sakflba_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1igubl9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1igubl9 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1igubl9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1igubl9 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mgis1jm(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_mgis1jm F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mgis1jm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_mgis1jm F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sakflba(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_sakflba F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sakflba_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_sakflba F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_split_root_len_eksvdj7(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_split_root_len_eksvdj7 F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 75u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l1;
    {
        {
            uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t5 = (t4 > ((uint64_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            void * t6 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t6) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint8_t t9 = ((t8 == ((uint8_t)47ULL)));
            if (!t9) {
                goto gm_lb2;
            }
            gm_l1 = ((uint64_t)1ULL);
            goto gm_lb1;
        }
gm_lb2:;
        gm_l1 = ((uint64_t)0ULL);
    }
gm_lb1:;
    uint64_t t10 = gm_l1;
    F.ret = t10;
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
__attribute__((aligned(4))) void gm_f_collect_0f0qu2r(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, const void * a2) {
    struct gm_fr_collect_0f0qu2r F;
    gm_b16_8 gm_l0; /* input */
    gm_th2lqbo77pvsc gm_l2; /* profile */
    gm_b16_8 gm_l3; /* root */
    gm_b16_8 gm_l5; /* e */
    gm_b16_8 gm_l8; /* name */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_t6j6smj7qoctu gm_l11; /* n */
    gm_t6j6smj7qoctu gm_l12; /* why */
    GM_STACK_CHECK(&F, 2415u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l13;
    gm_tikairc198460 gm_l14;
    gm_t171adjpb0m86 gm_l15;
    gm_tl572d7579hns gm_l16;
    gm_ttu09lij36f8c gm_l17;
    {
        gm_b16_8 t7 = gm_l0;
        gm_f_find_root_kjnm6hf((void *)&gm_l13, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
    if (t8) {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
        gm_l3 = t9;
    } else {
        gm_tr8dvlu9ik4gj t10;
        gm_f_extras_joquqpb((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out))[0] = 0;
        GM_ST(gm_tr8dvlu9ik4gj, ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 8), t10);
        goto gm_fdone;
    }
    {
        gm_b16_8 t11 = gm_l3;
        gm_f_read_manifest_u9uajvn((void *)&gm_l14, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (t12) {
    } else {
        gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
        memset(&(*(gm_t5detta1b4gnk *)gm_out), 0, sizeof (*(gm_t5detta1b4gnk *)gm_out));
        ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 8), t13);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l14) + 8), 320);
    }
    {
        void * t14 = (void *)((uint8_t *)&F.l4);
        gm_th2lqbo77pvsc t15 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)a2));
        gm_f_build_settings_brkieib((void *)&gm_l15, (void *)NULL, cx, NULL, t14, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t16) {
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l15) + 8), 152);
    } else {
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
        gm_l5 = t17;
        {
            gm_b16_8 t18 = gm_l3;
            gm_b16_8 t19;
            GM_ST(void *, (uint8_t *)&t19, (void *)(gm_se24c7hpp401n));
            GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(10));
            gm_b16_8 t20 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t21 = gm_l5;
            gm_t6j6smj7qoctu t22;
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t20);
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
            gm_b16_8 t23 = gm_f_format_f6rro2t((void *)NULL, cx, NULL, &t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
            memset(&(*(gm_t5detta1b4gnk *)gm_out), 0, sizeof (*(gm_t5detta1b4gnk *)gm_out));
            ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 8), t24);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t25;
        gm_f_list_nn63e5l((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t26;
        gm_f_list_d4kqqop((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tv37d3dpt2opu t27 = GM_LD(gm_tv37d3dpt2opu, ((uint8_t *)a1));
        gm_trqfvmjtt4sij t28;
        gm_f_list_epvducg((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tr8dvlu9ik4gj t29;
        gm_f_extras_joquqpb((void *)&t29, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t0mtdklbvlbd4 t30;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t30 + 0), t25);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t30 + 40), t26);
        GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&t30 + 80), t27);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t30 + 128), t28);
        GM_ST(gm_tr8dvlu9ik4gj, ((uint8_t *)&t30 + 168), t29);
        F.l7 = t30;
    }
    void * t31 = (void *)(((uint8_t *)&F.l7) + 128);
    gm_b16_8 t32 = gm_l3;
    gm_b0_1 t33 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t34 = (uint8_t)((((uint8_t *)&F.l4))[16] != 0);
    if (t34) {
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_l8 = t35;
    } else {
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_spec9er6f839v));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(16));
        gm_l8 = t36;
    }
    {
        void * t37 = (void *)((uint8_t *)&F.l7);
        gm_b16_8 t38 = gm_l3;
        void * t39 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t40 = gm_l8;
        gm_ti0g3bmheuq9o t41 = GM_LD(gm_ti0g3bmheuq9o, ((uint8_t *)&F.l6));
        gm_f_visit_n1kqfoj((void *)&gm_l16, (void *)NULL, cx, NULL, t37, t38, t39, t40, &t41, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
    if (t42) {
    } else {
        gm_b16_8 t43 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
        memset(&(*(gm_t5detta1b4gnk *)gm_out), 0, sizeof (*(gm_t5detta1b4gnk *)gm_out));
        ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 8), t43);
        goto gm_fdone;
    }
    gm_b16_8 t44 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 40));
    gm_l9 = t44;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t45 = gm_l10;
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t47 = (t45 < t46);
            if (!t47) {
                goto gm_lb1;
            }
            {
                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t50 = gm_l10;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l11), (((uint8_t *)t48) + (uintptr_t)t50 * 32), 32);
                        }
                        {
                            gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                            gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                            gm_b16_8 t53 = gm_l3;
                            gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                            gm_f_refusal_i20k9a8((void *)&gm_l17, (void *)NULL, cx, NULL, t52, t53, t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l17))[32] != 0);
                        if (t55) {
                            memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l17), 32);
                        } else {
                            goto gm_lb3;
                        }
                        {
                            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                            gm_b16_8 t57;
                            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_se24c7hpp401n));
                            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(10));
                            gm_b16_8 t58 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t56, t57);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                            gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 16));
                            gm_b16_8 t61 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 16));
                            gm_t0uuhaljsf410 t62;
                            GM_ST(gm_b16_8, ((uint8_t *)&t62 + 0), t58);
                            GM_ST(gm_b16_8, ((uint8_t *)&t62 + 16), t59);
                            GM_ST(gm_b16_8, ((uint8_t *)&t62 + 32), t60);
                            GM_ST(gm_b16_8, ((uint8_t *)&t62 + 48), t61);
                            gm_b16_8 t63 = gm_f_format_j5dplbp((void *)NULL, cx, NULL, &t62);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                            memset(&(*(gm_t5detta1b4gnk *)gm_out), 0, sizeof (*(gm_t5detta1b4gnk *)gm_out));
                            ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 8), t64);
                            goto gm_fdone;
                        }
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 177, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t65 = gm_l10;
            uint64_t t66 = (uint64_t)((uint64_t)t65 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t66;
        }
    }
gm_lb1:;
    {
        gm_tr8dvlu9ik4gj t67 = GM_LD(gm_tr8dvlu9ik4gj, (((uint8_t *)&F.l7) + 168));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out))[0] = 0;
        GM_ST(gm_tr8dvlu9ik4gj, ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 8), t67);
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
__attribute__((aligned(4))) void gm_f_collect_0f0qu2r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, const void * a2) {
    struct gm_fr_collect_0f0qu2r F;
    gm_b16_8 gm_l0; /* input */
    gm_th2lqbo77pvsc gm_l2; /* profile */
    gm_b16_8 gm_l3; /* root */
    gm_b16_8 gm_l5; /* e */
    gm_b16_8 gm_l8; /* name */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_t6j6smj7qoctu gm_l11; /* n */
    gm_t6j6smj7qoctu gm_l12; /* why */
    GM_STACK_CHECK(&F, 2415u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l13;
    gm_tikairc198460 gm_l14;
    gm_t171adjpb0m86 gm_l15;
    gm_tl572d7579hns gm_l16;
    gm_ttu09lij36f8c gm_l17;
    {
        gm_b16_8 t7 = gm_l0;
        gm_f_find_root_kjnm6hf_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
    if (t8) {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
        gm_l3 = t9;
    } else {
        gm_tr8dvlu9ik4gj t10;
        gm_f_extras_joquqpb_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out))[0] = 0;
        GM_ST(gm_tr8dvlu9ik4gj, ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 8), t10);
        goto gm_fdone;
    }
    {
        gm_b16_8 t11 = gm_l3;
        gm_f_read_manifest_u9uajvn_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (t12) {
    } else {
        gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
        memset(&(*(gm_t5detta1b4gnk *)gm_out), 0, sizeof (*(gm_t5detta1b4gnk *)gm_out));
        ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 8), t13);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l14) + 8), 320);
    }
    {
        void * t14 = (void *)((uint8_t *)&F.l4);
        gm_th2lqbo77pvsc t15 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)a2));
        gm_f_build_settings_brkieib_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t14, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t16) {
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l15) + 8), 152);
    } else {
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
        gm_l5 = t17;
        {
            gm_b16_8 t18 = gm_l3;
            gm_b16_8 t19;
            GM_ST(void *, (uint8_t *)&t19, (void *)(gm_se24c7hpp401n));
            GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(10));
            gm_b16_8 t20 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t21 = gm_l5;
            gm_t6j6smj7qoctu t22;
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t20);
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
            gm_b16_8 t23 = gm_f_format_f6rro2t_sso7d0d((void *)NULL, cx, NULL, &t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
            memset(&(*(gm_t5detta1b4gnk *)gm_out), 0, sizeof (*(gm_t5detta1b4gnk *)gm_out));
            ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 8), t24);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t25;
        gm_f_list_nn63e5l_sso7d0d((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t26;
        gm_f_list_d4kqqop_sso7d0d((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tv37d3dpt2opu t27 = GM_LD(gm_tv37d3dpt2opu, ((uint8_t *)a1));
        gm_trqfvmjtt4sij t28;
        gm_f_list_epvducg_sso7d0d((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tr8dvlu9ik4gj t29;
        gm_f_extras_joquqpb_sso7d0d((void *)&t29, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t0mtdklbvlbd4 t30;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t30 + 0), t25);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t30 + 40), t26);
        GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&t30 + 80), t27);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t30 + 128), t28);
        GM_ST(gm_tr8dvlu9ik4gj, ((uint8_t *)&t30 + 168), t29);
        F.l7 = t30;
    }
    void * t31 = (void *)(((uint8_t *)&F.l7) + 128);
    gm_b16_8 t32 = gm_l3;
    gm_b0_1 t33 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t34 = (uint8_t)((((uint8_t *)&F.l4))[16] != 0);
    if (t34) {
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_l8 = t35;
    } else {
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_spec9er6f839v));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(16));
        gm_l8 = t36;
    }
    {
        void * t37 = (void *)((uint8_t *)&F.l7);
        gm_b16_8 t38 = gm_l3;
        void * t39 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t40 = gm_l8;
        gm_ti0g3bmheuq9o t41 = GM_LD(gm_ti0g3bmheuq9o, ((uint8_t *)&F.l6));
        gm_f_visit_n1kqfoj_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t37, t38, t39, t40, &t41, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
    if (t42) {
    } else {
        gm_b16_8 t43 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
        memset(&(*(gm_t5detta1b4gnk *)gm_out), 0, sizeof (*(gm_t5detta1b4gnk *)gm_out));
        ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 8), t43);
        goto gm_fdone;
    }
    gm_b16_8 t44 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 40));
    gm_l9 = t44;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t45 = gm_l10;
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t47 = (t45 < t46);
            if (!t47) {
                goto gm_lb1;
            }
            {
                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t50 = gm_l10;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l11), (((uint8_t *)t48) + (uintptr_t)t50 * 32), 32);
                        }
                        {
                            gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                            gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                            gm_b16_8 t53 = gm_l3;
                            gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                            gm_f_refusal_i20k9a8_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t52, t53, t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l17))[32] != 0);
                        if (t55) {
                            memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l17), 32);
                        } else {
                            goto gm_lb3;
                        }
                        {
                            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                            gm_b16_8 t57;
                            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_se24c7hpp401n));
                            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(10));
                            gm_b16_8 t58 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t56, t57);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                            gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 16));
                            gm_b16_8 t61 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 16));
                            gm_t0uuhaljsf410 t62;
                            GM_ST(gm_b16_8, ((uint8_t *)&t62 + 0), t58);
                            GM_ST(gm_b16_8, ((uint8_t *)&t62 + 16), t59);
                            GM_ST(gm_b16_8, ((uint8_t *)&t62 + 32), t60);
                            GM_ST(gm_b16_8, ((uint8_t *)&t62 + 48), t61);
                            gm_b16_8 t63 = gm_f_format_j5dplbp_sso7d0d((void *)NULL, cx, NULL, &t62);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                            memset(&(*(gm_t5detta1b4gnk *)gm_out), 0, sizeof (*(gm_t5detta1b4gnk *)gm_out));
                            ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 8), t64);
                            goto gm_fdone;
                        }
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 177, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t65 = gm_l10;
            uint64_t t66 = (uint64_t)((uint64_t)t65 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t66;
        }
    }
gm_lb1:;
    {
        gm_tr8dvlu9ik4gj t67 = GM_LD(gm_tr8dvlu9ik4gj, (((uint8_t *)&F.l7) + 168));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out))[0] = 0;
        GM_ST(gm_tr8dvlu9ik4gj, ((uint8_t *)&(*(gm_t5detta1b4gnk *)gm_out) + 8), t67);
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
inline __attribute__((aligned(4))) void gm_f_dep_path_h9fcj1s(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_dep_path_h9fcj1s F;
    gm_b16_8 gm_l0; /* dir */
    gm_b16_8 gm_l1; /* rel */
    gm_b16_8 gm_l2; /* key */
    gm_b16_8 gm_l3; /* pkg */
    gm_b16_8 gm_l4; /* joined */
    GM_STACK_CHECK(&F, 341u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l5;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_normalize_bch4n2l((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t5;
    gm_b16_8 t6 = gm_l1;
    uint8_t t7 = gm_f_is_absolute_8fbem8j(t6);
    if (t7) {
        gm_l5 = ((uint8_t)1);
    } else {
        gm_b16_8 t8 = gm_l4;
        gm_b16_8 t9 = gm_l0;
        uint8_t t10 = gm_f_starts_with_ahdikpt((void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t11 = (uint8_t)!t10;
        gm_l5 = t11;
    }
    uint8_t t12 = gm_l5;
    if (t12) {
        gm_b16_8 t13 = gm_l2;
        gm_b16_8 t14 = gm_l3;
        gm_b16_8 t15 = gm_l1;
        gm_tfeab279c16rr t16;
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t13);
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t14);
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 32), t15);
        gm_b16_8 t17 = gm_f_format_vmb8nb9((void *)NULL, cx, NULL, &t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t18);
        goto gm_fdone;
    }
    gm_b16_8 t19 = gm_l4;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
    ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t19);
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
inline __attribute__((aligned(4))) void gm_f_dep_path_h9fcj1s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_dep_path_h9fcj1s F;
    gm_b16_8 gm_l0; /* dir */
    gm_b16_8 gm_l1; /* rel */
    gm_b16_8 gm_l2; /* key */
    gm_b16_8 gm_l3; /* pkg */
    gm_b16_8 gm_l4; /* joined */
    GM_STACK_CHECK(&F, 341u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l5;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_normalize_bch4n2l_sso7d0d((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t5;
    gm_b16_8 t6 = gm_l1;
    uint8_t t7 = gm_f_is_absolute_8fbem8j(t6);
    if (t7) {
        gm_l5 = ((uint8_t)1);
    } else {
        gm_b16_8 t8 = gm_l4;
        gm_b16_8 t9 = gm_l0;
        uint8_t t10 = gm_f_starts_with_ahdikpt_sso7d0d((void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t11 = (uint8_t)!t10;
        gm_l5 = t11;
    }
    uint8_t t12 = gm_l5;
    if (t12) {
        gm_b16_8 t13 = gm_l2;
        gm_b16_8 t14 = gm_l3;
        gm_b16_8 t15 = gm_l1;
        gm_tfeab279c16rr t16;
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t13);
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t14);
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 32), t15);
        gm_b16_8 t17 = gm_f_format_vmb8nb9_sso7d0d((void *)NULL, cx, NULL, &t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t18);
        goto gm_fdone;
    }
    gm_b16_8 t19 = gm_l4;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
    ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t19);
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
extern __attribute__((aligned(4))) void gm_f_extras_joquqpb(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_extras_joquqpb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) uint8_t gm_f_is_empty_8l7niee(void * a0);
inline __attribute__((aligned(4))) void gm_f_native_key_8c0hc3h(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_native_key_8c0hc3h F;
    void * gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 398u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 gm_l2;
    gm_b16_8 gm_l3;
    gm_b16_8 gm_l4;
    gm_b16_8 gm_l5;
    gm_b16_8 gm_l6;
    void * t2 = gm_l0;
    uint8_t t3 = (uint8_t)(((((uint8_t *)t2) + 56))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)t2) + 56));
        gm_l1 = t4;
    } else {
        gm_b16_8 t5 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
        gm_l1 = t6;
    }
    gm_b16_8 t7 = gm_l1;
    gm_l2 = t7;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t9 = (t8 > ((uint64_t)0ULL));
    if (t9) {
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_srcf8l485c5uq));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(9));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t10);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    void * t11 = gm_l0;
    uint8_t t12 = (uint8_t)(((((uint8_t *)t11) + 104))[16] != 0);
    if (t12) {
        gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t11) + 104));
        gm_l3 = t13;
    } else {
        gm_b16_8 t14 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        gm_l3 = t15;
    }
    gm_b16_8 t16 = gm_l3;
    gm_l4 = t16;
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint8_t t18 = (t17 > ((uint64_t)0ULL));
    if (t18) {
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sufp89bevlq87));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(4));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t19);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    void * t20 = gm_l0;
    uint8_t t21 = (uint8_t)(((((uint8_t *)t20) + 128))[16] != 0);
    if (t21) {
        gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 128));
        gm_l5 = t22;
    } else {
        gm_b16_8 t23 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        gm_l5 = t24;
    }
    gm_b16_8 t25 = gm_l5;
    gm_l6 = t25;
    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t27 = (t26 > ((uint64_t)0ULL));
    if (t27) {
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_svkmjs6p8bhtg));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t28);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_th2lqbo77pvsc gm_f_native_key_8c0hc3h_c(void * a0) { gm_th2lqbo77pvsc gm_r; gm_f_native_key_8c0hc3h(&gm_r, a0); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_resolve_path_kpnoes9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, uint8_t a4) {
    struct gm_fr_resolve_path_kpnoes9 F;
    gm_b16_8 gm_l0; /* dir */
    gm_b16_8 gm_l1; /* rel */
    gm_b16_8 gm_l2; /* key */
    gm_b16_8 gm_l3; /* name */
    uint8_t gm_l4; /* root */
    GM_STACK_CHECK(&F, 194u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t t2 = gm_l4;
    if (t2) {
        gm_b16_8 t3 = gm_l0;
        gm_b16_8 t4 = gm_l1;
        gm_b16_8 t5 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t6 = gm_f_normalize_bch4n2l((void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t6);
        goto gm_fdone;
    }
    gm_b16_8 t7 = gm_l0;
    gm_b16_8 t8 = gm_l1;
    gm_b16_8 t9 = gm_l2;
    gm_b16_8 t10 = gm_l3;
    gm_f_dep_path_h9fcj1s((void *)&(*(gm_t3ujhu6qph7de *)gm_out), (void *)NULL, cx, NULL, t7, t8, t9, t10);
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
inline __attribute__((aligned(4))) void gm_f_resolve_path_kpnoes9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, uint8_t a4) {
    struct gm_fr_resolve_path_kpnoes9 F;
    gm_b16_8 gm_l0; /* dir */
    gm_b16_8 gm_l1; /* rel */
    gm_b16_8 gm_l2; /* key */
    gm_b16_8 gm_l3; /* name */
    uint8_t gm_l4; /* root */
    GM_STACK_CHECK(&F, 194u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t t2 = gm_l4;
    if (t2) {
        gm_b16_8 t3 = gm_l0;
        gm_b16_8 t4 = gm_l1;
        gm_b16_8 t5 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t6 = gm_f_normalize_bch4n2l_sso7d0d((void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t6);
        goto gm_fdone;
    }
    gm_b16_8 t7 = gm_l0;
    gm_b16_8 t8 = gm_l1;
    gm_b16_8 t9 = gm_l2;
    gm_b16_8 t10 = gm_l3;
    gm_f_dep_path_h9fcj1s_sso7d0d((void *)&(*(gm_t3ujhu6qph7de *)gm_out), (void *)NULL, cx, NULL, t7, t8, t9, t10);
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
inline __attribute__((aligned(4))) void gm_f_root_settings_cs4jjnk(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_root_settings_cs4jjnk F;
    gm_b16_8 gm_l0; /* input */
    gm_th2lqbo77pvsc gm_l1; /* profile */
    gm_b16_8 gm_l2; /* p */
    gm_b16_8 gm_l3; /* root */
    gm_b16_8 gm_l5; /* path */
    gm_b16_8 gm_l6; /* e */
    GM_STACK_CHECK(&F, 1460u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_th2lqbo77pvsc gm_l8;
    gm_tikairc198460 gm_l9;
    gm_t171adjpb0m86 gm_l10;
    {
        gm_b16_8 t4 = gm_l0;
        gm_f_find_root_kjnm6hf((void *)&gm_l8, (void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
    if (t5) {
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
        gm_l3 = t6;
    } else {
        {
            {
                uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l1))[16] != 0);
                if (!t7) {
                    goto gm_lb2;
                }
                gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
                gm_l2 = t8;
                {
                    gm_b16_8 t9 = gm_l2;
                    gm_b16_8 t10 = gm_l0;
                    gm_t6j6smj7qoctu t11;
                    GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t9);
                    GM_ST(gm_b16_8, ((uint8_t *)&t11 + 16), t10);
                    gm_b16_8 t12 = gm_f_format_icvpspa((void *)NULL, cx, NULL, &t11);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
                    memset(&(*(gm_t9h00sl1nspi5 *)gm_out), 0, sizeof (*(gm_t9h00sl1nspi5 *)gm_out));
                    ((uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out) + 8), t13);
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
        {
            gm_tmktnt0k5ner6 t14;
            memset(&t14, 0, sizeof t14);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out))[0] = 0;
            GM_ST(gm_tmktnt0k5ner6, ((uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out) + 8), t14);
            goto gm_fdone;
        }
    }
    {
        gm_b16_8 t15 = gm_l3;
        gm_f_read_manifest_u9uajvn((void *)&gm_l9, (void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t16) {
    } else {
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
        memset(&(*(gm_t9h00sl1nspi5 *)gm_out), 0, sizeof (*(gm_t9h00sl1nspi5 *)gm_out));
        ((uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out) + 8), t17);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l9) + 8), 320);
    }
    gm_b16_8 t18 = gm_l3;
    gm_b16_8 t19;
    GM_ST(void *, (uint8_t *)&t19, (void *)(gm_se24c7hpp401n));
    GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(10));
    gm_b16_8 t20 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t20;
    {
        void * t21 = (void *)((uint8_t *)&F.l4);
        gm_th2lqbo77pvsc t22 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l1));
        gm_f_build_settings_brkieib((void *)&gm_l10, (void *)NULL, cx, NULL, t21, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t23) {
        memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l10) + 8), 152);
    } else {
        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
        gm_l6 = t24;
        {
            gm_b16_8 t25 = gm_l5;
            gm_b16_8 t26 = gm_l6;
            gm_t6j6smj7qoctu t27;
            GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t25);
            GM_ST(gm_b16_8, ((uint8_t *)&t27 + 16), t26);
            gm_b16_8 t28 = gm_f_format_f6rro2t((void *)NULL, cx, NULL, &t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
            memset(&(*(gm_t9h00sl1nspi5 *)gm_out), 0, sizeof (*(gm_t9h00sl1nspi5 *)gm_out));
            ((uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out) + 8), t29);
            goto gm_fdone;
        }
    }
    {
        gm_ti0g3bmheuq9o t30 = GM_LD(gm_ti0g3bmheuq9o, ((uint8_t *)&F.l7));
        gm_tmktnt0k5ner6 t31;
        GM_ST(uint8_t, (uint8_t *)&t31 + 153, 0);
        GM_ST(uint16_t, (uint8_t *)&t31 + 154, 0);
        GM_ST(uint32_t, (uint8_t *)&t31 + 156, 0);
        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&t31), t30);
        ((uint8_t *)&t31)[152] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out))[0] = 0;
        GM_ST(gm_tmktnt0k5ner6, ((uint8_t *)&(*(gm_t9h00sl1nspi5 *)gm_out) + 8), t31);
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
inline __attribute__((aligned(4))) uint8_t gm_f_same_strings_0sh4jt2(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_same_strings_0sh4jt2 F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 361u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t14 = (!(t12 == t13));
    if (t14) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t15;
    {
        {
            uint64_t t16 = gm_l3;
            uint64_t t17 = gm_l2;
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb6;
            }
            uint64_t t19 = (uint64_t)((uint64_t)t17 - (uint64_t)((uint64_t)1ULL));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb6;
            }
            for (;;) {
                uint64_t t22 = gm_l3;
                uint64_t t23 = gm_l2;
                uint8_t t24 = (t22 < t23);
                if (!t24) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t25 = gm_l3;
                            gm_l4 = t25;
                            void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t28 = gm_l4;
                            gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t26) + (uintptr_t)t28 * 16));
                            void * t30 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t32 = gm_l4;
                            gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t30) + (uintptr_t)t32 * 16));
                            uint8_t t34 = (!gm_eq0iqiubfm7e(((uint8_t *)&t29), ((uint8_t *)&t33)));
                            if (t34) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            goto gm_lb8;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 154, 5);
                    }
gm_lb8:;
                }
gm_lb7:;
                uint64_t t35 = gm_l3;
                uint64_t t36 = (uint64_t)((uint64_t)t35 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t36;
            }
        }
gm_lb6:;
        for (;;) {
            uint64_t t37 = gm_l3;
            uint64_t t38 = gm_l2;
            uint8_t t39 = (t37 < t38);
            if (!t39) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t40 = gm_l3;
                        gm_l4 = t40;
                        void * t41 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t43 = gm_l4;
                        gm_b16_8 t44 = GM_LD(gm_b16_8, (((uint8_t *)t41) + (uintptr_t)t43 * 16));
                        void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t47 = gm_l4;
                        if ((uintptr_t)t47 >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)t47, t46, gm_src9gqs06mvt4n2, 155, 24);
                        gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)t45) + (uintptr_t)t47 * 16));
                        uint8_t t49 = (!gm_eq0iqiubfm7e(((uint8_t *)&t44), ((uint8_t *)&t48)));
                        if (t49) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 154, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t50 = gm_l3;
            uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t51;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_visit_n1kqfoj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_b16_8 a3, const void * a4, uint8_t a5) {
    struct gm_fr_visit_n1kqfoj F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* dir */
    void * gm_l2; /* manifest */
    gm_b16_8 gm_l3; /* name */
    uint8_t gm_l5; /* root */
    gm_b16_8 gm_l6; /* key */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* d */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l13; /* s */
    gm_b16_8 gm_l14; /* path */
    uint8_t gm_l15; /* dup */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t6j6smj7qoctu gm_l18; /* x */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    gm_b16_8 gm_l21; /* l */
    uint8_t gm_l22; /* dup */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    gm_b16_8 gm_l25; /* x */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_b16_8 gm_l28; /* d */
    gm_b16_8 gm_l29; /* p */
    uint8_t gm_l30; /* dup */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    gm_b16_8 gm_l33; /* x */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    gm_b16_8 gm_l37; /* target */
    gm_th2lqbo77pvsc gm_l38; /* resolved */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    gm_b16_8 gm_l44; /* t */
    gm_b16_8 gm_l45; /* p */
    gm_b16_8 gm_l46; /* canon */
    uint8_t gm_l47; /* seen */
    gm_b16_8 gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    gm_b16_8 gm_l50; /* s */
    GM_STACK_CHECK(&F, 3782u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&F.l4, a4, sizeof F.l4);
    gm_l5 = a5;
    gm_th2lqbo77pvsc gm_l52;
    gm_t3ujhu6qph7de gm_l53;
    gm_t3ujhu6qph7de gm_l54;
    gm_t3ujhu6qph7de gm_l55;
    gm_tqetrgo0q24b5 gm_l56;
    gm_th2lqbo77pvsc gm_l57;
    gm_tikairc198460 gm_l58;
    gm_tl572d7579hns gm_l59;
    {
        uint8_t t65 = gm_l5;
        uint8_t t66 = (uint8_t)!t65;
        if (t66) {
            {
                {
                    {
                        void * t67 = (void *)((uint8_t *)&F.l4);
                        gm_f_native_key_8c0hc3h((void *)&gm_l52, t67);
                    }
                    uint8_t t68 = (uint8_t)((((uint8_t *)&gm_l52))[16] != 0);
                    if (!t68) {
                        goto gm_lb2;
                    }
                    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l52));
                    gm_l6 = t69;
                    {
                        void * t70 = gm_l0;
                        void * t71 = (void *)(((uint8_t *)t70) + 40);
                        gm_b16_8 t72 = gm_l1;
                        gm_b16_8 t73 = gm_l6;
                        gm_t6j6smj7qoctu t74;
                        GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t72);
                        GM_ST(gm_b16_8, ((uint8_t *)&t74 + 16), t73);
                        gm_b0_1 t75 = gm_f_push_74u2lbs((void *)NULL, cx, NULL, t71, &t74);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
gm_lb1:;
        }
        gm_trqfvmjtt4sij t76;
        gm_f_list_epvducg((void *)&t76, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t76;
        uint8_t t77 = (uint8_t)(((((uint8_t *)&F.l4) + 80))[16] != 0);
        if (t77) {
            gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 80));
            gm_l8 = t78;
        } else {
            gm_b16_8 t79 = gm_f_empty_slice_5nn7ph0();
            gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
            gm_l8 = t80;
        }
        gm_l9 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t81 = gm_l9;
                uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t83 = (t81 < t82);
                if (!t83) {
                    goto gm_lb3;
                }
                {
                    void * t84 = GM_LD(void *, ((uint8_t *)&gm_l8));
                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint64_t t86 = gm_l9;
                    {
                        {
                            gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)t84) + (uintptr_t)t86 * 16));
                            gm_l10 = t87;
                            void * t88 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t89 = gm_l1;
                            gm_b16_8 t90 = gm_l10;
                            gm_b16_8 t91;
                            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sdbqk29a3n8jm));
                            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(12));
                            gm_b16_8 t92 = gm_l3;
                            uint8_t t93 = gm_l5;
                            gm_f_resolve_path_kpnoes9((void *)&gm_l53, (void *)NULL, cx, NULL, t89, t90, t91, t92, t93);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t94 = (uint8_t)!((((uint8_t *)&gm_l53))[0] != 0);
                            if (t94) {
                            } else {
                                gm_b16_8 t95 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t95);
                                goto gm_fdone;
                            }
                            gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                            gm_b0_1 t97 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t88, t96);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 82, 5);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t98 = gm_l9;
                uint64_t t99 = (uint64_t)((uint64_t)t98 + (uint64_t)((uint64_t)1ULL));
                gm_l9 = t99;
            }
        }
gm_lb3:;
        uint8_t t100 = (uint8_t)(((((uint8_t *)&F.l4) + 56))[16] != 0);
        if (t100) {
            gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 56));
            gm_l11 = t101;
        } else {
            gm_b16_8 t102 = gm_f_empty_slice_5nn7ph0();
            gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&t102));
            gm_l11 = t103;
        }
    }
    {
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t104 = gm_l12;
                uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t106 = (t104 < t105);
                if (!t106) {
                    goto gm_lb8;
                }
                {
                    void * t107 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t109 = gm_l12;
                    {
                        {
                            gm_b16_8 t110 = GM_LD(gm_b16_8, (((uint8_t *)t107) + (uintptr_t)t109 * 16));
                            gm_l13 = t110;
                            gm_b16_8 t111 = gm_l1;
                            gm_b16_8 t112 = gm_l13;
                            gm_b16_8 t113;
                            GM_ST(void *, (uint8_t *)&t113, (void *)(gm_srcf8l485c5uq));
                            GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(9));
                            gm_b16_8 t114 = gm_l3;
                            uint8_t t115 = gm_l5;
                            gm_f_resolve_path_kpnoes9((void *)&gm_l54, (void *)NULL, cx, NULL, t111, t112, t113, t114, t115);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t116 = (uint8_t)!((((uint8_t *)&gm_l54))[0] != 0);
                            if (t116) {
                            } else {
                                gm_b16_8 t117 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l54) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t117);
                                goto gm_fdone;
                            }
                            gm_b16_8 t118 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l54) + 8));
                            gm_l14 = t118;
                            gm_b16_8 t119 = gm_l14;
                            uint8_t t120 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t119);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t121 = (uint8_t)!t120;
                            if (t121) {
                                gm_b16_8 t122 = gm_l1;
                                gm_b16_8 t123;
                                GM_ST(void *, (uint8_t *)&t123, (void *)(gm_se24c7hpp401n));
                                GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(10));
                                gm_b16_8 t124 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t122, t123);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t125 = gm_l3;
                                gm_b16_8 t126 = gm_l13;
                                gm_tfeab279c16rr t127;
                                GM_ST(gm_b16_8, ((uint8_t *)&t127 + 0), t124);
                                GM_ST(gm_b16_8, ((uint8_t *)&t127 + 16), t125);
                                GM_ST(gm_b16_8, ((uint8_t *)&t127 + 32), t126);
                                gm_b16_8 t128 = gm_f_format_u6l3ek2((void *)NULL, cx, NULL, &t127);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&t128));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t129);
                                goto gm_fdone;
                            }
                            gm_l15 = ((uint8_t)0);
                            void * t130 = gm_l0;
                            gm_b16_8 t131 = GM_LD(gm_b16_8, (((uint8_t *)t130) + 168));
                            gm_l16 = t131;
                            gm_l17 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t132 = gm_l17;
                                    uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t134 = (t132 < t133);
                                    if (!t134) {
                                        goto gm_lb13;
                                    }
                                    {
                                        void * t135 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                        uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                        uint64_t t137 = gm_l17;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l18), (((uint8_t *)t135) + (uintptr_t)t137 * 32), 32);
                                                {
                                                    {
                                                        gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                                                        gm_b16_8 t139 = gm_l14;
                                                        uint8_t t140 = (gm_eq0iqiubfm7e(((uint8_t *)&t138), ((uint8_t *)&t139)));
                                                        if (!t140) {
                                                            goto gm_lb19;
                                                        }
                                                        gm_b16_8 t141 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 16));
                                                        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                                        gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&t142));
                                                        uint8_t t144 = gm_f_same_strings_0sh4jt2(t141, t143);
                                                        if (!t144) {
                                                            goto gm_lb19;
                                                        }
                                                        gm_l15 = ((uint8_t)1);
                                                        goto gm_lb18;
                                                    }
gm_lb19:;
                                                }
gm_lb18:;
                                                goto gm_lb16;
                                            }
gm_lb17:;
                                            gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 91, 9);
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    uint64_t t145 = gm_l17;
                                    uint64_t t146 = (uint64_t)((uint64_t)t145 + (uint64_t)((uint64_t)1ULL));
                                    gm_l17 = t146;
                                }
                            }
gm_lb13:;
                            uint8_t t147 = gm_l15;
                            uint8_t t148 = (uint8_t)!t147;
                            if (t148) {
                                void * t149 = gm_l0;
                                void * t150 = (void *)(((uint8_t *)t149) + 168);
                                gm_b16_8 t151 = gm_l14;
                                gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                gm_b16_8 t153 = GM_LD(gm_b16_8, ((uint8_t *)&t152));
                                gm_t6j6smj7qoctu t154;
                                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 0), t151);
                                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 16), t153);
                                gm_b0_1 t155 = gm_f_push_86t0l9s((void *)NULL, cx, NULL, t150, &t154);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 85, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t156 = gm_l12;
                uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t157;
            }
        }
gm_lb8:;
    }
    {
        uint8_t t158 = (uint8_t)(((((uint8_t *)&F.l4) + 104))[16] != 0);
        if (t158) {
            gm_b16_8 t159 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 104));
            gm_l19 = t159;
        } else {
            gm_b16_8 t160 = gm_f_empty_slice_5nn7ph0();
            gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
            gm_l19 = t161;
        }
        gm_l20 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t162 = gm_l20;
                uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                uint8_t t164 = (t162 < t163);
                if (!t164) {
                    goto gm_lb20;
                }
                {
                    void * t165 = GM_LD(void *, ((uint8_t *)&gm_l19));
                    uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint64_t t167 = gm_l20;
                    {
                        {
                            gm_b16_8 t168 = GM_LD(gm_b16_8, (((uint8_t *)t165) + (uintptr_t)t167 * 16));
                            gm_l21 = t168;
                            gm_l22 = ((uint8_t)0);
                            void * t169 = gm_l0;
                            gm_b16_8 t170 = GM_LD(gm_b16_8, ((((uint8_t *)t169) + 168) + 40));
                            gm_l23 = t170;
                            gm_l24 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t171 = gm_l24;
                                    uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                    uint8_t t173 = (t171 < t172);
                                    if (!t173) {
                                        goto gm_lb25;
                                    }
                                    {
                                        void * t174 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                        uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                        uint64_t t176 = gm_l24;
                                        {
                                            {
                                                gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)t174) + (uintptr_t)t176 * 16));
                                                gm_l25 = t177;
                                                gm_b16_8 t178 = gm_l25;
                                                gm_b16_8 t179 = gm_l21;
                                                uint8_t t180 = (gm_eq0iqiubfm7e(((uint8_t *)&t178), ((uint8_t *)&t179)));
                                                if (t180) {
                                                    gm_l22 = ((uint8_t)1);
                                                }
                                                goto gm_lb28;
                                            }
gm_lb29:;
                                            gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 98, 9);
                                        }
gm_lb28:;
                                    }
gm_lb27:;
                                    uint64_t t181 = gm_l24;
                                    uint64_t t182 = (uint64_t)((uint64_t)t181 + (uint64_t)((uint64_t)1ULL));
                                    gm_l24 = t182;
                                }
                            }
gm_lb25:;
                            uint8_t t183 = gm_l22;
                            uint8_t t184 = (uint8_t)!t183;
                            if (t184) {
                                void * t185 = gm_l0;
                                void * t186 = (void *)((((uint8_t *)t185) + 168) + 40);
                                gm_b16_8 t187 = gm_l21;
                                gm_b0_1 t188 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t186, t187);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                        gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 96, 5);
                    }
gm_lb23:;
                }
gm_lb22:;
                uint64_t t189 = gm_l20;
                uint64_t t190 = (uint64_t)((uint64_t)t189 + (uint64_t)((uint64_t)1ULL));
                gm_l20 = t190;
            }
        }
gm_lb20:;
        uint8_t t191 = (uint8_t)(((((uint8_t *)&F.l4) + 128))[16] != 0);
        if (t191) {
            gm_b16_8 t192 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 128));
            gm_l26 = t192;
        } else {
            gm_b16_8 t193 = gm_f_empty_slice_5nn7ph0();
            gm_b16_8 t194 = GM_LD(gm_b16_8, ((uint8_t *)&t193));
            gm_l26 = t194;
        }
    }
    {
        gm_l27 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t195 = gm_l27;
                uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                uint8_t t197 = (t195 < t196);
                if (!t197) {
                    goto gm_lb30;
                }
                {
                    void * t198 = GM_LD(void *, ((uint8_t *)&gm_l26));
                    uint64_t t199 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    uint64_t t200 = gm_l27;
                    {
                        {
                            gm_b16_8 t201 = GM_LD(gm_b16_8, (((uint8_t *)t198) + (uintptr_t)t200 * 16));
                            gm_l28 = t201;
                            gm_b16_8 t202 = gm_l1;
                            gm_b16_8 t203 = gm_l28;
                            gm_b16_8 t204;
                            GM_ST(void *, (uint8_t *)&t204, (void *)(gm_svkmjs6p8bhtg));
                            GM_ST(uintptr_t, (uint8_t *)&t204 + 8, (uintptr_t)(8));
                            gm_b16_8 t205 = gm_l3;
                            uint8_t t206 = gm_l5;
                            gm_f_resolve_path_kpnoes9((void *)&gm_l55, (void *)NULL, cx, NULL, t202, t203, t204, t205, t206);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t207 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                            if (t207) {
                            } else {
                                gm_b16_8 t208 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t208);
                                goto gm_fdone;
                            }
                            gm_b16_8 t209 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                            gm_l29 = t209;
                            gm_l30 = ((uint8_t)0);
                            void * t210 = gm_l0;
                            gm_b16_8 t211 = GM_LD(gm_b16_8, ((((uint8_t *)t210) + 168) + 80));
                            gm_l31 = t211;
                            gm_l32 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t212 = gm_l32;
                                    uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint8_t t214 = (t212 < t213);
                                    if (!t214) {
                                        goto gm_lb35;
                                    }
                                    {
                                        void * t215 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                        uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint64_t t217 = gm_l32;
                                        {
                                            {
                                                gm_b16_8 t218 = GM_LD(gm_b16_8, (((uint8_t *)t215) + (uintptr_t)t217 * 16));
                                                gm_l33 = t218;
                                                gm_b16_8 t219 = gm_l33;
                                                gm_b16_8 t220 = gm_l29;
                                                uint8_t t221 = (gm_eq0iqiubfm7e(((uint8_t *)&t219), ((uint8_t *)&t220)));
                                                if (t221) {
                                                    gm_l30 = ((uint8_t)1);
                                                }
                                                goto gm_lb38;
                                            }
gm_lb39:;
                                            gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 106, 9);
                                        }
gm_lb38:;
                                    }
gm_lb37:;
                                    uint64_t t222 = gm_l32;
                                    uint64_t t223 = (uint64_t)((uint64_t)t222 + (uint64_t)((uint64_t)1ULL));
                                    gm_l32 = t223;
                                }
                            }
gm_lb35:;
                            uint8_t t224 = gm_l30;
                            uint8_t t225 = (uint8_t)!t224;
                            if (t225) {
                                void * t226 = gm_l0;
                                void * t227 = (void *)((((uint8_t *)t226) + 168) + 80);
                                gm_b16_8 t228 = gm_l29;
                                gm_b0_1 t229 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t227, t228);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb33;
                        }
gm_lb34:;
                        gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 103, 5);
                    }
gm_lb33:;
                }
gm_lb32:;
                uint64_t t230 = gm_l27;
                uint64_t t231 = (uint64_t)((uint64_t)t230 + (uint64_t)((uint64_t)1ULL));
                gm_l27 = t231;
            }
        }
gm_lb30:;
    }
    {
        void * t232 = gm_l2;
        gm_b16_8 t233 = GM_LD(gm_b16_8, (((uint8_t *)t232) + 48));
        gm_l34 = t233;
        gm_l35 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t234 = gm_l35;
                uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                uint8_t t236 = (t234 < t235);
                if (!t236) {
                    goto gm_lb40;
                }
                {
                    void * t237 = GM_LD(void *, ((uint8_t *)&gm_l34));
                    uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                    uint64_t t239 = gm_l35;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l36), (((uint8_t *)t237) + (uintptr_t)t239 * 128), 128);
                            }
                            gm_b16_8 t240;
                            GM_ST(void *, (uint8_t *)&t240, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t240 + 8, (uintptr_t)(0));
                            gm_l37 = t240;
                            {
                                memset(&gm_l38, 0, sizeof gm_l38);
                            }
                            {
                                {
                                    void * t241 = gm_l0;
                                    uint8_t t242 = (uint8_t)(((((uint8_t *)t241) + 80))[40] != 0);
                                    if (!t242) {
                                        goto gm_lb46;
                                    }
                                    memmove(((uint8_t *)&F.l39), (((uint8_t *)t241) + 80), 40);
                                    {
                                        {
                                            {
                                                void * t243 = (void *)((uint8_t *)&F.l39);
                                                gm_b16_8 t244 = gm_l1;
                                                gm_f_deps_of_i4no6j9((void *)&gm_l56, t243, t244);
                                            }
                                            uint8_t t245 = (uint8_t)((((uint8_t *)&gm_l56))[40] != 0);
                                            if (!t245) {
                                                goto gm_lb48;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l40), ((uint8_t *)&gm_l56), 40);
                                            }
                                            gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&F.l40));
                                            gm_l41 = t246;
                                            gm_l42 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t247 = gm_l42;
                                                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                    uint8_t t249 = (t247 < t248);
                                                    if (!t249) {
                                                        goto gm_lb49;
                                                    }
                                                    {
                                                        void * t250 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                                        uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                        uint64_t t252 = gm_l42;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&F.l43), (((uint8_t *)t250) + (uintptr_t)t252 * 40), 40);
                                                                gm_b16_8 t253 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
                                                                gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                                                                uint8_t t255 = (gm_eq0iqiubfm7e(((uint8_t *)&t253), ((uint8_t *)&t254)));
                                                                if (t255) {
                                                                    gm_b16_8 t256 = GM_LD(gm_b16_8, (((uint8_t *)&F.l43) + 16));
                                                                    GM_ST(uint8_t, (uint8_t *)&gm_l38 + 17, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&gm_l38 + 18, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&gm_l38 + 20, 0);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l38), t256);
                                                                    ((uint8_t *)&gm_l38)[16] = 1;
                                                                }
                                                                goto gm_lb52;
                                                            }
gm_lb53:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 116, 17);
                                                        }
gm_lb52:;
                                                    }
gm_lb51:;
                                                    uint64_t t257 = gm_l42;
                                                    uint64_t t258 = (uint64_t)((uint64_t)t257 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l42 = t258;
                                                }
                                            }
gm_lb49:;
                                            goto gm_lb47;
                                        }
gm_lb48:;
                                    }
gm_lb47:;
                                    goto gm_lb45;
                                }
gm_lb46:;
                            }
gm_lb45:;
                            {
                                {
                                    uint8_t t259 = (uint8_t)((((uint8_t *)&gm_l38))[16] != 0);
                                    if (!t259) {
                                        goto gm_lb55;
                                    }
                                    gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l38));
                                    gm_l44 = t260;
                                    gm_b16_8 t261 = gm_l44;
                                    gm_l37 = t261;
                                    goto gm_lb54;
                                }
gm_lb55:;
                                {
                                    {
                                        uint8_t t262 = GM_LD(uint8_t, ((((uint8_t *)&F.l36) + 24) + 0));
                                        uint8_t t263 = (uint8_t)(t262 == ((uint8_t)0ULL));
                                        if (!t263) {
                                            goto gm_lb57;
                                        }
                                        gm_b16_8 t264 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l36) + 24) + 8));
                                        gm_l45 = t264;
                                        gm_b16_8 t265 = gm_l1;
                                        gm_b16_8 t266 = gm_l45;
                                        gm_b16_8 t267 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t265, t266);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t268 = gm_f_normalize_bch4n2l((void *)NULL, cx, NULL, t267);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l37 = t268;
                                        goto gm_lb56;
                                    }
gm_lb57:;
                                    {
                                        goto gm_lb42;
                                    }
gm_lb58:;
                                    gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 124, 13);
                                }
gm_lb56:;
                            }
gm_lb54:;
                            {
                                gm_b16_8 t269 = gm_l37;
                                gm_f_canonicalize_epo7cln((void *)&gm_l57, (void *)NULL, cx, NULL, t269);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t270 = (uint8_t)((((uint8_t *)&gm_l57))[16] != 0);
                            if (t270) {
                                gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l57));
                                gm_l46 = t271;
                            } else {
                                goto gm_lb42;
                            }
                            gm_b16_8 t272 = gm_l46;
                            gm_b16_8 t273;
                            GM_ST(void *, (uint8_t *)&t273, (void *)(gm_se24c7hpp401n));
                            GM_ST(uintptr_t, (uint8_t *)&t273 + 8, (uintptr_t)(10));
                            gm_b16_8 t274 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t272, t273);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t275 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t274);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t276 = (uint8_t)!t275;
                            if (t276) {
                                goto gm_lb42;
                            }
                            {
                                void * t277 = gm_l0;
                                void * t278 = (void *)((uint8_t *)t277);
                                gm_b16_8 t279 = gm_l1;
                                gm_b16_8 t280 = gm_l46;
                                gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                                uint8_t t282 = GM_LD(uint8_t, (((uint8_t *)&F.l36) + 120));
                                gm_ts1lka1v5g5ua t283;
                                GM_ST(uint8_t, (uint8_t *)&t283 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&t283 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&t283 + 52, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t283 + 0), t279);
                                GM_ST(gm_b16_8, ((uint8_t *)&t283 + 16), t280);
                                GM_ST(gm_b16_8, ((uint8_t *)&t283 + 32), t281);
                                GM_ST(uint8_t, ((uint8_t *)&t283 + 48), t282);
                                gm_b0_1 t284 = gm_f_push_st6fd97((void *)NULL, cx, NULL, t278, &t283);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_l47 = ((uint8_t)0);
                            void * t285 = gm_l0;
                            gm_b16_8 t286 = GM_LD(gm_b16_8, (((uint8_t *)t285) + 128));
                            gm_l48 = t286;
                            gm_l49 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t287 = gm_l49;
                                    uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                    uint8_t t289 = (t287 < t288);
                                    if (!t289) {
                                        goto gm_lb59;
                                    }
                                    {
                                        void * t290 = GM_LD(void *, ((uint8_t *)&gm_l48));
                                        uint64_t t291 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                        uint64_t t292 = gm_l49;
                                        {
                                            {
                                                gm_b16_8 t293 = GM_LD(gm_b16_8, (((uint8_t *)t290) + (uintptr_t)t292 * 16));
                                                gm_l50 = t293;
                                                gm_b16_8 t294 = gm_l50;
                                                gm_b16_8 t295 = gm_l46;
                                                uint8_t t296 = (gm_eq0iqiubfm7e(((uint8_t *)&t294), ((uint8_t *)&t295)));
                                                if (t296) {
                                                    gm_l47 = ((uint8_t)1);
                                                }
                                                goto gm_lb62;
                                            }
gm_lb63:;
                                            gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 133, 9);
                                        }
gm_lb62:;
                                    }
gm_lb61:;
                                    uint64_t t297 = gm_l49;
                                    uint64_t t298 = (uint64_t)((uint64_t)t297 + (uint64_t)((uint64_t)1ULL));
                                    gm_l49 = t298;
                                }
                            }
gm_lb59:;
                            uint8_t t299 = gm_l47;
                            if (t299) {
                                goto gm_lb42;
                            }
                            void * t300 = gm_l0;
                            void * t301 = (void *)(((uint8_t *)t300) + 128);
                            gm_b16_8 t302 = gm_l46;
                            gm_b0_1 t303 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t301, t302);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                gm_b16_8 t304 = gm_l46;
                                gm_f_read_manifest_u9uajvn((void *)&gm_l58, (void *)NULL, cx, NULL, t304);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t305 = (uint8_t)!((((uint8_t *)&gm_l58))[0] != 0);
                            if (t305) {
                            } else {
                                gm_b16_8 t306 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l58) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t306);
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&F.l51), (((uint8_t *)&gm_l58) + 8), 320);
                            }
                            {
                                void * t307 = gm_l0;
                                gm_b16_8 t308 = gm_l46;
                                void * t309 = (void *)((uint8_t *)&F.l51);
                                gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                                gm_ti0g3bmheuq9o t311 = GM_LD(gm_ti0g3bmheuq9o, (((uint8_t *)&F.l51) + 88));
                                gm_f_visit_n1kqfoj((void *)&gm_l59, (void *)NULL, cx, NULL, t307, t308, t309, t310, &t311, ((uint8_t)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t312 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
                            if (t312) {
                            } else {
                                gm_b16_8 t313 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l59) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t313);
                                goto gm_fdone;
                            }
                            goto gm_lb43;
                        }
gm_lb44:;
                        gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 111, 5);
                    }
gm_lb43:;
                }
gm_lb42:;
                uint64_t t314 = gm_l35;
                uint64_t t315 = (uint64_t)((uint64_t)t314 + (uint64_t)((uint64_t)1ULL));
                gm_l35 = t315;
            }
        }
gm_lb40:;
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_visit_n1kqfoj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_b16_8 a3, const void * a4, uint8_t a5) {
    struct gm_fr_visit_n1kqfoj F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* dir */
    void * gm_l2; /* manifest */
    gm_b16_8 gm_l3; /* name */
    uint8_t gm_l5; /* root */
    gm_b16_8 gm_l6; /* key */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* d */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l13; /* s */
    gm_b16_8 gm_l14; /* path */
    uint8_t gm_l15; /* dup */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t6j6smj7qoctu gm_l18; /* x */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    gm_b16_8 gm_l21; /* l */
    uint8_t gm_l22; /* dup */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    gm_b16_8 gm_l25; /* x */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_b16_8 gm_l28; /* d */
    gm_b16_8 gm_l29; /* p */
    uint8_t gm_l30; /* dup */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    gm_b16_8 gm_l33; /* x */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    gm_b16_8 gm_l37; /* target */
    gm_th2lqbo77pvsc gm_l38; /* resolved */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    gm_b16_8 gm_l44; /* t */
    gm_b16_8 gm_l45; /* p */
    gm_b16_8 gm_l46; /* canon */
    uint8_t gm_l47; /* seen */
    gm_b16_8 gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    gm_b16_8 gm_l50; /* s */
    GM_STACK_CHECK(&F, 3782u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&F.l4, a4, sizeof F.l4);
    gm_l5 = a5;
    gm_th2lqbo77pvsc gm_l52;
    gm_t3ujhu6qph7de gm_l53;
    gm_t3ujhu6qph7de gm_l54;
    gm_t3ujhu6qph7de gm_l55;
    gm_tqetrgo0q24b5 gm_l56;
    gm_th2lqbo77pvsc gm_l57;
    gm_tikairc198460 gm_l58;
    gm_tl572d7579hns gm_l59;
    {
        uint8_t t65 = gm_l5;
        uint8_t t66 = (uint8_t)!t65;
        if (t66) {
            {
                {
                    {
                        void * t67 = (void *)((uint8_t *)&F.l4);
                        gm_f_native_key_8c0hc3h((void *)&gm_l52, t67);
                    }
                    uint8_t t68 = (uint8_t)((((uint8_t *)&gm_l52))[16] != 0);
                    if (!t68) {
                        goto gm_lb2;
                    }
                    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l52));
                    gm_l6 = t69;
                    {
                        void * t70 = gm_l0;
                        void * t71 = (void *)(((uint8_t *)t70) + 40);
                        gm_b16_8 t72 = gm_l1;
                        gm_b16_8 t73 = gm_l6;
                        gm_t6j6smj7qoctu t74;
                        GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t72);
                        GM_ST(gm_b16_8, ((uint8_t *)&t74 + 16), t73);
                        gm_b0_1 t75 = gm_f_push_74u2lbs_sso7d0d((void *)NULL, cx, NULL, t71, &t74);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
gm_lb1:;
        }
        gm_trqfvmjtt4sij t76;
        gm_f_list_epvducg_sso7d0d((void *)&t76, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t76;
        uint8_t t77 = (uint8_t)(((((uint8_t *)&F.l4) + 80))[16] != 0);
        if (t77) {
            gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 80));
            gm_l8 = t78;
        } else {
            gm_b16_8 t79 = gm_f_empty_slice_5nn7ph0();
            gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
            gm_l8 = t80;
        }
        gm_l9 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t81 = gm_l9;
                uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t83 = (t81 < t82);
                if (!t83) {
                    goto gm_lb3;
                }
                {
                    void * t84 = GM_LD(void *, ((uint8_t *)&gm_l8));
                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint64_t t86 = gm_l9;
                    {
                        {
                            gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)t84) + (uintptr_t)t86 * 16));
                            gm_l10 = t87;
                            void * t88 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t89 = gm_l1;
                            gm_b16_8 t90 = gm_l10;
                            gm_b16_8 t91;
                            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sdbqk29a3n8jm));
                            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(12));
                            gm_b16_8 t92 = gm_l3;
                            uint8_t t93 = gm_l5;
                            gm_f_resolve_path_kpnoes9_sso7d0d((void *)&gm_l53, (void *)NULL, cx, NULL, t89, t90, t91, t92, t93);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t94 = (uint8_t)!((((uint8_t *)&gm_l53))[0] != 0);
                            if (t94) {
                            } else {
                                gm_b16_8 t95 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t95);
                                goto gm_fdone;
                            }
                            gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                            gm_b0_1 t97 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t88, t96);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 82, 5);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t98 = gm_l9;
                uint64_t t99 = (uint64_t)((uint64_t)t98 + (uint64_t)((uint64_t)1ULL));
                gm_l9 = t99;
            }
        }
gm_lb3:;
        uint8_t t100 = (uint8_t)(((((uint8_t *)&F.l4) + 56))[16] != 0);
        if (t100) {
            gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 56));
            gm_l11 = t101;
        } else {
            gm_b16_8 t102 = gm_f_empty_slice_5nn7ph0();
            gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&t102));
            gm_l11 = t103;
        }
    }
    {
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t104 = gm_l12;
                uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t106 = (t104 < t105);
                if (!t106) {
                    goto gm_lb8;
                }
                {
                    void * t107 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t109 = gm_l12;
                    {
                        {
                            gm_b16_8 t110 = GM_LD(gm_b16_8, (((uint8_t *)t107) + (uintptr_t)t109 * 16));
                            gm_l13 = t110;
                            gm_b16_8 t111 = gm_l1;
                            gm_b16_8 t112 = gm_l13;
                            gm_b16_8 t113;
                            GM_ST(void *, (uint8_t *)&t113, (void *)(gm_srcf8l485c5uq));
                            GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(9));
                            gm_b16_8 t114 = gm_l3;
                            uint8_t t115 = gm_l5;
                            gm_f_resolve_path_kpnoes9_sso7d0d((void *)&gm_l54, (void *)NULL, cx, NULL, t111, t112, t113, t114, t115);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t116 = (uint8_t)!((((uint8_t *)&gm_l54))[0] != 0);
                            if (t116) {
                            } else {
                                gm_b16_8 t117 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l54) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t117);
                                goto gm_fdone;
                            }
                            gm_b16_8 t118 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l54) + 8));
                            gm_l14 = t118;
                            gm_b16_8 t119 = gm_l14;
                            uint8_t t120 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t119);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t121 = (uint8_t)!t120;
                            if (t121) {
                                gm_b16_8 t122 = gm_l1;
                                gm_b16_8 t123;
                                GM_ST(void *, (uint8_t *)&t123, (void *)(gm_se24c7hpp401n));
                                GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(10));
                                gm_b16_8 t124 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t122, t123);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t125 = gm_l3;
                                gm_b16_8 t126 = gm_l13;
                                gm_tfeab279c16rr t127;
                                GM_ST(gm_b16_8, ((uint8_t *)&t127 + 0), t124);
                                GM_ST(gm_b16_8, ((uint8_t *)&t127 + 16), t125);
                                GM_ST(gm_b16_8, ((uint8_t *)&t127 + 32), t126);
                                gm_b16_8 t128 = gm_f_format_u6l3ek2_sso7d0d((void *)NULL, cx, NULL, &t127);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&t128));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t129);
                                goto gm_fdone;
                            }
                            gm_l15 = ((uint8_t)0);
                            void * t130 = gm_l0;
                            gm_b16_8 t131 = GM_LD(gm_b16_8, (((uint8_t *)t130) + 168));
                            gm_l16 = t131;
                            gm_l17 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t132 = gm_l17;
                                    uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t134 = (t132 < t133);
                                    if (!t134) {
                                        goto gm_lb13;
                                    }
                                    {
                                        void * t135 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                        uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                        uint64_t t137 = gm_l17;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l18), (((uint8_t *)t135) + (uintptr_t)t137 * 32), 32);
                                                {
                                                    {
                                                        gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                                                        gm_b16_8 t139 = gm_l14;
                                                        uint8_t t140 = (gm_eq0iqiubfm7e(((uint8_t *)&t138), ((uint8_t *)&t139)));
                                                        if (!t140) {
                                                            goto gm_lb19;
                                                        }
                                                        gm_b16_8 t141 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 16));
                                                        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                                        gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&t142));
                                                        uint8_t t144 = gm_f_same_strings_0sh4jt2(t141, t143);
                                                        if (!t144) {
                                                            goto gm_lb19;
                                                        }
                                                        gm_l15 = ((uint8_t)1);
                                                        goto gm_lb18;
                                                    }
gm_lb19:;
                                                }
gm_lb18:;
                                                goto gm_lb16;
                                            }
gm_lb17:;
                                            gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 91, 9);
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    uint64_t t145 = gm_l17;
                                    uint64_t t146 = (uint64_t)((uint64_t)t145 + (uint64_t)((uint64_t)1ULL));
                                    gm_l17 = t146;
                                }
                            }
gm_lb13:;
                            uint8_t t147 = gm_l15;
                            uint8_t t148 = (uint8_t)!t147;
                            if (t148) {
                                void * t149 = gm_l0;
                                void * t150 = (void *)(((uint8_t *)t149) + 168);
                                gm_b16_8 t151 = gm_l14;
                                gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                gm_b16_8 t153 = GM_LD(gm_b16_8, ((uint8_t *)&t152));
                                gm_t6j6smj7qoctu t154;
                                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 0), t151);
                                GM_ST(gm_b16_8, ((uint8_t *)&t154 + 16), t153);
                                gm_b0_1 t155 = gm_f_push_86t0l9s_sso7d0d((void *)NULL, cx, NULL, t150, &t154);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 85, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t156 = gm_l12;
                uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t157;
            }
        }
gm_lb8:;
    }
    {
        uint8_t t158 = (uint8_t)(((((uint8_t *)&F.l4) + 104))[16] != 0);
        if (t158) {
            gm_b16_8 t159 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 104));
            gm_l19 = t159;
        } else {
            gm_b16_8 t160 = gm_f_empty_slice_5nn7ph0();
            gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
            gm_l19 = t161;
        }
        gm_l20 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t162 = gm_l20;
                uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                uint8_t t164 = (t162 < t163);
                if (!t164) {
                    goto gm_lb20;
                }
                {
                    void * t165 = GM_LD(void *, ((uint8_t *)&gm_l19));
                    uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint64_t t167 = gm_l20;
                    {
                        {
                            gm_b16_8 t168 = GM_LD(gm_b16_8, (((uint8_t *)t165) + (uintptr_t)t167 * 16));
                            gm_l21 = t168;
                            gm_l22 = ((uint8_t)0);
                            void * t169 = gm_l0;
                            gm_b16_8 t170 = GM_LD(gm_b16_8, ((((uint8_t *)t169) + 168) + 40));
                            gm_l23 = t170;
                            gm_l24 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t171 = gm_l24;
                                    uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                    uint8_t t173 = (t171 < t172);
                                    if (!t173) {
                                        goto gm_lb25;
                                    }
                                    {
                                        void * t174 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                        uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                        uint64_t t176 = gm_l24;
                                        {
                                            {
                                                gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)t174) + (uintptr_t)t176 * 16));
                                                gm_l25 = t177;
                                                gm_b16_8 t178 = gm_l25;
                                                gm_b16_8 t179 = gm_l21;
                                                uint8_t t180 = (gm_eq0iqiubfm7e(((uint8_t *)&t178), ((uint8_t *)&t179)));
                                                if (t180) {
                                                    gm_l22 = ((uint8_t)1);
                                                }
                                                goto gm_lb28;
                                            }
gm_lb29:;
                                            gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 98, 9);
                                        }
gm_lb28:;
                                    }
gm_lb27:;
                                    uint64_t t181 = gm_l24;
                                    uint64_t t182 = (uint64_t)((uint64_t)t181 + (uint64_t)((uint64_t)1ULL));
                                    gm_l24 = t182;
                                }
                            }
gm_lb25:;
                            uint8_t t183 = gm_l22;
                            uint8_t t184 = (uint8_t)!t183;
                            if (t184) {
                                void * t185 = gm_l0;
                                void * t186 = (void *)((((uint8_t *)t185) + 168) + 40);
                                gm_b16_8 t187 = gm_l21;
                                gm_b0_1 t188 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t186, t187);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                        gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 96, 5);
                    }
gm_lb23:;
                }
gm_lb22:;
                uint64_t t189 = gm_l20;
                uint64_t t190 = (uint64_t)((uint64_t)t189 + (uint64_t)((uint64_t)1ULL));
                gm_l20 = t190;
            }
        }
gm_lb20:;
        uint8_t t191 = (uint8_t)(((((uint8_t *)&F.l4) + 128))[16] != 0);
        if (t191) {
            gm_b16_8 t192 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 128));
            gm_l26 = t192;
        } else {
            gm_b16_8 t193 = gm_f_empty_slice_5nn7ph0();
            gm_b16_8 t194 = GM_LD(gm_b16_8, ((uint8_t *)&t193));
            gm_l26 = t194;
        }
    }
    {
        gm_l27 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t195 = gm_l27;
                uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                uint8_t t197 = (t195 < t196);
                if (!t197) {
                    goto gm_lb30;
                }
                {
                    void * t198 = GM_LD(void *, ((uint8_t *)&gm_l26));
                    uint64_t t199 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                    uint64_t t200 = gm_l27;
                    {
                        {
                            gm_b16_8 t201 = GM_LD(gm_b16_8, (((uint8_t *)t198) + (uintptr_t)t200 * 16));
                            gm_l28 = t201;
                            gm_b16_8 t202 = gm_l1;
                            gm_b16_8 t203 = gm_l28;
                            gm_b16_8 t204;
                            GM_ST(void *, (uint8_t *)&t204, (void *)(gm_svkmjs6p8bhtg));
                            GM_ST(uintptr_t, (uint8_t *)&t204 + 8, (uintptr_t)(8));
                            gm_b16_8 t205 = gm_l3;
                            uint8_t t206 = gm_l5;
                            gm_f_resolve_path_kpnoes9_sso7d0d((void *)&gm_l55, (void *)NULL, cx, NULL, t202, t203, t204, t205, t206);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t207 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                            if (t207) {
                            } else {
                                gm_b16_8 t208 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t208);
                                goto gm_fdone;
                            }
                            gm_b16_8 t209 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                            gm_l29 = t209;
                            gm_l30 = ((uint8_t)0);
                            void * t210 = gm_l0;
                            gm_b16_8 t211 = GM_LD(gm_b16_8, ((((uint8_t *)t210) + 168) + 80));
                            gm_l31 = t211;
                            gm_l32 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t212 = gm_l32;
                                    uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint8_t t214 = (t212 < t213);
                                    if (!t214) {
                                        goto gm_lb35;
                                    }
                                    {
                                        void * t215 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                        uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint64_t t217 = gm_l32;
                                        {
                                            {
                                                gm_b16_8 t218 = GM_LD(gm_b16_8, (((uint8_t *)t215) + (uintptr_t)t217 * 16));
                                                gm_l33 = t218;
                                                gm_b16_8 t219 = gm_l33;
                                                gm_b16_8 t220 = gm_l29;
                                                uint8_t t221 = (gm_eq0iqiubfm7e(((uint8_t *)&t219), ((uint8_t *)&t220)));
                                                if (t221) {
                                                    gm_l30 = ((uint8_t)1);
                                                }
                                                goto gm_lb38;
                                            }
gm_lb39:;
                                            gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 106, 9);
                                        }
gm_lb38:;
                                    }
gm_lb37:;
                                    uint64_t t222 = gm_l32;
                                    uint64_t t223 = (uint64_t)((uint64_t)t222 + (uint64_t)((uint64_t)1ULL));
                                    gm_l32 = t223;
                                }
                            }
gm_lb35:;
                            uint8_t t224 = gm_l30;
                            uint8_t t225 = (uint8_t)!t224;
                            if (t225) {
                                void * t226 = gm_l0;
                                void * t227 = (void *)((((uint8_t *)t226) + 168) + 80);
                                gm_b16_8 t228 = gm_l29;
                                gm_b0_1 t229 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t227, t228);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb33;
                        }
gm_lb34:;
                        gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 103, 5);
                    }
gm_lb33:;
                }
gm_lb32:;
                uint64_t t230 = gm_l27;
                uint64_t t231 = (uint64_t)((uint64_t)t230 + (uint64_t)((uint64_t)1ULL));
                gm_l27 = t231;
            }
        }
gm_lb30:;
    }
    {
        void * t232 = gm_l2;
        gm_b16_8 t233 = GM_LD(gm_b16_8, (((uint8_t *)t232) + 48));
        gm_l34 = t233;
        gm_l35 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t234 = gm_l35;
                uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                uint8_t t236 = (t234 < t235);
                if (!t236) {
                    goto gm_lb40;
                }
                {
                    void * t237 = GM_LD(void *, ((uint8_t *)&gm_l34));
                    uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                    uint64_t t239 = gm_l35;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l36), (((uint8_t *)t237) + (uintptr_t)t239 * 128), 128);
                            }
                            gm_b16_8 t240;
                            GM_ST(void *, (uint8_t *)&t240, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t240 + 8, (uintptr_t)(0));
                            gm_l37 = t240;
                            {
                                memset(&gm_l38, 0, sizeof gm_l38);
                            }
                            {
                                {
                                    void * t241 = gm_l0;
                                    uint8_t t242 = (uint8_t)(((((uint8_t *)t241) + 80))[40] != 0);
                                    if (!t242) {
                                        goto gm_lb46;
                                    }
                                    memmove(((uint8_t *)&F.l39), (((uint8_t *)t241) + 80), 40);
                                    {
                                        {
                                            {
                                                void * t243 = (void *)((uint8_t *)&F.l39);
                                                gm_b16_8 t244 = gm_l1;
                                                gm_f_deps_of_i4no6j9((void *)&gm_l56, t243, t244);
                                            }
                                            uint8_t t245 = (uint8_t)((((uint8_t *)&gm_l56))[40] != 0);
                                            if (!t245) {
                                                goto gm_lb48;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l40), ((uint8_t *)&gm_l56), 40);
                                            }
                                            gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&F.l40));
                                            gm_l41 = t246;
                                            gm_l42 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t247 = gm_l42;
                                                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                    uint8_t t249 = (t247 < t248);
                                                    if (!t249) {
                                                        goto gm_lb49;
                                                    }
                                                    {
                                                        void * t250 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                                        uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                        uint64_t t252 = gm_l42;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&F.l43), (((uint8_t *)t250) + (uintptr_t)t252 * 40), 40);
                                                                gm_b16_8 t253 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
                                                                gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                                                                uint8_t t255 = (gm_eq0iqiubfm7e(((uint8_t *)&t253), ((uint8_t *)&t254)));
                                                                if (t255) {
                                                                    gm_b16_8 t256 = GM_LD(gm_b16_8, (((uint8_t *)&F.l43) + 16));
                                                                    GM_ST(uint8_t, (uint8_t *)&gm_l38 + 17, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&gm_l38 + 18, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&gm_l38 + 20, 0);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l38), t256);
                                                                    ((uint8_t *)&gm_l38)[16] = 1;
                                                                }
                                                                goto gm_lb52;
                                                            }
gm_lb53:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 116, 17);
                                                        }
gm_lb52:;
                                                    }
gm_lb51:;
                                                    uint64_t t257 = gm_l42;
                                                    uint64_t t258 = (uint64_t)((uint64_t)t257 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l42 = t258;
                                                }
                                            }
gm_lb49:;
                                            goto gm_lb47;
                                        }
gm_lb48:;
                                    }
gm_lb47:;
                                    goto gm_lb45;
                                }
gm_lb46:;
                            }
gm_lb45:;
                            {
                                {
                                    uint8_t t259 = (uint8_t)((((uint8_t *)&gm_l38))[16] != 0);
                                    if (!t259) {
                                        goto gm_lb55;
                                    }
                                    gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l38));
                                    gm_l44 = t260;
                                    gm_b16_8 t261 = gm_l44;
                                    gm_l37 = t261;
                                    goto gm_lb54;
                                }
gm_lb55:;
                                {
                                    {
                                        uint8_t t262 = GM_LD(uint8_t, ((((uint8_t *)&F.l36) + 24) + 0));
                                        uint8_t t263 = (uint8_t)(t262 == ((uint8_t)0ULL));
                                        if (!t263) {
                                            goto gm_lb57;
                                        }
                                        gm_b16_8 t264 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l36) + 24) + 8));
                                        gm_l45 = t264;
                                        gm_b16_8 t265 = gm_l1;
                                        gm_b16_8 t266 = gm_l45;
                                        gm_b16_8 t267 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t265, t266);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t268 = gm_f_normalize_bch4n2l_sso7d0d((void *)NULL, cx, NULL, t267);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l37 = t268;
                                        goto gm_lb56;
                                    }
gm_lb57:;
                                    {
                                        goto gm_lb42;
                                    }
gm_lb58:;
                                    gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 124, 13);
                                }
gm_lb56:;
                            }
gm_lb54:;
                            {
                                gm_b16_8 t269 = gm_l37;
                                gm_f_canonicalize_epo7cln_sso7d0d((void *)&gm_l57, (void *)NULL, cx, NULL, t269);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t270 = (uint8_t)((((uint8_t *)&gm_l57))[16] != 0);
                            if (t270) {
                                gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l57));
                                gm_l46 = t271;
                            } else {
                                goto gm_lb42;
                            }
                            gm_b16_8 t272 = gm_l46;
                            gm_b16_8 t273;
                            GM_ST(void *, (uint8_t *)&t273, (void *)(gm_se24c7hpp401n));
                            GM_ST(uintptr_t, (uint8_t *)&t273 + 8, (uintptr_t)(10));
                            gm_b16_8 t274 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t272, t273);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t275 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t274);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t276 = (uint8_t)!t275;
                            if (t276) {
                                goto gm_lb42;
                            }
                            {
                                void * t277 = gm_l0;
                                void * t278 = (void *)((uint8_t *)t277);
                                gm_b16_8 t279 = gm_l1;
                                gm_b16_8 t280 = gm_l46;
                                gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                                uint8_t t282 = GM_LD(uint8_t, (((uint8_t *)&F.l36) + 120));
                                gm_ts1lka1v5g5ua t283;
                                GM_ST(uint8_t, (uint8_t *)&t283 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&t283 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&t283 + 52, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t283 + 0), t279);
                                GM_ST(gm_b16_8, ((uint8_t *)&t283 + 16), t280);
                                GM_ST(gm_b16_8, ((uint8_t *)&t283 + 32), t281);
                                GM_ST(uint8_t, ((uint8_t *)&t283 + 48), t282);
                                gm_b0_1 t284 = gm_f_push_st6fd97_sso7d0d((void *)NULL, cx, NULL, t278, &t283);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_l47 = ((uint8_t)0);
                            void * t285 = gm_l0;
                            gm_b16_8 t286 = GM_LD(gm_b16_8, (((uint8_t *)t285) + 128));
                            gm_l48 = t286;
                            gm_l49 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t287 = gm_l49;
                                    uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                    uint8_t t289 = (t287 < t288);
                                    if (!t289) {
                                        goto gm_lb59;
                                    }
                                    {
                                        void * t290 = GM_LD(void *, ((uint8_t *)&gm_l48));
                                        uint64_t t291 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                        uint64_t t292 = gm_l49;
                                        {
                                            {
                                                gm_b16_8 t293 = GM_LD(gm_b16_8, (((uint8_t *)t290) + (uintptr_t)t292 * 16));
                                                gm_l50 = t293;
                                                gm_b16_8 t294 = gm_l50;
                                                gm_b16_8 t295 = gm_l46;
                                                uint8_t t296 = (gm_eq0iqiubfm7e(((uint8_t *)&t294), ((uint8_t *)&t295)));
                                                if (t296) {
                                                    gm_l47 = ((uint8_t)1);
                                                }
                                                goto gm_lb62;
                                            }
gm_lb63:;
                                            gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 133, 9);
                                        }
gm_lb62:;
                                    }
gm_lb61:;
                                    uint64_t t297 = gm_l49;
                                    uint64_t t298 = (uint64_t)((uint64_t)t297 + (uint64_t)((uint64_t)1ULL));
                                    gm_l49 = t298;
                                }
                            }
gm_lb59:;
                            uint8_t t299 = gm_l47;
                            if (t299) {
                                goto gm_lb42;
                            }
                            void * t300 = gm_l0;
                            void * t301 = (void *)(((uint8_t *)t300) + 128);
                            gm_b16_8 t302 = gm_l46;
                            gm_b0_1 t303 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t301, t302);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                gm_b16_8 t304 = gm_l46;
                                gm_f_read_manifest_u9uajvn_sso7d0d((void *)&gm_l58, (void *)NULL, cx, NULL, t304);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t305 = (uint8_t)!((((uint8_t *)&gm_l58))[0] != 0);
                            if (t305) {
                            } else {
                                gm_b16_8 t306 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l58) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t306);
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&F.l51), (((uint8_t *)&gm_l58) + 8), 320);
                            }
                            {
                                void * t307 = gm_l0;
                                gm_b16_8 t308 = gm_l46;
                                void * t309 = (void *)((uint8_t *)&F.l51);
                                gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                                gm_ti0g3bmheuq9o t311 = GM_LD(gm_ti0g3bmheuq9o, (((uint8_t *)&F.l51) + 88));
                                gm_f_visit_n1kqfoj_sso7d0d((void *)&gm_l59, (void *)NULL, cx, NULL, t307, t308, t309, t310, &t311, ((uint8_t)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t312 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
                            if (t312) {
                            } else {
                                gm_b16_8 t313 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l59) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t313);
                                goto gm_fdone;
                            }
                            goto gm_lb43;
                        }
gm_lb44:;
                        gm_trap("no match arm matched the scrutinee", gm_src9gqs06mvt4n2, 111, 5);
                    }
gm_lb43:;
                }
gm_lb42:;
                uint64_t t314 = gm_l35;
                uint64_t t315 = (uint64_t)((uint64_t)t314 + (uint64_t)((uint64_t)1ULL));
                gm_l35 = t315;
            }
        }
gm_lb40:;
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
