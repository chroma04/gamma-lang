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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c397a852g56_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cl074tnvacc_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k57t2irdkrj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8fruav5okp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klqsv7u6rqp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kr6bh0vc4ij_t;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; } gm_t2abnvcnt53ot;
typedef struct { uint8_t a[8]; } gm_t2doi72kmmlil;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint8_t a[2]; } gm_t5liq177ejcou;
typedef struct { uint8_t f0; uint8_t p1[7]; uint64_t f1; uint32_t f2; uint8_t p3[4]; int64_t f3; } gm_t7cpju6gsoq8i;
typedef struct { uint64_t f0; uint32_t f1; uint8_t p2[4]; int64_t f2; } gm_t7gmo6pqctshj;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t a[3]; } gm_tbj0k88pk6eio;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t a[6]; } gm_to0h0s1jvvfsp;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t a[4]; } gm_tpvg3mjn3dp06;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
_Static_assert(sizeof(gm_t2abnvcnt53ot) == 4 && _Alignof(gm_t2abnvcnt53ot) == 1 && offsetof(gm_t2abnvcnt53ot, f0) == 0 && offsetof(gm_t2abnvcnt53ot, f1) == 1 && offsetof(gm_t2abnvcnt53ot, f2) == 2 && offsetof(gm_t2abnvcnt53ot, f3) == 3, "layout of `(u8, u8, u8, u8)`");
_Static_assert(sizeof(gm_t2doi72kmmlil) == 8 && _Alignof(gm_t2doi72kmmlil) == 1 && offsetof(gm_t2doi72kmmlil, a) == 0, "layout of `[8]u8`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t5liq177ejcou) == 2 && _Alignof(gm_t5liq177ejcou) == 1 && offsetof(gm_t5liq177ejcou, a) == 0, "layout of `[2]bool`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_b16_8 f0; gm_tmn7n0n9raou5 f1; uint8_t f2; uint8_t f3; uint8_t p4[6]; gm_b16_8 f4; uint8_t f5; uint8_t pe[7]; } gm_t72botj6mlufl;
_Static_assert(sizeof(gm_t7cpju6gsoq8i) == 32 && _Alignof(gm_t7cpju6gsoq8i) == 8 && offsetof(gm_t7cpju6gsoq8i, f0) == 0 && offsetof(gm_t7cpju6gsoq8i, f1) == 8 && offsetof(gm_t7cpju6gsoq8i, f2) == 16 && offsetof(gm_t7cpju6gsoq8i, f3) == 24, "layout of `WasmReloc`");
_Static_assert(sizeof(gm_t7gmo6pqctshj) == 24 && _Alignof(gm_t7gmo6pqctshj) == 8 && offsetof(gm_t7gmo6pqctshj, f0) == 0 && offsetof(gm_t7gmo6pqctshj, f1) == 8 && offsetof(gm_t7gmo6pqctshj, f2) == 16, "layout of `Reloc`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
typedef struct { gm_b16_8 a[3]; } gm_t9bmh80edou9c;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[3]; uint32_t f2; uint8_t p3[4]; int64_t f3; } gm_tahqcvmvbjbl2;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbj0k88pk6eio) == 3 && _Alignof(gm_tbj0k88pk6eio) == 1 && offsetof(gm_tbj0k88pk6eio, a) == 0, "layout of `[3]u8`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[3]; uint32_t f2; uint8_t f3; uint8_t p4[7]; int64_t f4; } gm_tmmfvjso9i1fl;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_to0h0s1jvvfsp) == 6 && _Alignof(gm_to0h0s1jvvfsp) == 1 && offsetof(gm_to0h0s1jvvfsp, a) == 0, "layout of `[6]u8`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t pe[4]; } gm_tommf4j9upomc;
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
_Static_assert(sizeof(gm_tpvg3mjn3dp06) == 4 && _Alignof(gm_tpvg3mjn3dp06) == 1 && offsetof(gm_tpvg3mjn3dp06, a) == 0, "layout of `[4]u8`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t72botj6mlufl) == 56 && _Alignof(gm_t72botj6mlufl) == 8 && offsetof(gm_t72botj6mlufl, f0) == 0 && offsetof(gm_t72botj6mlufl, f1) == 16 && offsetof(gm_t72botj6mlufl, f2) == 24 && offsetof(gm_t72botj6mlufl, f3) == 25 && offsetof(gm_t72botj6mlufl, f4) == 32 && offsetof(gm_t72botj6mlufl, f5) == 48, "layout of `Sym`");
_Static_assert(sizeof(gm_t9bmh80edou9c) == 48 && _Alignof(gm_t9bmh80edou9c) == 8 && offsetof(gm_t9bmh80edou9c, a) == 0, "layout of `[3]string`");
_Static_assert(sizeof(gm_tahqcvmvbjbl2) == 24 && _Alignof(gm_tahqcvmvbjbl2) == 8 && offsetof(gm_tahqcvmvbjbl2, f0) == 0 && offsetof(gm_tahqcvmvbjbl2, f1) == 4 && offsetof(gm_tahqcvmvbjbl2, f2) == 8 && offsetof(gm_tahqcvmvbjbl2, f3) == 16, "layout of `Fix`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
typedef struct { uint64_t f0; gm_t72botj6mlufl f1; } gm_thleed0bd45mn;
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; uint64_t f2; uint64_t f3; gm_trqfvmjtt4sij f4; } gm_tiut22mttpf1c;
_Static_assert(sizeof(gm_tmmfvjso9i1fl) == 32 && _Alignof(gm_tmmfvjso9i1fl) == 8 && offsetof(gm_tmmfvjso9i1fl, f0) == 0 && offsetof(gm_tmmfvjso9i1fl, f1) == 8 && offsetof(gm_tmmfvjso9i1fl, f2) == 12 && offsetof(gm_tmmfvjso9i1fl, f3) == 16 && offsetof(gm_tmmfvjso9i1fl, f4) == 24, "layout of `ObjReloc`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tommf4j9upomc) == 24 && _Alignof(gm_tommf4j9upomc) == 8 && offsetof(gm_tommf4j9upomc, f0) == 0 && offsetof(gm_tommf4j9upomc, f1) == 16, "layout of `(string, u32)`");
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; uint32_t f3; uint8_t pe[4]; } gm_tpi4m0cl51fo8;
typedef struct { gm_trqfvmjtt4sij f0; uint64_t f1; uint64_t f2; uint8_t f3; uint8_t f4; uint8_t p5[6]; uint64_t f5; gm_trqfvmjtt4sij f6; } gm_tq7l3f0hgmam0;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint64_t f0; gm_tiut22mttpf1c f1; } gm_td04ogqgmu5tk;
_Static_assert(sizeof(gm_thleed0bd45mn) == 64 && _Alignof(gm_thleed0bd45mn) == 8 && offsetof(gm_thleed0bd45mn, f0) == 0 && offsetof(gm_thleed0bd45mn, f1) == 8, "layout of `(usize, Sym)`");
_Static_assert(sizeof(gm_tiut22mttpf1c) == 112 && _Alignof(gm_tiut22mttpf1c) == 8 && offsetof(gm_tiut22mttpf1c, f0) == 0 && offsetof(gm_tiut22mttpf1c, f1) == 16 && offsetof(gm_tiut22mttpf1c, f2) == 56 && offsetof(gm_tiut22mttpf1c, f3) == 64 && offsetof(gm_tiut22mttpf1c, f4) == 72, "layout of `Section`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; uint8_t f3; uint8_t p4[7]; gm_trqfvmjtt4sij f4; gm_tpi4m0cl51fo8 f5; gm_trqfvmjtt4sij f6; gm_trqfvmjtt4sij f7; gm_trqfvmjtt4sij f8; gm_trqfvmjtt4sij f9; } gm_tj40jkhqcn1c9;
_Static_assert(sizeof(gm_tpi4m0cl51fo8) == 128 && _Alignof(gm_tpi4m0cl51fo8) == 8 && offsetof(gm_tpi4m0cl51fo8, f0) == 0 && offsetof(gm_tpi4m0cl51fo8, f1) == 40 && offsetof(gm_tpi4m0cl51fo8, f2) == 80 && offsetof(gm_tpi4m0cl51fo8, f3) == 120, "layout of `CodeDebug`");
_Static_assert(sizeof(gm_tq7l3f0hgmam0) == 112 && _Alignof(gm_tq7l3f0hgmam0) == 8 && offsetof(gm_tq7l3f0hgmam0, f0) == 0 && offsetof(gm_tq7l3f0hgmam0, f1) == 40 && offsetof(gm_tq7l3f0hgmam0, f2) == 48 && offsetof(gm_tq7l3f0hgmam0, f3) == 56 && offsetof(gm_tq7l3f0hgmam0, f4) == 57 && offsetof(gm_tq7l3f0hgmam0, f5) == 64 && offsetof(gm_tq7l3f0hgmam0, f6) == 72, "layout of `Data`");
_Static_assert(sizeof(gm_td04ogqgmu5tk) == 120 && _Alignof(gm_td04ogqgmu5tk) == 8 && offsetof(gm_td04ogqgmu5tk, f0) == 0 && offsetof(gm_td04ogqgmu5tk, f1) == 8, "layout of `(usize, Section)`");
_Static_assert(sizeof(gm_tj40jkhqcn1c9) == 424 && _Alignof(gm_tj40jkhqcn1c9) == 8 && offsetof(gm_tj40jkhqcn1c9, f0) == 0 && offsetof(gm_tj40jkhqcn1c9, f1) == 8 && offsetof(gm_tj40jkhqcn1c9, f2) == 48 && offsetof(gm_tj40jkhqcn1c9, f3) == 88 && offsetof(gm_tj40jkhqcn1c9, f4) == 96 && offsetof(gm_tj40jkhqcn1c9, f5) == 136 && offsetof(gm_tj40jkhqcn1c9, f6) == 264 && offsetof(gm_tj40jkhqcn1c9, f7) == 304 && offsetof(gm_tj40jkhqcn1c9, f8) == 344 && offsetof(gm_tj40jkhqcn1c9, f9) == 384, "layout of `Code`");
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jagk2mc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_nq8oe6l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_apivkkf {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_hashed_0gnu61f {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_ve3qs5b {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_8p8idoc {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_b1hf3tu_6 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_format_a5ho6po {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ahgk48j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kdqidfm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_m1knqqk {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_68i4e4c {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_map_rs5nlfs {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_insist_vokri9m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_key_eq_7nhp7gb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_odgtuo9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_peq770b {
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
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_mgiuutp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_074448v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_custom_hsmv0g5 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* all */
    gm_b0_1 ret;
};
struct gm_fr_put_import_atksv3p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_name_c2mhhe4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_relocs_1bb5t2o {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* b */
    gm_b0_1 ret;
};
struct gm_fr_put_wasm_section_6p32c46 {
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
struct gm_fr_regrow_uj44d0h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_d1qo8mf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sort_by_fe1djlv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_symbol__cf6ggak {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_write_wasm_g16q14f {
    gm_frame h;
    gm_tj40jkhqcn1c9 l7; /* c */
    gm_tq7l3f0hgmam0 l13; /* d */
    gm_ti1pf1a08scv7 l17; /* own */
    gm_t72botj6mlufl l21; /* x */
    gm_t72botj6mlufl l26; /* x */
    gm_trqfvmjtt4sij l29; /* imports */
    gm_t72botj6mlufl l38; /* s */
    gm_trqfvmjtt4sij l39; /* functions */
    gm_tj40jkhqcn1c9 l42; /* c */
    gm_trqfvmjtt4sij l43; /* table */
    uint32_t l44; /* count */
    gm_trqfvmjtt4sij l49; /* data */
    gm_trqfvmjtt4sij l50; /* segments */
    gm_trqfvmjtt4sij l52; /* data_relocs */
    gm_t72botj6mlufl l56; /* x */
    gm_t72botj6mlufl l60; /* x */
    gm_trqfvmjtt4sij l78; /* bodies */
    gm_trqfvmjtt4sij l79; /* code_relocs */
    gm_tj40jkhqcn1c9 l82; /* c */
    gm_trqfvmjtt4sij l93; /* types */
    gm_trqfvmjtt4sij l101; /* out */
    gm_trqfvmjtt4sij l103; /* all */
    gm_tiut22mttpf1c l107; /* s */
    gm_trqfvmjtt4sij l108; /* linking */
    gm_trqfvmjtt4sij l109; /* info */
    gm_trqfvmjtt4sij l110; /* symbols */
    gm_tiut22mttpf1c l114; /* s */
    gm_trqfvmjtt4sij l115; /* relocs */
    gm_trqfvmjtt4sij l121; /* features */
    gm_tfeab279c16rr l122; /* <tmp> */
    gm_t9bmh80edou9c l123; /* <tmp> */
    gm_trqfvmjtt4sij l127; /* list_ */
    gm_trqfvmjtt4sij ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqq1pakvg2gk(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint8_t gm_f_all_zero_e2qss3q(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jagk2mc(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_nq8oe6l(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_apivkkf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_apivkkf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_0gnu61f(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ve3qs5b(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_8p8idoc(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_6(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a5ho6po(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a5ho6po_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kdqidfm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kdqidfm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_m1knqqk(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_68i4e4c(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_68i4e4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) void gm_f_hash_map_rs5nlfs(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_rs5nlfs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_insist_vokri9m(uint8_t a0);
__attribute__((aligned(4))) void gm_f_introsort_hbcft6j(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) uint8_t gm_f_is_function_8o841uo(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_peq770b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_peq770b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mgiuutp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mgiuutp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_074448v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_074448v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_custom_hsmv0g5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_custom_hsmv0g5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_import_atksv3p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_name_c2mhhe4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_name_c2mhhe4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_relocs_1bb5t2o(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_relocs_1bb5t2o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_sleb_cc3h4cj(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_sleb_cc3h4cj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, int64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_uleb_c25dts7(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_uleb_c25dts7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_wasm_section_6p32c46(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_wasm_section_6p32c46_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_uj44d0h(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_uj44d0h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_sort_by_fe1djlv(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) uint32_t gm_f_symbol__cf6ggak(void *env, gm_node *cx, gm_node *inst, uint8_t a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) uint32_t gm_f_type_index_be23epu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint32_t gm_f_type_index_be23epu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint8_t gm_f_wasm_code_bc5fj3i(uint8_t a0);
__attribute__((aligned(4))) void gm_f_write_wasm_g16q14f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_write_wasm_g16q14f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
extern const gm_c397a852g56_t gm_c397a852g56[1] __attribute__((aligned(8)));
extern const gm_cl074tnvacc_t gm_cl074tnvacc[1] __attribute__((aligned(8)));
extern const gm_k57t2irdkrj_t gm_k57t2irdkrj[1] __attribute__((aligned(8)));
extern const gm_k8fruav5okp_t gm_k8fruav5okp[1] __attribute__((aligned(8)));
extern const gm_klqsv7u6rqp_t gm_klqsv7u6rqp[1] __attribute__((aligned(8)));
extern const gm_kr6bh0vc4ij_t gm_kr6bh0vc4ij[1] __attribute__((aligned(8)));
extern const uint8_t gm_s01q8kiui0q78[8];
extern const uint8_t gm_s205esok2u8pk[4];
extern const uint8_t gm_s2c267emk2nni[6];
extern const uint8_t gm_s2dn5a279gd3e[16];
extern const uint8_t gm_s32qjl85ij016[9];
extern const uint8_t gm_s3m5ql5voef28[6];
extern const uint8_t gm_s80bjhkp33t2a[5];
extern const uint8_t gm_s8qfjbcmma6kj[11];
extern const uint8_t gm_scca34uh5mv1c[16];
extern const uint8_t gm_scse5dtccd9vf[51];
extern const uint8_t gm_sd41m8r3ekflv[20];
extern const uint8_t gm_sfm6l8cjfpngl[16];
extern const uint8_t gm_sg48jlrfb2sv7[42];
extern const uint8_t gm_sghhr4l4ghq7g[11];
extern const uint8_t gm_sgmep2sbh4p96[9];
extern const uint8_t gm_sjog510n2ftg8[6];
extern const uint8_t gm_skdlh41j251c6[8];
extern const uint8_t gm_slhtvs1n3f2vk[26];
extern const uint8_t gm_snqrph78256p1[8];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcigoiei37ooh3[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcrgc9bkquf6nr[];
extern const gm_tmpl gm_tpl398tmjigf269;
extern const gm_tmpl gm_tpl9pelssvuodft;
extern const gm_tmpl gm_tple75bobdc6q0g;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline bool gm_eqq1pakvg2gk(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jagk2mc(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jagk2mc F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_nq8oe6l(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_nq8oe6l F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_apivkkf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_entry_apivkkf F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint32_t gm_l2; /* default */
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
    uint64_t t7 = gm_f_key_hash_odgtuo9(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_0gnu61f(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_68i4e4c((void *)NULL, cx, NULL, t28);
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
        uint32_t t64 = gm_l2;
        gm_tommf4j9upomc t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_tommf4j9upomc, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_apivkkf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_entry_apivkkf F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint32_t gm_l2; /* default */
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
    uint64_t t7 = gm_f_key_hash_odgtuo9(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_0gnu61f(t8, t9, t10);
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
        gm_b0_1 t29 = gm_f_grow_68i4e4c_sso7d0d((void *)NULL, cx, NULL, t28);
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
        uint32_t t64 = gm_l2;
        gm_tommf4j9upomc t65;
        GM_ST(uint32_t, (uint8_t *)&t65 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(uint32_t, ((uint8_t *)&t65 + 16), t64);
        GM_ST(gm_tommf4j9upomc, ((uint8_t *)t62), t65);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_0gnu61f(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_0gnu61f F;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ve3qs5b(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_ve3qs5b F;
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
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_0gnu61f(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_8p8idoc(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_8p8idoc F;
    void * gm_l0; /* x */
    void * gm_l1; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 51u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    void * t4 = gm_l1;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 8));
    uint8_t t6 = (t3 < t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_6(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_6 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a5ho6po(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_a5ho6po F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjog510n2ftg8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl398tmjigf269), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a5ho6po_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_a5ho6po F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjog510n2ftg8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl398tmjigf269), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ahgk48j F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3m5ql5voef28));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tple75bobdc6q0g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ahgk48j F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3m5ql5voef28));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tple75bobdc6q0g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kdqidfm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kdqidfm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgmep2sbh4p96));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9pelssvuodft), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kdqidfm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kdqidfm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgmep2sbh4p96));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9pelssvuodft), t3);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_m1knqqk(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_m1knqqk F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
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
    gm_tf5srh4mp4b3i t4 = gm_f_find_ve3qs5b(t2, t3);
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
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 24) + 16));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_68i4e4c(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_68i4e4c F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_6));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_68i4e4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_68i4e4c F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)24ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_6));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_hash_map_rs5nlfs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_rs5nlfs F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_jagk2mc();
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
inline __attribute__((aligned(4))) void gm_f_list_peq770b(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_peq770b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_nq8oe6l();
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
inline __attribute__((aligned(4))) void gm_f_list_peq770b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_peq770b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_nq8oe6l();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mgiuutp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_mgiuutp F;
    void * gm_l0; /* l */
    gm_t7cpju6gsoq8i gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_nq8oe6l();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_uj44d0h((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mgiuutp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_mgiuutp F;
    void * gm_l0; /* l */
    gm_t7cpju6gsoq8i gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_nq8oe6l();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_uj44d0h_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_074448v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_put_074448v F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 93u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_apivkkf((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_074448v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_put_074448v F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint32_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 93u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    uint32_t t4 = gm_l2;
    gm_f_entry_apivkkf_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_import_atksv3p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1) {
    struct gm_fr_put_import_atksv3p F;
    gm_b16_8 gm_l0; /* name */
    uint8_t gm_l1; /* kind */
    GM_STACK_CHECK(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_write_wasm_g16q14f *)((&F.h)->up))->l29);
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s205esok2u8pk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b0_1 t4 = gm_f_put_name_c2mhhe4((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = (void *)((uint8_t *)&((struct gm_fr_write_wasm_g16q14f *)((&F.h)->up))->l29);
    gm_b16_8 t6 = gm_l0;
    gm_b0_1 t7 = gm_f_put_name_c2mhhe4((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = (void *)((uint8_t *)&((struct gm_fr_write_wasm_g16q14f *)((&F.h)->up))->l29);
    uint8_t t9 = gm_l1;
    gm_b0_1 t10 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_name_c2mhhe4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_put_name_c2mhhe4 F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* s */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t4 = (uint64_t)t3;
    gm_b0_1 t5 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    gm_b16_8 t7 = gm_l1;
    gm_b0_1 t8 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_name_c2mhhe4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_put_name_c2mhhe4 F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* s */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t4 = (uint64_t)t3;
    gm_b0_1 t5 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    gm_b16_8 t7 = gm_l1;
    gm_b0_1 t8 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_wasm_section_6p32c46(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_put_wasm_section_6p32c46 F;
    void * gm_l0; /* out */
    uint8_t gm_l1; /* id */
    gm_b16_8 gm_l2; /* body */
    GM_STACK_CHECK(&F, 82u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    gm_b0_1 t4 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t7 = (uint64_t)t6;
    gm_b0_1 t8 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = gm_l0;
    gm_b16_8 t10 = gm_l2;
    gm_b0_1 t11 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_wasm_section_6p32c46_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_put_wasm_section_6p32c46 F;
    void * gm_l0; /* out */
    uint8_t gm_l1; /* id */
    gm_b16_8 gm_l2; /* body */
    GM_STACK_CHECK(&F, 82u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    gm_b0_1 t4 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t7 = (uint64_t)t6;
    gm_b0_1 t8 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = gm_l0;
    gm_b16_8 t10 = gm_l2;
    gm_b0_1 t11 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_uj44d0h(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_uj44d0h F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_uj44d0h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_uj44d0h F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_d1qo8mf F;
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
    gm_b16_8 t15 = gm_f_empty_slice_ijtp9lo();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t13, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_d1qo8mf F;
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
    gm_b16_8 t15 = gm_f_empty_slice_ijtp9lo();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_3cp9o8d_sso7d0d((void *)NULL, cx, NULL, t13, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_sort_by_fe1djlv(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_fe1djlv F;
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
    gm_f_introsort_hbcft6j(t2, t3);
    if (gm_unw.kind) {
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
extern __attribute__((aligned(4))) uint8_t gm_f_fn_8p8idoc(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_custom_hsmv0g5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_put_custom_hsmv0g5 F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* body */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t2;
    gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t2;
    void * t3 = (void *)((uint8_t *)&F.l3);
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t r6; bool o7 = __builtin_add_overflow(t4, t5, &r6);
    if (o7) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 63, 17);
    uint64_t t8 = r6;
    uint64_t r9; bool o10 = __builtin_add_overflow(t8, ((uint64_t)4ULL), &r9);
    if (o10) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 63, 17);
    uint64_t t11 = r9;
    gm_b0_1 t12 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t3, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t13 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t14 = gm_l1;
    gm_b0_1 t15 = gm_f_put_name_c2mhhe4((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t16 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t17 = gm_l2;
    gm_b0_1 t18 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
    gm_b0_1 t22 = gm_f_put_wasm_section_6p32c46((void *)NULL, cx, NULL, t19, ((uint8_t)0ULL), t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_custom_hsmv0g5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_put_custom_hsmv0g5 F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* body */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t2;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t2;
    void * t3 = (void *)((uint8_t *)&F.l3);
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t r6; bool o7 = __builtin_add_overflow(t4, t5, &r6);
    if (o7) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 63, 17);
    uint64_t t8 = r6;
    uint64_t r9; bool o10 = __builtin_add_overflow(t8, ((uint64_t)4ULL), &r9);
    if (o10) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 63, 17);
    uint64_t t11 = r9;
    gm_b0_1 t12 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t3, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t13 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t14 = gm_l1;
    gm_b0_1 t15 = gm_f_put_name_c2mhhe4_sso7d0d((void *)NULL, cx, NULL, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t16 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t17 = gm_l2;
    gm_b0_1 t18 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l0;
    gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
    gm_b0_1 t22 = gm_f_put_wasm_section_6p32c46_sso7d0d((void *)NULL, cx, NULL, t19, ((uint8_t)0ULL), t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_put_import_atksv3p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_put_name_c2mhhe4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_put_name_c2mhhe4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_relocs_1bb5t2o(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_b16_8 a3) {
    struct gm_fr_put_relocs_1bb5t2o F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l2; /* section */
    gm_b16_8 gm_l3; /* relocs */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t7cpju6gsoq8i gm_l7; /* r */
    GM_STACK_CHECK(&F, 398u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_trqfvmjtt4sij t9;
    gm_f_list_uvfu1k1((void *)&t9, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l4 = t9;
    void * t10 = (void *)((uint8_t *)&F.l4);
    uint64_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t13 = (void *)((uint8_t *)&F.l4);
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t15 = (uint64_t)t14;
    gm_b0_1 t16 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t13, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t17 = gm_l3;
    gm_l5 = t17;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l6;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t23 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&gm_l7), (((uint8_t *)t21) + (uintptr_t)t23 * 32), 32);
                        void * t24 = (void *)((uint8_t *)&F.l4);
                        uint8_t t25 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                        gm_b0_1 t26 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t24, t25);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t27 = (void *)((uint8_t *)&F.l4);
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t29 = (uint64_t)t28;
                        gm_b0_1 t30 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t27, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t31 = (void *)((uint8_t *)&F.l4);
                        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 16));
                        uint64_t t33 = (uint64_t)t32;
                        gm_b0_1 t34 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t31, t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t35 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                        gm_t2abnvcnt53ot t36;
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)4ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 1), ((uint8_t)5ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 2), ((uint8_t)8ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 3), ((uint8_t)9ULL));
                        uint8_t t37 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t36) + 0, ((uint8_t *)&t35))) t37 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t36) + 1, ((uint8_t *)&t35))) t37 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t36) + 2, ((uint8_t *)&t35))) t37 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t36) + 3, ((uint8_t *)&t35))) t37 = 1;
                        uint8_t t38 = (uint8_t)(t37);
                        if (t38) {
                            void * t39 = (void *)((uint8_t *)&F.l4);
                            int64_t t40 = GM_LD(int64_t, (((uint8_t *)&gm_l7) + 24));
                            gm_b0_1 t41 = gm_f_put_sleb_cc3h4cj((void *)NULL, cx, NULL, t39, t40);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 75, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t42 = gm_l6;
            uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t43;
        }
    }
gm_lb1:;
    void * t44 = gm_l0;
    gm_b16_8 t45 = gm_l1;
    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
    gm_b0_1 t48 = gm_f_put_custom_hsmv0g5((void *)NULL, cx, NULL, t44, t45, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_relocs_1bb5t2o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_b16_8 a3) {
    struct gm_fr_put_relocs_1bb5t2o F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l2; /* section */
    gm_b16_8 gm_l3; /* relocs */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t7cpju6gsoq8i gm_l7; /* r */
    GM_STACK_CHECK(&F, 398u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_trqfvmjtt4sij t9;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l4 = t9;
    void * t10 = (void *)((uint8_t *)&F.l4);
    uint64_t t11 = gm_l2;
    gm_b0_1 t12 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t13 = (void *)((uint8_t *)&F.l4);
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t15 = (uint64_t)t14;
    gm_b0_1 t16 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t13, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t17 = gm_l3;
    gm_l5 = t17;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l6;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t23 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&gm_l7), (((uint8_t *)t21) + (uintptr_t)t23 * 32), 32);
                        void * t24 = (void *)((uint8_t *)&F.l4);
                        uint8_t t25 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                        gm_b0_1 t26 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t24, t25);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t27 = (void *)((uint8_t *)&F.l4);
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t29 = (uint64_t)t28;
                        gm_b0_1 t30 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t27, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t31 = (void *)((uint8_t *)&F.l4);
                        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 16));
                        uint64_t t33 = (uint64_t)t32;
                        gm_b0_1 t34 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t31, t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t35 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                        gm_t2abnvcnt53ot t36;
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)4ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 1), ((uint8_t)5ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 2), ((uint8_t)8ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 3), ((uint8_t)9ULL));
                        uint8_t t37 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t36) + 0, ((uint8_t *)&t35))) t37 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t36) + 1, ((uint8_t *)&t35))) t37 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t36) + 2, ((uint8_t *)&t35))) t37 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t36) + 3, ((uint8_t *)&t35))) t37 = 1;
                        uint8_t t38 = (uint8_t)(t37);
                        if (t38) {
                            void * t39 = (void *)((uint8_t *)&F.l4);
                            int64_t t40 = GM_LD(int64_t, (((uint8_t *)&gm_l7) + 24));
                            gm_b0_1 t41 = gm_f_put_sleb_cc3h4cj_sso7d0d((void *)NULL, cx, NULL, t39, t40);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 75, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t42 = gm_l6;
            uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t43;
        }
    }
gm_lb1:;
    void * t44 = gm_l0;
    gm_b16_8 t45 = gm_l1;
    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
    gm_b0_1 t48 = gm_f_put_custom_hsmv0g5_sso7d0d((void *)NULL, cx, NULL, t44, t45, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_put_wasm_section_6p32c46(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_put_wasm_section_6p32c46_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint32_t gm_f_symbol__cf6ggak(void *env, gm_node *cx, gm_node *inst, uint8_t a0, uint64_t a1) {
    struct gm_fr_symbol__cf6ggak F;
    uint8_t gm_l0; /* kind */
    uint64_t gm_l1; /* flags */
    GM_STACK_CHECK(&F, 58u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_write_wasm_g16q14f *)((&F.h)->up))->l43);
    uint8_t t3 = gm_l0;
    gm_b0_1 t4 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = (void *)((uint8_t *)&((struct gm_fr_write_wasm_g16q14f *)((&F.h)->up))->l43);
    uint64_t t6 = gm_l1;
    gm_b0_1 t7 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_write_wasm_g16q14f *)((&F.h)->up))->l44));
    uint32_t r9; bool o10 = __builtin_add_overflow(t8, ((uint32_t)1ULL), &r9);
    if (o10) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 142, 9);
    uint32_t t11 = r9;
    GM_ST(uint32_t, ((uint8_t *)&((struct gm_fr_write_wasm_g16q14f *)((&F.h)->up))->l44), t11);
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_write_wasm_g16q14f *)((&F.h)->up))->l44));
    uint32_t x15 = t12;
    uint32_t r13 = (uint32_t)(x15 - ((uint32_t)1ULL)); bool o14 = r13 > x15;
    if (o14) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 143, 9);
    uint32_t t16 = r13;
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
__attribute__((aligned(4))) void gm_f_write_wasm_g16q14f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_write_wasm_g16q14f F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* code */
    gm_b16_8 gm_l2; /* debug */
    uint64_t gm_l3; /* n */
    gm_b16_8 gm_l4; /* used */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_tahqcvmvbjbl2 gm_l10; /* x */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_t7gmo6pqctshj gm_l16; /* r */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* k */
    gm_b16_8 gm_l22; /* of */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* k */
    gm_b16_8 gm_l27; /* func */
    uint32_t gm_l28; /* funcs */
    uint64_t gm_l30; /* import_count */
    gm_closure gm_l31; /* put_import */
    gm_t5liq177ejcou gm_l32; /* <temporary array> */
    gm_tbj0k88pk6eio gm_l33; /* <temporary array> */
    gm_t5liq177ejcou gm_l34; /* <temporary array> */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* k */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    gm_b16_8 gm_l45; /* number */
    gm_closure gm_l46; /* symbol_ */
    uint32_t gm_l47; /* sp */
    uint32_t gm_l48; /* second_ */
    uint32_t gm_l51; /* segment_count */
    uint64_t gm_l53; /* pieces */
    gm_b16_8 gm_l54; /* <tmp> */
    uint64_t gm_l55; /* <tmp> */
    gm_b16_8 gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    uint64_t gm_l59; /* k */
    uint64_t gm_l61; /* flags */
    uint32_t gm_l62; /* at */
    void * gm_l63; /* d */
    uint64_t gm_l64; /* size */
    gm_b16_8 gm_l65; /* name */
    uint8_t gm_l66; /* zero */
    gm_tpvg3mjn3dp06 gm_l67; /* <temporary array> */
    uint64_t gm_l68; /* from */
    uint64_t gm_l69; /* <tmp> */
    uint64_t gm_l70; /* <tmp> */
    gm_b16_8 gm_l71; /* <tmp> */
    uint64_t gm_l72; /* <tmp> */
    gm_t7gmo6pqctshj gm_l73; /* r */
    uint8_t gm_l74; /* is_fn */
    uint64_t gm_l75; /* <tmp> */
    uint64_t gm_l76; /* <tmp> */
    uint64_t gm_l77; /* k */
    gm_b16_8 gm_l80; /* <tmp> */
    uint64_t gm_l81; /* <tmp> */
    uint64_t gm_l83; /* from */
    gm_b16_8 gm_l84; /* <tmp> */
    uint64_t gm_l85; /* <tmp> */
    gm_tahqcvmvbjbl2 gm_l86; /* x */
    uint8_t gm_l87; /* kind */
    uint32_t gm_l88; /* index */
    uint32_t gm_l89; /* debug_symbols */
    uint64_t gm_l90; /* <tmp> */
    uint64_t gm_l91; /* <tmp> */
    uint64_t gm_l92; /* k */
    gm_b16_8 gm_l94; /* <tmp> */
    uint64_t gm_l95; /* <tmp> */
    gm_b16_8 gm_l96; /* t */
    uint64_t gm_l97; /* params */
    uint64_t gm_l98; /* <tmp> */
    uint64_t gm_l99; /* <tmp> */
    uint64_t gm_l100; /* k */
    gm_t2doi72kmmlil gm_l102; /* <temporary array> */
    gm_to0h0s1jvvfsp gm_l104; /* <temporary array> */
    gm_b16_8 gm_l105; /* <tmp> */
    uint64_t gm_l106; /* <tmp> */
    gm_b16_8 gm_l111; /* <tmp> */
    uint64_t gm_l112; /* <tmp> */
    uint64_t gm_l113; /* k */
    gm_b16_8 gm_l116; /* <tmp> */
    uint64_t gm_l117; /* <tmp> */
    gm_tmmfvjso9i1fl gm_l118; /* r */
    uint8_t gm_l119; /* kind */
    uint32_t gm_l120; /* index */
    gm_b16_8 gm_l124; /* <tmp> */
    uint64_t gm_l125; /* <tmp> */
    gm_b16_8 gm_l126; /* f */
    gm_b16_8 gm_l128; /* <tmp> */
    uint64_t gm_l129; /* <tmp> */
    gm_b16_8 gm_l130; /* f */
    GM_STACK_CHECK(&F, 9425u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_thleed0bd45mn gm_l131;
    gm_thleed0bd45mn gm_l132;
    uint32_t gm_l133;
    uint32_t gm_l134;
    gm_t9805qtonbsag gm_l135;
    gm_thleed0bd45mn gm_l136;
    uint8_t gm_l137;
    uint8_t gm_l138;
    uint8_t gm_l139;
    gm_thleed0bd45mn gm_l140;
    uint64_t gm_l141;
    uint8_t gm_l142;
    uint8_t gm_l143;
    gm_b16_8 gm_l144;
    gm_b16_8 gm_l145;
    uint8_t gm_l146;
    uint8_t gm_l147;
    gm_ttovhfee8mf28 gm_l148;
    uint32_t gm_l149;
    gm_ttovhfee8mf28 gm_l150;
    uint64_t gm_l151;
    gm_td04ogqgmu5tk gm_l152;
    gm_ttovhfee8mf28 gm_l153;
    uint8_t gm_l154;
    gm_ttovhfee8mf28 gm_l155;
    {
        void * t135 = gm_l0;
        uint64_t t136 = GM_LD(uint64_t, ((((uint8_t *)t135) + 16) + 8));
        gm_l3 = t136;
        uint64_t t137 = gm_l3;
        gm_b16_8 t138 = gm_f_make_fill_6j075c3((void *)NULL, cx, NULL, t137, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8fruav5okp)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t138;
        gm_b16_8 t139 = gm_l1;
        gm_l5 = t139;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t141 = gm_l6;
                uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t143 = (t141 < t142);
                if (!t143) {
                    goto gm_lb1;
                }
                {
                    void * t144 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t146 = gm_l6;
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t144) + (uintptr_t)t146 * 424), 424);
                            gm_b16_8 t147 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 48));
                            gm_l8 = t147;
                            gm_l9 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t149 = gm_l9;
                                    uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint8_t t151 = (t149 < t150);
                                    if (!t151) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t152 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                        uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint64_t t154 = gm_l9;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l10), (((uint8_t *)t152) + (uintptr_t)t154 * 24), 24);
                                                gm_t9qkh0rsooc8d t155 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l10) + 4));
                                                gm_t9qkh0rsooc8d t156;
                                                GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)18ULL));
                                                gm_t9qkh0rsooc8d t157;
                                                GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)19ULL));
                                                gm_t0am46iohlpol t158;
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t158 + 0), t156);
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t158 + 1), t157);
                                                uint8_t t159 = 0;
                                                if (gm_eqq1pakvg2gk(((uint8_t *)&t158) + 0, ((uint8_t *)&t155))) t159 = 1;
                                                if (gm_eqq1pakvg2gk(((uint8_t *)&t158) + 1, ((uint8_t *)&t155))) t159 = 1;
                                                uint8_t t160 = (uint8_t)(!t159);
                                                if (t160) {
                                                    void * t161 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                    uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                    uint32_t t163 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 8));
                                                    if ((uintptr_t)t163 >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)t163, t162, gm_srcigoiei37ooh3, 94, 84);
                                                    GM_ST(uint8_t, (((uint8_t *)t161) + (uintptr_t)t163 * 1), ((uint8_t)1));
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 94, 21);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t164 = gm_l9;
                                    uint64_t t165 = (uint64_t)((uint64_t)t164 + (uint64_t)((uint64_t)1ULL));
                                    gm_l9 = t165;
                                }
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 94, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t166 = gm_l6;
                uint64_t t167 = (uint64_t)((uint64_t)t166 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t167;
            }
        }
gm_lb1:;
    }
    {
        void * t168 = gm_l0;
        gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)t168) + 56));
        gm_l11 = t169;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t171 = gm_l12;
                uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t173 = (t171 < t172);
                if (!t173) {
                    goto gm_lb11;
                }
                {
                    void * t174 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t176 = gm_l12;
                    {
                        {
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)t174) + (uintptr_t)t176 * 112), 112);
                            gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 72));
                            gm_l14 = t177;
                            gm_l15 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t179 = gm_l15;
                                    uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint8_t t181 = (t179 < t180);
                                    if (!t181) {
                                        goto gm_lb16;
                                    }
                                    {
                                        void * t182 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t184 = gm_l15;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l16), (((uint8_t *)t182) + (uintptr_t)t184 * 24), 24);
                                                void * t185 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                uint32_t t187 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 8));
                                                if ((uintptr_t)t187 >= (uintptr_t)(t186)) gm_trap_index((uintptr_t)t187, t186, gm_srcigoiei37ooh3, 95, 43);
                                                GM_ST(uint8_t, (((uint8_t *)t185) + (uintptr_t)t187 * 1), ((uint8_t)1));
                                                goto gm_lb19;
                                            }
gm_lb20:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 95, 23);
                                        }
gm_lb19:;
                                    }
gm_lb18:;
                                    uint64_t t188 = gm_l15;
                                    uint64_t t189 = (uint64_t)((uint64_t)t188 + (uint64_t)((uint64_t)1ULL));
                                    gm_l15 = t189;
                                }
                            }
gm_lb16:;
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 95, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t190 = gm_l12;
                uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t191;
            }
        }
gm_lb11:;
        gm_ti1pf1a08scv7 t192;
        gm_f_hash_map_rs5nlfs((void *)&t192, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t192;
        void * t193 = gm_l0;
        gm_b16_8 t194 = GM_LD(gm_b16_8, (((uint8_t *)t193) + 16));
        gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&t194));
        gm_l18 = t195;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t197 = gm_l19;
                uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint8_t t199 = (t197 < t198);
                if (!t199) {
                    goto gm_lb21;
                }
                {
                    {
                        uint64_t t200 = gm_l19;
                        void * t201 = GM_LD(void *, ((uint8_t *)&gm_l18));
                        uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                        uint64_t t203 = gm_l19;
                        gm_t72botj6mlufl t204 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t201) + (uintptr_t)t203 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l131 + 0), t200);
                        GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l131 + 8), t204);
                    }
                    {
                        {
                            uint64_t t205 = GM_LD(uint64_t, ((uint8_t *)&gm_l131));
                            gm_l20 = t205;
                            memmove(((uint8_t *)&F.l21), (((uint8_t *)&gm_l131) + 8), 56);
                            {
                                {
                                    gm_tmn7n0n9raou5 t206 = GM_LD(gm_tmn7n0n9raou5, (((uint8_t *)&F.l21) + 16));
                                    uint8_t t207 = GM_LD(uint8_t, (((uint8_t *)&t206) + 0));
                                    uint8_t t208 = (uint8_t)(!(t207 == ((uint8_t)2ULL)));
                                    if (!t208) {
                                        goto gm_lb27;
                                    }
                                    uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&F.l21) + 24));
                                    if (!t209) {
                                        goto gm_lb27;
                                    }
                                    void * t210 = (void *)((uint8_t *)&F.l17);
                                    gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                                    uint64_t t212 = gm_l20;
                                    gm_tmn7n0n9raou5 t213;
                                    GM_ST(uint8_t, (uint8_t *)&t213 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t213 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t213 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t213 + 0), ((uint8_t)2ULL));
                                    if (!((uint64_t)(t212) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcigoiei37ooh3, 98, 99);
                                    uint32_t t214 = (uint32_t)t212;
                                    gm_b0_1 t215 = gm_f_put_074448v((void *)NULL, cx, NULL, t210, t211, t214);
                                    if (gm_unw.kind) {
                                        goto gm_ll196;
                                    }
                                    goto gm_lb26;
                                }
gm_lb27:;
                            }
gm_lb26:;
                            goto gm_lb24;
                        }
gm_lb25:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 98, 5);
                    }
gm_lb24:;
                }
gm_lb23:;
                uint64_t t216 = gm_l19;
                uint64_t t217 = (uint64_t)((uint64_t)t216 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t217;
            }
        }
        goto gm_ls218;
gm_ll196:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb21; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        }
        goto gm_lad;
gm_ls218:;
gm_lb21:;
    }
    {
        uint64_t t219 = gm_l3;
        gm_b16_8 t220 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t219, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kr6bh0vc4ij)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t220;
        void * t221 = gm_l0;
        gm_b16_8 t222 = GM_LD(gm_b16_8, (((uint8_t *)t221) + 16));
        gm_b16_8 t223 = GM_LD(gm_b16_8, ((uint8_t *)&t222));
        gm_l23 = t223;
        gm_l24 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t225 = gm_l24;
                uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                uint8_t t227 = (t225 < t226);
                if (!t227) {
                    goto gm_lb28;
                }
                {
                    {
                        uint64_t t228 = gm_l24;
                        void * t229 = GM_LD(void *, ((uint8_t *)&gm_l23));
                        uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                        uint64_t t231 = gm_l24;
                        gm_t72botj6mlufl t232 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t229) + (uintptr_t)t231 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l132 + 0), t228);
                        GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l132 + 8), t232);
                    }
                    {
                        {
                            uint64_t t233 = GM_LD(uint64_t, ((uint8_t *)&gm_l132));
                            gm_l25 = t233;
                            memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l132) + 8), 56);
                            void * t234 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t236 = gm_l25;
                            if ((uintptr_t)t236 >= (uintptr_t)(t235)) gm_trap_index((uintptr_t)t236, t235, gm_srcigoiei37ooh3, 101, 9);
                            gm_tmn7n0n9raou5 t237 = GM_LD(gm_tmn7n0n9raou5, (((uint8_t *)&F.l26) + 16));
                            uint8_t t238 = GM_LD(uint8_t, (((uint8_t *)&t237) + 0));
                            uint8_t t239 = (uint8_t)((t238 == ((uint8_t)2ULL)));
                            gm_tmn7n0n9raou5 t240;
                            GM_ST(uint8_t, (uint8_t *)&t240 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t240 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t240 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t240 + 0), ((uint8_t)2ULL));
                            if (t239) {
                                void * t241 = (void *)((uint8_t *)&F.l17);
                                gm_b16_8 t242 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                gm_t9805qtonbsag t243 = gm_f_get_m1knqqk(t241, t242);
                                gm_l135 = t243;
                                uint8_t t244 = (uint8_t)((((uint8_t *)&gm_l135))[4] != 0);
                                if (t244) {
                                    uint32_t t245 = GM_LD(uint32_t, ((uint8_t *)&gm_l135));
                                    gm_l134 = t245;
                                } else {
                                    uint64_t t246 = gm_l25;
                                    if (!((uint64_t)(t246) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcigoiei37ooh3, 101, 60);
                                    uint32_t t247 = (uint32_t)t246;
                                    gm_l134 = t247;
                                }
                                uint32_t t248 = gm_l134;
                                gm_l133 = t248;
                            } else {
                                uint64_t t249 = gm_l25;
                                if (!((uint64_t)(t249) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcigoiei37ooh3, 101, 75);
                                uint32_t t250 = (uint32_t)t249;
                                gm_l133 = t250;
                            }
                            uint32_t t251 = gm_l133;
                            GM_ST(uint32_t, (((uint8_t *)t234) + (uintptr_t)t236 * 4), t251);
                            void * t252 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t254 = gm_l25;
                            if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srcigoiei37ooh3, 102, 12);
                            uint32_t t255 = GM_LD(uint32_t, (((uint8_t *)t252) + (uintptr_t)t254 * 4));
                            uint64_t t256 = gm_l25;
                            if (!((uint64_t)(t256) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcigoiei37ooh3, 102, 25);
                            uint32_t t257 = (uint32_t)t256;
                            uint8_t t258 = (!(t255 == t257));
                            if (t258) {
                                void * t259 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t261 = gm_l25;
                                if ((uintptr_t)t261 >= (uintptr_t)(t260)) gm_trap_index((uintptr_t)t261, t260, gm_srcigoiei37ooh3, 102, 37);
                                GM_ST(uint8_t, (((uint8_t *)t259) + (uintptr_t)t261 * 1), ((uint8_t)0));
                            }
                            goto gm_lb31;
                        }
gm_lb32:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 100, 5);
                    }
gm_lb31:;
                }
gm_lb30:;
                uint64_t t262 = gm_l24;
                uint64_t t263 = (uint64_t)((uint64_t)t262 + (uint64_t)((uint64_t)1ULL));
                gm_l24 = t263;
            }
        }
gm_lb28:;
    }
    {
        uint64_t t264 = gm_l3;
        gm_b16_8 t265 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t264, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k57t2irdkrj)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l27 = t265;
        gm_l28 = ((uint32_t)0ULL);
        gm_trqfvmjtt4sij t266;
        gm_f_list_uvfu1k1((void *)&t266, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l29 = t266;
        gm_l30 = ((uint64_t)3ULL);
        gm_closure t267 = ((gm_closure){(void *)gm_f_put_import_atksv3p, (void *)&F.h, cx});
        gm_l31 = t267;
        gm_closure t268 = gm_l31;
        gm_b16_8 t269;
        GM_ST(void *, (uint8_t *)&t269, (void *)(gm_s2dn5a279gd3e));
        GM_ST(uintptr_t, (uint8_t *)&t269 + 8, (uintptr_t)(15));
        gm_closure t270 = t268;
        gm_node *ccx271 = t270.cx;
        gm_node cn272; { gm_node *f = gm_find(cx, 587034433); if (f) { cn272 = *f; cn272.next = ccx271; ccx271 = &cn272; } }
        void * t273 = t270.code;
        gm_b0_1 t274;
        if (GM_PTR_TAGGED(t273)) {
            ((void (*)(gm_b16_8, uint8_t))GM_PTR_UNTAG(t273))(t269, ((uint8_t)2ULL));
        } else {
            t274 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8, uint8_t))t273)(t270.env, ccx271, NULL, t269, ((uint8_t)2ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t275 = (void *)((uint8_t *)&F.l29);
        gm_t5liq177ejcou t276;
        GM_ST(uint8_t, ((uint8_t *)&t276 + 0), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t276 + 1), ((uint8_t)0ULL));
        gm_l32 = t276;
        void * t277 = (void *)((uint8_t *)&gm_l32);
        uint64_t t278 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t279;
        GM_ST(void *, (uint8_t *)&t279, (void *)(((uint8_t *)t277 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t279 + 8, (uintptr_t)(t278));
        gm_b0_1 t280 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t275, t279);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t281 = gm_l31;
        gm_b16_8 t282;
        GM_ST(void *, (uint8_t *)&t282, (void *)(gm_slhtvs1n3f2vk));
        GM_ST(uintptr_t, (uint8_t *)&t282 + 8, (uintptr_t)(25));
        gm_closure t283 = t281;
        gm_node *ccx284 = t283.cx;
        gm_node cn285; { gm_node *f = gm_find(cx, 587034433); if (f) { cn285 = *f; cn285.next = ccx284; ccx284 = &cn285; } }
        void * t286 = t283.code;
        gm_b0_1 t287;
        if (GM_PTR_TAGGED(t286)) {
            ((void (*)(gm_b16_8, uint8_t))GM_PTR_UNTAG(t286))(t282, ((uint8_t)1ULL));
        } else {
            t287 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8, uint8_t))t286)(t283.env, ccx284, NULL, t282, ((uint8_t)1ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t288 = (void *)((uint8_t *)&F.l29);
        gm_tbj0k88pk6eio t289;
        GM_ST(uint8_t, ((uint8_t *)&t289 + 0), ((uint8_t)112ULL));
        GM_ST(uint8_t, ((uint8_t *)&t289 + 1), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t289 + 2), ((uint8_t)0ULL));
        gm_l33 = t289;
        void * t290 = (void *)((uint8_t *)&gm_l33);
        uint64_t t291 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t292;
        GM_ST(void *, (uint8_t *)&t292, (void *)(((uint8_t *)t290 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t292 + 8, (uintptr_t)(t291));
        gm_b0_1 t293 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t288, t292);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t294 = gm_l31;
        gm_b16_8 t295 = GM_LD(gm_b16_8, ((uint8_t *)gm_c397a852g56));
        gm_closure t296 = t294;
        gm_node *ccx297 = t296.cx;
        gm_node cn298; { gm_node *f = gm_find(cx, 587034433); if (f) { cn298 = *f; cn298.next = ccx297; ccx297 = &cn298; } }
        void * t299 = t296.code;
        gm_b0_1 t300;
        if (GM_PTR_TAGGED(t299)) {
            ((void (*)(gm_b16_8, uint8_t))GM_PTR_UNTAG(t299))(t295, ((uint8_t)3ULL));
        } else {
            t300 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8, uint8_t))t299)(t296.env, ccx297, NULL, t295, ((uint8_t)3ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t301 = (void *)((uint8_t *)&F.l29);
        uint8_t t302 = gm_f_wasm_code_bc5fj3i(((uint8_t)105ULL));
        gm_t5liq177ejcou t303;
        GM_ST(uint8_t, ((uint8_t *)&t303 + 0), t302);
        GM_ST(uint8_t, ((uint8_t *)&t303 + 1), ((uint8_t)1ULL));
        gm_l34 = t303;
        void * t304 = (void *)((uint8_t *)&gm_l34);
        uint64_t t305 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t306;
        GM_ST(void *, (uint8_t *)&t306, (void *)(((uint8_t *)t304 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t306 + 8, (uintptr_t)(t305));
        gm_b0_1 t307 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t301, t306);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t308 = gm_l0;
        gm_b16_8 t309 = GM_LD(gm_b16_8, (((uint8_t *)t308) + 16));
        gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&t309));
        gm_l35 = t310;
        gm_l36 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t312 = gm_l36;
                uint64_t t313 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                uint8_t t314 = (t312 < t313);
                if (!t314) {
                    goto gm_lb33;
                }
                {
                    {
                        uint64_t t315 = gm_l36;
                        void * t316 = GM_LD(void *, ((uint8_t *)&gm_l35));
                        uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                        uint64_t t318 = gm_l36;
                        gm_t72botj6mlufl t319 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t316) + (uintptr_t)t318 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l136 + 0), t315);
                        GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l136 + 8), t319);
                    }
                    {
                        {
                            uint64_t t320 = GM_LD(uint64_t, ((uint8_t *)&gm_l136));
                            gm_l37 = t320;
                            memmove(((uint8_t *)&F.l38), (((uint8_t *)&gm_l136) + 8), 56);
                            gm_tmn7n0n9raou5 t321 = GM_LD(gm_tmn7n0n9raou5, (((uint8_t *)&F.l38) + 16));
                            uint8_t t322 = GM_LD(uint8_t, (((uint8_t *)&t321) + 0));
                            uint8_t t323 = (uint8_t)(!(t322 == ((uint8_t)2ULL)));
                            gm_tmn7n0n9raou5 t324;
                            GM_ST(uint8_t, (uint8_t *)&t324 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t324 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t324 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t324 + 0), ((uint8_t)2ULL));
                            if (t323) {
                                gm_l138 = ((uint8_t)1);
                            } else {
                                uint64_t t325 = GM_LD(uint64_t, ((((uint8_t *)&F.l38) + 32) + 8));
                                uint8_t t326 = ((t325 == ((uint64_t)0ULL)));
                                gm_l138 = t326;
                            }
                            uint8_t t327 = gm_l138;
                            if (t327) {
                                gm_l137 = ((uint8_t)1);
                            } else {
                                void * t328 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t329 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t330 = gm_l37;
                                if ((uintptr_t)t330 >= (uintptr_t)(t329)) gm_trap_index((uintptr_t)t330, t329, gm_srcigoiei37ooh3, 121, 59);
                                uint8_t t331 = GM_LD(uint8_t, (((uint8_t *)t328) + (uintptr_t)t330 * 1));
                                uint8_t t332 = (uint8_t)!t331;
                                gm_l137 = t332;
                            }
                            uint8_t t333 = gm_l137;
                            if (t333) {
                                goto gm_lb35;
                            }
                            gm_closure t334 = gm_l31;
                            gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
                            gm_closure t336 = t334;
                            gm_node *ccx337 = t336.cx;
                            gm_node cn338; { gm_node *f = gm_find(cx, 587034433); if (f) { cn338 = *f; cn338.next = ccx337; ccx337 = &cn338; } }
                            void * t339 = t336.code;
                            gm_b0_1 t340;
                            if (GM_PTR_TAGGED(t339)) {
                                ((void (*)(gm_b16_8, uint8_t))GM_PTR_UNTAG(t339))(t335, ((uint8_t)0ULL));
                            } else {
                                t340 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8, uint8_t))t339)(t336.env, ccx337, NULL, t335, ((uint8_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll311;
                            }
                            void * t341 = (void *)((uint8_t *)&F.l29);
                            void * t342 = gm_l0;
                            gm_b16_8 t343 = GM_LD(gm_b16_8, (((uint8_t *)&F.l38) + 32));
                            uint32_t t344 = gm_f_type_index_be23epu((void *)NULL, cx, NULL, t342, t343);
                            if (gm_unw.kind) {
                                goto gm_ll311;
                            }
                            uint64_t t345 = (uint64_t)t344;
                            gm_b0_1 t346 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t341, t345);
                            if (gm_unw.kind) {
                                goto gm_ll311;
                            }
                            uint64_t t347 = gm_l30;
                            uint64_t r348; bool o349 = __builtin_add_overflow(t347, ((uint64_t)1ULL), &r348);
                            if (o349) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 124, 9);
                            uint64_t t350 = r348;
                            gm_l30 = t350;
                            void * t351 = GM_LD(void *, ((uint8_t *)&gm_l27));
                            uint64_t t352 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                            uint64_t t353 = gm_l37;
                            if ((uintptr_t)t353 >= (uintptr_t)(t352)) gm_trap_index((uintptr_t)t353, t352, gm_srcigoiei37ooh3, 125, 9);
                            uint32_t t354 = gm_l28;
                            GM_ST(uint32_t, (((uint8_t *)t351) + (uintptr_t)t353 * 4), t354);
                            uint32_t t355 = gm_l28;
                            uint32_t r356; bool o357 = __builtin_add_overflow(t355, ((uint32_t)1ULL), &r356);
                            if (o357) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 126, 9);
                            uint32_t t358 = r356;
                            gm_l28 = t358;
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 120, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t359 = gm_l36;
                uint64_t t360 = (uint64_t)((uint64_t)t359 + (uint64_t)((uint64_t)1ULL));
                gm_l36 = t360;
            }
        }
        goto gm_ls361;
gm_ll311:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb33; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb35; }
        }
        goto gm_lad;
gm_ls361:;
gm_lb33:;
    }
    {
        gm_trqfvmjtt4sij t362;
        gm_f_list_uvfu1k1((void *)&t362, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l39 = t362;
        void * t363 = (void *)((uint8_t *)&F.l39);
        uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t365 = (uint64_t)t364;
        gm_b0_1 t366 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t363, t365);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t367 = gm_l1;
        gm_l40 = t367;
        gm_l41 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t369 = gm_l41;
                uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                uint8_t t371 = (t369 < t370);
                if (!t371) {
                    goto gm_lb38;
                }
                {
                    void * t372 = GM_LD(void *, ((uint8_t *)&gm_l40));
                    uint64_t t373 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                    uint64_t t374 = gm_l41;
                    {
                        {
                            memmove(((uint8_t *)&F.l42), (((uint8_t *)t372) + (uintptr_t)t374 * 424), 424);
                            void * t375 = GM_LD(void *, ((uint8_t *)&gm_l27));
                            uint64_t t376 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                            uint32_t t377 = GM_LD(uint32_t, ((uint8_t *)&F.l42));
                            if ((uintptr_t)t377 >= (uintptr_t)(t376)) gm_trap_index((uintptr_t)t377, t376, gm_srcigoiei37ooh3, 131, 9);
                            uint32_t t378 = gm_l28;
                            GM_ST(uint32_t, (((uint8_t *)t375) + (uintptr_t)t377 * 4), t378);
                            uint32_t t379 = gm_l28;
                            uint32_t r380; bool o381 = __builtin_add_overflow(t379, ((uint32_t)1ULL), &r380);
                            if (o381) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 132, 9);
                            uint32_t t382 = r380;
                            gm_l28 = t382;
                            void * t383 = (void *)((uint8_t *)&F.l39);
                            void * t384 = gm_l0;
                            void * t385 = gm_l0;
                            void * t386 = GM_LD(void *, (((uint8_t *)t385) + 16));
                            uint64_t t387 = GM_LD(uint64_t, ((((uint8_t *)t385) + 16) + 8));
                            uint32_t t388 = GM_LD(uint32_t, ((uint8_t *)&F.l42));
                            if ((uintptr_t)t388 >= (uintptr_t)(t387)) gm_trap_index((uintptr_t)t388, t387, gm_srcigoiei37ooh3, 133, 47);
                            gm_b16_8 t389 = GM_LD(gm_b16_8, ((((uint8_t *)t386) + (uintptr_t)t388 * 56) + 32));
                            uint32_t t390 = gm_f_type_index_be23epu((void *)NULL, cx, NULL, t384, t389);
                            if (gm_unw.kind) {
                                goto gm_ll368;
                            }
                            uint64_t t391 = (uint64_t)t390;
                            gm_b0_1 t392 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t383, t391);
                            if (gm_unw.kind) {
                                goto gm_ll368;
                            }
                            goto gm_lb41;
                        }
gm_lb42:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 130, 5);
                    }
gm_lb41:;
                }
gm_lb40:;
                uint64_t t393 = gm_l41;
                uint64_t t394 = (uint64_t)((uint64_t)t393 + (uint64_t)((uint64_t)1ULL));
                gm_l41 = t394;
            }
        }
        goto gm_ls395;
gm_ll368:;
        if (gm_unw.frame == &F.h && gm_unw.label == 7) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb38; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb40; }
        }
        goto gm_lad;
gm_ls395:;
gm_lb38:;
        gm_trqfvmjtt4sij t396;
        gm_f_list_uvfu1k1((void *)&t396, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l43 = t396;
        F.l44 = ((uint32_t)0ULL);
        uint64_t t397 = gm_l3;
        gm_b16_8 t398 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t397, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klqsv7u6rqp)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l45 = t398;
        gm_closure t399 = ((gm_closure){(void *)gm_f_symbol__cf6ggak, (void *)&F.h, cx});
        gm_l46 = t399;
        gm_closure t400 = gm_l46;
        gm_closure t401 = t400;
        gm_node *ccx402 = t401.cx;
        gm_node cn403; { gm_node *f = gm_find(cx, 587034433); if (f) { cn403 = *f; cn403.next = ccx402; ccx402 = &cn403; } }
        void * t404 = t401.code;
        uint32_t t405;
        if (GM_PTR_TAGGED(t404)) {
            t405 = ((uint32_t (*)(uint8_t, uint64_t))GM_PTR_UNTAG(t404))(((uint8_t)2ULL), ((uint64_t)16ULL));
        } else {
            t405 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint8_t, uint64_t))t404)(t401.env, ccx402, NULL, ((uint8_t)2ULL), ((uint64_t)16ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l47 = t405;
        void * t406 = (void *)((uint8_t *)&F.l43);
        gm_b0_1 t407 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t406, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_closure t408 = gm_l46;
        gm_closure t409 = t408;
        gm_node *ccx410 = t409.cx;
        gm_node cn411; { gm_node *f = gm_find(cx, 587034433); if (f) { cn411 = *f; cn411.next = ccx410; ccx410 = &cn411; } }
        void * t412 = t409.code;
        uint32_t t413;
        if (GM_PTR_TAGGED(t412)) {
            t413 = ((uint32_t (*)(uint8_t, uint64_t))GM_PTR_UNTAG(t412))(((uint8_t)2ULL), ((uint64_t)2ULL));
        } else {
            t413 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint8_t, uint64_t))t412)(t409.env, ccx410, NULL, ((uint8_t)2ULL), ((uint64_t)2ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l48 = t413;
        void * t414 = (void *)((uint8_t *)&F.l43);
        gm_b0_1 t415 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t414, ((uint64_t)1ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t416 = (void *)((uint8_t *)&F.l43);
        gm_b16_8 t417 = GM_LD(gm_b16_8, ((uint8_t *)gm_cl074tnvacc));
        gm_b0_1 t418 = gm_f_put_name_c2mhhe4((void *)NULL, cx, NULL, t416, t417);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t419;
        gm_f_list_uvfu1k1((void *)&t419, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l49 = t419;
        gm_trqfvmjtt4sij t420;
        gm_f_list_uvfu1k1((void *)&t420, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l50 = t420;
        gm_l51 = ((uint32_t)0ULL);
        gm_trqfvmjtt4sij t421;
        gm_f_list_peq770b((void *)&t421, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l52 = t421;
        gm_l53 = ((uint64_t)0ULL);
        void * t422 = gm_l0;
        gm_b16_8 t423 = GM_LD(gm_b16_8, (((uint8_t *)t422) + 16));
        gm_l54 = t423;
        gm_l55 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t425 = gm_l55;
                uint64_t t426 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                uint8_t t427 = (t425 < t426);
                if (!t427) {
                    goto gm_lb43;
                }
                {
                    void * t428 = GM_LD(void *, ((uint8_t *)&gm_l54));
                    uint64_t t429 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                    uint64_t t430 = gm_l55;
                    {
                        {
                            memmove(((uint8_t *)&F.l56), (((uint8_t *)t428) + (uintptr_t)t430 * 56), 56);
                            {
                                {
                                    uint8_t t431 = GM_LD(uint8_t, ((((uint8_t *)&F.l56) + 16) + 0));
                                    uint8_t t432 = (uint8_t)(t431 == ((uint8_t)1ULL));
                                    if (!t432) {
                                        goto gm_lb49;
                                    }
                                    gm_l139 = ((uint8_t)1);
                                    goto gm_lb48;
                                }
gm_lb49:;
                                {
                                    gm_l139 = ((uint8_t)0);
                                    goto gm_lb48;
                                }
gm_lb50:;
                                gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 156, 26);
                            }
gm_lb48:;
                            uint8_t t433 = gm_l139;
                            if (t433) {
                                uint64_t t434 = gm_l53;
                                uint64_t r435; bool o436 = __builtin_add_overflow(t434, ((uint64_t)1ULL), &r435);
                                if (o436) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 156, 47);
                                uint64_t t437 = r435;
                                gm_l53 = t437;
                            }
                            goto gm_lb46;
                        }
gm_lb47:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 156, 5);
                    }
gm_lb46:;
                }
gm_lb45:;
                uint64_t t438 = gm_l55;
                uint64_t t439 = (uint64_t)((uint64_t)t438 + (uint64_t)((uint64_t)1ULL));
                gm_l55 = t439;
            }
        }
gm_lb43:;
        void * t440 = (void *)((uint8_t *)&F.l49);
        uint64_t t441 = gm_l53;
        gm_b0_1 t442 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t440, t441);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t443 = gm_l0;
        gm_b16_8 t444 = GM_LD(gm_b16_8, (((uint8_t *)t443) + 16));
        gm_b16_8 t445 = GM_LD(gm_b16_8, ((uint8_t *)&t444));
        gm_l57 = t445;
        gm_l58 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t447 = gm_l58;
                    uint64_t t448 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                    uint8_t t449 = (t447 < t448);
                    if (!t449) {
                        goto gm_lb51;
                    }
                    {
                        {
                            uint64_t t450 = gm_l58;
                            void * t451 = GM_LD(void *, ((uint8_t *)&gm_l57));
                            uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                            uint64_t t453 = gm_l58;
                            gm_t72botj6mlufl t454 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t451) + (uintptr_t)t453 * 56));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l140 + 0), t450);
                            GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l140 + 8), t454);
                            {
                                {
                                    {
                                        {
                                            uint64_t t455 = GM_LD(uint64_t, ((uint8_t *)&gm_l140));
                                            gm_l59 = t455;
                                            memmove(((uint8_t *)&F.l60), (((uint8_t *)&gm_l140) + 8), 56);
                                            uint8_t t456 = GM_LD(uint8_t, (((uint8_t *)&F.l60) + 48));
                                            if (t456) {
                                                gm_l61 = ((uint64_t)32ULL);
                                            } else {
                                                uint8_t t457 = GM_LD(uint8_t, (((uint8_t *)&F.l60) + 24));
                                                if (t457) {
                                                    gm_l141 = ((uint64_t)4ULL);
                                                } else {
                                                    gm_l141 = ((uint64_t)2ULL);
                                                }
                                                uint64_t t458 = gm_l141;
                                                gm_l61 = t458;
                                            }
                                            {
                                                {
                                                    {
                                                        uint8_t t459 = GM_LD(uint8_t, ((((uint8_t *)&F.l60) + 16) + 0));
                                                        uint8_t t460 = (uint8_t)(t459 == ((uint8_t)0ULL));
                                                        if (!t460) {
                                                            goto gm_lb57;
                                                        }
                                                        void * t461 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                        uint64_t t462 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                        uint64_t t463 = gm_l59;
                                                        if ((uintptr_t)t463 >= (uintptr_t)(t462)) gm_trap_index((uintptr_t)t463, t462, gm_srcigoiei37ooh3, 161, 25);
                                                        uint32_t t464 = GM_LD(uint32_t, (((uint8_t *)t461) + (uintptr_t)t463 * 4));
                                                        uint8_t t465 = (!(t464 == ((uint32_t)4294967295ULL)));
                                                        if (t465) {
                                                            void * t466 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                            uint64_t t467 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                            uint64_t t468 = gm_l59;
                                                            if ((uintptr_t)t468 >= (uintptr_t)(t467)) gm_trap_index((uintptr_t)t468, t467, gm_srcigoiei37ooh3, 162, 17);
                                                            gm_closure t469 = gm_l46;
                                                            uint64_t t470 = gm_l61;
                                                            gm_closure t471 = t469;
                                                            gm_node *ccx472 = t471.cx;
                                                            gm_node cn473; { gm_node *f = gm_find(cx, 587034433); if (f) { cn473 = *f; cn473.next = ccx472; ccx472 = &cn473; } }
                                                            void * t474 = t471.code;
                                                            uint32_t t475;
                                                            if (GM_PTR_TAGGED(t474)) {
                                                                t475 = ((uint32_t (*)(uint8_t, uint64_t))GM_PTR_UNTAG(t474))(((uint8_t)0ULL), t470);
                                                            } else {
                                                                t475 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint8_t, uint64_t))t474)(t471.env, ccx472, NULL, ((uint8_t)0ULL), t470);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll446;
                                                            }
                                                            GM_ST(uint32_t, (((uint8_t *)t466) + (uintptr_t)t468 * 4), t475);
                                                            void * t476 = (void *)((uint8_t *)&F.l43);
                                                            void * t477 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                            uint64_t t478 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                            uint64_t t479 = gm_l59;
                                                            if ((uintptr_t)t479 >= (uintptr_t)(t478)) gm_trap_index((uintptr_t)t479, t478, gm_srcigoiei37ooh3, 163, 38);
                                                            uint32_t t480 = GM_LD(uint32_t, (((uint8_t *)t477) + (uintptr_t)t479 * 4));
                                                            uint64_t t481 = (uint64_t)t480;
                                                            gm_b0_1 t482 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t476, t481);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll446;
                                                            }
                                                            void * t483 = (void *)((uint8_t *)&F.l43);
                                                            gm_b16_8 t484 = GM_LD(gm_b16_8, ((uint8_t *)&F.l60));
                                                            gm_b0_1 t485 = gm_f_put_name_c2mhhe4((void *)NULL, cx, NULL, t483, t484);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll446;
                                                            }
                                                        }
                                                        goto gm_lb56;
                                                    }
gm_lb57:;
                                                    {
                                                        uint8_t t486 = GM_LD(uint8_t, ((((uint8_t *)&F.l60) + 16) + 0));
                                                        uint8_t t487 = (uint8_t)(t486 == ((uint8_t)2ULL));
                                                        if (!t487) {
                                                            goto gm_lb58;
                                                        }
                                                        void * t488 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                        uint64_t t489 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                        uint64_t t490 = gm_l59;
                                                        if ((uintptr_t)t490 >= (uintptr_t)(t489)) gm_trap_index((uintptr_t)t490, t489, gm_srcigoiei37ooh3, 166, 27);
                                                        uint8_t t491 = GM_LD(uint8_t, (((uint8_t *)t488) + (uintptr_t)t490 * 1));
                                                        if (t491) {
                                                            void * t492 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                            uint64_t t493 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                            uint64_t t494 = gm_l59;
                                                            if ((uintptr_t)t494 >= (uintptr_t)(t493)) gm_trap_index((uintptr_t)t494, t493, gm_srcigoiei37ooh3, 167, 17);
                                                            gm_closure t495 = gm_l46;
                                                            uint64_t t496 = GM_LD(uint64_t, ((((uint8_t *)&F.l60) + 32) + 8));
                                                            uint8_t t497 = (t496 > ((uint64_t)0ULL));
                                                            if (t497) {
                                                                gm_l142 = ((uint8_t)0ULL);
                                                            } else {
                                                                gm_l142 = ((uint8_t)1ULL);
                                                            }
                                                            uint8_t t498 = gm_l142;
                                                            gm_closure t499 = t495;
                                                            gm_node *ccx500 = t499.cx;
                                                            gm_node cn501; { gm_node *f = gm_find(cx, 587034433); if (f) { cn501 = *f; cn501.next = ccx500; ccx500 = &cn501; } }
                                                            void * t502 = t499.code;
                                                            uint32_t t503;
                                                            if (GM_PTR_TAGGED(t502)) {
                                                                t503 = ((uint32_t (*)(uint8_t, uint64_t))GM_PTR_UNTAG(t502))(t498, ((uint64_t)16ULL));
                                                            } else {
                                                                t503 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint8_t, uint64_t))t502)(t499.env, ccx500, NULL, t498, ((uint64_t)16ULL));
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll446;
                                                            }
                                                            GM_ST(uint32_t, (((uint8_t *)t492) + (uintptr_t)t494 * 4), t503);
                                                            uint64_t t504 = GM_LD(uint64_t, ((((uint8_t *)&F.l60) + 32) + 8));
                                                            uint8_t t505 = (t504 > ((uint64_t)0ULL));
                                                            if (t505) {
                                                                void * t506 = (void *)((uint8_t *)&F.l43);
                                                                void * t507 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                                uint64_t t508 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                uint64_t t509 = gm_l59;
                                                                if ((uintptr_t)t509 >= (uintptr_t)(t508)) gm_trap_index((uintptr_t)t509, t508, gm_srcigoiei37ooh3, 168, 58);
                                                                uint32_t t510 = GM_LD(uint32_t, (((uint8_t *)t507) + (uintptr_t)t509 * 4));
                                                                uint64_t t511 = (uint64_t)t510;
                                                                gm_b0_1 t512 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t506, t511);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll446;
                                                                }
                                                            } else {
                                                                void * t513 = (void *)((uint8_t *)&F.l43);
                                                                gm_b16_8 t514 = GM_LD(gm_b16_8, ((uint8_t *)&F.l60));
                                                                gm_b0_1 t515 = gm_f_put_name_c2mhhe4((void *)NULL, cx, NULL, t513, t514);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll446;
                                                                }
                                                            }
                                                        }
                                                        goto gm_lb56;
                                                    }
gm_lb58:;
                                                }
                                                {
                                                    {
                                                        uint8_t t516 = GM_LD(uint8_t, ((((uint8_t *)&F.l60) + 16) + 0));
                                                        uint8_t t517 = (uint8_t)(t516 == ((uint8_t)1ULL));
                                                        if (!t517) {
                                                            goto gm_lb59;
                                                        }
                                                        uint32_t t518 = GM_LD(uint32_t, ((((uint8_t *)&F.l60) + 16) + 4));
                                                        gm_l62 = t518;
                                                        void * t519 = gm_l0;
                                                        void * t520 = GM_LD(void *, (((uint8_t *)t519) + 56));
                                                        uint64_t t521 = GM_LD(uint64_t, ((((uint8_t *)t519) + 56) + 8));
                                                        uint32_t t522 = gm_l62;
                                                        if ((uintptr_t)t522 >= (uintptr_t)(t521)) gm_trap_index((uintptr_t)t522, t521, gm_srcigoiei37ooh3, 171, 23);
                                                        void * t523 = (void *)(((uint8_t *)t520) + (uintptr_t)t522 * 112);
                                                        gm_l63 = t523;
                                                        void * t524 = gm_l63;
                                                        uint64_t t525 = GM_LD(uint64_t, (((uint8_t *)t524) + 40));
                                                        void * t526 = gm_l63;
                                                        uint64_t t527 = GM_LD(uint64_t, (((uint8_t *)t526) + 8));
                                                        uint64_t t528 = (uint64_t)t527;
                                                        uint64_t t529 = (t525 > t528 ? t525 : t528);
                                                        gm_l64 = t529;
                                                        uint64_t t530 = GM_LD(uint64_t, (((uint8_t *)&F.l60) + 8));
                                                        uint8_t t531 = (t530 > ((uint64_t)0ULL));
                                                        if (t531) {
                                                            gm_b16_8 t532 = GM_LD(gm_b16_8, ((uint8_t *)&F.l60));
                                                            gm_l65 = t532;
                                                        } else {
                                                            uint64_t t533 = gm_l59;
                                                            gm_t4ce0jd3tdro4 t534;
                                                            GM_ST(uint64_t, ((uint8_t *)&t534 + 0), t533);
                                                            gm_b16_8 t535 = gm_f_format_a5ho6po((void *)NULL, cx, NULL, t534);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll446;
                                                            }
                                                            gm_b16_8 t536 = GM_LD(gm_b16_8, ((uint8_t *)&t535));
                                                            gm_l65 = t536;
                                                        }
                                                        void * t537 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                        uint64_t t538 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                        uint64_t t539 = gm_l59;
                                                        if ((uintptr_t)t539 >= (uintptr_t)(t538)) gm_trap_index((uintptr_t)t539, t538, gm_srcigoiei37ooh3, 174, 17);
                                                        gm_closure t540 = gm_l46;
                                                        uint64_t t541 = gm_l61;
                                                        gm_closure t542 = t540;
                                                        gm_node *ccx543 = t542.cx;
                                                        gm_node cn544; { gm_node *f = gm_find(cx, 587034433); if (f) { cn544 = *f; cn544.next = ccx543; ccx543 = &cn544; } }
                                                        void * t545 = t542.code;
                                                        uint32_t t546;
                                                        if (GM_PTR_TAGGED(t545)) {
                                                            t546 = ((uint32_t (*)(uint8_t, uint64_t))GM_PTR_UNTAG(t545))(((uint8_t)1ULL), t541);
                                                        } else {
                                                            t546 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint8_t, uint64_t))t545)(t542.env, ccx543, NULL, ((uint8_t)1ULL), t541);
                                                        }
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        GM_ST(uint32_t, (((uint8_t *)t537) + (uintptr_t)t539 * 4), t546);
                                                        void * t547 = (void *)((uint8_t *)&F.l43);
                                                        gm_b16_8 t548 = gm_l65;
                                                        gm_b0_1 t549 = gm_f_put_name_c2mhhe4((void *)NULL, cx, NULL, t547, t548);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t550 = (void *)((uint8_t *)&F.l43);
                                                        uint32_t t551 = gm_l51;
                                                        uint64_t t552 = (uint64_t)t551;
                                                        gm_b0_1 t553 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t550, t552);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t554 = (void *)((uint8_t *)&F.l43);
                                                        gm_b0_1 t555 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t554, ((uint64_t)0ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t556 = (void *)((uint8_t *)&F.l43);
                                                        uint64_t t557 = gm_l64;
                                                        gm_b0_1 t558 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t556, t557);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        uint32_t t559 = gm_l51;
                                                        uint32_t r560; bool o561 = __builtin_add_overflow(t559, ((uint32_t)1ULL), &r560);
                                                        if (o561) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 179, 17);
                                                        uint32_t t562 = r560;
                                                        gm_l51 = t562;
                                                        void * t563 = gm_l63;
                                                        uint64_t t564 = GM_LD(uint64_t, ((((uint8_t *)t563) + 72) + 8));
                                                        uint8_t t565 = ((t564 == ((uint64_t)0ULL)));
                                                        if (t565) {
                                                            void * t566 = gm_l63;
                                                            gm_b16_8 t567 = GM_LD(gm_b16_8, ((uint8_t *)t566));
                                                            gm_b16_8 t568 = GM_LD(gm_b16_8, ((uint8_t *)&t567));
                                                            uint8_t t569 = gm_f_all_zero_e2qss3q(t568);
                                                            gm_l143 = t569;
                                                        } else {
                                                            gm_l143 = ((uint8_t)0);
                                                        }
                                                        uint8_t t570 = gm_l143;
                                                        gm_l66 = t570;
                                                        void * t571 = (void *)((uint8_t *)&F.l50);
                                                        {
                                                            {
                                                                uint8_t t572 = gm_l66;
                                                                if (!t572) {
                                                                    goto gm_lb61;
                                                                }
                                                                void * t573 = gm_l63;
                                                                uint8_t t574 = GM_LD(uint8_t, (((uint8_t *)t573) + 56));
                                                                uint8_t t575 = (uint8_t)!t574;
                                                                if (!t575) {
                                                                    goto gm_lb61;
                                                                }
                                                                gm_b16_8 t576;
                                                                GM_ST(void *, (uint8_t *)&t576, (void *)(gm_s80bjhkp33t2a));
                                                                GM_ST(uintptr_t, (uint8_t *)&t576 + 8, (uintptr_t)(4));
                                                                gm_l144 = t576;
                                                                goto gm_lb60;
                                                            }
gm_lb61:;
                                                            void * t577 = gm_l63;
                                                            uint8_t t578 = GM_LD(uint8_t, (((uint8_t *)t577) + 56));
                                                            if (t578) {
                                                                gm_b16_8 t579;
                                                                GM_ST(void *, (uint8_t *)&t579, (void *)(gm_skdlh41j251c6));
                                                                GM_ST(uintptr_t, (uint8_t *)&t579 + 8, (uintptr_t)(7));
                                                                gm_l145 = t579;
                                                            } else {
                                                                gm_b16_8 t580;
                                                                GM_ST(void *, (uint8_t *)&t580, (void *)(gm_s2c267emk2nni));
                                                                GM_ST(uintptr_t, (uint8_t *)&t580 + 8, (uintptr_t)(5));
                                                                gm_l145 = t580;
                                                            }
                                                            gm_b16_8 t581 = gm_l145;
                                                            gm_l144 = t581;
                                                        }
gm_lb60:;
                                                        gm_b16_8 t582 = gm_l144;
                                                        gm_b16_8 t583 = gm_l65;
                                                        gm_t6j6smj7qoctu t584;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t584 + 0), t582);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t584 + 16), t583);
                                                        gm_b16_8 t585 = gm_f_format_ahgk48j((void *)NULL, cx, NULL, &t584);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        gm_b16_8 t586 = GM_LD(gm_b16_8, ((uint8_t *)&t585));
                                                        gm_b0_1 t587 = gm_f_put_name_c2mhhe4((void *)NULL, cx, NULL, t571, t586);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t588 = (void *)((uint8_t *)&F.l50);
                                                        void * t589 = gm_l63;
                                                        uint64_t t590 = GM_LD(uint64_t, (((uint8_t *)t589) + 48));
                                                        uint32_t t591 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t590) & (((unsigned __int128)1 << 64) - 1)), 64);
                                                        uint64_t t592 = (uint64_t)t591;
                                                        gm_b0_1 t593 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t588, t592);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t594 = (void *)((uint8_t *)&F.l50);
                                                        gm_b0_1 t595 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t594, ((uint64_t)0ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t596 = (void *)((uint8_t *)&F.l49);
                                                        gm_tpvg3mjn3dp06 t597;
                                                        GM_ST(uint8_t, ((uint8_t *)&t597 + 0), ((uint8_t)0ULL));
                                                        GM_ST(uint8_t, ((uint8_t *)&t597 + 1), ((uint8_t)65ULL));
                                                        GM_ST(uint8_t, ((uint8_t *)&t597 + 2), ((uint8_t)0ULL));
                                                        GM_ST(uint8_t, ((uint8_t *)&t597 + 3), ((uint8_t)11ULL));
                                                        gm_l67 = t597;
                                                        void * t598 = (void *)((uint8_t *)&gm_l67);
                                                        uint64_t t599 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                        gm_b16_8 t600;
                                                        GM_ST(void *, (uint8_t *)&t600, (void *)(((uint8_t *)t598 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                        GM_ST(uintptr_t, (uint8_t *)&t600 + 8, (uintptr_t)(t599));
                                                        gm_b0_1 t601 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t596, t600);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t602 = (void *)((uint8_t *)&F.l49);
                                                        uint64_t t603 = gm_l64;
                                                        gm_b0_1 t604 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t602, t603);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        uint64_t t605 = GM_LD(uint64_t, (((uint8_t *)&F.l49) + 8));
                                                        gm_l68 = t605;
                                                        void * t606 = (void *)((uint8_t *)&F.l49);
                                                        void * t607 = gm_l63;
                                                        gm_b16_8 t608 = GM_LD(gm_b16_8, ((uint8_t *)t607));
                                                        gm_b16_8 t609 = GM_LD(gm_b16_8, ((uint8_t *)&t608));
                                                        gm_b0_1 t610 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t606, t609);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t611 = gm_l63;
                                                        uint64_t t612 = GM_LD(uint64_t, (((uint8_t *)t611) + 8));
                                                        uint64_t t613 = (uint64_t)t612;
                                                        gm_l70 = t613;
                                                        uint64_t t614 = gm_l64;
                                                        gm_l69 = t614;
                                                        {
                                                            for (;;) {
                                                                uint64_t t616 = gm_l70;
                                                                uint64_t t617 = gm_l69;
                                                                uint8_t t618 = (t616 < t617);
                                                                if (!t618) {
                                                                    goto gm_lb62;
                                                                }
                                                                {
                                                                    {
                                                                        {
                                                                            void * t619 = (void *)((uint8_t *)&F.l49);
                                                                            gm_b0_1 t620 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t619, ((uint8_t)0ULL));
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ll615;
                                                                            }
                                                                            goto gm_lb65;
                                                                        }
gm_lb66:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 188, 17);
                                                                    }
gm_lb65:;
                                                                }
gm_lb64:;
                                                                uint64_t t621 = gm_l70;
                                                                uint64_t t622 = (uint64_t)((uint64_t)t621 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l70 = t622;
                                                            }
                                                        }
                                                        goto gm_ls623;
gm_ll615:;
                                                        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
                                                        if (gm_unw.kind == GM_BREAK) {
                                                        gm_unw.kind = GM_NONE; goto gm_lb62; }
                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                        gm_unw.kind = GM_NONE; goto gm_lb64; }
                                                        }
                                                        goto gm_ll446;
gm_ls623:;
gm_lb62:;
                                                        void * t624 = gm_l63;
                                                        gm_b16_8 t625 = GM_LD(gm_b16_8, (((uint8_t *)t624) + 72));
                                                        gm_l71 = t625;
                                                        gm_l72 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t627 = gm_l72;
                                                                uint64_t t628 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                                                                uint8_t t629 = (t627 < t628);
                                                                if (!t629) {
                                                                    goto gm_lb67;
                                                                }
                                                                {
                                                                    void * t630 = GM_LD(void *, ((uint8_t *)&gm_l71));
                                                                    uint64_t t631 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                                                                    uint64_t t632 = gm_l72;
                                                                    {
                                                                        {
                                                                            {
                                                                                memmove(((uint8_t *)&gm_l73), (((uint8_t *)t630) + (uintptr_t)t632 * 24), 24);
                                                                            }
                                                                            void * t633 = gm_l0;
                                                                            uint32_t t634 = GM_LD(uint32_t, (((uint8_t *)&gm_l73) + 8));
                                                                            uint8_t t635 = gm_f_is_function_8o841uo(t633, t634);
                                                                            gm_l74 = t635;
                                                                            {
                                                                                void * t636 = (void *)((uint8_t *)&F.l52);
                                                                                uint8_t t637 = gm_l74;
                                                                                if (t637) {
                                                                                    gm_l146 = ((uint8_t)2ULL);
                                                                                } else {
                                                                                    gm_l146 = ((uint8_t)5ULL);
                                                                                }
                                                                                uint8_t t638 = gm_l146;
                                                                                uint64_t t639 = gm_l68;
                                                                                uint64_t t640 = GM_LD(uint64_t, ((uint8_t *)&gm_l73));
                                                                                uint64_t t641 = (uint64_t)t640;
                                                                                uint64_t r642; bool o643 = __builtin_add_overflow(t639, t641, &r642);
                                                                                if (o643) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 191, 100);
                                                                                uint64_t t644 = r642;
                                                                                uint32_t t645 = GM_LD(uint32_t, (((uint8_t *)&gm_l73) + 8));
                                                                                int64_t t646 = GM_LD(int64_t, (((uint8_t *)&gm_l73) + 16));
                                                                                gm_t7cpju6gsoq8i t647;
                                                                                GM_ST(uint8_t, (uint8_t *)&t647 + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&t647 + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&t647 + 4, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&t647 + 20, 0);
                                                                                GM_ST(uint8_t, ((uint8_t *)&t647 + 0), t638);
                                                                                GM_ST(uint64_t, ((uint8_t *)&t647 + 8), t644);
                                                                                GM_ST(uint32_t, ((uint8_t *)&t647 + 16), t645);
                                                                                GM_ST(int64_t, ((uint8_t *)&t647 + 24), t646);
                                                                                gm_b0_1 t648 = gm_f_push_mgiuutp((void *)NULL, cx, NULL, t636, &t647);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll626;
                                                                                }
                                                                            }
                                                                            uint8_t t649 = gm_l74;
                                                                            uint8_t t650 = (uint8_t)!t649;
                                                                            if (t650) {
                                                                                gm_l147 = ((uint8_t)1);
                                                                            } else {
                                                                                int64_t t651 = GM_LD(int64_t, (((uint8_t *)&gm_l73) + 16));
                                                                                uint8_t t652 = ((t651 == ((int64_t)0LL)));
                                                                                gm_l147 = t652;
                                                                            }
                                                                            uint8_t t653 = gm_l147;
                                                                            gm_f_insist_vokri9m(t653);
                                                                            goto gm_lb70;
                                                                        }
gm_lb71:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 189, 17);
                                                                    }
gm_lb70:;
                                                                }
gm_lb69:;
                                                                uint64_t t654 = gm_l72;
                                                                uint64_t t655 = (uint64_t)((uint64_t)t654 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l72 = t655;
                                                            }
                                                        }
                                                        goto gm_ls656;
gm_ll626:;
                                                        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
                                                        if (gm_unw.kind == GM_BREAK) {
                                                        gm_unw.kind = GM_NONE; goto gm_lb67; }
                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                        gm_unw.kind = GM_NONE; goto gm_lb69; }
                                                        }
                                                        goto gm_ll446;
gm_ls656:;
gm_lb67:;
                                                        goto gm_lb56;
                                                    }
gm_lb59:;
                                                }
                                                {
                                                    gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 160, 9);
                                                }
                                            }
gm_lb56:;
                                        }
                                        {
                                            goto gm_lb54;
                                        }
                                    }
gm_lb55:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 158, 5);
                                }
                            }
gm_lb54:;
                        }
                    }
gm_lb53:;
                }
                {
                    uint64_t t657 = gm_l58;
                    uint64_t t658 = (uint64_t)((uint64_t)t657 + (uint64_t)((uint64_t)1ULL));
                    gm_l58 = t658;
                }
            }
        }
        goto gm_ls659;
gm_ll446:;
        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb51; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb53; }
        }
        goto gm_lad;
gm_ls659:;
gm_lb51:;
    }
    {
        gm_l76 = ((uint64_t)0ULL);
        uint64_t t660 = GM_LD(uint64_t, (((uint8_t *)&F.l52) + 8));
        gm_l75 = t660;
        {
            for (;;) {
                uint64_t t662 = gm_l76;
                uint64_t t663 = gm_l75;
                uint8_t t664 = (t662 < t663);
                if (!t664) {
                    goto gm_lb72;
                }
                {
                    {
                        {
                            uint64_t t665 = gm_l76;
                            gm_l77 = t665;
                            void * t666 = GM_LD(void *, ((uint8_t *)&F.l52));
                            uint64_t t667 = GM_LD(uint64_t, (((uint8_t *)&F.l52) + 8));
                            uint64_t t668 = gm_l77;
                            if ((uintptr_t)t668 >= (uintptr_t)(t667)) gm_trap_index((uintptr_t)t668, t667, gm_srcigoiei37ooh3, 197, 35);
                            void * t669 = GM_LD(void *, ((uint8_t *)&gm_l45));
                            uint64_t t670 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                            void * t671 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t672 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            void * t673 = GM_LD(void *, ((uint8_t *)&F.l52));
                            uint64_t t674 = GM_LD(uint64_t, (((uint8_t *)&F.l52) + 8));
                            uint64_t t675 = gm_l77;
                            if ((uintptr_t)t675 >= (uintptr_t)(t674)) gm_trap_index((uintptr_t)t675, t674, gm_srcigoiei37ooh3, 197, 68);
                            uint32_t t676 = GM_LD(uint32_t, ((((uint8_t *)t673) + (uintptr_t)t675 * 32) + 16));
                            if ((uintptr_t)t676 >= (uintptr_t)(t672)) gm_trap_index((uintptr_t)t676, t672, gm_srcigoiei37ooh3, 197, 65);
                            uint32_t t677 = GM_LD(uint32_t, (((uint8_t *)t671) + (uintptr_t)t676 * 4));
                            if ((uintptr_t)t677 >= (uintptr_t)(t670)) gm_trap_index((uintptr_t)t677, t670, gm_srcigoiei37ooh3, 197, 58);
                            uint32_t t678 = GM_LD(uint32_t, (((uint8_t *)t669) + (uintptr_t)t677 * 4));
                            GM_ST(uint32_t, ((((uint8_t *)t666) + (uintptr_t)t668 * 32) + 16), t678);
                            goto gm_lb75;
                        }
gm_lb76:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 197, 5);
                    }
gm_lb75:;
                }
gm_lb74:;
                uint64_t t679 = gm_l76;
                uint64_t t680 = (uint64_t)((uint64_t)t679 + (uint64_t)((uint64_t)1ULL));
                gm_l76 = t680;
            }
        }
gm_lb72:;
        gm_trqfvmjtt4sij t681;
        gm_f_list_uvfu1k1((void *)&t681, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l78 = t681;
        void * t682 = (void *)((uint8_t *)&F.l78);
        uint64_t t683 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t684 = (uint64_t)t683;
        gm_b0_1 t685 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t682, t684);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t686;
        gm_f_list_peq770b((void *)&t686, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l79 = t686;
        gm_b16_8 t687 = gm_l1;
        gm_l80 = t687;
        gm_l81 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t689 = gm_l81;
                uint64_t t690 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                uint8_t t691 = (t689 < t690);
                if (!t691) {
                    goto gm_lb77;
                }
                {
                    void * t692 = GM_LD(void *, ((uint8_t *)&gm_l80));
                    uint64_t t693 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                    uint64_t t694 = gm_l81;
                    {
                        {
                            memmove(((uint8_t *)&F.l82), (((uint8_t *)t692) + (uintptr_t)t694 * 424), 424);
                            void * t695 = (void *)((uint8_t *)&F.l78);
                            uint64_t t696 = GM_LD(uint64_t, ((((uint8_t *)&F.l82) + 8) + 8));
                            uint64_t t697 = (uint64_t)t696;
                            gm_b0_1 t698 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t695, t697);
                            if (gm_unw.kind) {
                                goto gm_ll688;
                            }
                            uint64_t t699 = GM_LD(uint64_t, (((uint8_t *)&F.l78) + 8));
                            gm_l83 = t699;
                            void * t700 = (void *)((uint8_t *)&F.l78);
                            gm_b16_8 t701 = GM_LD(gm_b16_8, (((uint8_t *)&F.l82) + 8));
                            gm_b16_8 t702 = GM_LD(gm_b16_8, ((uint8_t *)&t701));
                            gm_b0_1 t703 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t700, t702);
                            if (gm_unw.kind) {
                                goto gm_ll688;
                            }
                            gm_b16_8 t704 = GM_LD(gm_b16_8, (((uint8_t *)&F.l82) + 48));
                            gm_l84 = t704;
                            gm_l85 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t706 = gm_l85;
                                    uint64_t t707 = GM_LD(uint64_t, (((uint8_t *)&gm_l84) + 8));
                                    uint8_t t708 = (t706 < t707);
                                    if (!t708) {
                                        goto gm_lb82;
                                    }
                                    {
                                        void * t709 = GM_LD(void *, ((uint8_t *)&gm_l84));
                                        uint64_t t710 = GM_LD(uint64_t, (((uint8_t *)&gm_l84) + 8));
                                        uint64_t t711 = gm_l85;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&gm_l86), (((uint8_t *)t709) + (uintptr_t)t711 * 24), 24);
                                                }
                                                {
                                                    {
                                                        uint8_t t712 = GM_LD(uint8_t, ((((uint8_t *)&gm_l86) + 4) + 0));
                                                        uint8_t t713 = (uint8_t)(t712 == ((uint8_t)15ULL));
                                                        if (!t713) {
                                                            goto gm_lb88;
                                                        }
                                                        void * t714 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                        uint64_t t715 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                        void * t716 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                        uint64_t t717 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                        uint32_t t718 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                                        if ((uintptr_t)t718 >= (uintptr_t)(t717)) gm_trap_index((uintptr_t)t718, t717, gm_srcigoiei37ooh3, 207, 47);
                                                        uint32_t t719 = GM_LD(uint32_t, (((uint8_t *)t716) + (uintptr_t)t718 * 4));
                                                        if ((uintptr_t)t719 >= (uintptr_t)(t715)) gm_trap_index((uintptr_t)t719, t715, gm_srcigoiei37ooh3, 207, 40);
                                                        uint32_t t720 = GM_LD(uint32_t, (((uint8_t *)t714) + (uintptr_t)t719 * 4));
                                                        gm_ttovhfee8mf28 t721;
                                                        GM_ST(uint8_t, (uint8_t *)&t721 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t721 + 2, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t721 + 0), ((uint8_t)0ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&t721 + 4), t720);
                                                        gm_l148 = t721;
                                                        goto gm_lb87;
                                                    }
gm_lb88:;
                                                    {
                                                        uint8_t t722 = GM_LD(uint8_t, ((((uint8_t *)&gm_l86) + 4) + 0));
                                                        uint8_t t723 = (uint8_t)(t722 == ((uint8_t)16ULL));
                                                        if (!t723) {
                                                            goto gm_lb89;
                                                        }
                                                        void * t724 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                        uint64_t t725 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                        void * t726 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                        uint64_t t727 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                        uint32_t t728 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                                        if ((uintptr_t)t728 >= (uintptr_t)(t727)) gm_trap_index((uintptr_t)t728, t727, gm_srcigoiei37ooh3, 208, 54);
                                                        uint32_t t729 = GM_LD(uint32_t, (((uint8_t *)t726) + (uintptr_t)t728 * 4));
                                                        if ((uintptr_t)t729 >= (uintptr_t)(t725)) gm_trap_index((uintptr_t)t729, t725, gm_srcigoiei37ooh3, 208, 47);
                                                        uint32_t t730 = GM_LD(uint32_t, (((uint8_t *)t724) + (uintptr_t)t729 * 4));
                                                        gm_ttovhfee8mf28 t731;
                                                        GM_ST(uint8_t, (uint8_t *)&t731 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t731 + 2, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t731 + 0), ((uint8_t)1ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&t731 + 4), t730);
                                                        gm_l148 = t731;
                                                        goto gm_lb87;
                                                    }
gm_lb89:;
                                                    {
                                                        uint8_t t732 = GM_LD(uint8_t, ((((uint8_t *)&gm_l86) + 4) + 0));
                                                        uint8_t t733 = (uint8_t)(t732 == ((uint8_t)17ULL));
                                                        if (!t733) {
                                                            goto gm_lb90;
                                                        }
                                                        void * t734 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                        uint64_t t735 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                        void * t736 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                        uint64_t t737 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                        uint32_t t738 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                                        if ((uintptr_t)t738 >= (uintptr_t)(t737)) gm_trap_index((uintptr_t)t738, t737, gm_srcigoiei37ooh3, 209, 50);
                                                        uint32_t t739 = GM_LD(uint32_t, (((uint8_t *)t736) + (uintptr_t)t738 * 4));
                                                        if ((uintptr_t)t739 >= (uintptr_t)(t735)) gm_trap_index((uintptr_t)t739, t735, gm_srcigoiei37ooh3, 209, 43);
                                                        uint32_t t740 = GM_LD(uint32_t, (((uint8_t *)t734) + (uintptr_t)t739 * 4));
                                                        gm_ttovhfee8mf28 t741;
                                                        GM_ST(uint8_t, (uint8_t *)&t741 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t741 + 2, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t741 + 0), ((uint8_t)4ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&t741 + 4), t740);
                                                        gm_l148 = t741;
                                                        goto gm_lb87;
                                                    }
gm_lb90:;
                                                    {
                                                        uint8_t t742 = GM_LD(uint8_t, ((((uint8_t *)&gm_l86) + 4) + 0));
                                                        uint8_t t743 = (uint8_t)(t742 == ((uint8_t)18ULL));
                                                        if (!t743) {
                                                            goto gm_lb91;
                                                        }
                                                        uint32_t t744 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                                        gm_ttovhfee8mf28 t745;
                                                        GM_ST(uint8_t, (uint8_t *)&t745 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t745 + 2, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t745 + 0), ((uint8_t)6ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&t745 + 4), t744);
                                                        gm_l148 = t745;
                                                        goto gm_lb87;
                                                    }
gm_lb91:;
                                                    {
                                                        uint8_t t746 = GM_LD(uint8_t, ((((uint8_t *)&gm_l86) + 4) + 0));
                                                        uint8_t t747 = (uint8_t)(t746 == ((uint8_t)19ULL));
                                                        if (!t747) {
                                                            goto gm_lb92;
                                                        }
                                                        uint32_t t748 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                                        uint8_t t749 = ((t748 == ((uint32_t)0ULL)));
                                                        if (t749) {
                                                            uint32_t t750 = gm_l47;
                                                            gm_l149 = t750;
                                                        } else {
                                                            uint32_t t751 = gm_l48;
                                                            gm_l149 = t751;
                                                        }
                                                        uint32_t t752 = gm_l149;
                                                        gm_ttovhfee8mf28 t753;
                                                        GM_ST(uint8_t, (uint8_t *)&t753 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t753 + 2, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t753 + 0), ((uint8_t)7ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&t753 + 4), t752);
                                                        gm_l148 = t753;
                                                        goto gm_lb87;
                                                    }
gm_lb92:;
                                                    {
                                                        gm_b16_8 t754;
                                                        GM_ST(void *, (uint8_t *)&t754, (void *)(gm_sg48jlrfb2sv7));
                                                        GM_ST(uintptr_t, (uint8_t *)&t754 + 8, (uintptr_t)(41));
                                                        gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t754)), GM_LD(uintptr_t, ((uint8_t *)&t754) + 8), gm_srcigoiei37ooh3, 212, 22);
                                                    }
gm_lb93:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 206, 30);
                                                }
gm_lb87:;
                                                gm_ttovhfee8mf28 t755 = gm_l148;
                                                gm_l150 = t755;
                                                uint8_t t756 = GM_LD(uint8_t, ((uint8_t *)&gm_l150));
                                                gm_l87 = t756;
                                                uint32_t t757 = GM_LD(uint32_t, (((uint8_t *)&gm_l150) + 4));
                                                gm_l88 = t757;
                                                {
                                                    void * t758 = (void *)((uint8_t *)&F.l79);
                                                    uint8_t t759 = gm_l87;
                                                    uint64_t t760 = gm_l83;
                                                    uint32_t t761 = GM_LD(uint32_t, ((uint8_t *)&gm_l86));
                                                    uint64_t t762 = (uint64_t)t761;
                                                    uint64_t r763; bool o764 = __builtin_add_overflow(t760, t762, &r763);
                                                    if (o764) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 214, 56);
                                                    uint64_t t765 = r763;
                                                    uint32_t t766 = gm_l88;
                                                    int64_t t767 = GM_LD(int64_t, (((uint8_t *)&gm_l86) + 16));
                                                    gm_t7cpju6gsoq8i t768;
                                                    GM_ST(uint8_t, (uint8_t *)&t768 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t768 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t768 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t768 + 20, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t768 + 0), t759);
                                                    GM_ST(uint64_t, ((uint8_t *)&t768 + 8), t765);
                                                    GM_ST(uint32_t, ((uint8_t *)&t768 + 16), t766);
                                                    GM_ST(int64_t, ((uint8_t *)&t768 + 24), t767);
                                                    gm_b0_1 t769 = gm_f_push_mgiuutp((void *)NULL, cx, NULL, t758, &t768);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll705;
                                                    }
                                                }
                                                goto gm_lb85;
                                            }
gm_lb86:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 205, 9);
                                        }
gm_lb85:;
                                    }
gm_lb84:;
                                    uint64_t t770 = gm_l85;
                                    uint64_t t771 = (uint64_t)((uint64_t)t770 + (uint64_t)((uint64_t)1ULL));
                                    gm_l85 = t771;
                                }
                            }
                            goto gm_ls772;
gm_ll705:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 14) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb82; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb84; }
                            }
                            goto gm_ll688;
gm_ls772:;
gm_lb82:;
                            goto gm_lb80;
                        }
gm_lb81:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 201, 5);
                    }
gm_lb80:;
                }
gm_lb79:;
                uint64_t t773 = gm_l81;
                uint64_t t774 = (uint64_t)((uint64_t)t773 + (uint64_t)((uint64_t)1ULL));
                gm_l81 = t774;
            }
        }
        goto gm_ls775;
gm_ll688:;
        if (gm_unw.frame == &F.h && gm_unw.label == 13) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb77; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb79; }
        }
        goto gm_lad;
gm_ls775:;
gm_lb77:;
    }
    {
        uint32_t t776 = F.l44;
        gm_l89 = t776;
        gm_l91 = ((uint64_t)0ULL);
        uint64_t t777 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_l90 = t777;
        {
            for (;;) {
                uint64_t t779 = gm_l91;
                uint64_t t780 = gm_l90;
                uint8_t t781 = (t779 < t780);
                if (!t781) {
                    goto gm_lb94;
                }
                {
                    {
                        {
                            uint64_t t782 = gm_l91;
                            gm_l92 = t782;
                            gm_closure t783 = gm_l46;
                            gm_closure t784 = t783;
                            gm_node *ccx785 = t784.cx;
                            gm_node cn786; { gm_node *f = gm_find(cx, 587034433); if (f) { cn786 = *f; cn786.next = ccx785; ccx785 = &cn786; } }
                            void * t787 = t784.code;
                            uint32_t t788;
                            if (GM_PTR_TAGGED(t787)) {
                                t788 = ((uint32_t (*)(uint8_t, uint64_t))GM_PTR_UNTAG(t787))(((uint8_t)3ULL), ((uint64_t)2ULL));
                            } else {
                                t788 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint8_t, uint64_t))t787)(t784.env, ccx785, NULL, ((uint8_t)3ULL), ((uint64_t)2ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll778;
                            }
                            void * t789 = (void *)((uint8_t *)&F.l43);
                            uint64_t t790 = gm_l92;
                            uint64_t t791 = (uint64_t)t790;
                            uint64_t r792; bool o793 = __builtin_add_overflow(((uint64_t)6ULL), t791, &r792);
                            if (o793) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 221, 26);
                            uint64_t t794 = r792;
                            gm_b0_1 t795 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t789, t794);
                            if (gm_unw.kind) {
                                goto gm_ll778;
                            }
                            goto gm_lb97;
                        }
gm_lb98:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 219, 5);
                    }
gm_lb97:;
                }
gm_lb96:;
                uint64_t t796 = gm_l91;
                uint64_t t797 = (uint64_t)((uint64_t)t796 + (uint64_t)((uint64_t)1ULL));
                gm_l91 = t797;
            }
        }
        goto gm_ls798;
gm_ll778:;
        if (gm_unw.frame == &F.h && gm_unw.label == 15) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb94; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb96; }
        }
        goto gm_lad;
gm_ls798:;
gm_lb94:;
        gm_trqfvmjtt4sij t799;
        gm_f_list_uvfu1k1((void *)&t799, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l93 = t799;
        void * t800 = (void *)((uint8_t *)&F.l93);
        void * t801 = gm_l0;
        uint64_t t802 = GM_LD(uint64_t, ((((uint8_t *)t801) + 368) + 8));
        uint64_t t803 = (uint64_t)t802;
        gm_b0_1 t804 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t800, t803);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t805 = gm_l0;
        gm_b16_8 t806 = GM_LD(gm_b16_8, (((uint8_t *)t805) + 368));
        gm_l94 = t806;
        gm_l95 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t808 = gm_l95;
                uint64_t t809 = GM_LD(uint64_t, (((uint8_t *)&gm_l94) + 8));
                uint8_t t810 = (t808 < t809);
                if (!t810) {
                    goto gm_lb99;
                }
                {
                    void * t811 = GM_LD(void *, ((uint8_t *)&gm_l94));
                    uint64_t t812 = GM_LD(uint64_t, (((uint8_t *)&gm_l94) + 8));
                    uint64_t t813 = gm_l95;
                    {
                        {
                            gm_b16_8 t814 = GM_LD(gm_b16_8, (((uint8_t *)t811) + (uintptr_t)t813 * 16));
                            gm_l96 = t814;
                            void * t815 = (void *)((uint8_t *)&F.l93);
                            gm_b0_1 t816 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t815, ((uint8_t)96ULL));
                            if (gm_unw.kind) {
                                goto gm_ll807;
                            }
                            uint64_t t817 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                            uint64_t x820 = t817;
                            uint64_t r818 = (uint64_t)(x820 - ((uint64_t)1ULL)); bool o819 = r818 > x820;
                            if (o819) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 227, 19);
                            uint64_t t821 = r818;
                            void * t822 = GM_LD(void *, ((uint8_t *)&gm_l96));
                            uint64_t t823 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                            uint64_t t824 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                            uint64_t x827 = t824;
                            uint64_t r825 = (uint64_t)(x827 - ((uint64_t)1ULL)); bool o826 = r825 > x827;
                            if (o826) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 227, 37);
                            uint64_t t828 = r825;
                            if ((uintptr_t)t828 >= (uintptr_t)(t823)) gm_trap_index((uintptr_t)t828, t823, gm_srcigoiei37ooh3, 227, 35);
                            uint8_t t829 = GM_LD(uint8_t, (((uint8_t *)t822) + (uintptr_t)t828 * 1));
                            uint8_t t830 = ((t829 == ((uint8_t)58ULL)));
                            if (t830) {
                                gm_l151 = ((uint64_t)0ULL);
                            } else {
                                gm_l151 = ((uint64_t)1ULL);
                            }
                            uint64_t t831 = gm_l151;
                            uint64_t x834 = t821;
                            uint64_t r832 = (uint64_t)(x834 - t831); bool o833 = r832 > x834;
                            if (o833) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 227, 19);
                            uint64_t t835 = r832;
                            gm_l97 = t835;
                            void * t836 = (void *)((uint8_t *)&F.l93);
                            uint64_t t837 = gm_l97;
                            uint64_t t838 = (uint64_t)t837;
                            gm_b0_1 t839 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t836, t838);
                            if (gm_unw.kind) {
                                goto gm_ll807;
                            }
                            gm_l99 = ((uint64_t)0ULL);
                            uint64_t t840 = gm_l97;
                            gm_l98 = t840;
                            {
                                for (;;) {
                                    uint64_t t842 = gm_l99;
                                    uint64_t t843 = gm_l98;
                                    uint8_t t844 = (t842 < t843);
                                    if (!t844) {
                                        goto gm_lb104;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t845 = gm_l99;
                                                gm_l100 = t845;
                                                void * t846 = (void *)((uint8_t *)&F.l93);
                                                void * t847 = GM_LD(void *, ((uint8_t *)&gm_l96));
                                                uint64_t t848 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                                                uint64_t t849 = gm_l100;
                                                if ((uintptr_t)t849 >= (uintptr_t)(t848)) gm_trap_index((uintptr_t)t849, t848, gm_srcigoiei37ooh3, 229, 51);
                                                uint8_t t850 = GM_LD(uint8_t, (((uint8_t *)t847) + (uintptr_t)t849 * 1));
                                                uint8_t t851 = gm_f_wasm_code_bc5fj3i(t850);
                                                gm_b0_1 t852 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t846, t851);
                                                if (gm_unw.kind) {
                                                    goto gm_ll841;
                                                }
                                                goto gm_lb107;
                                            }
gm_lb108:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 229, 9);
                                        }
gm_lb107:;
                                    }
gm_lb106:;
                                    uint64_t t853 = gm_l99;
                                    uint64_t t854 = (uint64_t)((uint64_t)t853 + (uint64_t)((uint64_t)1ULL));
                                    gm_l99 = t854;
                                }
                            }
                            goto gm_ls855;
gm_ll841:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 17) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb104; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb106; }
                            }
                            goto gm_ll807;
gm_ls855:;
gm_lb104:;
                            void * t856 = (void *)((uint8_t *)&F.l93);
                            uint64_t t857 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                            uint64_t x860 = t857;
                            uint64_t r858 = (uint64_t)(x860 - ((uint64_t)1ULL)); bool o859 = r858 > x860;
                            if (o859) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 230, 30);
                            uint64_t t861 = r858;
                            uint64_t t862 = gm_l97;
                            uint64_t x865 = t861;
                            uint64_t r863 = (uint64_t)(x865 - t862); bool o864 = r863 > x865;
                            if (o864) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 230, 30);
                            uint64_t t866 = r863;
                            uint64_t t867 = (uint64_t)t866;
                            gm_b0_1 t868 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t856, t867);
                            if (gm_unw.kind) {
                                goto gm_ll807;
                            }
                            uint64_t t869 = gm_l97;
                            uint64_t r870; bool o871 = __builtin_add_overflow(t869, ((uint64_t)1ULL), &r870);
                            if (o871) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 231, 12);
                            uint64_t t872 = r870;
                            uint64_t t873 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                            uint8_t t874 = (t872 < t873);
                            if (t874) {
                                void * t875 = (void *)((uint8_t *)&F.l93);
                                void * t876 = GM_LD(void *, ((uint8_t *)&gm_l96));
                                uint64_t t877 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                                uint64_t t878 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                                uint64_t x881 = t878;
                                uint64_t r879 = (uint64_t)(x881 - ((uint64_t)1ULL)); bool o880 = r879 > x881;
                                if (o880) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 231, 56);
                                uint64_t t882 = r879;
                                if ((uintptr_t)t882 >= (uintptr_t)(t877)) gm_trap_index((uintptr_t)t882, t877, gm_srcigoiei37ooh3, 231, 54);
                                uint8_t t883 = GM_LD(uint8_t, (((uint8_t *)t876) + (uintptr_t)t882 * 1));
                                uint8_t t884 = gm_f_wasm_code_bc5fj3i(t883);
                                gm_b0_1 t885 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t875, t884);
                                if (gm_unw.kind) {
                                    goto gm_ll807;
                                }
                            }
                            goto gm_lb102;
                        }
gm_lb103:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 225, 5);
                    }
gm_lb102:;
                }
gm_lb101:;
                uint64_t t886 = gm_l95;
                uint64_t t887 = (uint64_t)((uint64_t)t886 + (uint64_t)((uint64_t)1ULL));
                gm_l95 = t887;
            }
        }
        goto gm_ls888;
gm_ll807:;
        if (gm_unw.frame == &F.h && gm_unw.label == 16) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb99; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb101; }
        }
        goto gm_lad;
gm_ls888:;
gm_lb99:;
    }
    {
        gm_trqfvmjtt4sij t889;
        gm_f_list_uvfu1k1((void *)&t889, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l101 = t889;
        void * t890 = (void *)((uint8_t *)&F.l101);
        uint64_t t891 = GM_LD(uint64_t, (((uint8_t *)&F.l78) + 8));
        uint64_t t892 = GM_LD(uint64_t, (((uint8_t *)&F.l49) + 8));
        uint64_t r893; bool o894 = __builtin_add_overflow(t891, t892, &r893);
        if (o894) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 234, 17);
        uint64_t t895 = r893;
        uint64_t t896 = GM_LD(uint64_t, (((uint8_t *)&F.l43) + 8));
        uint64_t r897; bool o898 = __builtin_add_overflow(t895, t896, &r897);
        if (o898) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 234, 17);
        uint64_t t899 = r897;
        uint64_t r900; bool o901 = __builtin_add_overflow(t899, ((uint64_t)4096ULL), &r900);
        if (o901) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 234, 17);
        uint64_t t902 = r900;
        gm_b0_1 t903 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t890, t902);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t904 = (void *)((uint8_t *)&F.l101);
        gm_t2doi72kmmlil t905;
        GM_ST(uint8_t, ((uint8_t *)&t905 + 0), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 1), ((uint8_t)97ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 2), ((uint8_t)115ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 3), ((uint8_t)109ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 4), ((uint8_t)1ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 5), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 6), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 7), ((uint8_t)0ULL));
        gm_l102 = t905;
        void * t906 = (void *)((uint8_t *)&gm_l102);
        uint64_t t907 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t908;
        GM_ST(void *, (uint8_t *)&t908, (void *)(((uint8_t *)t906 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t908 + 8, (uintptr_t)(t907));
        gm_b0_1 t909 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t904, t908);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t910 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t911 = GM_LD(gm_b16_8, ((uint8_t *)&F.l93));
        gm_b16_8 t912 = GM_LD(gm_b16_8, ((uint8_t *)&t911));
        gm_b0_1 t913 = gm_f_put_wasm_section_6p32c46((void *)NULL, cx, NULL, t910, ((uint8_t)1ULL), t912);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t914;
        gm_f_list_uvfu1k1((void *)&t914, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l103 = t914;
        void * t915 = (void *)((uint8_t *)&F.l103);
        uint64_t t916 = gm_l30;
        gm_b0_1 t917 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t915, t916);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t918 = (void *)((uint8_t *)&F.l103);
        gm_b16_8 t919 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
        gm_b16_8 t920 = GM_LD(gm_b16_8, ((uint8_t *)&t919));
        gm_b0_1 t921 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t918, t920);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t922 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t923 = GM_LD(gm_b16_8, ((uint8_t *)&F.l103));
        gm_b16_8 t924 = GM_LD(gm_b16_8, ((uint8_t *)&t923));
        gm_b0_1 t925 = gm_f_put_wasm_section_6p32c46((void *)NULL, cx, NULL, t922, ((uint8_t)2ULL), t924);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t926 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t927 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
        gm_b16_8 t928 = GM_LD(gm_b16_8, ((uint8_t *)&t927));
        gm_b0_1 t929 = gm_f_put_wasm_section_6p32c46((void *)NULL, cx, NULL, t926, ((uint8_t)3ULL), t928);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t930 = (void *)((uint8_t *)&F.l101);
        uint8_t t931 = gm_f_wasm_code_bc5fj3i(((uint8_t)108ULL));
        gm_to0h0s1jvvfsp t932;
        GM_ST(uint8_t, ((uint8_t *)&t932 + 0), ((uint8_t)1ULL));
        GM_ST(uint8_t, ((uint8_t *)&t932 + 1), t931);
        GM_ST(uint8_t, ((uint8_t *)&t932 + 2), ((uint8_t)1ULL));
        GM_ST(uint8_t, ((uint8_t *)&t932 + 3), ((uint8_t)66ULL));
        GM_ST(uint8_t, ((uint8_t *)&t932 + 4), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t932 + 5), ((uint8_t)11ULL));
        gm_l104 = t932;
        void * t933 = (void *)((uint8_t *)&gm_l104);
        uint64_t t934 = ((uintptr_t)((uint64_t)6ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t935;
        GM_ST(void *, (uint8_t *)&t935, (void *)(((uint8_t *)t933 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t935 + 8, (uintptr_t)(t934));
        gm_b0_1 t936 = gm_f_put_wasm_section_6p32c46((void *)NULL, cx, NULL, t930, ((uint8_t)6ULL), t935);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t937 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t938 = GM_LD(gm_b16_8, ((uint8_t *)&F.l78));
        gm_b16_8 t939 = GM_LD(gm_b16_8, ((uint8_t *)&t938));
        gm_b0_1 t940 = gm_f_put_wasm_section_6p32c46((void *)NULL, cx, NULL, t937, ((uint8_t)10ULL), t939);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t941 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t942 = GM_LD(gm_b16_8, ((uint8_t *)&F.l49));
        gm_b16_8 t943 = GM_LD(gm_b16_8, ((uint8_t *)&t942));
        gm_b0_1 t944 = gm_f_put_wasm_section_6p32c46((void *)NULL, cx, NULL, t941, ((uint8_t)11ULL), t943);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t945 = gm_l2;
        gm_l105 = t945;
        gm_l106 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t947 = gm_l106;
                uint64_t t948 = GM_LD(uint64_t, (((uint8_t *)&gm_l105) + 8));
                uint8_t t949 = (t947 < t948);
                if (!t949) {
                    goto gm_lb109;
                }
                {
                    void * t950 = GM_LD(void *, ((uint8_t *)&gm_l105));
                    uint64_t t951 = GM_LD(uint64_t, (((uint8_t *)&gm_l105) + 8));
                    uint64_t t952 = gm_l106;
                    {
                        {
                            memmove(((uint8_t *)&F.l107), (((uint8_t *)t950) + (uintptr_t)t952 * 112), 112);
                            void * t953 = (void *)((uint8_t *)&F.l101);
                            gm_b16_8 t954 = GM_LD(gm_b16_8, ((uint8_t *)&F.l107));
                            gm_b16_8 t955 = GM_LD(gm_b16_8, (((uint8_t *)&F.l107) + 16));
                            gm_b16_8 t956 = GM_LD(gm_b16_8, ((uint8_t *)&t955));
                            gm_b0_1 t957 = gm_f_put_custom_hsmv0g5((void *)NULL, cx, NULL, t953, t954, t956);
                            if (gm_unw.kind) {
                                goto gm_ll946;
                            }
                            goto gm_lb112;
                        }
gm_lb113:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 245, 5);
                    }
gm_lb112:;
                }
gm_lb111:;
                uint64_t t958 = gm_l106;
                uint64_t t959 = (uint64_t)((uint64_t)t958 + (uint64_t)((uint64_t)1ULL));
                gm_l106 = t959;
            }
        }
        goto gm_ls960;
gm_ll946:;
        if (gm_unw.frame == &F.h && gm_unw.label == 18) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb109; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb111; }
        }
        goto gm_lad;
gm_ls960:;
gm_lb109:;
    }
    {
        gm_trqfvmjtt4sij t961;
        gm_f_list_uvfu1k1((void *)&t961, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l108 = t961;
        void * t962 = (void *)((uint8_t *)&F.l108);
        gm_b0_1 t963 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t962, ((uint64_t)2ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t964;
        gm_f_list_uvfu1k1((void *)&t964, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l109 = t964;
        void * t965 = (void *)((uint8_t *)&F.l109);
        uint32_t t966 = gm_l51;
        uint64_t t967 = (uint64_t)t966;
        gm_b0_1 t968 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t965, t967);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t969 = (void *)((uint8_t *)&F.l109);
        gm_b16_8 t970 = GM_LD(gm_b16_8, ((uint8_t *)&F.l50));
        gm_b16_8 t971 = GM_LD(gm_b16_8, ((uint8_t *)&t970));
        gm_b0_1 t972 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t969, t971);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t973 = (void *)((uint8_t *)&F.l108);
        gm_b16_8 t974 = GM_LD(gm_b16_8, ((uint8_t *)&F.l109));
        gm_b16_8 t975 = GM_LD(gm_b16_8, ((uint8_t *)&t974));
        gm_b0_1 t976 = gm_f_put_wasm_section_6p32c46((void *)NULL, cx, NULL, t973, ((uint8_t)5ULL), t975);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t977;
        gm_f_list_uvfu1k1((void *)&t977, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l110 = t977;
        void * t978 = (void *)((uint8_t *)&F.l110);
        uint32_t t979 = F.l44;
        uint64_t t980 = (uint64_t)t979;
        gm_b0_1 t981 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t978, t980);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t982 = (void *)((uint8_t *)&F.l110);
        gm_b16_8 t983 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
        gm_b16_8 t984 = GM_LD(gm_b16_8, ((uint8_t *)&t983));
        gm_b0_1 t985 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t982, t984);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t986 = (void *)((uint8_t *)&F.l108);
        gm_b16_8 t987 = GM_LD(gm_b16_8, ((uint8_t *)&F.l110));
        gm_b16_8 t988 = GM_LD(gm_b16_8, ((uint8_t *)&t987));
        gm_b0_1 t989 = gm_f_put_wasm_section_6p32c46((void *)NULL, cx, NULL, t986, ((uint8_t)8ULL), t988);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t990 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t991;
        GM_ST(void *, (uint8_t *)&t991, (void *)(gm_snqrph78256p1));
        GM_ST(uintptr_t, (uint8_t *)&t991 + 8, (uintptr_t)(7));
        gm_b16_8 t992 = GM_LD(gm_b16_8, ((uint8_t *)&F.l108));
        gm_b16_8 t993 = GM_LD(gm_b16_8, ((uint8_t *)&t992));
        gm_b0_1 t994 = gm_f_put_custom_hsmv0g5((void *)NULL, cx, NULL, t990, t991, t993);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t995 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t996;
        GM_ST(void *, (uint8_t *)&t996, (void *)(gm_sghhr4l4ghq7g));
        GM_ST(uintptr_t, (uint8_t *)&t996 + 8, (uintptr_t)(10));
        gm_b16_8 t997 = GM_LD(gm_b16_8, ((uint8_t *)&F.l79));
        gm_b16_8 t998 = GM_LD(gm_b16_8, ((uint8_t *)&t997));
        gm_b0_1 t999 = gm_f_put_relocs_1bb5t2o((void *)NULL, cx, NULL, t995, t996, ((uint64_t)4ULL), t998);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1000 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t1001;
        GM_ST(void *, (uint8_t *)&t1001, (void *)(gm_s8qfjbcmma6kj));
        GM_ST(uintptr_t, (uint8_t *)&t1001 + 8, (uintptr_t)(10));
        gm_b16_8 t1002 = GM_LD(gm_b16_8, ((uint8_t *)&F.l52));
        gm_b16_8 t1003 = GM_LD(gm_b16_8, ((uint8_t *)&t1002));
        gm_b0_1 t1004 = gm_f_put_relocs_1bb5t2o((void *)NULL, cx, NULL, t1000, t1001, ((uint64_t)5ULL), t1003);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t1005 = gm_l2;
        gm_l111 = t1005;
        gm_l112 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t1007 = gm_l112;
                uint64_t t1008 = GM_LD(uint64_t, (((uint8_t *)&gm_l111) + 8));
                uint8_t t1009 = (t1007 < t1008);
                if (!t1009) {
                    goto gm_lb114;
                }
                {
                    {
                        uint64_t t1010 = gm_l112;
                        void * t1011 = GM_LD(void *, ((uint8_t *)&gm_l111));
                        uint64_t t1012 = GM_LD(uint64_t, (((uint8_t *)&gm_l111) + 8));
                        uint64_t t1013 = gm_l112;
                        gm_tiut22mttpf1c t1014 = GM_LD(gm_tiut22mttpf1c, (((uint8_t *)t1011) + (uintptr_t)t1013 * 112));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l152 + 0), t1010);
                        GM_ST(gm_tiut22mttpf1c, ((uint8_t *)&gm_l152 + 8), t1014);
                    }
                    {
                        {
                            uint64_t t1015 = GM_LD(uint64_t, ((uint8_t *)&gm_l152));
                            gm_l113 = t1015;
                            {
                                memmove(((uint8_t *)&F.l114), (((uint8_t *)&gm_l152) + 8), 112);
                            }
                            {
                                gm_trqfvmjtt4sij t1016;
                                gm_f_list_peq770b((void *)&t1016, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll1006;
                                }
                                F.l115 = t1016;
                            }
                            gm_b16_8 t1017 = GM_LD(gm_b16_8, (((uint8_t *)&F.l114) + 72));
                            gm_l116 = t1017;
                            gm_l117 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t1019 = gm_l117;
                                    uint64_t t1020 = GM_LD(uint64_t, (((uint8_t *)&gm_l116) + 8));
                                    uint8_t t1021 = (t1019 < t1020);
                                    if (!t1021) {
                                        goto gm_lb119;
                                    }
                                    {
                                        void * t1022 = GM_LD(void *, ((uint8_t *)&gm_l116));
                                        uint64_t t1023 = GM_LD(uint64_t, (((uint8_t *)&gm_l116) + 8));
                                        uint64_t t1024 = gm_l117;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&gm_l118), (((uint8_t *)t1022) + (uintptr_t)t1024 * 32), 32);
                                                }
                                                uint8_t t1025 = GM_LD(uint8_t, (((uint8_t *)&gm_l118) + 16));
                                                if (t1025) {
                                                    uint32_t t1026 = gm_l89;
                                                    uint32_t t1027 = GM_LD(uint32_t, (((uint8_t *)&gm_l118) + 12));
                                                    uint32_t r1028; bool o1029 = __builtin_add_overflow(t1026, t1027, &r1028);
                                                    if (o1029) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 262, 66);
                                                    uint32_t t1030 = r1028;
                                                    gm_ttovhfee8mf28 t1031;
                                                    GM_ST(uint8_t, (uint8_t *)&t1031 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t1031 + 2, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t1031 + 0), ((uint8_t)9ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t1031 + 4), t1030);
                                                    gm_l153 = t1031;
                                                } else {
                                                    void * t1032 = gm_l0;
                                                    uint32_t t1033 = GM_LD(uint32_t, (((uint8_t *)&gm_l118) + 12));
                                                    uint8_t t1034 = gm_f_is_function_8o841uo(t1032, t1033);
                                                    if (t1034) {
                                                        gm_l154 = ((uint8_t)8ULL);
                                                    } else {
                                                        gm_l154 = ((uint8_t)5ULL);
                                                    }
                                                    uint8_t t1035 = gm_l154;
                                                    void * t1036 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                    uint64_t t1037 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                    uint32_t t1038 = GM_LD(uint32_t, (((uint8_t *)&gm_l118) + 12));
                                                    if ((uintptr_t)t1038 >= (uintptr_t)(t1037)) gm_trap_index((uintptr_t)t1038, t1037, gm_srcigoiei37ooh3, 262, 154);
                                                    uint32_t t1039 = GM_LD(uint32_t, (((uint8_t *)t1036) + (uintptr_t)t1038 * 4));
                                                    gm_ttovhfee8mf28 t1040;
                                                    GM_ST(uint8_t, (uint8_t *)&t1040 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t1040 + 2, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t1040 + 0), t1035);
                                                    GM_ST(uint32_t, ((uint8_t *)&t1040 + 4), t1039);
                                                    gm_l153 = t1040;
                                                }
                                                gm_ttovhfee8mf28 t1041 = gm_l153;
                                                gm_l155 = t1041;
                                                uint8_t t1042 = GM_LD(uint8_t, ((uint8_t *)&gm_l155));
                                                gm_l119 = t1042;
                                                uint32_t t1043 = GM_LD(uint32_t, (((uint8_t *)&gm_l155) + 4));
                                                gm_l120 = t1043;
                                                {
                                                    void * t1044 = (void *)((uint8_t *)&F.l115);
                                                    uint8_t t1045 = gm_l119;
                                                    uint64_t t1046 = GM_LD(uint64_t, ((uint8_t *)&gm_l118));
                                                    uint64_t t1047 = (uint64_t)t1046;
                                                    uint32_t t1048 = gm_l120;
                                                    int64_t t1049 = GM_LD(int64_t, (((uint8_t *)&gm_l118) + 24));
                                                    gm_t7cpju6gsoq8i t1050;
                                                    GM_ST(uint8_t, (uint8_t *)&t1050 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t1050 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t1050 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t1050 + 20, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t1050 + 0), t1045);
                                                    GM_ST(uint64_t, ((uint8_t *)&t1050 + 8), t1047);
                                                    GM_ST(uint32_t, ((uint8_t *)&t1050 + 16), t1048);
                                                    GM_ST(int64_t, ((uint8_t *)&t1050 + 24), t1049);
                                                    gm_b0_1 t1051 = gm_f_push_mgiuutp((void *)NULL, cx, NULL, t1044, &t1050);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll1018;
                                                    }
                                                }
                                                goto gm_lb122;
                                            }
gm_lb123:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 261, 9);
                                        }
gm_lb122:;
                                    }
gm_lb121:;
                                    uint64_t t1052 = gm_l117;
                                    uint64_t t1053 = (uint64_t)((uint64_t)t1052 + (uint64_t)((uint64_t)1ULL));
                                    gm_l117 = t1053;
                                }
                            }
                            goto gm_ls1054;
gm_ll1018:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 20) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb119; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb121; }
                            }
                            goto gm_ll1006;
gm_ls1054:;
gm_lb119:;
                            gm_b16_8 t1055 = GM_LD(gm_b16_8, ((uint8_t *)&F.l115));
                            gm_closure t1056 = ((gm_closure){GM_PTR_TAG(gm_f_fn_8p8idoc), NULL, cx});
                            gm_f_sort_by_fe1djlv(t1055, t1056);
                            if (gm_unw.kind) {
                                goto gm_ll1006;
                            }
                            void * t1057 = (void *)((uint8_t *)&F.l101);
                            gm_b16_8 t1058 = GM_LD(gm_b16_8, ((uint8_t *)&F.l114));
                            gm_tnpifv20irnph t1059;
                            GM_ST(gm_b16_8, ((uint8_t *)&t1059 + 0), t1058);
                            gm_b16_8 t1060 = gm_f_format_kdqidfm((void *)NULL, cx, NULL, t1059);
                            if (gm_unw.kind) {
                                goto gm_ll1006;
                            }
                            gm_b16_8 t1061 = GM_LD(gm_b16_8, ((uint8_t *)&t1060));
                            uint64_t t1062 = gm_l113;
                            uint64_t t1063 = (uint64_t)t1062;
                            uint64_t r1064; bool o1065 = __builtin_add_overflow(((uint64_t)6ULL), t1063, &r1064);
                            if (o1065) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 267, 58);
                            uint64_t t1066 = r1064;
                            gm_b16_8 t1067 = GM_LD(gm_b16_8, ((uint8_t *)&F.l115));
                            gm_b16_8 t1068 = GM_LD(gm_b16_8, ((uint8_t *)&t1067));
                            gm_b0_1 t1069 = gm_f_put_relocs_1bb5t2o((void *)NULL, cx, NULL, t1057, t1061, t1066, t1068);
                            if (gm_unw.kind) {
                                goto gm_ll1006;
                            }
                            goto gm_lb117;
                        }
gm_lb118:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 259, 5);
                    }
gm_lb117:;
                }
gm_lb116:;
                uint64_t t1070 = gm_l112;
                uint64_t t1071 = (uint64_t)((uint64_t)t1070 + (uint64_t)((uint64_t)1ULL));
                gm_l112 = t1071;
            }
        }
        goto gm_ls1072;
gm_ll1006:;
        if (gm_unw.frame == &F.h && gm_unw.label == 19) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb114; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb116; }
        }
        goto gm_lad;
gm_ls1072:;
gm_lb114:;
    }
    {
        gm_trqfvmjtt4sij t1073;
        gm_f_list_epvducg((void *)&t1073, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l121 = t1073;
        gm_b16_8 t1074;
        GM_ST(void *, (uint8_t *)&t1074, (void *)(gm_sfm6l8cjfpngl));
        GM_ST(uintptr_t, (uint8_t *)&t1074 + 8, (uintptr_t)(15));
        gm_b16_8 t1075;
        GM_ST(void *, (uint8_t *)&t1075, (void *)(gm_sd41m8r3ekflv));
        GM_ST(uintptr_t, (uint8_t *)&t1075 + 8, (uintptr_t)(19));
        gm_b16_8 t1076;
        GM_ST(void *, (uint8_t *)&t1076, (void *)(gm_s32qjl85ij016));
        GM_ST(uintptr_t, (uint8_t *)&t1076 + 8, (uintptr_t)(8));
        GM_ST(gm_b16_8, ((uint8_t *)&F.l122 + 0), t1074);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l122 + 16), t1075);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l122 + 32), t1076);
        gm_b16_8 t1077 = GM_LD(gm_b16_8, ((uint8_t *)&F.l122));
        gm_b16_8 t1078 = GM_LD(gm_b16_8, (((uint8_t *)&F.l122) + 16));
        gm_b16_8 t1079 = GM_LD(gm_b16_8, (((uint8_t *)&F.l122) + 32));
        gm_t9bmh80edou9c t1080;
        GM_ST(gm_b16_8, ((uint8_t *)&t1080 + 0), t1077);
        GM_ST(gm_b16_8, ((uint8_t *)&t1080 + 16), t1078);
        GM_ST(gm_b16_8, ((uint8_t *)&t1080 + 32), t1079);
        F.l123 = t1080;
        void * t1081 = (void *)((uint8_t *)&F.l123);
        uint64_t t1082 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t1083;
        GM_ST(void *, (uint8_t *)&t1083, (void *)(((uint8_t *)t1081 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t1083 + 8, (uintptr_t)(t1082));
        gm_l124 = t1083;
        gm_l125 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t1085 = gm_l125;
                uint64_t t1086 = GM_LD(uint64_t, (((uint8_t *)&gm_l124) + 8));
                uint8_t t1087 = (t1085 < t1086);
                if (!t1087) {
                    goto gm_lb124;
                }
                {
                    void * t1088 = GM_LD(void *, ((uint8_t *)&gm_l124));
                    uint64_t t1089 = GM_LD(uint64_t, (((uint8_t *)&gm_l124) + 8));
                    uint64_t t1090 = gm_l125;
                    {
                        {
                            gm_b16_8 t1091 = GM_LD(gm_b16_8, (((uint8_t *)t1088) + (uintptr_t)t1090 * 16));
                            gm_l126 = t1091;
                            void * t1092 = (void *)((uint8_t *)&F.l121);
                            gm_b16_8 t1093 = gm_l126;
                            gm_b0_1 t1094 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t1092, t1093);
                            if (gm_unw.kind) {
                                goto gm_ll1084;
                            }
                            goto gm_lb127;
                        }
gm_lb128:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 270, 5);
                    }
gm_lb127:;
                }
gm_lb126:;
                uint64_t t1095 = gm_l125;
                uint64_t t1096 = (uint64_t)((uint64_t)t1095 + (uint64_t)((uint64_t)1ULL));
                gm_l125 = t1096;
            }
        }
        goto gm_ls1097;
gm_ll1084:;
        if (gm_unw.frame == &F.h && gm_unw.label == 21) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb124; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb126; }
        }
        goto gm_lad;
gm_ls1097:;
gm_lb124:;
        void * t1098 = gm_l0;
        uint8_t t1099 = GM_LD(uint8_t, (((uint8_t *)t1098) + 408));
        if (t1099) {
            void * t1100 = (void *)((uint8_t *)&F.l121);
            gm_b16_8 t1101;
            GM_ST(void *, (uint8_t *)&t1101, (void *)(gm_s01q8kiui0q78));
            GM_ST(uintptr_t, (uint8_t *)&t1101 + 8, (uintptr_t)(7));
            gm_b0_1 t1102 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t1100, t1101);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_trqfvmjtt4sij t1103;
        gm_f_list_uvfu1k1((void *)&t1103, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l127 = t1103;
        void * t1104 = (void *)((uint8_t *)&F.l127);
        uint64_t t1105 = GM_LD(uint64_t, (((uint8_t *)&F.l121) + 8));
        uint64_t t1106 = (uint64_t)t1105;
        gm_b0_1 t1107 = gm_f_put_uleb_c25dts7((void *)NULL, cx, NULL, t1104, t1106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t1108 = GM_LD(gm_b16_8, ((uint8_t *)&F.l121));
        gm_l128 = t1108;
        gm_l129 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t1110 = gm_l129;
                uint64_t t1111 = GM_LD(uint64_t, (((uint8_t *)&gm_l128) + 8));
                uint8_t t1112 = (t1110 < t1111);
                if (!t1112) {
                    goto gm_lb129;
                }
                {
                    void * t1113 = GM_LD(void *, ((uint8_t *)&gm_l128));
                    uint64_t t1114 = GM_LD(uint64_t, (((uint8_t *)&gm_l128) + 8));
                    uint64_t t1115 = gm_l129;
                    {
                        {
                            gm_b16_8 t1116 = GM_LD(gm_b16_8, (((uint8_t *)t1113) + (uintptr_t)t1115 * 16));
                            gm_l130 = t1116;
                            void * t1117 = (void *)((uint8_t *)&F.l127);
                            gm_b0_1 t1118 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t1117, ((uint8_t)43ULL));
                            if (gm_unw.kind) {
                                goto gm_ll1109;
                            }
                            void * t1119 = (void *)((uint8_t *)&F.l127);
                            gm_b16_8 t1120 = gm_l130;
                            gm_b0_1 t1121 = gm_f_put_name_c2mhhe4((void *)NULL, cx, NULL, t1119, t1120);
                            if (gm_unw.kind) {
                                goto gm_ll1109;
                            }
                            goto gm_lb132;
                        }
gm_lb133:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 274, 5);
                    }
gm_lb132:;
                }
gm_lb131:;
                uint64_t t1122 = gm_l129;
                uint64_t t1123 = (uint64_t)((uint64_t)t1122 + (uint64_t)((uint64_t)1ULL));
                gm_l129 = t1123;
            }
        }
        goto gm_ls1124;
gm_ll1109:;
        if (gm_unw.frame == &F.h && gm_unw.label == 22) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb129; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb131; }
        }
        goto gm_lad;
gm_ls1124:;
gm_lb129:;
    }
    {
        void * t1125 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t1126;
        GM_ST(void *, (uint8_t *)&t1126, (void *)(gm_scca34uh5mv1c));
        GM_ST(uintptr_t, (uint8_t *)&t1126 + 8, (uintptr_t)(15));
        gm_b16_8 t1127 = GM_LD(gm_b16_8, ((uint8_t *)&F.l127));
        gm_b16_8 t1128 = GM_LD(gm_b16_8, ((uint8_t *)&t1127));
        gm_b0_1 t1129 = gm_f_put_custom_hsmv0g5((void *)NULL, cx, NULL, t1125, t1126, t1128);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memmove(gm_out, ((uint8_t *)&F.l101), 40);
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
__attribute__((aligned(4))) void gm_f_write_wasm_g16q14f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_write_wasm_g16q14f F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* code */
    gm_b16_8 gm_l2; /* debug */
    uint64_t gm_l3; /* n */
    gm_b16_8 gm_l4; /* used */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_tahqcvmvbjbl2 gm_l10; /* x */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_t7gmo6pqctshj gm_l16; /* r */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* k */
    gm_b16_8 gm_l22; /* of */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* k */
    gm_b16_8 gm_l27; /* func */
    uint32_t gm_l28; /* funcs */
    uint64_t gm_l30; /* import_count */
    gm_closure gm_l31; /* put_import */
    gm_t5liq177ejcou gm_l32; /* <temporary array> */
    gm_tbj0k88pk6eio gm_l33; /* <temporary array> */
    gm_t5liq177ejcou gm_l34; /* <temporary array> */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* k */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    gm_b16_8 gm_l45; /* number */
    gm_closure gm_l46; /* symbol_ */
    uint32_t gm_l47; /* sp */
    uint32_t gm_l48; /* second_ */
    uint32_t gm_l51; /* segment_count */
    uint64_t gm_l53; /* pieces */
    gm_b16_8 gm_l54; /* <tmp> */
    uint64_t gm_l55; /* <tmp> */
    gm_b16_8 gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    uint64_t gm_l59; /* k */
    uint64_t gm_l61; /* flags */
    uint32_t gm_l62; /* at */
    void * gm_l63; /* d */
    uint64_t gm_l64; /* size */
    gm_b16_8 gm_l65; /* name */
    uint8_t gm_l66; /* zero */
    gm_tpvg3mjn3dp06 gm_l67; /* <temporary array> */
    uint64_t gm_l68; /* from */
    uint64_t gm_l69; /* <tmp> */
    uint64_t gm_l70; /* <tmp> */
    gm_b16_8 gm_l71; /* <tmp> */
    uint64_t gm_l72; /* <tmp> */
    gm_t7gmo6pqctshj gm_l73; /* r */
    uint8_t gm_l74; /* is_fn */
    uint64_t gm_l75; /* <tmp> */
    uint64_t gm_l76; /* <tmp> */
    uint64_t gm_l77; /* k */
    gm_b16_8 gm_l80; /* <tmp> */
    uint64_t gm_l81; /* <tmp> */
    uint64_t gm_l83; /* from */
    gm_b16_8 gm_l84; /* <tmp> */
    uint64_t gm_l85; /* <tmp> */
    gm_tahqcvmvbjbl2 gm_l86; /* x */
    uint8_t gm_l87; /* kind */
    uint32_t gm_l88; /* index */
    uint32_t gm_l89; /* debug_symbols */
    uint64_t gm_l90; /* <tmp> */
    uint64_t gm_l91; /* <tmp> */
    uint64_t gm_l92; /* k */
    gm_b16_8 gm_l94; /* <tmp> */
    uint64_t gm_l95; /* <tmp> */
    gm_b16_8 gm_l96; /* t */
    uint64_t gm_l97; /* params */
    uint64_t gm_l98; /* <tmp> */
    uint64_t gm_l99; /* <tmp> */
    uint64_t gm_l100; /* k */
    gm_t2doi72kmmlil gm_l102; /* <temporary array> */
    gm_to0h0s1jvvfsp gm_l104; /* <temporary array> */
    gm_b16_8 gm_l105; /* <tmp> */
    uint64_t gm_l106; /* <tmp> */
    gm_b16_8 gm_l111; /* <tmp> */
    uint64_t gm_l112; /* <tmp> */
    uint64_t gm_l113; /* k */
    gm_b16_8 gm_l116; /* <tmp> */
    uint64_t gm_l117; /* <tmp> */
    gm_tmmfvjso9i1fl gm_l118; /* r */
    uint8_t gm_l119; /* kind */
    uint32_t gm_l120; /* index */
    gm_b16_8 gm_l124; /* <tmp> */
    uint64_t gm_l125; /* <tmp> */
    gm_b16_8 gm_l126; /* f */
    gm_b16_8 gm_l128; /* <tmp> */
    uint64_t gm_l129; /* <tmp> */
    gm_b16_8 gm_l130; /* f */
    GM_STACK_CHECK(&F, 9425u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_thleed0bd45mn gm_l131;
    gm_thleed0bd45mn gm_l132;
    uint32_t gm_l133;
    uint32_t gm_l134;
    gm_t9805qtonbsag gm_l135;
    gm_thleed0bd45mn gm_l136;
    uint8_t gm_l137;
    uint8_t gm_l138;
    uint8_t gm_l139;
    gm_thleed0bd45mn gm_l140;
    uint64_t gm_l141;
    uint8_t gm_l142;
    uint8_t gm_l143;
    gm_b16_8 gm_l144;
    gm_b16_8 gm_l145;
    uint8_t gm_l146;
    uint8_t gm_l147;
    gm_ttovhfee8mf28 gm_l148;
    uint32_t gm_l149;
    gm_ttovhfee8mf28 gm_l150;
    uint64_t gm_l151;
    gm_td04ogqgmu5tk gm_l152;
    gm_ttovhfee8mf28 gm_l153;
    uint8_t gm_l154;
    gm_ttovhfee8mf28 gm_l155;
    {
        void * t135 = gm_l0;
        uint64_t t136 = GM_LD(uint64_t, ((((uint8_t *)t135) + 16) + 8));
        gm_l3 = t136;
        uint64_t t137 = gm_l3;
        gm_b16_8 t138 = gm_f_make_fill_6j075c3_sso7d0d((void *)NULL, cx, NULL, t137, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8fruav5okp)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t138;
        gm_b16_8 t139 = gm_l1;
        gm_l5 = t139;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t141 = gm_l6;
                uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t143 = (t141 < t142);
                if (!t143) {
                    goto gm_lb1;
                }
                {
                    void * t144 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t146 = gm_l6;
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t144) + (uintptr_t)t146 * 424), 424);
                            gm_b16_8 t147 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 48));
                            gm_l8 = t147;
                            gm_l9 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t149 = gm_l9;
                                    uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint8_t t151 = (t149 < t150);
                                    if (!t151) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t152 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                        uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint64_t t154 = gm_l9;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l10), (((uint8_t *)t152) + (uintptr_t)t154 * 24), 24);
                                                gm_t9qkh0rsooc8d t155 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l10) + 4));
                                                gm_t9qkh0rsooc8d t156;
                                                GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)18ULL));
                                                gm_t9qkh0rsooc8d t157;
                                                GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)19ULL));
                                                gm_t0am46iohlpol t158;
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t158 + 0), t156);
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t158 + 1), t157);
                                                uint8_t t159 = 0;
                                                if (gm_eqq1pakvg2gk(((uint8_t *)&t158) + 0, ((uint8_t *)&t155))) t159 = 1;
                                                if (gm_eqq1pakvg2gk(((uint8_t *)&t158) + 1, ((uint8_t *)&t155))) t159 = 1;
                                                uint8_t t160 = (uint8_t)(!t159);
                                                if (t160) {
                                                    void * t161 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                    uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                    uint32_t t163 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 8));
                                                    if ((uintptr_t)t163 >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)t163, t162, gm_srcigoiei37ooh3, 94, 84);
                                                    GM_ST(uint8_t, (((uint8_t *)t161) + (uintptr_t)t163 * 1), ((uint8_t)1));
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 94, 21);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t164 = gm_l9;
                                    uint64_t t165 = (uint64_t)((uint64_t)t164 + (uint64_t)((uint64_t)1ULL));
                                    gm_l9 = t165;
                                }
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 94, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t166 = gm_l6;
                uint64_t t167 = (uint64_t)((uint64_t)t166 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t167;
            }
        }
gm_lb1:;
    }
    {
        void * t168 = gm_l0;
        gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)t168) + 56));
        gm_l11 = t169;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t171 = gm_l12;
                uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t173 = (t171 < t172);
                if (!t173) {
                    goto gm_lb11;
                }
                {
                    void * t174 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t176 = gm_l12;
                    {
                        {
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)t174) + (uintptr_t)t176 * 112), 112);
                            gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 72));
                            gm_l14 = t177;
                            gm_l15 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t179 = gm_l15;
                                    uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint8_t t181 = (t179 < t180);
                                    if (!t181) {
                                        goto gm_lb16;
                                    }
                                    {
                                        void * t182 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t184 = gm_l15;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l16), (((uint8_t *)t182) + (uintptr_t)t184 * 24), 24);
                                                void * t185 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                uint32_t t187 = GM_LD(uint32_t, (((uint8_t *)&gm_l16) + 8));
                                                if ((uintptr_t)t187 >= (uintptr_t)(t186)) gm_trap_index((uintptr_t)t187, t186, gm_srcigoiei37ooh3, 95, 43);
                                                GM_ST(uint8_t, (((uint8_t *)t185) + (uintptr_t)t187 * 1), ((uint8_t)1));
                                                goto gm_lb19;
                                            }
gm_lb20:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 95, 23);
                                        }
gm_lb19:;
                                    }
gm_lb18:;
                                    uint64_t t188 = gm_l15;
                                    uint64_t t189 = (uint64_t)((uint64_t)t188 + (uint64_t)((uint64_t)1ULL));
                                    gm_l15 = t189;
                                }
                            }
gm_lb16:;
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 95, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t190 = gm_l12;
                uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t191;
            }
        }
gm_lb11:;
        gm_ti1pf1a08scv7 t192;
        gm_f_hash_map_rs5nlfs_sso7d0d((void *)&t192, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t192;
        void * t193 = gm_l0;
        gm_b16_8 t194 = GM_LD(gm_b16_8, (((uint8_t *)t193) + 16));
        gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&t194));
        gm_l18 = t195;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t197 = gm_l19;
                uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint8_t t199 = (t197 < t198);
                if (!t199) {
                    goto gm_lb21;
                }
                {
                    {
                        uint64_t t200 = gm_l19;
                        void * t201 = GM_LD(void *, ((uint8_t *)&gm_l18));
                        uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                        uint64_t t203 = gm_l19;
                        gm_t72botj6mlufl t204 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t201) + (uintptr_t)t203 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l131 + 0), t200);
                        GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l131 + 8), t204);
                    }
                    {
                        {
                            uint64_t t205 = GM_LD(uint64_t, ((uint8_t *)&gm_l131));
                            gm_l20 = t205;
                            memmove(((uint8_t *)&F.l21), (((uint8_t *)&gm_l131) + 8), 56);
                            {
                                {
                                    gm_tmn7n0n9raou5 t206 = GM_LD(gm_tmn7n0n9raou5, (((uint8_t *)&F.l21) + 16));
                                    uint8_t t207 = GM_LD(uint8_t, (((uint8_t *)&t206) + 0));
                                    uint8_t t208 = (uint8_t)(!(t207 == ((uint8_t)2ULL)));
                                    if (!t208) {
                                        goto gm_lb27;
                                    }
                                    uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&F.l21) + 24));
                                    if (!t209) {
                                        goto gm_lb27;
                                    }
                                    void * t210 = (void *)((uint8_t *)&F.l17);
                                    gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                                    uint64_t t212 = gm_l20;
                                    gm_tmn7n0n9raou5 t213;
                                    GM_ST(uint8_t, (uint8_t *)&t213 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t213 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t213 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t213 + 0), ((uint8_t)2ULL));
                                    if (!((uint64_t)(t212) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcigoiei37ooh3, 98, 99);
                                    uint32_t t214 = (uint32_t)t212;
                                    gm_b0_1 t215 = gm_f_put_074448v_sso7d0d((void *)NULL, cx, NULL, t210, t211, t214);
                                    if (gm_unw.kind) {
                                        goto gm_ll196;
                                    }
                                    goto gm_lb26;
                                }
gm_lb27:;
                            }
gm_lb26:;
                            goto gm_lb24;
                        }
gm_lb25:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 98, 5);
                    }
gm_lb24:;
                }
gm_lb23:;
                uint64_t t216 = gm_l19;
                uint64_t t217 = (uint64_t)((uint64_t)t216 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t217;
            }
        }
        goto gm_ls218;
gm_ll196:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb21; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        }
        goto gm_lad;
gm_ls218:;
gm_lb21:;
    }
    {
        uint64_t t219 = gm_l3;
        gm_b16_8 t220 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t219, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kr6bh0vc4ij)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t220;
        void * t221 = gm_l0;
        gm_b16_8 t222 = GM_LD(gm_b16_8, (((uint8_t *)t221) + 16));
        gm_b16_8 t223 = GM_LD(gm_b16_8, ((uint8_t *)&t222));
        gm_l23 = t223;
        gm_l24 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t225 = gm_l24;
                uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                uint8_t t227 = (t225 < t226);
                if (!t227) {
                    goto gm_lb28;
                }
                {
                    {
                        uint64_t t228 = gm_l24;
                        void * t229 = GM_LD(void *, ((uint8_t *)&gm_l23));
                        uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                        uint64_t t231 = gm_l24;
                        gm_t72botj6mlufl t232 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t229) + (uintptr_t)t231 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l132 + 0), t228);
                        GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l132 + 8), t232);
                    }
                    {
                        {
                            uint64_t t233 = GM_LD(uint64_t, ((uint8_t *)&gm_l132));
                            gm_l25 = t233;
                            memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l132) + 8), 56);
                            void * t234 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t236 = gm_l25;
                            if ((uintptr_t)t236 >= (uintptr_t)(t235)) gm_trap_index((uintptr_t)t236, t235, gm_srcigoiei37ooh3, 101, 9);
                            gm_tmn7n0n9raou5 t237 = GM_LD(gm_tmn7n0n9raou5, (((uint8_t *)&F.l26) + 16));
                            uint8_t t238 = GM_LD(uint8_t, (((uint8_t *)&t237) + 0));
                            uint8_t t239 = (uint8_t)((t238 == ((uint8_t)2ULL)));
                            gm_tmn7n0n9raou5 t240;
                            GM_ST(uint8_t, (uint8_t *)&t240 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t240 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t240 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t240 + 0), ((uint8_t)2ULL));
                            if (t239) {
                                void * t241 = (void *)((uint8_t *)&F.l17);
                                gm_b16_8 t242 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                gm_t9805qtonbsag t243 = gm_f_get_m1knqqk(t241, t242);
                                gm_l135 = t243;
                                uint8_t t244 = (uint8_t)((((uint8_t *)&gm_l135))[4] != 0);
                                if (t244) {
                                    uint32_t t245 = GM_LD(uint32_t, ((uint8_t *)&gm_l135));
                                    gm_l134 = t245;
                                } else {
                                    uint64_t t246 = gm_l25;
                                    if (!((uint64_t)(t246) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcigoiei37ooh3, 101, 60);
                                    uint32_t t247 = (uint32_t)t246;
                                    gm_l134 = t247;
                                }
                                uint32_t t248 = gm_l134;
                                gm_l133 = t248;
                            } else {
                                uint64_t t249 = gm_l25;
                                if (!((uint64_t)(t249) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcigoiei37ooh3, 101, 75);
                                uint32_t t250 = (uint32_t)t249;
                                gm_l133 = t250;
                            }
                            uint32_t t251 = gm_l133;
                            GM_ST(uint32_t, (((uint8_t *)t234) + (uintptr_t)t236 * 4), t251);
                            void * t252 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t254 = gm_l25;
                            if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srcigoiei37ooh3, 102, 12);
                            uint32_t t255 = GM_LD(uint32_t, (((uint8_t *)t252) + (uintptr_t)t254 * 4));
                            uint64_t t256 = gm_l25;
                            if (!((uint64_t)(t256) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcigoiei37ooh3, 102, 25);
                            uint32_t t257 = (uint32_t)t256;
                            uint8_t t258 = (!(t255 == t257));
                            if (t258) {
                                void * t259 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t261 = gm_l25;
                                if ((uintptr_t)t261 >= (uintptr_t)(t260)) gm_trap_index((uintptr_t)t261, t260, gm_srcigoiei37ooh3, 102, 37);
                                GM_ST(uint8_t, (((uint8_t *)t259) + (uintptr_t)t261 * 1), ((uint8_t)0));
                            }
                            goto gm_lb31;
                        }
gm_lb32:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 100, 5);
                    }
gm_lb31:;
                }
gm_lb30:;
                uint64_t t262 = gm_l24;
                uint64_t t263 = (uint64_t)((uint64_t)t262 + (uint64_t)((uint64_t)1ULL));
                gm_l24 = t263;
            }
        }
gm_lb28:;
    }
    {
        uint64_t t264 = gm_l3;
        gm_b16_8 t265 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t264, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k57t2irdkrj)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l27 = t265;
        gm_l28 = ((uint32_t)0ULL);
        gm_trqfvmjtt4sij t266;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t266, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l29 = t266;
        gm_l30 = ((uint64_t)3ULL);
        gm_closure t267 = ((gm_closure){(void *)gm_f_put_import_atksv3p, (void *)&F.h, cx});
        gm_l31 = t267;
        gm_closure t268 = gm_l31;
        gm_b16_8 t269;
        GM_ST(void *, (uint8_t *)&t269, (void *)(gm_s2dn5a279gd3e));
        GM_ST(uintptr_t, (uint8_t *)&t269 + 8, (uintptr_t)(15));
        gm_closure t270 = t268;
        gm_node *ccx271 = t270.cx;
        gm_node cn272; { gm_node *f = gm_find(cx, 587034433); if (f) { cn272 = *f; cn272.next = ccx271; ccx271 = &cn272; } }
        void * t273 = t270.code;
        gm_b0_1 t274;
        if (GM_PTR_TAGGED(t273)) {
            ((void (*)(gm_b16_8, uint8_t))GM_PTR_UNTAG(t273))(t269, ((uint8_t)2ULL));
        } else {
            t274 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8, uint8_t))t273)(t270.env, ccx271, NULL, t269, ((uint8_t)2ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t275 = (void *)((uint8_t *)&F.l29);
        gm_t5liq177ejcou t276;
        GM_ST(uint8_t, ((uint8_t *)&t276 + 0), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t276 + 1), ((uint8_t)0ULL));
        gm_l32 = t276;
        void * t277 = (void *)((uint8_t *)&gm_l32);
        uint64_t t278 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t279;
        GM_ST(void *, (uint8_t *)&t279, (void *)(((uint8_t *)t277 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t279 + 8, (uintptr_t)(t278));
        gm_b0_1 t280 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t275, t279);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t281 = gm_l31;
        gm_b16_8 t282;
        GM_ST(void *, (uint8_t *)&t282, (void *)(gm_slhtvs1n3f2vk));
        GM_ST(uintptr_t, (uint8_t *)&t282 + 8, (uintptr_t)(25));
        gm_closure t283 = t281;
        gm_node *ccx284 = t283.cx;
        gm_node cn285; { gm_node *f = gm_find(cx, 587034433); if (f) { cn285 = *f; cn285.next = ccx284; ccx284 = &cn285; } }
        void * t286 = t283.code;
        gm_b0_1 t287;
        if (GM_PTR_TAGGED(t286)) {
            ((void (*)(gm_b16_8, uint8_t))GM_PTR_UNTAG(t286))(t282, ((uint8_t)1ULL));
        } else {
            t287 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8, uint8_t))t286)(t283.env, ccx284, NULL, t282, ((uint8_t)1ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t288 = (void *)((uint8_t *)&F.l29);
        gm_tbj0k88pk6eio t289;
        GM_ST(uint8_t, ((uint8_t *)&t289 + 0), ((uint8_t)112ULL));
        GM_ST(uint8_t, ((uint8_t *)&t289 + 1), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t289 + 2), ((uint8_t)0ULL));
        gm_l33 = t289;
        void * t290 = (void *)((uint8_t *)&gm_l33);
        uint64_t t291 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t292;
        GM_ST(void *, (uint8_t *)&t292, (void *)(((uint8_t *)t290 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t292 + 8, (uintptr_t)(t291));
        gm_b0_1 t293 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t288, t292);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t294 = gm_l31;
        gm_b16_8 t295 = GM_LD(gm_b16_8, ((uint8_t *)gm_c397a852g56));
        gm_closure t296 = t294;
        gm_node *ccx297 = t296.cx;
        gm_node cn298; { gm_node *f = gm_find(cx, 587034433); if (f) { cn298 = *f; cn298.next = ccx297; ccx297 = &cn298; } }
        void * t299 = t296.code;
        gm_b0_1 t300;
        if (GM_PTR_TAGGED(t299)) {
            ((void (*)(gm_b16_8, uint8_t))GM_PTR_UNTAG(t299))(t295, ((uint8_t)3ULL));
        } else {
            t300 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8, uint8_t))t299)(t296.env, ccx297, NULL, t295, ((uint8_t)3ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t301 = (void *)((uint8_t *)&F.l29);
        uint8_t t302 = gm_f_wasm_code_bc5fj3i(((uint8_t)105ULL));
        gm_t5liq177ejcou t303;
        GM_ST(uint8_t, ((uint8_t *)&t303 + 0), t302);
        GM_ST(uint8_t, ((uint8_t *)&t303 + 1), ((uint8_t)1ULL));
        gm_l34 = t303;
        void * t304 = (void *)((uint8_t *)&gm_l34);
        uint64_t t305 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t306;
        GM_ST(void *, (uint8_t *)&t306, (void *)(((uint8_t *)t304 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t306 + 8, (uintptr_t)(t305));
        gm_b0_1 t307 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t301, t306);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t308 = gm_l0;
        gm_b16_8 t309 = GM_LD(gm_b16_8, (((uint8_t *)t308) + 16));
        gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&t309));
        gm_l35 = t310;
        gm_l36 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t312 = gm_l36;
                uint64_t t313 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                uint8_t t314 = (t312 < t313);
                if (!t314) {
                    goto gm_lb33;
                }
                {
                    {
                        uint64_t t315 = gm_l36;
                        void * t316 = GM_LD(void *, ((uint8_t *)&gm_l35));
                        uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                        uint64_t t318 = gm_l36;
                        gm_t72botj6mlufl t319 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t316) + (uintptr_t)t318 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l136 + 0), t315);
                        GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l136 + 8), t319);
                    }
                    {
                        {
                            uint64_t t320 = GM_LD(uint64_t, ((uint8_t *)&gm_l136));
                            gm_l37 = t320;
                            memmove(((uint8_t *)&F.l38), (((uint8_t *)&gm_l136) + 8), 56);
                            gm_tmn7n0n9raou5 t321 = GM_LD(gm_tmn7n0n9raou5, (((uint8_t *)&F.l38) + 16));
                            uint8_t t322 = GM_LD(uint8_t, (((uint8_t *)&t321) + 0));
                            uint8_t t323 = (uint8_t)(!(t322 == ((uint8_t)2ULL)));
                            gm_tmn7n0n9raou5 t324;
                            GM_ST(uint8_t, (uint8_t *)&t324 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t324 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t324 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t324 + 0), ((uint8_t)2ULL));
                            if (t323) {
                                gm_l138 = ((uint8_t)1);
                            } else {
                                uint64_t t325 = GM_LD(uint64_t, ((((uint8_t *)&F.l38) + 32) + 8));
                                uint8_t t326 = ((t325 == ((uint64_t)0ULL)));
                                gm_l138 = t326;
                            }
                            uint8_t t327 = gm_l138;
                            if (t327) {
                                gm_l137 = ((uint8_t)1);
                            } else {
                                void * t328 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t329 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t330 = gm_l37;
                                if ((uintptr_t)t330 >= (uintptr_t)(t329)) gm_trap_index((uintptr_t)t330, t329, gm_srcigoiei37ooh3, 121, 59);
                                uint8_t t331 = GM_LD(uint8_t, (((uint8_t *)t328) + (uintptr_t)t330 * 1));
                                uint8_t t332 = (uint8_t)!t331;
                                gm_l137 = t332;
                            }
                            uint8_t t333 = gm_l137;
                            if (t333) {
                                goto gm_lb35;
                            }
                            gm_closure t334 = gm_l31;
                            gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
                            gm_closure t336 = t334;
                            gm_node *ccx337 = t336.cx;
                            gm_node cn338; { gm_node *f = gm_find(cx, 587034433); if (f) { cn338 = *f; cn338.next = ccx337; ccx337 = &cn338; } }
                            void * t339 = t336.code;
                            gm_b0_1 t340;
                            if (GM_PTR_TAGGED(t339)) {
                                ((void (*)(gm_b16_8, uint8_t))GM_PTR_UNTAG(t339))(t335, ((uint8_t)0ULL));
                            } else {
                                t340 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8, uint8_t))t339)(t336.env, ccx337, NULL, t335, ((uint8_t)0ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll311;
                            }
                            void * t341 = (void *)((uint8_t *)&F.l29);
                            void * t342 = gm_l0;
                            gm_b16_8 t343 = GM_LD(gm_b16_8, (((uint8_t *)&F.l38) + 32));
                            uint32_t t344 = gm_f_type_index_be23epu_sso7d0d((void *)NULL, cx, NULL, t342, t343);
                            if (gm_unw.kind) {
                                goto gm_ll311;
                            }
                            uint64_t t345 = (uint64_t)t344;
                            gm_b0_1 t346 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t341, t345);
                            if (gm_unw.kind) {
                                goto gm_ll311;
                            }
                            uint64_t t347 = gm_l30;
                            uint64_t r348; bool o349 = __builtin_add_overflow(t347, ((uint64_t)1ULL), &r348);
                            if (o349) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 124, 9);
                            uint64_t t350 = r348;
                            gm_l30 = t350;
                            void * t351 = GM_LD(void *, ((uint8_t *)&gm_l27));
                            uint64_t t352 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                            uint64_t t353 = gm_l37;
                            if ((uintptr_t)t353 >= (uintptr_t)(t352)) gm_trap_index((uintptr_t)t353, t352, gm_srcigoiei37ooh3, 125, 9);
                            uint32_t t354 = gm_l28;
                            GM_ST(uint32_t, (((uint8_t *)t351) + (uintptr_t)t353 * 4), t354);
                            uint32_t t355 = gm_l28;
                            uint32_t r356; bool o357 = __builtin_add_overflow(t355, ((uint32_t)1ULL), &r356);
                            if (o357) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 126, 9);
                            uint32_t t358 = r356;
                            gm_l28 = t358;
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 120, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t359 = gm_l36;
                uint64_t t360 = (uint64_t)((uint64_t)t359 + (uint64_t)((uint64_t)1ULL));
                gm_l36 = t360;
            }
        }
        goto gm_ls361;
gm_ll311:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb33; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb35; }
        }
        goto gm_lad;
gm_ls361:;
gm_lb33:;
    }
    {
        gm_trqfvmjtt4sij t362;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t362, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l39 = t362;
        void * t363 = (void *)((uint8_t *)&F.l39);
        uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t365 = (uint64_t)t364;
        gm_b0_1 t366 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t363, t365);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t367 = gm_l1;
        gm_l40 = t367;
        gm_l41 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t369 = gm_l41;
                uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                uint8_t t371 = (t369 < t370);
                if (!t371) {
                    goto gm_lb38;
                }
                {
                    void * t372 = GM_LD(void *, ((uint8_t *)&gm_l40));
                    uint64_t t373 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                    uint64_t t374 = gm_l41;
                    {
                        {
                            memmove(((uint8_t *)&F.l42), (((uint8_t *)t372) + (uintptr_t)t374 * 424), 424);
                            void * t375 = GM_LD(void *, ((uint8_t *)&gm_l27));
                            uint64_t t376 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                            uint32_t t377 = GM_LD(uint32_t, ((uint8_t *)&F.l42));
                            if ((uintptr_t)t377 >= (uintptr_t)(t376)) gm_trap_index((uintptr_t)t377, t376, gm_srcigoiei37ooh3, 131, 9);
                            uint32_t t378 = gm_l28;
                            GM_ST(uint32_t, (((uint8_t *)t375) + (uintptr_t)t377 * 4), t378);
                            uint32_t t379 = gm_l28;
                            uint32_t r380; bool o381 = __builtin_add_overflow(t379, ((uint32_t)1ULL), &r380);
                            if (o381) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 132, 9);
                            uint32_t t382 = r380;
                            gm_l28 = t382;
                            void * t383 = (void *)((uint8_t *)&F.l39);
                            void * t384 = gm_l0;
                            void * t385 = gm_l0;
                            void * t386 = GM_LD(void *, (((uint8_t *)t385) + 16));
                            uint64_t t387 = GM_LD(uint64_t, ((((uint8_t *)t385) + 16) + 8));
                            uint32_t t388 = GM_LD(uint32_t, ((uint8_t *)&F.l42));
                            if ((uintptr_t)t388 >= (uintptr_t)(t387)) gm_trap_index((uintptr_t)t388, t387, gm_srcigoiei37ooh3, 133, 47);
                            gm_b16_8 t389 = GM_LD(gm_b16_8, ((((uint8_t *)t386) + (uintptr_t)t388 * 56) + 32));
                            uint32_t t390 = gm_f_type_index_be23epu_sso7d0d((void *)NULL, cx, NULL, t384, t389);
                            if (gm_unw.kind) {
                                goto gm_ll368;
                            }
                            uint64_t t391 = (uint64_t)t390;
                            gm_b0_1 t392 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t383, t391);
                            if (gm_unw.kind) {
                                goto gm_ll368;
                            }
                            goto gm_lb41;
                        }
gm_lb42:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 130, 5);
                    }
gm_lb41:;
                }
gm_lb40:;
                uint64_t t393 = gm_l41;
                uint64_t t394 = (uint64_t)((uint64_t)t393 + (uint64_t)((uint64_t)1ULL));
                gm_l41 = t394;
            }
        }
        goto gm_ls395;
gm_ll368:;
        if (gm_unw.frame == &F.h && gm_unw.label == 7) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb38; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb40; }
        }
        goto gm_lad;
gm_ls395:;
gm_lb38:;
        gm_trqfvmjtt4sij t396;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t396, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l43 = t396;
        F.l44 = ((uint32_t)0ULL);
        uint64_t t397 = gm_l3;
        gm_b16_8 t398 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t397, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klqsv7u6rqp)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l45 = t398;
        gm_closure t399 = ((gm_closure){(void *)gm_f_symbol__cf6ggak, (void *)&F.h, cx});
        gm_l46 = t399;
        gm_closure t400 = gm_l46;
        gm_closure t401 = t400;
        gm_node *ccx402 = t401.cx;
        gm_node cn403; { gm_node *f = gm_find(cx, 587034433); if (f) { cn403 = *f; cn403.next = ccx402; ccx402 = &cn403; } }
        void * t404 = t401.code;
        uint32_t t405;
        if (GM_PTR_TAGGED(t404)) {
            t405 = ((uint32_t (*)(uint8_t, uint64_t))GM_PTR_UNTAG(t404))(((uint8_t)2ULL), ((uint64_t)16ULL));
        } else {
            t405 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint8_t, uint64_t))t404)(t401.env, ccx402, NULL, ((uint8_t)2ULL), ((uint64_t)16ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l47 = t405;
        void * t406 = (void *)((uint8_t *)&F.l43);
        gm_b0_1 t407 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t406, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_closure t408 = gm_l46;
        gm_closure t409 = t408;
        gm_node *ccx410 = t409.cx;
        gm_node cn411; { gm_node *f = gm_find(cx, 587034433); if (f) { cn411 = *f; cn411.next = ccx410; ccx410 = &cn411; } }
        void * t412 = t409.code;
        uint32_t t413;
        if (GM_PTR_TAGGED(t412)) {
            t413 = ((uint32_t (*)(uint8_t, uint64_t))GM_PTR_UNTAG(t412))(((uint8_t)2ULL), ((uint64_t)2ULL));
        } else {
            t413 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint8_t, uint64_t))t412)(t409.env, ccx410, NULL, ((uint8_t)2ULL), ((uint64_t)2ULL));
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l48 = t413;
        void * t414 = (void *)((uint8_t *)&F.l43);
        gm_b0_1 t415 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t414, ((uint64_t)1ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t416 = (void *)((uint8_t *)&F.l43);
        gm_b16_8 t417 = GM_LD(gm_b16_8, ((uint8_t *)gm_cl074tnvacc));
        gm_b0_1 t418 = gm_f_put_name_c2mhhe4_sso7d0d((void *)NULL, cx, NULL, t416, t417);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t419;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t419, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l49 = t419;
        gm_trqfvmjtt4sij t420;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t420, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l50 = t420;
        gm_l51 = ((uint32_t)0ULL);
        gm_trqfvmjtt4sij t421;
        gm_f_list_peq770b_sso7d0d((void *)&t421, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l52 = t421;
        gm_l53 = ((uint64_t)0ULL);
        void * t422 = gm_l0;
        gm_b16_8 t423 = GM_LD(gm_b16_8, (((uint8_t *)t422) + 16));
        gm_l54 = t423;
        gm_l55 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t425 = gm_l55;
                uint64_t t426 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                uint8_t t427 = (t425 < t426);
                if (!t427) {
                    goto gm_lb43;
                }
                {
                    void * t428 = GM_LD(void *, ((uint8_t *)&gm_l54));
                    uint64_t t429 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                    uint64_t t430 = gm_l55;
                    {
                        {
                            memmove(((uint8_t *)&F.l56), (((uint8_t *)t428) + (uintptr_t)t430 * 56), 56);
                            {
                                {
                                    uint8_t t431 = GM_LD(uint8_t, ((((uint8_t *)&F.l56) + 16) + 0));
                                    uint8_t t432 = (uint8_t)(t431 == ((uint8_t)1ULL));
                                    if (!t432) {
                                        goto gm_lb49;
                                    }
                                    gm_l139 = ((uint8_t)1);
                                    goto gm_lb48;
                                }
gm_lb49:;
                                {
                                    gm_l139 = ((uint8_t)0);
                                    goto gm_lb48;
                                }
gm_lb50:;
                                gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 156, 26);
                            }
gm_lb48:;
                            uint8_t t433 = gm_l139;
                            if (t433) {
                                uint64_t t434 = gm_l53;
                                uint64_t r435; bool o436 = __builtin_add_overflow(t434, ((uint64_t)1ULL), &r435);
                                if (o436) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 156, 47);
                                uint64_t t437 = r435;
                                gm_l53 = t437;
                            }
                            goto gm_lb46;
                        }
gm_lb47:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 156, 5);
                    }
gm_lb46:;
                }
gm_lb45:;
                uint64_t t438 = gm_l55;
                uint64_t t439 = (uint64_t)((uint64_t)t438 + (uint64_t)((uint64_t)1ULL));
                gm_l55 = t439;
            }
        }
gm_lb43:;
        void * t440 = (void *)((uint8_t *)&F.l49);
        uint64_t t441 = gm_l53;
        gm_b0_1 t442 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t440, t441);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t443 = gm_l0;
        gm_b16_8 t444 = GM_LD(gm_b16_8, (((uint8_t *)t443) + 16));
        gm_b16_8 t445 = GM_LD(gm_b16_8, ((uint8_t *)&t444));
        gm_l57 = t445;
        gm_l58 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t447 = gm_l58;
                    uint64_t t448 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                    uint8_t t449 = (t447 < t448);
                    if (!t449) {
                        goto gm_lb51;
                    }
                    {
                        {
                            uint64_t t450 = gm_l58;
                            void * t451 = GM_LD(void *, ((uint8_t *)&gm_l57));
                            uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                            uint64_t t453 = gm_l58;
                            gm_t72botj6mlufl t454 = GM_LD(gm_t72botj6mlufl, (((uint8_t *)t451) + (uintptr_t)t453 * 56));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l140 + 0), t450);
                            GM_ST(gm_t72botj6mlufl, ((uint8_t *)&gm_l140 + 8), t454);
                            {
                                {
                                    {
                                        {
                                            uint64_t t455 = GM_LD(uint64_t, ((uint8_t *)&gm_l140));
                                            gm_l59 = t455;
                                            memmove(((uint8_t *)&F.l60), (((uint8_t *)&gm_l140) + 8), 56);
                                            uint8_t t456 = GM_LD(uint8_t, (((uint8_t *)&F.l60) + 48));
                                            if (t456) {
                                                gm_l61 = ((uint64_t)32ULL);
                                            } else {
                                                uint8_t t457 = GM_LD(uint8_t, (((uint8_t *)&F.l60) + 24));
                                                if (t457) {
                                                    gm_l141 = ((uint64_t)4ULL);
                                                } else {
                                                    gm_l141 = ((uint64_t)2ULL);
                                                }
                                                uint64_t t458 = gm_l141;
                                                gm_l61 = t458;
                                            }
                                            {
                                                {
                                                    {
                                                        uint8_t t459 = GM_LD(uint8_t, ((((uint8_t *)&F.l60) + 16) + 0));
                                                        uint8_t t460 = (uint8_t)(t459 == ((uint8_t)0ULL));
                                                        if (!t460) {
                                                            goto gm_lb57;
                                                        }
                                                        void * t461 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                        uint64_t t462 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                        uint64_t t463 = gm_l59;
                                                        if ((uintptr_t)t463 >= (uintptr_t)(t462)) gm_trap_index((uintptr_t)t463, t462, gm_srcigoiei37ooh3, 161, 25);
                                                        uint32_t t464 = GM_LD(uint32_t, (((uint8_t *)t461) + (uintptr_t)t463 * 4));
                                                        uint8_t t465 = (!(t464 == ((uint32_t)4294967295ULL)));
                                                        if (t465) {
                                                            void * t466 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                            uint64_t t467 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                            uint64_t t468 = gm_l59;
                                                            if ((uintptr_t)t468 >= (uintptr_t)(t467)) gm_trap_index((uintptr_t)t468, t467, gm_srcigoiei37ooh3, 162, 17);
                                                            gm_closure t469 = gm_l46;
                                                            uint64_t t470 = gm_l61;
                                                            gm_closure t471 = t469;
                                                            gm_node *ccx472 = t471.cx;
                                                            gm_node cn473; { gm_node *f = gm_find(cx, 587034433); if (f) { cn473 = *f; cn473.next = ccx472; ccx472 = &cn473; } }
                                                            void * t474 = t471.code;
                                                            uint32_t t475;
                                                            if (GM_PTR_TAGGED(t474)) {
                                                                t475 = ((uint32_t (*)(uint8_t, uint64_t))GM_PTR_UNTAG(t474))(((uint8_t)0ULL), t470);
                                                            } else {
                                                                t475 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint8_t, uint64_t))t474)(t471.env, ccx472, NULL, ((uint8_t)0ULL), t470);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll446;
                                                            }
                                                            GM_ST(uint32_t, (((uint8_t *)t466) + (uintptr_t)t468 * 4), t475);
                                                            void * t476 = (void *)((uint8_t *)&F.l43);
                                                            void * t477 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                            uint64_t t478 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                            uint64_t t479 = gm_l59;
                                                            if ((uintptr_t)t479 >= (uintptr_t)(t478)) gm_trap_index((uintptr_t)t479, t478, gm_srcigoiei37ooh3, 163, 38);
                                                            uint32_t t480 = GM_LD(uint32_t, (((uint8_t *)t477) + (uintptr_t)t479 * 4));
                                                            uint64_t t481 = (uint64_t)t480;
                                                            gm_b0_1 t482 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t476, t481);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll446;
                                                            }
                                                            void * t483 = (void *)((uint8_t *)&F.l43);
                                                            gm_b16_8 t484 = GM_LD(gm_b16_8, ((uint8_t *)&F.l60));
                                                            gm_b0_1 t485 = gm_f_put_name_c2mhhe4_sso7d0d((void *)NULL, cx, NULL, t483, t484);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll446;
                                                            }
                                                        }
                                                        goto gm_lb56;
                                                    }
gm_lb57:;
                                                    {
                                                        uint8_t t486 = GM_LD(uint8_t, ((((uint8_t *)&F.l60) + 16) + 0));
                                                        uint8_t t487 = (uint8_t)(t486 == ((uint8_t)2ULL));
                                                        if (!t487) {
                                                            goto gm_lb58;
                                                        }
                                                        void * t488 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                        uint64_t t489 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                        uint64_t t490 = gm_l59;
                                                        if ((uintptr_t)t490 >= (uintptr_t)(t489)) gm_trap_index((uintptr_t)t490, t489, gm_srcigoiei37ooh3, 166, 27);
                                                        uint8_t t491 = GM_LD(uint8_t, (((uint8_t *)t488) + (uintptr_t)t490 * 1));
                                                        if (t491) {
                                                            void * t492 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                            uint64_t t493 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                            uint64_t t494 = gm_l59;
                                                            if ((uintptr_t)t494 >= (uintptr_t)(t493)) gm_trap_index((uintptr_t)t494, t493, gm_srcigoiei37ooh3, 167, 17);
                                                            gm_closure t495 = gm_l46;
                                                            uint64_t t496 = GM_LD(uint64_t, ((((uint8_t *)&F.l60) + 32) + 8));
                                                            uint8_t t497 = (t496 > ((uint64_t)0ULL));
                                                            if (t497) {
                                                                gm_l142 = ((uint8_t)0ULL);
                                                            } else {
                                                                gm_l142 = ((uint8_t)1ULL);
                                                            }
                                                            uint8_t t498 = gm_l142;
                                                            gm_closure t499 = t495;
                                                            gm_node *ccx500 = t499.cx;
                                                            gm_node cn501; { gm_node *f = gm_find(cx, 587034433); if (f) { cn501 = *f; cn501.next = ccx500; ccx500 = &cn501; } }
                                                            void * t502 = t499.code;
                                                            uint32_t t503;
                                                            if (GM_PTR_TAGGED(t502)) {
                                                                t503 = ((uint32_t (*)(uint8_t, uint64_t))GM_PTR_UNTAG(t502))(t498, ((uint64_t)16ULL));
                                                            } else {
                                                                t503 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint8_t, uint64_t))t502)(t499.env, ccx500, NULL, t498, ((uint64_t)16ULL));
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll446;
                                                            }
                                                            GM_ST(uint32_t, (((uint8_t *)t492) + (uintptr_t)t494 * 4), t503);
                                                            uint64_t t504 = GM_LD(uint64_t, ((((uint8_t *)&F.l60) + 32) + 8));
                                                            uint8_t t505 = (t504 > ((uint64_t)0ULL));
                                                            if (t505) {
                                                                void * t506 = (void *)((uint8_t *)&F.l43);
                                                                void * t507 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                                uint64_t t508 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                uint64_t t509 = gm_l59;
                                                                if ((uintptr_t)t509 >= (uintptr_t)(t508)) gm_trap_index((uintptr_t)t509, t508, gm_srcigoiei37ooh3, 168, 58);
                                                                uint32_t t510 = GM_LD(uint32_t, (((uint8_t *)t507) + (uintptr_t)t509 * 4));
                                                                uint64_t t511 = (uint64_t)t510;
                                                                gm_b0_1 t512 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t506, t511);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll446;
                                                                }
                                                            } else {
                                                                void * t513 = (void *)((uint8_t *)&F.l43);
                                                                gm_b16_8 t514 = GM_LD(gm_b16_8, ((uint8_t *)&F.l60));
                                                                gm_b0_1 t515 = gm_f_put_name_c2mhhe4_sso7d0d((void *)NULL, cx, NULL, t513, t514);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll446;
                                                                }
                                                            }
                                                        }
                                                        goto gm_lb56;
                                                    }
gm_lb58:;
                                                }
                                                {
                                                    {
                                                        uint8_t t516 = GM_LD(uint8_t, ((((uint8_t *)&F.l60) + 16) + 0));
                                                        uint8_t t517 = (uint8_t)(t516 == ((uint8_t)1ULL));
                                                        if (!t517) {
                                                            goto gm_lb59;
                                                        }
                                                        uint32_t t518 = GM_LD(uint32_t, ((((uint8_t *)&F.l60) + 16) + 4));
                                                        gm_l62 = t518;
                                                        void * t519 = gm_l0;
                                                        void * t520 = GM_LD(void *, (((uint8_t *)t519) + 56));
                                                        uint64_t t521 = GM_LD(uint64_t, ((((uint8_t *)t519) + 56) + 8));
                                                        uint32_t t522 = gm_l62;
                                                        if ((uintptr_t)t522 >= (uintptr_t)(t521)) gm_trap_index((uintptr_t)t522, t521, gm_srcigoiei37ooh3, 171, 23);
                                                        void * t523 = (void *)(((uint8_t *)t520) + (uintptr_t)t522 * 112);
                                                        gm_l63 = t523;
                                                        void * t524 = gm_l63;
                                                        uint64_t t525 = GM_LD(uint64_t, (((uint8_t *)t524) + 40));
                                                        void * t526 = gm_l63;
                                                        uint64_t t527 = GM_LD(uint64_t, (((uint8_t *)t526) + 8));
                                                        uint64_t t528 = (uint64_t)t527;
                                                        uint64_t t529 = (t525 > t528 ? t525 : t528);
                                                        gm_l64 = t529;
                                                        uint64_t t530 = GM_LD(uint64_t, (((uint8_t *)&F.l60) + 8));
                                                        uint8_t t531 = (t530 > ((uint64_t)0ULL));
                                                        if (t531) {
                                                            gm_b16_8 t532 = GM_LD(gm_b16_8, ((uint8_t *)&F.l60));
                                                            gm_l65 = t532;
                                                        } else {
                                                            uint64_t t533 = gm_l59;
                                                            gm_t4ce0jd3tdro4 t534;
                                                            GM_ST(uint64_t, ((uint8_t *)&t534 + 0), t533);
                                                            gm_b16_8 t535 = gm_f_format_a5ho6po_sso7d0d((void *)NULL, cx, NULL, t534);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll446;
                                                            }
                                                            gm_b16_8 t536 = GM_LD(gm_b16_8, ((uint8_t *)&t535));
                                                            gm_l65 = t536;
                                                        }
                                                        void * t537 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                        uint64_t t538 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                        uint64_t t539 = gm_l59;
                                                        if ((uintptr_t)t539 >= (uintptr_t)(t538)) gm_trap_index((uintptr_t)t539, t538, gm_srcigoiei37ooh3, 174, 17);
                                                        gm_closure t540 = gm_l46;
                                                        uint64_t t541 = gm_l61;
                                                        gm_closure t542 = t540;
                                                        gm_node *ccx543 = t542.cx;
                                                        gm_node cn544; { gm_node *f = gm_find(cx, 587034433); if (f) { cn544 = *f; cn544.next = ccx543; ccx543 = &cn544; } }
                                                        void * t545 = t542.code;
                                                        uint32_t t546;
                                                        if (GM_PTR_TAGGED(t545)) {
                                                            t546 = ((uint32_t (*)(uint8_t, uint64_t))GM_PTR_UNTAG(t545))(((uint8_t)1ULL), t541);
                                                        } else {
                                                            t546 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint8_t, uint64_t))t545)(t542.env, ccx543, NULL, ((uint8_t)1ULL), t541);
                                                        }
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        GM_ST(uint32_t, (((uint8_t *)t537) + (uintptr_t)t539 * 4), t546);
                                                        void * t547 = (void *)((uint8_t *)&F.l43);
                                                        gm_b16_8 t548 = gm_l65;
                                                        gm_b0_1 t549 = gm_f_put_name_c2mhhe4_sso7d0d((void *)NULL, cx, NULL, t547, t548);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t550 = (void *)((uint8_t *)&F.l43);
                                                        uint32_t t551 = gm_l51;
                                                        uint64_t t552 = (uint64_t)t551;
                                                        gm_b0_1 t553 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t550, t552);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t554 = (void *)((uint8_t *)&F.l43);
                                                        gm_b0_1 t555 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t554, ((uint64_t)0ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t556 = (void *)((uint8_t *)&F.l43);
                                                        uint64_t t557 = gm_l64;
                                                        gm_b0_1 t558 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t556, t557);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        uint32_t t559 = gm_l51;
                                                        uint32_t r560; bool o561 = __builtin_add_overflow(t559, ((uint32_t)1ULL), &r560);
                                                        if (o561) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 179, 17);
                                                        uint32_t t562 = r560;
                                                        gm_l51 = t562;
                                                        void * t563 = gm_l63;
                                                        uint64_t t564 = GM_LD(uint64_t, ((((uint8_t *)t563) + 72) + 8));
                                                        uint8_t t565 = ((t564 == ((uint64_t)0ULL)));
                                                        if (t565) {
                                                            void * t566 = gm_l63;
                                                            gm_b16_8 t567 = GM_LD(gm_b16_8, ((uint8_t *)t566));
                                                            gm_b16_8 t568 = GM_LD(gm_b16_8, ((uint8_t *)&t567));
                                                            uint8_t t569 = gm_f_all_zero_e2qss3q(t568);
                                                            gm_l143 = t569;
                                                        } else {
                                                            gm_l143 = ((uint8_t)0);
                                                        }
                                                        uint8_t t570 = gm_l143;
                                                        gm_l66 = t570;
                                                        void * t571 = (void *)((uint8_t *)&F.l50);
                                                        {
                                                            {
                                                                uint8_t t572 = gm_l66;
                                                                if (!t572) {
                                                                    goto gm_lb61;
                                                                }
                                                                void * t573 = gm_l63;
                                                                uint8_t t574 = GM_LD(uint8_t, (((uint8_t *)t573) + 56));
                                                                uint8_t t575 = (uint8_t)!t574;
                                                                if (!t575) {
                                                                    goto gm_lb61;
                                                                }
                                                                gm_b16_8 t576;
                                                                GM_ST(void *, (uint8_t *)&t576, (void *)(gm_s80bjhkp33t2a));
                                                                GM_ST(uintptr_t, (uint8_t *)&t576 + 8, (uintptr_t)(4));
                                                                gm_l144 = t576;
                                                                goto gm_lb60;
                                                            }
gm_lb61:;
                                                            void * t577 = gm_l63;
                                                            uint8_t t578 = GM_LD(uint8_t, (((uint8_t *)t577) + 56));
                                                            if (t578) {
                                                                gm_b16_8 t579;
                                                                GM_ST(void *, (uint8_t *)&t579, (void *)(gm_skdlh41j251c6));
                                                                GM_ST(uintptr_t, (uint8_t *)&t579 + 8, (uintptr_t)(7));
                                                                gm_l145 = t579;
                                                            } else {
                                                                gm_b16_8 t580;
                                                                GM_ST(void *, (uint8_t *)&t580, (void *)(gm_s2c267emk2nni));
                                                                GM_ST(uintptr_t, (uint8_t *)&t580 + 8, (uintptr_t)(5));
                                                                gm_l145 = t580;
                                                            }
                                                            gm_b16_8 t581 = gm_l145;
                                                            gm_l144 = t581;
                                                        }
gm_lb60:;
                                                        gm_b16_8 t582 = gm_l144;
                                                        gm_b16_8 t583 = gm_l65;
                                                        gm_t6j6smj7qoctu t584;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t584 + 0), t582);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t584 + 16), t583);
                                                        gm_b16_8 t585 = gm_f_format_ahgk48j_sso7d0d((void *)NULL, cx, NULL, &t584);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        gm_b16_8 t586 = GM_LD(gm_b16_8, ((uint8_t *)&t585));
                                                        gm_b0_1 t587 = gm_f_put_name_c2mhhe4_sso7d0d((void *)NULL, cx, NULL, t571, t586);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t588 = (void *)((uint8_t *)&F.l50);
                                                        void * t589 = gm_l63;
                                                        uint64_t t590 = GM_LD(uint64_t, (((uint8_t *)t589) + 48));
                                                        uint32_t t591 = (uint32_t)gm_ctz(((unsigned __int128)(uint64_t)(t590) & (((unsigned __int128)1 << 64) - 1)), 64);
                                                        uint64_t t592 = (uint64_t)t591;
                                                        gm_b0_1 t593 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t588, t592);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t594 = (void *)((uint8_t *)&F.l50);
                                                        gm_b0_1 t595 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t594, ((uint64_t)0ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t596 = (void *)((uint8_t *)&F.l49);
                                                        gm_tpvg3mjn3dp06 t597;
                                                        GM_ST(uint8_t, ((uint8_t *)&t597 + 0), ((uint8_t)0ULL));
                                                        GM_ST(uint8_t, ((uint8_t *)&t597 + 1), ((uint8_t)65ULL));
                                                        GM_ST(uint8_t, ((uint8_t *)&t597 + 2), ((uint8_t)0ULL));
                                                        GM_ST(uint8_t, ((uint8_t *)&t597 + 3), ((uint8_t)11ULL));
                                                        gm_l67 = t597;
                                                        void * t598 = (void *)((uint8_t *)&gm_l67);
                                                        uint64_t t599 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                        gm_b16_8 t600;
                                                        GM_ST(void *, (uint8_t *)&t600, (void *)(((uint8_t *)t598 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                        GM_ST(uintptr_t, (uint8_t *)&t600 + 8, (uintptr_t)(t599));
                                                        gm_b0_1 t601 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t596, t600);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t602 = (void *)((uint8_t *)&F.l49);
                                                        uint64_t t603 = gm_l64;
                                                        gm_b0_1 t604 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t602, t603);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        uint64_t t605 = GM_LD(uint64_t, (((uint8_t *)&F.l49) + 8));
                                                        gm_l68 = t605;
                                                        void * t606 = (void *)((uint8_t *)&F.l49);
                                                        void * t607 = gm_l63;
                                                        gm_b16_8 t608 = GM_LD(gm_b16_8, ((uint8_t *)t607));
                                                        gm_b16_8 t609 = GM_LD(gm_b16_8, ((uint8_t *)&t608));
                                                        gm_b0_1 t610 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t606, t609);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll446;
                                                        }
                                                        void * t611 = gm_l63;
                                                        uint64_t t612 = GM_LD(uint64_t, (((uint8_t *)t611) + 8));
                                                        uint64_t t613 = (uint64_t)t612;
                                                        gm_l70 = t613;
                                                        uint64_t t614 = gm_l64;
                                                        gm_l69 = t614;
                                                        {
                                                            for (;;) {
                                                                uint64_t t616 = gm_l70;
                                                                uint64_t t617 = gm_l69;
                                                                uint8_t t618 = (t616 < t617);
                                                                if (!t618) {
                                                                    goto gm_lb62;
                                                                }
                                                                {
                                                                    {
                                                                        {
                                                                            void * t619 = (void *)((uint8_t *)&F.l49);
                                                                            gm_b0_1 t620 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t619, ((uint8_t)0ULL));
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ll615;
                                                                            }
                                                                            goto gm_lb65;
                                                                        }
gm_lb66:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 188, 17);
                                                                    }
gm_lb65:;
                                                                }
gm_lb64:;
                                                                uint64_t t621 = gm_l70;
                                                                uint64_t t622 = (uint64_t)((uint64_t)t621 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l70 = t622;
                                                            }
                                                        }
                                                        goto gm_ls623;
gm_ll615:;
                                                        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
                                                        if (gm_unw.kind == GM_BREAK) {
                                                        gm_unw.kind = GM_NONE; goto gm_lb62; }
                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                        gm_unw.kind = GM_NONE; goto gm_lb64; }
                                                        }
                                                        goto gm_ll446;
gm_ls623:;
gm_lb62:;
                                                        void * t624 = gm_l63;
                                                        gm_b16_8 t625 = GM_LD(gm_b16_8, (((uint8_t *)t624) + 72));
                                                        gm_l71 = t625;
                                                        gm_l72 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t627 = gm_l72;
                                                                uint64_t t628 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                                                                uint8_t t629 = (t627 < t628);
                                                                if (!t629) {
                                                                    goto gm_lb67;
                                                                }
                                                                {
                                                                    void * t630 = GM_LD(void *, ((uint8_t *)&gm_l71));
                                                                    uint64_t t631 = GM_LD(uint64_t, (((uint8_t *)&gm_l71) + 8));
                                                                    uint64_t t632 = gm_l72;
                                                                    {
                                                                        {
                                                                            {
                                                                                memmove(((uint8_t *)&gm_l73), (((uint8_t *)t630) + (uintptr_t)t632 * 24), 24);
                                                                            }
                                                                            void * t633 = gm_l0;
                                                                            uint32_t t634 = GM_LD(uint32_t, (((uint8_t *)&gm_l73) + 8));
                                                                            uint8_t t635 = gm_f_is_function_8o841uo(t633, t634);
                                                                            gm_l74 = t635;
                                                                            {
                                                                                void * t636 = (void *)((uint8_t *)&F.l52);
                                                                                uint8_t t637 = gm_l74;
                                                                                if (t637) {
                                                                                    gm_l146 = ((uint8_t)2ULL);
                                                                                } else {
                                                                                    gm_l146 = ((uint8_t)5ULL);
                                                                                }
                                                                                uint8_t t638 = gm_l146;
                                                                                uint64_t t639 = gm_l68;
                                                                                uint64_t t640 = GM_LD(uint64_t, ((uint8_t *)&gm_l73));
                                                                                uint64_t t641 = (uint64_t)t640;
                                                                                uint64_t r642; bool o643 = __builtin_add_overflow(t639, t641, &r642);
                                                                                if (o643) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 191, 100);
                                                                                uint64_t t644 = r642;
                                                                                uint32_t t645 = GM_LD(uint32_t, (((uint8_t *)&gm_l73) + 8));
                                                                                int64_t t646 = GM_LD(int64_t, (((uint8_t *)&gm_l73) + 16));
                                                                                gm_t7cpju6gsoq8i t647;
                                                                                GM_ST(uint8_t, (uint8_t *)&t647 + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&t647 + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&t647 + 4, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&t647 + 20, 0);
                                                                                GM_ST(uint8_t, ((uint8_t *)&t647 + 0), t638);
                                                                                GM_ST(uint64_t, ((uint8_t *)&t647 + 8), t644);
                                                                                GM_ST(uint32_t, ((uint8_t *)&t647 + 16), t645);
                                                                                GM_ST(int64_t, ((uint8_t *)&t647 + 24), t646);
                                                                                gm_b0_1 t648 = gm_f_push_mgiuutp_sso7d0d((void *)NULL, cx, NULL, t636, &t647);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll626;
                                                                                }
                                                                            }
                                                                            uint8_t t649 = gm_l74;
                                                                            uint8_t t650 = (uint8_t)!t649;
                                                                            if (t650) {
                                                                                gm_l147 = ((uint8_t)1);
                                                                            } else {
                                                                                int64_t t651 = GM_LD(int64_t, (((uint8_t *)&gm_l73) + 16));
                                                                                uint8_t t652 = ((t651 == ((int64_t)0LL)));
                                                                                gm_l147 = t652;
                                                                            }
                                                                            uint8_t t653 = gm_l147;
                                                                            gm_f_insist_vokri9m(t653);
                                                                            goto gm_lb70;
                                                                        }
gm_lb71:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 189, 17);
                                                                    }
gm_lb70:;
                                                                }
gm_lb69:;
                                                                uint64_t t654 = gm_l72;
                                                                uint64_t t655 = (uint64_t)((uint64_t)t654 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l72 = t655;
                                                            }
                                                        }
                                                        goto gm_ls656;
gm_ll626:;
                                                        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
                                                        if (gm_unw.kind == GM_BREAK) {
                                                        gm_unw.kind = GM_NONE; goto gm_lb67; }
                                                        if (gm_unw.kind == GM_CONTINUE) {
                                                        gm_unw.kind = GM_NONE; goto gm_lb69; }
                                                        }
                                                        goto gm_ll446;
gm_ls656:;
gm_lb67:;
                                                        goto gm_lb56;
                                                    }
gm_lb59:;
                                                }
                                                {
                                                    gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 160, 9);
                                                }
                                            }
gm_lb56:;
                                        }
                                        {
                                            goto gm_lb54;
                                        }
                                    }
gm_lb55:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 158, 5);
                                }
                            }
gm_lb54:;
                        }
                    }
gm_lb53:;
                }
                {
                    uint64_t t657 = gm_l58;
                    uint64_t t658 = (uint64_t)((uint64_t)t657 + (uint64_t)((uint64_t)1ULL));
                    gm_l58 = t658;
                }
            }
        }
        goto gm_ls659;
gm_ll446:;
        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb51; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb53; }
        }
        goto gm_lad;
gm_ls659:;
gm_lb51:;
    }
    {
        gm_l76 = ((uint64_t)0ULL);
        uint64_t t660 = GM_LD(uint64_t, (((uint8_t *)&F.l52) + 8));
        gm_l75 = t660;
        {
            for (;;) {
                uint64_t t662 = gm_l76;
                uint64_t t663 = gm_l75;
                uint8_t t664 = (t662 < t663);
                if (!t664) {
                    goto gm_lb72;
                }
                {
                    {
                        {
                            uint64_t t665 = gm_l76;
                            gm_l77 = t665;
                            void * t666 = GM_LD(void *, ((uint8_t *)&F.l52));
                            uint64_t t667 = GM_LD(uint64_t, (((uint8_t *)&F.l52) + 8));
                            uint64_t t668 = gm_l77;
                            if ((uintptr_t)t668 >= (uintptr_t)(t667)) gm_trap_index((uintptr_t)t668, t667, gm_srcigoiei37ooh3, 197, 35);
                            void * t669 = GM_LD(void *, ((uint8_t *)&gm_l45));
                            uint64_t t670 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                            void * t671 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t672 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            void * t673 = GM_LD(void *, ((uint8_t *)&F.l52));
                            uint64_t t674 = GM_LD(uint64_t, (((uint8_t *)&F.l52) + 8));
                            uint64_t t675 = gm_l77;
                            if ((uintptr_t)t675 >= (uintptr_t)(t674)) gm_trap_index((uintptr_t)t675, t674, gm_srcigoiei37ooh3, 197, 68);
                            uint32_t t676 = GM_LD(uint32_t, ((((uint8_t *)t673) + (uintptr_t)t675 * 32) + 16));
                            if ((uintptr_t)t676 >= (uintptr_t)(t672)) gm_trap_index((uintptr_t)t676, t672, gm_srcigoiei37ooh3, 197, 65);
                            uint32_t t677 = GM_LD(uint32_t, (((uint8_t *)t671) + (uintptr_t)t676 * 4));
                            if ((uintptr_t)t677 >= (uintptr_t)(t670)) gm_trap_index((uintptr_t)t677, t670, gm_srcigoiei37ooh3, 197, 58);
                            uint32_t t678 = GM_LD(uint32_t, (((uint8_t *)t669) + (uintptr_t)t677 * 4));
                            GM_ST(uint32_t, ((((uint8_t *)t666) + (uintptr_t)t668 * 32) + 16), t678);
                            goto gm_lb75;
                        }
gm_lb76:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 197, 5);
                    }
gm_lb75:;
                }
gm_lb74:;
                uint64_t t679 = gm_l76;
                uint64_t t680 = (uint64_t)((uint64_t)t679 + (uint64_t)((uint64_t)1ULL));
                gm_l76 = t680;
            }
        }
gm_lb72:;
        gm_trqfvmjtt4sij t681;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t681, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l78 = t681;
        void * t682 = (void *)((uint8_t *)&F.l78);
        uint64_t t683 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t684 = (uint64_t)t683;
        gm_b0_1 t685 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t682, t684);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t686;
        gm_f_list_peq770b_sso7d0d((void *)&t686, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l79 = t686;
        gm_b16_8 t687 = gm_l1;
        gm_l80 = t687;
        gm_l81 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t689 = gm_l81;
                uint64_t t690 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                uint8_t t691 = (t689 < t690);
                if (!t691) {
                    goto gm_lb77;
                }
                {
                    void * t692 = GM_LD(void *, ((uint8_t *)&gm_l80));
                    uint64_t t693 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                    uint64_t t694 = gm_l81;
                    {
                        {
                            memmove(((uint8_t *)&F.l82), (((uint8_t *)t692) + (uintptr_t)t694 * 424), 424);
                            void * t695 = (void *)((uint8_t *)&F.l78);
                            uint64_t t696 = GM_LD(uint64_t, ((((uint8_t *)&F.l82) + 8) + 8));
                            uint64_t t697 = (uint64_t)t696;
                            gm_b0_1 t698 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t695, t697);
                            if (gm_unw.kind) {
                                goto gm_ll688;
                            }
                            uint64_t t699 = GM_LD(uint64_t, (((uint8_t *)&F.l78) + 8));
                            gm_l83 = t699;
                            void * t700 = (void *)((uint8_t *)&F.l78);
                            gm_b16_8 t701 = GM_LD(gm_b16_8, (((uint8_t *)&F.l82) + 8));
                            gm_b16_8 t702 = GM_LD(gm_b16_8, ((uint8_t *)&t701));
                            gm_b0_1 t703 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t700, t702);
                            if (gm_unw.kind) {
                                goto gm_ll688;
                            }
                            gm_b16_8 t704 = GM_LD(gm_b16_8, (((uint8_t *)&F.l82) + 48));
                            gm_l84 = t704;
                            gm_l85 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t706 = gm_l85;
                                    uint64_t t707 = GM_LD(uint64_t, (((uint8_t *)&gm_l84) + 8));
                                    uint8_t t708 = (t706 < t707);
                                    if (!t708) {
                                        goto gm_lb82;
                                    }
                                    {
                                        void * t709 = GM_LD(void *, ((uint8_t *)&gm_l84));
                                        uint64_t t710 = GM_LD(uint64_t, (((uint8_t *)&gm_l84) + 8));
                                        uint64_t t711 = gm_l85;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&gm_l86), (((uint8_t *)t709) + (uintptr_t)t711 * 24), 24);
                                                }
                                                {
                                                    {
                                                        uint8_t t712 = GM_LD(uint8_t, ((((uint8_t *)&gm_l86) + 4) + 0));
                                                        uint8_t t713 = (uint8_t)(t712 == ((uint8_t)15ULL));
                                                        if (!t713) {
                                                            goto gm_lb88;
                                                        }
                                                        void * t714 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                        uint64_t t715 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                        void * t716 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                        uint64_t t717 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                        uint32_t t718 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                                        if ((uintptr_t)t718 >= (uintptr_t)(t717)) gm_trap_index((uintptr_t)t718, t717, gm_srcigoiei37ooh3, 207, 47);
                                                        uint32_t t719 = GM_LD(uint32_t, (((uint8_t *)t716) + (uintptr_t)t718 * 4));
                                                        if ((uintptr_t)t719 >= (uintptr_t)(t715)) gm_trap_index((uintptr_t)t719, t715, gm_srcigoiei37ooh3, 207, 40);
                                                        uint32_t t720 = GM_LD(uint32_t, (((uint8_t *)t714) + (uintptr_t)t719 * 4));
                                                        gm_ttovhfee8mf28 t721;
                                                        GM_ST(uint8_t, (uint8_t *)&t721 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t721 + 2, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t721 + 0), ((uint8_t)0ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&t721 + 4), t720);
                                                        gm_l148 = t721;
                                                        goto gm_lb87;
                                                    }
gm_lb88:;
                                                    {
                                                        uint8_t t722 = GM_LD(uint8_t, ((((uint8_t *)&gm_l86) + 4) + 0));
                                                        uint8_t t723 = (uint8_t)(t722 == ((uint8_t)16ULL));
                                                        if (!t723) {
                                                            goto gm_lb89;
                                                        }
                                                        void * t724 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                        uint64_t t725 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                        void * t726 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                        uint64_t t727 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                        uint32_t t728 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                                        if ((uintptr_t)t728 >= (uintptr_t)(t727)) gm_trap_index((uintptr_t)t728, t727, gm_srcigoiei37ooh3, 208, 54);
                                                        uint32_t t729 = GM_LD(uint32_t, (((uint8_t *)t726) + (uintptr_t)t728 * 4));
                                                        if ((uintptr_t)t729 >= (uintptr_t)(t725)) gm_trap_index((uintptr_t)t729, t725, gm_srcigoiei37ooh3, 208, 47);
                                                        uint32_t t730 = GM_LD(uint32_t, (((uint8_t *)t724) + (uintptr_t)t729 * 4));
                                                        gm_ttovhfee8mf28 t731;
                                                        GM_ST(uint8_t, (uint8_t *)&t731 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t731 + 2, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t731 + 0), ((uint8_t)1ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&t731 + 4), t730);
                                                        gm_l148 = t731;
                                                        goto gm_lb87;
                                                    }
gm_lb89:;
                                                    {
                                                        uint8_t t732 = GM_LD(uint8_t, ((((uint8_t *)&gm_l86) + 4) + 0));
                                                        uint8_t t733 = (uint8_t)(t732 == ((uint8_t)17ULL));
                                                        if (!t733) {
                                                            goto gm_lb90;
                                                        }
                                                        void * t734 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                        uint64_t t735 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                        void * t736 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                        uint64_t t737 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                        uint32_t t738 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                                        if ((uintptr_t)t738 >= (uintptr_t)(t737)) gm_trap_index((uintptr_t)t738, t737, gm_srcigoiei37ooh3, 209, 50);
                                                        uint32_t t739 = GM_LD(uint32_t, (((uint8_t *)t736) + (uintptr_t)t738 * 4));
                                                        if ((uintptr_t)t739 >= (uintptr_t)(t735)) gm_trap_index((uintptr_t)t739, t735, gm_srcigoiei37ooh3, 209, 43);
                                                        uint32_t t740 = GM_LD(uint32_t, (((uint8_t *)t734) + (uintptr_t)t739 * 4));
                                                        gm_ttovhfee8mf28 t741;
                                                        GM_ST(uint8_t, (uint8_t *)&t741 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t741 + 2, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t741 + 0), ((uint8_t)4ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&t741 + 4), t740);
                                                        gm_l148 = t741;
                                                        goto gm_lb87;
                                                    }
gm_lb90:;
                                                    {
                                                        uint8_t t742 = GM_LD(uint8_t, ((((uint8_t *)&gm_l86) + 4) + 0));
                                                        uint8_t t743 = (uint8_t)(t742 == ((uint8_t)18ULL));
                                                        if (!t743) {
                                                            goto gm_lb91;
                                                        }
                                                        uint32_t t744 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                                        gm_ttovhfee8mf28 t745;
                                                        GM_ST(uint8_t, (uint8_t *)&t745 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t745 + 2, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t745 + 0), ((uint8_t)6ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&t745 + 4), t744);
                                                        gm_l148 = t745;
                                                        goto gm_lb87;
                                                    }
gm_lb91:;
                                                    {
                                                        uint8_t t746 = GM_LD(uint8_t, ((((uint8_t *)&gm_l86) + 4) + 0));
                                                        uint8_t t747 = (uint8_t)(t746 == ((uint8_t)19ULL));
                                                        if (!t747) {
                                                            goto gm_lb92;
                                                        }
                                                        uint32_t t748 = GM_LD(uint32_t, (((uint8_t *)&gm_l86) + 8));
                                                        uint8_t t749 = ((t748 == ((uint32_t)0ULL)));
                                                        if (t749) {
                                                            uint32_t t750 = gm_l47;
                                                            gm_l149 = t750;
                                                        } else {
                                                            uint32_t t751 = gm_l48;
                                                            gm_l149 = t751;
                                                        }
                                                        uint32_t t752 = gm_l149;
                                                        gm_ttovhfee8mf28 t753;
                                                        GM_ST(uint8_t, (uint8_t *)&t753 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t753 + 2, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t753 + 0), ((uint8_t)7ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&t753 + 4), t752);
                                                        gm_l148 = t753;
                                                        goto gm_lb87;
                                                    }
gm_lb92:;
                                                    {
                                                        gm_b16_8 t754;
                                                        GM_ST(void *, (uint8_t *)&t754, (void *)(gm_sg48jlrfb2sv7));
                                                        GM_ST(uintptr_t, (uint8_t *)&t754 + 8, (uintptr_t)(41));
                                                        gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t754)), GM_LD(uintptr_t, ((uint8_t *)&t754) + 8), gm_srcigoiei37ooh3, 212, 22);
                                                    }
gm_lb93:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 206, 30);
                                                }
gm_lb87:;
                                                gm_ttovhfee8mf28 t755 = gm_l148;
                                                gm_l150 = t755;
                                                uint8_t t756 = GM_LD(uint8_t, ((uint8_t *)&gm_l150));
                                                gm_l87 = t756;
                                                uint32_t t757 = GM_LD(uint32_t, (((uint8_t *)&gm_l150) + 4));
                                                gm_l88 = t757;
                                                {
                                                    void * t758 = (void *)((uint8_t *)&F.l79);
                                                    uint8_t t759 = gm_l87;
                                                    uint64_t t760 = gm_l83;
                                                    uint32_t t761 = GM_LD(uint32_t, ((uint8_t *)&gm_l86));
                                                    uint64_t t762 = (uint64_t)t761;
                                                    uint64_t r763; bool o764 = __builtin_add_overflow(t760, t762, &r763);
                                                    if (o764) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 214, 56);
                                                    uint64_t t765 = r763;
                                                    uint32_t t766 = gm_l88;
                                                    int64_t t767 = GM_LD(int64_t, (((uint8_t *)&gm_l86) + 16));
                                                    gm_t7cpju6gsoq8i t768;
                                                    GM_ST(uint8_t, (uint8_t *)&t768 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t768 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t768 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t768 + 20, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t768 + 0), t759);
                                                    GM_ST(uint64_t, ((uint8_t *)&t768 + 8), t765);
                                                    GM_ST(uint32_t, ((uint8_t *)&t768 + 16), t766);
                                                    GM_ST(int64_t, ((uint8_t *)&t768 + 24), t767);
                                                    gm_b0_1 t769 = gm_f_push_mgiuutp_sso7d0d((void *)NULL, cx, NULL, t758, &t768);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll705;
                                                    }
                                                }
                                                goto gm_lb85;
                                            }
gm_lb86:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 205, 9);
                                        }
gm_lb85:;
                                    }
gm_lb84:;
                                    uint64_t t770 = gm_l85;
                                    uint64_t t771 = (uint64_t)((uint64_t)t770 + (uint64_t)((uint64_t)1ULL));
                                    gm_l85 = t771;
                                }
                            }
                            goto gm_ls772;
gm_ll705:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 14) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb82; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb84; }
                            }
                            goto gm_ll688;
gm_ls772:;
gm_lb82:;
                            goto gm_lb80;
                        }
gm_lb81:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 201, 5);
                    }
gm_lb80:;
                }
gm_lb79:;
                uint64_t t773 = gm_l81;
                uint64_t t774 = (uint64_t)((uint64_t)t773 + (uint64_t)((uint64_t)1ULL));
                gm_l81 = t774;
            }
        }
        goto gm_ls775;
gm_ll688:;
        if (gm_unw.frame == &F.h && gm_unw.label == 13) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb77; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb79; }
        }
        goto gm_lad;
gm_ls775:;
gm_lb77:;
    }
    {
        uint32_t t776 = F.l44;
        gm_l89 = t776;
        gm_l91 = ((uint64_t)0ULL);
        uint64_t t777 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_l90 = t777;
        {
            for (;;) {
                uint64_t t779 = gm_l91;
                uint64_t t780 = gm_l90;
                uint8_t t781 = (t779 < t780);
                if (!t781) {
                    goto gm_lb94;
                }
                {
                    {
                        {
                            uint64_t t782 = gm_l91;
                            gm_l92 = t782;
                            gm_closure t783 = gm_l46;
                            gm_closure t784 = t783;
                            gm_node *ccx785 = t784.cx;
                            gm_node cn786; { gm_node *f = gm_find(cx, 587034433); if (f) { cn786 = *f; cn786.next = ccx785; ccx785 = &cn786; } }
                            void * t787 = t784.code;
                            uint32_t t788;
                            if (GM_PTR_TAGGED(t787)) {
                                t788 = ((uint32_t (*)(uint8_t, uint64_t))GM_PTR_UNTAG(t787))(((uint8_t)3ULL), ((uint64_t)2ULL));
                            } else {
                                t788 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint8_t, uint64_t))t787)(t784.env, ccx785, NULL, ((uint8_t)3ULL), ((uint64_t)2ULL));
                            }
                            if (gm_unw.kind) {
                                goto gm_ll778;
                            }
                            void * t789 = (void *)((uint8_t *)&F.l43);
                            uint64_t t790 = gm_l92;
                            uint64_t t791 = (uint64_t)t790;
                            uint64_t r792; bool o793 = __builtin_add_overflow(((uint64_t)6ULL), t791, &r792);
                            if (o793) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 221, 26);
                            uint64_t t794 = r792;
                            gm_b0_1 t795 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t789, t794);
                            if (gm_unw.kind) {
                                goto gm_ll778;
                            }
                            goto gm_lb97;
                        }
gm_lb98:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 219, 5);
                    }
gm_lb97:;
                }
gm_lb96:;
                uint64_t t796 = gm_l91;
                uint64_t t797 = (uint64_t)((uint64_t)t796 + (uint64_t)((uint64_t)1ULL));
                gm_l91 = t797;
            }
        }
        goto gm_ls798;
gm_ll778:;
        if (gm_unw.frame == &F.h && gm_unw.label == 15) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb94; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb96; }
        }
        goto gm_lad;
gm_ls798:;
gm_lb94:;
        gm_trqfvmjtt4sij t799;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t799, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l93 = t799;
        void * t800 = (void *)((uint8_t *)&F.l93);
        void * t801 = gm_l0;
        uint64_t t802 = GM_LD(uint64_t, ((((uint8_t *)t801) + 368) + 8));
        uint64_t t803 = (uint64_t)t802;
        gm_b0_1 t804 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t800, t803);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t805 = gm_l0;
        gm_b16_8 t806 = GM_LD(gm_b16_8, (((uint8_t *)t805) + 368));
        gm_l94 = t806;
        gm_l95 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t808 = gm_l95;
                uint64_t t809 = GM_LD(uint64_t, (((uint8_t *)&gm_l94) + 8));
                uint8_t t810 = (t808 < t809);
                if (!t810) {
                    goto gm_lb99;
                }
                {
                    void * t811 = GM_LD(void *, ((uint8_t *)&gm_l94));
                    uint64_t t812 = GM_LD(uint64_t, (((uint8_t *)&gm_l94) + 8));
                    uint64_t t813 = gm_l95;
                    {
                        {
                            gm_b16_8 t814 = GM_LD(gm_b16_8, (((uint8_t *)t811) + (uintptr_t)t813 * 16));
                            gm_l96 = t814;
                            void * t815 = (void *)((uint8_t *)&F.l93);
                            gm_b0_1 t816 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t815, ((uint8_t)96ULL));
                            if (gm_unw.kind) {
                                goto gm_ll807;
                            }
                            uint64_t t817 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                            uint64_t x820 = t817;
                            uint64_t r818 = (uint64_t)(x820 - ((uint64_t)1ULL)); bool o819 = r818 > x820;
                            if (o819) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 227, 19);
                            uint64_t t821 = r818;
                            void * t822 = GM_LD(void *, ((uint8_t *)&gm_l96));
                            uint64_t t823 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                            uint64_t t824 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                            uint64_t x827 = t824;
                            uint64_t r825 = (uint64_t)(x827 - ((uint64_t)1ULL)); bool o826 = r825 > x827;
                            if (o826) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 227, 37);
                            uint64_t t828 = r825;
                            if ((uintptr_t)t828 >= (uintptr_t)(t823)) gm_trap_index((uintptr_t)t828, t823, gm_srcigoiei37ooh3, 227, 35);
                            uint8_t t829 = GM_LD(uint8_t, (((uint8_t *)t822) + (uintptr_t)t828 * 1));
                            uint8_t t830 = ((t829 == ((uint8_t)58ULL)));
                            if (t830) {
                                gm_l151 = ((uint64_t)0ULL);
                            } else {
                                gm_l151 = ((uint64_t)1ULL);
                            }
                            uint64_t t831 = gm_l151;
                            uint64_t x834 = t821;
                            uint64_t r832 = (uint64_t)(x834 - t831); bool o833 = r832 > x834;
                            if (o833) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 227, 19);
                            uint64_t t835 = r832;
                            gm_l97 = t835;
                            void * t836 = (void *)((uint8_t *)&F.l93);
                            uint64_t t837 = gm_l97;
                            uint64_t t838 = (uint64_t)t837;
                            gm_b0_1 t839 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t836, t838);
                            if (gm_unw.kind) {
                                goto gm_ll807;
                            }
                            gm_l99 = ((uint64_t)0ULL);
                            uint64_t t840 = gm_l97;
                            gm_l98 = t840;
                            {
                                for (;;) {
                                    uint64_t t842 = gm_l99;
                                    uint64_t t843 = gm_l98;
                                    uint8_t t844 = (t842 < t843);
                                    if (!t844) {
                                        goto gm_lb104;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t845 = gm_l99;
                                                gm_l100 = t845;
                                                void * t846 = (void *)((uint8_t *)&F.l93);
                                                void * t847 = GM_LD(void *, ((uint8_t *)&gm_l96));
                                                uint64_t t848 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                                                uint64_t t849 = gm_l100;
                                                if ((uintptr_t)t849 >= (uintptr_t)(t848)) gm_trap_index((uintptr_t)t849, t848, gm_srcigoiei37ooh3, 229, 51);
                                                uint8_t t850 = GM_LD(uint8_t, (((uint8_t *)t847) + (uintptr_t)t849 * 1));
                                                uint8_t t851 = gm_f_wasm_code_bc5fj3i(t850);
                                                gm_b0_1 t852 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t846, t851);
                                                if (gm_unw.kind) {
                                                    goto gm_ll841;
                                                }
                                                goto gm_lb107;
                                            }
gm_lb108:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 229, 9);
                                        }
gm_lb107:;
                                    }
gm_lb106:;
                                    uint64_t t853 = gm_l99;
                                    uint64_t t854 = (uint64_t)((uint64_t)t853 + (uint64_t)((uint64_t)1ULL));
                                    gm_l99 = t854;
                                }
                            }
                            goto gm_ls855;
gm_ll841:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 17) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb104; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb106; }
                            }
                            goto gm_ll807;
gm_ls855:;
gm_lb104:;
                            void * t856 = (void *)((uint8_t *)&F.l93);
                            uint64_t t857 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                            uint64_t x860 = t857;
                            uint64_t r858 = (uint64_t)(x860 - ((uint64_t)1ULL)); bool o859 = r858 > x860;
                            if (o859) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 230, 30);
                            uint64_t t861 = r858;
                            uint64_t t862 = gm_l97;
                            uint64_t x865 = t861;
                            uint64_t r863 = (uint64_t)(x865 - t862); bool o864 = r863 > x865;
                            if (o864) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 230, 30);
                            uint64_t t866 = r863;
                            uint64_t t867 = (uint64_t)t866;
                            gm_b0_1 t868 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t856, t867);
                            if (gm_unw.kind) {
                                goto gm_ll807;
                            }
                            uint64_t t869 = gm_l97;
                            uint64_t r870; bool o871 = __builtin_add_overflow(t869, ((uint64_t)1ULL), &r870);
                            if (o871) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 231, 12);
                            uint64_t t872 = r870;
                            uint64_t t873 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                            uint8_t t874 = (t872 < t873);
                            if (t874) {
                                void * t875 = (void *)((uint8_t *)&F.l93);
                                void * t876 = GM_LD(void *, ((uint8_t *)&gm_l96));
                                uint64_t t877 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                                uint64_t t878 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                                uint64_t x881 = t878;
                                uint64_t r879 = (uint64_t)(x881 - ((uint64_t)1ULL)); bool o880 = r879 > x881;
                                if (o880) gm_trap("integer overflow in `-`", gm_srcigoiei37ooh3, 231, 56);
                                uint64_t t882 = r879;
                                if ((uintptr_t)t882 >= (uintptr_t)(t877)) gm_trap_index((uintptr_t)t882, t877, gm_srcigoiei37ooh3, 231, 54);
                                uint8_t t883 = GM_LD(uint8_t, (((uint8_t *)t876) + (uintptr_t)t882 * 1));
                                uint8_t t884 = gm_f_wasm_code_bc5fj3i(t883);
                                gm_b0_1 t885 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t875, t884);
                                if (gm_unw.kind) {
                                    goto gm_ll807;
                                }
                            }
                            goto gm_lb102;
                        }
gm_lb103:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 225, 5);
                    }
gm_lb102:;
                }
gm_lb101:;
                uint64_t t886 = gm_l95;
                uint64_t t887 = (uint64_t)((uint64_t)t886 + (uint64_t)((uint64_t)1ULL));
                gm_l95 = t887;
            }
        }
        goto gm_ls888;
gm_ll807:;
        if (gm_unw.frame == &F.h && gm_unw.label == 16) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb99; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb101; }
        }
        goto gm_lad;
gm_ls888:;
gm_lb99:;
    }
    {
        gm_trqfvmjtt4sij t889;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t889, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l101 = t889;
        void * t890 = (void *)((uint8_t *)&F.l101);
        uint64_t t891 = GM_LD(uint64_t, (((uint8_t *)&F.l78) + 8));
        uint64_t t892 = GM_LD(uint64_t, (((uint8_t *)&F.l49) + 8));
        uint64_t r893; bool o894 = __builtin_add_overflow(t891, t892, &r893);
        if (o894) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 234, 17);
        uint64_t t895 = r893;
        uint64_t t896 = GM_LD(uint64_t, (((uint8_t *)&F.l43) + 8));
        uint64_t r897; bool o898 = __builtin_add_overflow(t895, t896, &r897);
        if (o898) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 234, 17);
        uint64_t t899 = r897;
        uint64_t r900; bool o901 = __builtin_add_overflow(t899, ((uint64_t)4096ULL), &r900);
        if (o901) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 234, 17);
        uint64_t t902 = r900;
        gm_b0_1 t903 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t890, t902);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t904 = (void *)((uint8_t *)&F.l101);
        gm_t2doi72kmmlil t905;
        GM_ST(uint8_t, ((uint8_t *)&t905 + 0), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 1), ((uint8_t)97ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 2), ((uint8_t)115ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 3), ((uint8_t)109ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 4), ((uint8_t)1ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 5), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 6), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t905 + 7), ((uint8_t)0ULL));
        gm_l102 = t905;
        void * t906 = (void *)((uint8_t *)&gm_l102);
        uint64_t t907 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t908;
        GM_ST(void *, (uint8_t *)&t908, (void *)(((uint8_t *)t906 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t908 + 8, (uintptr_t)(t907));
        gm_b0_1 t909 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t904, t908);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t910 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t911 = GM_LD(gm_b16_8, ((uint8_t *)&F.l93));
        gm_b16_8 t912 = GM_LD(gm_b16_8, ((uint8_t *)&t911));
        gm_b0_1 t913 = gm_f_put_wasm_section_6p32c46_sso7d0d((void *)NULL, cx, NULL, t910, ((uint8_t)1ULL), t912);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t914;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t914, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l103 = t914;
        void * t915 = (void *)((uint8_t *)&F.l103);
        uint64_t t916 = gm_l30;
        gm_b0_1 t917 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t915, t916);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t918 = (void *)((uint8_t *)&F.l103);
        gm_b16_8 t919 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
        gm_b16_8 t920 = GM_LD(gm_b16_8, ((uint8_t *)&t919));
        gm_b0_1 t921 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t918, t920);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t922 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t923 = GM_LD(gm_b16_8, ((uint8_t *)&F.l103));
        gm_b16_8 t924 = GM_LD(gm_b16_8, ((uint8_t *)&t923));
        gm_b0_1 t925 = gm_f_put_wasm_section_6p32c46_sso7d0d((void *)NULL, cx, NULL, t922, ((uint8_t)2ULL), t924);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t926 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t927 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
        gm_b16_8 t928 = GM_LD(gm_b16_8, ((uint8_t *)&t927));
        gm_b0_1 t929 = gm_f_put_wasm_section_6p32c46_sso7d0d((void *)NULL, cx, NULL, t926, ((uint8_t)3ULL), t928);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t930 = (void *)((uint8_t *)&F.l101);
        uint8_t t931 = gm_f_wasm_code_bc5fj3i(((uint8_t)108ULL));
        gm_to0h0s1jvvfsp t932;
        GM_ST(uint8_t, ((uint8_t *)&t932 + 0), ((uint8_t)1ULL));
        GM_ST(uint8_t, ((uint8_t *)&t932 + 1), t931);
        GM_ST(uint8_t, ((uint8_t *)&t932 + 2), ((uint8_t)1ULL));
        GM_ST(uint8_t, ((uint8_t *)&t932 + 3), ((uint8_t)66ULL));
        GM_ST(uint8_t, ((uint8_t *)&t932 + 4), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t932 + 5), ((uint8_t)11ULL));
        gm_l104 = t932;
        void * t933 = (void *)((uint8_t *)&gm_l104);
        uint64_t t934 = ((uintptr_t)((uint64_t)6ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t935;
        GM_ST(void *, (uint8_t *)&t935, (void *)(((uint8_t *)t933 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t935 + 8, (uintptr_t)(t934));
        gm_b0_1 t936 = gm_f_put_wasm_section_6p32c46_sso7d0d((void *)NULL, cx, NULL, t930, ((uint8_t)6ULL), t935);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t937 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t938 = GM_LD(gm_b16_8, ((uint8_t *)&F.l78));
        gm_b16_8 t939 = GM_LD(gm_b16_8, ((uint8_t *)&t938));
        gm_b0_1 t940 = gm_f_put_wasm_section_6p32c46_sso7d0d((void *)NULL, cx, NULL, t937, ((uint8_t)10ULL), t939);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t941 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t942 = GM_LD(gm_b16_8, ((uint8_t *)&F.l49));
        gm_b16_8 t943 = GM_LD(gm_b16_8, ((uint8_t *)&t942));
        gm_b0_1 t944 = gm_f_put_wasm_section_6p32c46_sso7d0d((void *)NULL, cx, NULL, t941, ((uint8_t)11ULL), t943);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t945 = gm_l2;
        gm_l105 = t945;
        gm_l106 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t947 = gm_l106;
                uint64_t t948 = GM_LD(uint64_t, (((uint8_t *)&gm_l105) + 8));
                uint8_t t949 = (t947 < t948);
                if (!t949) {
                    goto gm_lb109;
                }
                {
                    void * t950 = GM_LD(void *, ((uint8_t *)&gm_l105));
                    uint64_t t951 = GM_LD(uint64_t, (((uint8_t *)&gm_l105) + 8));
                    uint64_t t952 = gm_l106;
                    {
                        {
                            memmove(((uint8_t *)&F.l107), (((uint8_t *)t950) + (uintptr_t)t952 * 112), 112);
                            void * t953 = (void *)((uint8_t *)&F.l101);
                            gm_b16_8 t954 = GM_LD(gm_b16_8, ((uint8_t *)&F.l107));
                            gm_b16_8 t955 = GM_LD(gm_b16_8, (((uint8_t *)&F.l107) + 16));
                            gm_b16_8 t956 = GM_LD(gm_b16_8, ((uint8_t *)&t955));
                            gm_b0_1 t957 = gm_f_put_custom_hsmv0g5_sso7d0d((void *)NULL, cx, NULL, t953, t954, t956);
                            if (gm_unw.kind) {
                                goto gm_ll946;
                            }
                            goto gm_lb112;
                        }
gm_lb113:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 245, 5);
                    }
gm_lb112:;
                }
gm_lb111:;
                uint64_t t958 = gm_l106;
                uint64_t t959 = (uint64_t)((uint64_t)t958 + (uint64_t)((uint64_t)1ULL));
                gm_l106 = t959;
            }
        }
        goto gm_ls960;
gm_ll946:;
        if (gm_unw.frame == &F.h && gm_unw.label == 18) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb109; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb111; }
        }
        goto gm_lad;
gm_ls960:;
gm_lb109:;
    }
    {
        gm_trqfvmjtt4sij t961;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t961, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l108 = t961;
        void * t962 = (void *)((uint8_t *)&F.l108);
        gm_b0_1 t963 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t962, ((uint64_t)2ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t964;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t964, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l109 = t964;
        void * t965 = (void *)((uint8_t *)&F.l109);
        uint32_t t966 = gm_l51;
        uint64_t t967 = (uint64_t)t966;
        gm_b0_1 t968 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t965, t967);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t969 = (void *)((uint8_t *)&F.l109);
        gm_b16_8 t970 = GM_LD(gm_b16_8, ((uint8_t *)&F.l50));
        gm_b16_8 t971 = GM_LD(gm_b16_8, ((uint8_t *)&t970));
        gm_b0_1 t972 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t969, t971);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t973 = (void *)((uint8_t *)&F.l108);
        gm_b16_8 t974 = GM_LD(gm_b16_8, ((uint8_t *)&F.l109));
        gm_b16_8 t975 = GM_LD(gm_b16_8, ((uint8_t *)&t974));
        gm_b0_1 t976 = gm_f_put_wasm_section_6p32c46_sso7d0d((void *)NULL, cx, NULL, t973, ((uint8_t)5ULL), t975);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t977;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t977, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l110 = t977;
        void * t978 = (void *)((uint8_t *)&F.l110);
        uint32_t t979 = F.l44;
        uint64_t t980 = (uint64_t)t979;
        gm_b0_1 t981 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t978, t980);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t982 = (void *)((uint8_t *)&F.l110);
        gm_b16_8 t983 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
        gm_b16_8 t984 = GM_LD(gm_b16_8, ((uint8_t *)&t983));
        gm_b0_1 t985 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t982, t984);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t986 = (void *)((uint8_t *)&F.l108);
        gm_b16_8 t987 = GM_LD(gm_b16_8, ((uint8_t *)&F.l110));
        gm_b16_8 t988 = GM_LD(gm_b16_8, ((uint8_t *)&t987));
        gm_b0_1 t989 = gm_f_put_wasm_section_6p32c46_sso7d0d((void *)NULL, cx, NULL, t986, ((uint8_t)8ULL), t988);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t990 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t991;
        GM_ST(void *, (uint8_t *)&t991, (void *)(gm_snqrph78256p1));
        GM_ST(uintptr_t, (uint8_t *)&t991 + 8, (uintptr_t)(7));
        gm_b16_8 t992 = GM_LD(gm_b16_8, ((uint8_t *)&F.l108));
        gm_b16_8 t993 = GM_LD(gm_b16_8, ((uint8_t *)&t992));
        gm_b0_1 t994 = gm_f_put_custom_hsmv0g5_sso7d0d((void *)NULL, cx, NULL, t990, t991, t993);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t995 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t996;
        GM_ST(void *, (uint8_t *)&t996, (void *)(gm_sghhr4l4ghq7g));
        GM_ST(uintptr_t, (uint8_t *)&t996 + 8, (uintptr_t)(10));
        gm_b16_8 t997 = GM_LD(gm_b16_8, ((uint8_t *)&F.l79));
        gm_b16_8 t998 = GM_LD(gm_b16_8, ((uint8_t *)&t997));
        gm_b0_1 t999 = gm_f_put_relocs_1bb5t2o_sso7d0d((void *)NULL, cx, NULL, t995, t996, ((uint64_t)4ULL), t998);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t1000 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t1001;
        GM_ST(void *, (uint8_t *)&t1001, (void *)(gm_s8qfjbcmma6kj));
        GM_ST(uintptr_t, (uint8_t *)&t1001 + 8, (uintptr_t)(10));
        gm_b16_8 t1002 = GM_LD(gm_b16_8, ((uint8_t *)&F.l52));
        gm_b16_8 t1003 = GM_LD(gm_b16_8, ((uint8_t *)&t1002));
        gm_b0_1 t1004 = gm_f_put_relocs_1bb5t2o_sso7d0d((void *)NULL, cx, NULL, t1000, t1001, ((uint64_t)5ULL), t1003);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t1005 = gm_l2;
        gm_l111 = t1005;
        gm_l112 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t1007 = gm_l112;
                uint64_t t1008 = GM_LD(uint64_t, (((uint8_t *)&gm_l111) + 8));
                uint8_t t1009 = (t1007 < t1008);
                if (!t1009) {
                    goto gm_lb114;
                }
                {
                    {
                        uint64_t t1010 = gm_l112;
                        void * t1011 = GM_LD(void *, ((uint8_t *)&gm_l111));
                        uint64_t t1012 = GM_LD(uint64_t, (((uint8_t *)&gm_l111) + 8));
                        uint64_t t1013 = gm_l112;
                        gm_tiut22mttpf1c t1014 = GM_LD(gm_tiut22mttpf1c, (((uint8_t *)t1011) + (uintptr_t)t1013 * 112));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l152 + 0), t1010);
                        GM_ST(gm_tiut22mttpf1c, ((uint8_t *)&gm_l152 + 8), t1014);
                    }
                    {
                        {
                            uint64_t t1015 = GM_LD(uint64_t, ((uint8_t *)&gm_l152));
                            gm_l113 = t1015;
                            {
                                memmove(((uint8_t *)&F.l114), (((uint8_t *)&gm_l152) + 8), 112);
                            }
                            {
                                gm_trqfvmjtt4sij t1016;
                                gm_f_list_peq770b_sso7d0d((void *)&t1016, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll1006;
                                }
                                F.l115 = t1016;
                            }
                            gm_b16_8 t1017 = GM_LD(gm_b16_8, (((uint8_t *)&F.l114) + 72));
                            gm_l116 = t1017;
                            gm_l117 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t1019 = gm_l117;
                                    uint64_t t1020 = GM_LD(uint64_t, (((uint8_t *)&gm_l116) + 8));
                                    uint8_t t1021 = (t1019 < t1020);
                                    if (!t1021) {
                                        goto gm_lb119;
                                    }
                                    {
                                        void * t1022 = GM_LD(void *, ((uint8_t *)&gm_l116));
                                        uint64_t t1023 = GM_LD(uint64_t, (((uint8_t *)&gm_l116) + 8));
                                        uint64_t t1024 = gm_l117;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&gm_l118), (((uint8_t *)t1022) + (uintptr_t)t1024 * 32), 32);
                                                }
                                                uint8_t t1025 = GM_LD(uint8_t, (((uint8_t *)&gm_l118) + 16));
                                                if (t1025) {
                                                    uint32_t t1026 = gm_l89;
                                                    uint32_t t1027 = GM_LD(uint32_t, (((uint8_t *)&gm_l118) + 12));
                                                    uint32_t r1028; bool o1029 = __builtin_add_overflow(t1026, t1027, &r1028);
                                                    if (o1029) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 262, 66);
                                                    uint32_t t1030 = r1028;
                                                    gm_ttovhfee8mf28 t1031;
                                                    GM_ST(uint8_t, (uint8_t *)&t1031 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t1031 + 2, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t1031 + 0), ((uint8_t)9ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t1031 + 4), t1030);
                                                    gm_l153 = t1031;
                                                } else {
                                                    void * t1032 = gm_l0;
                                                    uint32_t t1033 = GM_LD(uint32_t, (((uint8_t *)&gm_l118) + 12));
                                                    uint8_t t1034 = gm_f_is_function_8o841uo(t1032, t1033);
                                                    if (t1034) {
                                                        gm_l154 = ((uint8_t)8ULL);
                                                    } else {
                                                        gm_l154 = ((uint8_t)5ULL);
                                                    }
                                                    uint8_t t1035 = gm_l154;
                                                    void * t1036 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                    uint64_t t1037 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                                                    uint32_t t1038 = GM_LD(uint32_t, (((uint8_t *)&gm_l118) + 12));
                                                    if ((uintptr_t)t1038 >= (uintptr_t)(t1037)) gm_trap_index((uintptr_t)t1038, t1037, gm_srcigoiei37ooh3, 262, 154);
                                                    uint32_t t1039 = GM_LD(uint32_t, (((uint8_t *)t1036) + (uintptr_t)t1038 * 4));
                                                    gm_ttovhfee8mf28 t1040;
                                                    GM_ST(uint8_t, (uint8_t *)&t1040 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t1040 + 2, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t1040 + 0), t1035);
                                                    GM_ST(uint32_t, ((uint8_t *)&t1040 + 4), t1039);
                                                    gm_l153 = t1040;
                                                }
                                                gm_ttovhfee8mf28 t1041 = gm_l153;
                                                gm_l155 = t1041;
                                                uint8_t t1042 = GM_LD(uint8_t, ((uint8_t *)&gm_l155));
                                                gm_l119 = t1042;
                                                uint32_t t1043 = GM_LD(uint32_t, (((uint8_t *)&gm_l155) + 4));
                                                gm_l120 = t1043;
                                                {
                                                    void * t1044 = (void *)((uint8_t *)&F.l115);
                                                    uint8_t t1045 = gm_l119;
                                                    uint64_t t1046 = GM_LD(uint64_t, ((uint8_t *)&gm_l118));
                                                    uint64_t t1047 = (uint64_t)t1046;
                                                    uint32_t t1048 = gm_l120;
                                                    int64_t t1049 = GM_LD(int64_t, (((uint8_t *)&gm_l118) + 24));
                                                    gm_t7cpju6gsoq8i t1050;
                                                    GM_ST(uint8_t, (uint8_t *)&t1050 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t1050 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t1050 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t1050 + 20, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t1050 + 0), t1045);
                                                    GM_ST(uint64_t, ((uint8_t *)&t1050 + 8), t1047);
                                                    GM_ST(uint32_t, ((uint8_t *)&t1050 + 16), t1048);
                                                    GM_ST(int64_t, ((uint8_t *)&t1050 + 24), t1049);
                                                    gm_b0_1 t1051 = gm_f_push_mgiuutp_sso7d0d((void *)NULL, cx, NULL, t1044, &t1050);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll1018;
                                                    }
                                                }
                                                goto gm_lb122;
                                            }
gm_lb123:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 261, 9);
                                        }
gm_lb122:;
                                    }
gm_lb121:;
                                    uint64_t t1052 = gm_l117;
                                    uint64_t t1053 = (uint64_t)((uint64_t)t1052 + (uint64_t)((uint64_t)1ULL));
                                    gm_l117 = t1053;
                                }
                            }
                            goto gm_ls1054;
gm_ll1018:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 20) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb119; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb121; }
                            }
                            goto gm_ll1006;
gm_ls1054:;
gm_lb119:;
                            gm_b16_8 t1055 = GM_LD(gm_b16_8, ((uint8_t *)&F.l115));
                            gm_closure t1056 = ((gm_closure){GM_PTR_TAG(gm_f_fn_8p8idoc), NULL, cx});
                            gm_f_sort_by_fe1djlv(t1055, t1056);
                            if (gm_unw.kind) {
                                goto gm_ll1006;
                            }
                            void * t1057 = (void *)((uint8_t *)&F.l101);
                            gm_b16_8 t1058 = GM_LD(gm_b16_8, ((uint8_t *)&F.l114));
                            gm_tnpifv20irnph t1059;
                            GM_ST(gm_b16_8, ((uint8_t *)&t1059 + 0), t1058);
                            gm_b16_8 t1060 = gm_f_format_kdqidfm_sso7d0d((void *)NULL, cx, NULL, t1059);
                            if (gm_unw.kind) {
                                goto gm_ll1006;
                            }
                            gm_b16_8 t1061 = GM_LD(gm_b16_8, ((uint8_t *)&t1060));
                            uint64_t t1062 = gm_l113;
                            uint64_t t1063 = (uint64_t)t1062;
                            uint64_t r1064; bool o1065 = __builtin_add_overflow(((uint64_t)6ULL), t1063, &r1064);
                            if (o1065) gm_trap("integer overflow in `+`", gm_srcigoiei37ooh3, 267, 58);
                            uint64_t t1066 = r1064;
                            gm_b16_8 t1067 = GM_LD(gm_b16_8, ((uint8_t *)&F.l115));
                            gm_b16_8 t1068 = GM_LD(gm_b16_8, ((uint8_t *)&t1067));
                            gm_b0_1 t1069 = gm_f_put_relocs_1bb5t2o_sso7d0d((void *)NULL, cx, NULL, t1057, t1061, t1066, t1068);
                            if (gm_unw.kind) {
                                goto gm_ll1006;
                            }
                            goto gm_lb117;
                        }
gm_lb118:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 259, 5);
                    }
gm_lb117:;
                }
gm_lb116:;
                uint64_t t1070 = gm_l112;
                uint64_t t1071 = (uint64_t)((uint64_t)t1070 + (uint64_t)((uint64_t)1ULL));
                gm_l112 = t1071;
            }
        }
        goto gm_ls1072;
gm_ll1006:;
        if (gm_unw.frame == &F.h && gm_unw.label == 19) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb114; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb116; }
        }
        goto gm_lad;
gm_ls1072:;
gm_lb114:;
    }
    {
        gm_trqfvmjtt4sij t1073;
        gm_f_list_epvducg_sso7d0d((void *)&t1073, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l121 = t1073;
        gm_b16_8 t1074;
        GM_ST(void *, (uint8_t *)&t1074, (void *)(gm_sfm6l8cjfpngl));
        GM_ST(uintptr_t, (uint8_t *)&t1074 + 8, (uintptr_t)(15));
        gm_b16_8 t1075;
        GM_ST(void *, (uint8_t *)&t1075, (void *)(gm_sd41m8r3ekflv));
        GM_ST(uintptr_t, (uint8_t *)&t1075 + 8, (uintptr_t)(19));
        gm_b16_8 t1076;
        GM_ST(void *, (uint8_t *)&t1076, (void *)(gm_s32qjl85ij016));
        GM_ST(uintptr_t, (uint8_t *)&t1076 + 8, (uintptr_t)(8));
        GM_ST(gm_b16_8, ((uint8_t *)&F.l122 + 0), t1074);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l122 + 16), t1075);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l122 + 32), t1076);
        gm_b16_8 t1077 = GM_LD(gm_b16_8, ((uint8_t *)&F.l122));
        gm_b16_8 t1078 = GM_LD(gm_b16_8, (((uint8_t *)&F.l122) + 16));
        gm_b16_8 t1079 = GM_LD(gm_b16_8, (((uint8_t *)&F.l122) + 32));
        gm_t9bmh80edou9c t1080;
        GM_ST(gm_b16_8, ((uint8_t *)&t1080 + 0), t1077);
        GM_ST(gm_b16_8, ((uint8_t *)&t1080 + 16), t1078);
        GM_ST(gm_b16_8, ((uint8_t *)&t1080 + 32), t1079);
        F.l123 = t1080;
        void * t1081 = (void *)((uint8_t *)&F.l123);
        uint64_t t1082 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t1083;
        GM_ST(void *, (uint8_t *)&t1083, (void *)(((uint8_t *)t1081 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t1083 + 8, (uintptr_t)(t1082));
        gm_l124 = t1083;
        gm_l125 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t1085 = gm_l125;
                uint64_t t1086 = GM_LD(uint64_t, (((uint8_t *)&gm_l124) + 8));
                uint8_t t1087 = (t1085 < t1086);
                if (!t1087) {
                    goto gm_lb124;
                }
                {
                    void * t1088 = GM_LD(void *, ((uint8_t *)&gm_l124));
                    uint64_t t1089 = GM_LD(uint64_t, (((uint8_t *)&gm_l124) + 8));
                    uint64_t t1090 = gm_l125;
                    {
                        {
                            gm_b16_8 t1091 = GM_LD(gm_b16_8, (((uint8_t *)t1088) + (uintptr_t)t1090 * 16));
                            gm_l126 = t1091;
                            void * t1092 = (void *)((uint8_t *)&F.l121);
                            gm_b16_8 t1093 = gm_l126;
                            gm_b0_1 t1094 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t1092, t1093);
                            if (gm_unw.kind) {
                                goto gm_ll1084;
                            }
                            goto gm_lb127;
                        }
gm_lb128:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 270, 5);
                    }
gm_lb127:;
                }
gm_lb126:;
                uint64_t t1095 = gm_l125;
                uint64_t t1096 = (uint64_t)((uint64_t)t1095 + (uint64_t)((uint64_t)1ULL));
                gm_l125 = t1096;
            }
        }
        goto gm_ls1097;
gm_ll1084:;
        if (gm_unw.frame == &F.h && gm_unw.label == 21) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb124; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb126; }
        }
        goto gm_lad;
gm_ls1097:;
gm_lb124:;
        void * t1098 = gm_l0;
        uint8_t t1099 = GM_LD(uint8_t, (((uint8_t *)t1098) + 408));
        if (t1099) {
            void * t1100 = (void *)((uint8_t *)&F.l121);
            gm_b16_8 t1101;
            GM_ST(void *, (uint8_t *)&t1101, (void *)(gm_s01q8kiui0q78));
            GM_ST(uintptr_t, (uint8_t *)&t1101 + 8, (uintptr_t)(7));
            gm_b0_1 t1102 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t1100, t1101);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_trqfvmjtt4sij t1103;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t1103, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l127 = t1103;
        void * t1104 = (void *)((uint8_t *)&F.l127);
        uint64_t t1105 = GM_LD(uint64_t, (((uint8_t *)&F.l121) + 8));
        uint64_t t1106 = (uint64_t)t1105;
        gm_b0_1 t1107 = gm_f_put_uleb_c25dts7_sso7d0d((void *)NULL, cx, NULL, t1104, t1106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t1108 = GM_LD(gm_b16_8, ((uint8_t *)&F.l121));
        gm_l128 = t1108;
        gm_l129 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t1110 = gm_l129;
                uint64_t t1111 = GM_LD(uint64_t, (((uint8_t *)&gm_l128) + 8));
                uint8_t t1112 = (t1110 < t1111);
                if (!t1112) {
                    goto gm_lb129;
                }
                {
                    void * t1113 = GM_LD(void *, ((uint8_t *)&gm_l128));
                    uint64_t t1114 = GM_LD(uint64_t, (((uint8_t *)&gm_l128) + 8));
                    uint64_t t1115 = gm_l129;
                    {
                        {
                            gm_b16_8 t1116 = GM_LD(gm_b16_8, (((uint8_t *)t1113) + (uintptr_t)t1115 * 16));
                            gm_l130 = t1116;
                            void * t1117 = (void *)((uint8_t *)&F.l127);
                            gm_b0_1 t1118 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t1117, ((uint8_t)43ULL));
                            if (gm_unw.kind) {
                                goto gm_ll1109;
                            }
                            void * t1119 = (void *)((uint8_t *)&F.l127);
                            gm_b16_8 t1120 = gm_l130;
                            gm_b0_1 t1121 = gm_f_put_name_c2mhhe4_sso7d0d((void *)NULL, cx, NULL, t1119, t1120);
                            if (gm_unw.kind) {
                                goto gm_ll1109;
                            }
                            goto gm_lb132;
                        }
gm_lb133:;
                        gm_trap("no match arm matched the scrutinee", gm_srcigoiei37ooh3, 274, 5);
                    }
gm_lb132:;
                }
gm_lb131:;
                uint64_t t1122 = gm_l129;
                uint64_t t1123 = (uint64_t)((uint64_t)t1122 + (uint64_t)((uint64_t)1ULL));
                gm_l129 = t1123;
            }
        }
        goto gm_ls1124;
gm_ll1109:;
        if (gm_unw.frame == &F.h && gm_unw.label == 22) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb129; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb131; }
        }
        goto gm_lad;
gm_ls1124:;
gm_lb129:;
    }
    {
        void * t1125 = (void *)((uint8_t *)&F.l101);
        gm_b16_8 t1126;
        GM_ST(void *, (uint8_t *)&t1126, (void *)(gm_scca34uh5mv1c));
        GM_ST(uintptr_t, (uint8_t *)&t1126 + 8, (uintptr_t)(15));
        gm_b16_8 t1127 = GM_LD(gm_b16_8, ((uint8_t *)&F.l127));
        gm_b16_8 t1128 = GM_LD(gm_b16_8, ((uint8_t *)&t1127));
        gm_b0_1 t1129 = gm_f_put_custom_hsmv0g5_sso7d0d((void *)NULL, cx, NULL, t1125, t1126, t1128);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memmove(gm_out, ((uint8_t *)&F.l101), 40);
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
