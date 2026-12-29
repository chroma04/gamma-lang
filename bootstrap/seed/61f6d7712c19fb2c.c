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
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[8]; } gm_c1erfstgsme_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c20nmmudpfs_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c9cafgnsrud_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_4_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cka88d5t8lu_3_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cnohofor2q6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[16]; const void *f4; uint8_t f5[16]; const void *f6; uint8_t f7[16]; const void *f8; uint8_t f9[16]; const void *f10; uint8_t f11[16]; const void *f12; uint8_t f13[16]; } gm_cq0v3rhocjc_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_csd3p6j3fi7_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cssal36m00k_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k0aq559hoc3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k2od9r55rik_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3c218cno4u_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4tm38v6sfg_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k51ttiui002_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5f5kjfl5dk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k70n01rs29g_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k7cjf51u3fi_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k7kk46pp0jh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8dmoq8md82_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kc70899lq6o_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kce4fe0gaus_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ke178bocvsk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kifue1f6r1h_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjkuevct1f7_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kk1slciupfb_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km3j4oudi9q_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kn8hdnj2l6l_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knf3q4t272v_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_koi7tji8th6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_koj9d40hk9h_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kokqjn8bicr_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_koppb8p0sr4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_koq1fec7o7c_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_krqndqjm3aq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ks377mio4lg_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ks8uc9groec_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksf28ih9po7_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kt9q4ej0ohh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktf9u7pvqna_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktlhnahslvt_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kuj8c90m0p6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kupfgni7mgp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kv68sf5221h_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kvep4ch2i5q_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
gm_t3mf58gv9kf3n gm_dt3t1u951rul_sihmrkv_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dt3t1u951rul_sihmrkv_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_h3ujpb1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_piee3rm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_rb4acgi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern const uint8_t gm_c040dhjtnqe[3] __attribute__((aligned(1)));
extern const uint8_t gm_c053o7qte86[15] __attribute__((aligned(1)));
extern const uint8_t gm_c0qnbsji8r6[16] __attribute__((aligned(1)));
extern const uint8_t gm_c0tggmkj5d0[1] __attribute__((aligned(1)));
extern const uint8_t gm_c1a7su7cl2q[797] __attribute__((aligned(1)));
extern const gm_c1erfstgsme_t gm_c1erfstgsme[1] __attribute__((aligned(8)));
extern const uint8_t gm_c1n1qv5oass[24] __attribute__((aligned(1)));
extern const uint8_t gm_c1raaavlpm2[10] __attribute__((aligned(1)));
extern const gm_c20nmmudpfs_t gm_c20nmmudpfs[1] __attribute__((aligned(8)));
extern const uint8_t gm_c23k1krmdun[8] __attribute__((aligned(1)));
extern const uint8_t gm_c2clu5qlo92[15] __attribute__((aligned(1)));
extern const uint8_t gm_c2huomk81ef[16] __attribute__((aligned(1)));
extern const uint8_t gm_c2lt8b4esfv[4] __attribute__((aligned(1)));
extern const uint8_t gm_c2n30o6p5rm[4] __attribute__((aligned(1)));
extern const uint8_t gm_c30av4qfbt9[23] __attribute__((aligned(1)));
extern const uint8_t gm_c3je9nctmkk[7] __attribute__((aligned(1)));
extern const uint8_t gm_c3kocbd3l5h[4] __attribute__((aligned(1)));
extern const uint8_t gm_c3v935br7l4[39] __attribute__((aligned(1)));
extern const uint8_t gm_c4b5gel6971[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4bjacgqo1f[14] __attribute__((aligned(1)));
extern const uint8_t gm_c4kvb24l6bd[15] __attribute__((aligned(1)));
extern const uint8_t gm_c52r1if5c0d[9] __attribute__((aligned(1)));
extern const uint8_t gm_c56aucdvsfl[2] __attribute__((aligned(1)));
extern const uint8_t gm_c698icrakbf[10] __attribute__((aligned(1)));
extern const uint8_t gm_c6fnt0nq7td[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6g488uqdlc[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6j8058db1d[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7h71gauv3n[6] __attribute__((aligned(1)));
extern const uint8_t gm_c7t1lf9pblu[17] __attribute__((aligned(1)));
extern const uint8_t gm_c7ujc81tb8d[14] __attribute__((aligned(1)));
extern const uint8_t gm_c8eo4f724ve[13] __attribute__((aligned(1)));
extern const uint8_t gm_c8gbqs1el1o[5] __attribute__((aligned(1)));
extern const uint8_t gm_c8md0vijr66[9] __attribute__((aligned(1)));
extern const uint8_t gm_c8rjrj2vn2v[10] __attribute__((aligned(1)));
extern const uint8_t gm_c8s6pvak3q8[12] __attribute__((aligned(1)));
extern const uint8_t gm_c974hu6vu6h[11] __attribute__((aligned(1)));
extern const uint8_t gm_c976g7lfbn1[13] __attribute__((aligned(1)));
extern const uint8_t gm_c97ddtbimgk[20] __attribute__((aligned(1)));
extern const uint8_t gm_c9bddg2o6vl[17] __attribute__((aligned(1)));
extern const gm_c9cafgnsrud_t gm_c9cafgnsrud[1] __attribute__((aligned(8)));
extern const uint8_t gm_c9e90i436eq[12] __attribute__((aligned(1)));
extern const uint8_t gm_c9ipcrgg7b1[4] __attribute__((aligned(1)));
extern const uint8_t gm_c9ivqlrdgh5[12] __attribute__((aligned(1)));
extern const uint8_t gm_c9jchaiv2ur[6] __attribute__((aligned(1)));
extern const uint8_t gm_ca5ign4gosf[13] __attribute__((aligned(1)));
extern const uint8_t gm_cajrm882b9k[83] __attribute__((aligned(1)));
extern const uint8_t gm_can8b2cka31[21] __attribute__((aligned(1)));
extern const uint8_t gm_capce5uk8b6[15] __attribute__((aligned(1)));
extern const uint8_t gm_caqh3u0blfn[16] __attribute__((aligned(1)));
extern const uint8_t gm_cb99br80fsc[82] __attribute__((aligned(1)));
extern const uint8_t gm_cbjh9sk1tcb[175] __attribute__((aligned(1)));
extern const uint8_t gm_cbkngm2o96p[5] __attribute__((aligned(1)));
extern const uint8_t gm_cbrd7qaam49[11] __attribute__((aligned(1)));
extern const uint8_t gm_cc3iks1lr9m[15] __attribute__((aligned(1)));
extern const uint8_t gm_cc4khc2rmpn[24] __attribute__((aligned(1)));
extern const uint8_t gm_cc75jp5hpbv[4] __attribute__((aligned(1)));
extern const uint8_t gm_ccab6khnhmn[51] __attribute__((aligned(1)));
extern const uint8_t gm_ccb8g03q3co[13] __attribute__((aligned(1)));
extern const uint8_t gm_cceqph0g3ub[4] __attribute__((aligned(1)));
extern const uint8_t gm_ccg980jkcrh[1307] __attribute__((aligned(1)));
extern const uint8_t gm_cd8jnvl8ujg[10] __attribute__((aligned(1)));
extern const uint8_t gm_cdenlae5o5n[4] __attribute__((aligned(1)));
extern const uint8_t gm_cdfbeebsfpe[8] __attribute__((aligned(1)));
extern const uint8_t gm_cdkanebk3cv[11] __attribute__((aligned(1)));
extern const uint8_t gm_cdrhbmd9op5[15] __attribute__((aligned(1)));
extern const uint8_t gm_ce6mj8s0n1p[10] __attribute__((aligned(1)));
extern const uint8_t gm_ce9kahcvfp7[1] __attribute__((aligned(8)));
extern const uint8_t gm_cebrh712ku4[9] __attribute__((aligned(1)));
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const uint8_t gm_cel0duaak22[61] __attribute__((aligned(1)));
extern const uint8_t gm_cf43he6s9c4[3] __attribute__((aligned(1)));
extern const uint8_t gm_cf5nhunqlle[6] __attribute__((aligned(1)));
extern const uint8_t gm_cfdpblf0a9k[5] __attribute__((aligned(1)));
extern const uint8_t gm_cfkvti2s7oq[12] __attribute__((aligned(1)));
extern const uint8_t gm_cflf9dvklnj[4] __attribute__((aligned(1)));
extern const uint8_t gm_cftil4g103c[5] __attribute__((aligned(1)));
extern const uint8_t gm_cfuaut7oa51[4] __attribute__((aligned(1)));
extern const uint8_t gm_cg8kccif0rg[13] __attribute__((aligned(1)));
extern const uint8_t gm_cgacq6m02em[9] __attribute__((aligned(1)));
extern const gm_cgsmfcq937e_4_t gm_cgsmfcq937e_4[1] __attribute__((aligned(8)));
extern const uint8_t gm_ch01hdtnibn[13] __attribute__((aligned(1)));
extern const uint8_t gm_ch4t1ng8gsj[10] __attribute__((aligned(1)));
extern const uint8_t gm_chaq9rl4vvu[13] __attribute__((aligned(1)));
extern const uint8_t gm_chi829lc7qj[1] __attribute__((aligned(16)));
extern const uint8_t gm_ci303fjl6q3[10] __attribute__((aligned(1)));
extern const uint8_t gm_ci7lmabjiao[1] __attribute__((aligned(1)));
extern const uint8_t gm_cibj24dglm2[5] __attribute__((aligned(1)));
extern const uint8_t gm_cip1m933ees[18] __attribute__((aligned(1)));
extern const uint8_t gm_cj2569turei[6] __attribute__((aligned(1)));
extern const uint8_t gm_cj6hocvs91c[5] __attribute__((aligned(1)));
extern const uint8_t gm_cjau0k9jnb9[8] __attribute__((aligned(1)));
extern const uint8_t gm_cjf2gvuseof[9] __attribute__((aligned(1)));
extern const uint8_t gm_ck07ic6qkdb[3] __attribute__((aligned(1)));
extern const uint8_t gm_ck19roh26aa[13] __attribute__((aligned(1)));
extern const uint8_t gm_ck1elso50jm[12] __attribute__((aligned(1)));
extern const uint8_t gm_ck3j0r2lm3c[586] __attribute__((aligned(1)));
extern const uint8_t gm_ck4pksg2re9[4] __attribute__((aligned(1)));
extern const uint8_t gm_ck9qpls5vrv[9] __attribute__((aligned(1)));
extern const gm_cka88d5t8lu_3_t gm_cka88d5t8lu_3[1] __attribute__((aligned(8)));
extern const uint8_t gm_ckh0dpcur7l[16] __attribute__((aligned(1)));
extern const uint8_t gm_ckunbsrn0q4[4] __attribute__((aligned(1)));
extern const uint8_t gm_ckv4b3b2vir[10] __attribute__((aligned(1)));
extern const uint8_t gm_cl068ilmmnn[12] __attribute__((aligned(1)));
extern const uint8_t gm_cl5lsi5v3da[26] __attribute__((aligned(1)));
extern const uint8_t gm_clj5j4fe48r[28] __attribute__((aligned(1)));
extern const uint8_t gm_cllju3hn0st[10] __attribute__((aligned(1)));
extern const uint8_t gm_clqtohp2237[9] __attribute__((aligned(1)));
extern const uint8_t gm_cm4l0jfiiu4[14] __attribute__((aligned(1)));
extern const uint8_t gm_cmlbdu53mlm[15] __attribute__((aligned(1)));
extern const uint8_t gm_cmnvl4hv2j1[22] __attribute__((aligned(1)));
extern const uint8_t gm_cmoa94k7or4[20] __attribute__((aligned(1)));
extern const gm_cnohofor2q6_t gm_cnohofor2q6[1] __attribute__((aligned(8)));
extern const uint8_t gm_cobl3ovkhve[6] __attribute__((aligned(1)));
extern const uint8_t gm_cobmatgahr2[12] __attribute__((aligned(1)));
extern const uint8_t gm_coriqdvruni[17] __attribute__((aligned(1)));
extern const uint8_t gm_cos9sb6a9lb[23] __attribute__((aligned(1)));
extern const uint8_t gm_cotu7er5dhe[5] __attribute__((aligned(1)));
extern const uint8_t gm_cp32j5neo11[14] __attribute__((aligned(1)));
extern const uint8_t gm_cp35mgmo7du[10] __attribute__((aligned(1)));
extern const uint8_t gm_cpaqp63radj[12] __attribute__((aligned(1)));
extern const uint8_t gm_cpfds3vl5qm[11] __attribute__((aligned(1)));
extern const uint8_t gm_cpj4oe9o3oa[7] __attribute__((aligned(1)));
extern const uint8_t gm_cpk106ndf0n[5] __attribute__((aligned(1)));
extern const uint8_t gm_cprueqv60kg[1] __attribute__((aligned(1)));
extern const gm_cq0v3rhocjc_t gm_cq0v3rhocjc[1] __attribute__((aligned(8)));
extern const uint8_t gm_cq65b0igde0[8] __attribute__((aligned(1)));
extern const uint8_t gm_cqcd73fk01j[17] __attribute__((aligned(1)));
extern const uint8_t gm_cqth171db5e[5] __attribute__((aligned(1)));
extern const uint8_t gm_cr70jibs5dt[11] __attribute__((aligned(1)));
extern const uint8_t gm_crddmct55sq[8] __attribute__((aligned(1)));
extern const uint8_t gm_credf759dhv[29] __attribute__((aligned(1)));
extern const uint8_t gm_crgi5vjt5vo[12] __attribute__((aligned(1)));
extern const uint8_t gm_crisf10uaru[4] __attribute__((aligned(1)));
extern const uint8_t gm_crj72mh8evn[13] __attribute__((aligned(1)));
extern const uint8_t gm_crku0dulnqt[11] __attribute__((aligned(1)));
extern const uint8_t gm_crri3fcfba6[86] __attribute__((aligned(1)));
extern const uint8_t gm_cs33p3chbq6[3] __attribute__((aligned(1)));
extern const uint8_t gm_cs3bdjc9neb[11] __attribute__((aligned(1)));
extern const uint8_t gm_cs59p9rapuh[18] __attribute__((aligned(1)));
extern const uint8_t gm_cs5feb7nj6r[3] __attribute__((aligned(1)));
extern const uint8_t gm_cs7mo4s633e[4] __attribute__((aligned(1)));
extern const uint8_t gm_cs8it3e9mec[11] __attribute__((aligned(1)));
extern const gm_csd3p6j3fi7_t gm_csd3p6j3fi7[1] __attribute__((aligned(8)));
extern const uint8_t gm_csd5760s0js[1] __attribute__((aligned(1)));
extern const uint8_t gm_csrkjnntvpb[13] __attribute__((aligned(1)));
extern const uint8_t gm_csrs2siqj5e[7] __attribute__((aligned(1)));
extern const gm_cssal36m00k_t gm_cssal36m00k[1] __attribute__((aligned(8)));
extern const uint8_t gm_csu7k86qqgd[256] __attribute__((aligned(4)));
extern const uint8_t gm_csuk5s5ns14[9] __attribute__((aligned(1)));
extern const uint8_t gm_ct6asj8mekt[34] __attribute__((aligned(1)));
extern const uint8_t gm_cu04o97732p[7] __attribute__((aligned(1)));
extern const uint8_t gm_cuatq5eq33c[7] __attribute__((aligned(1)));
extern const uint8_t gm_cubqnpdse2d[4] __attribute__((aligned(1)));
extern const uint8_t gm_cuh831l01nh[11] __attribute__((aligned(1)));
extern const uint8_t gm_cunmn6cn3je[11] __attribute__((aligned(1)));
extern const uint8_t gm_cv27davra86[15] __attribute__((aligned(1)));
extern const uint8_t gm_cv88avb349r[4] __attribute__((aligned(1)));
extern const uint8_t gm_cvdcuck4f17[7] __attribute__((aligned(1)));
extern const uint8_t gm_cvri4sm2196[11] __attribute__((aligned(1)));
extern void *const gm_hd3t1u951rul_sihmrkv[];
extern void *const gm_hl0rv6t1kjg3_sso7d0d[];
extern void *const gm_hla29ksgbbgu[];
extern void *const gm_hlcmc42shhek_sso7d0d[];
extern const gm_k0aq559hoc3_t gm_k0aq559hoc3[1] __attribute__((aligned(8)));
extern const gm_k2od9r55rik_t gm_k2od9r55rik[1] __attribute__((aligned(8)));
extern const gm_k3c218cno4u_t gm_k3c218cno4u[1] __attribute__((aligned(8)));
extern const gm_k4tm38v6sfg_t gm_k4tm38v6sfg[1] __attribute__((aligned(8)));
extern const gm_k51ttiui002_t gm_k51ttiui002[1] __attribute__((aligned(8)));
extern const gm_k5f5kjfl5dk_t gm_k5f5kjfl5dk[1] __attribute__((aligned(8)));
extern const gm_k70n01rs29g_t gm_k70n01rs29g[1] __attribute__((aligned(8)));
extern const gm_k7cjf51u3fi_t gm_k7cjf51u3fi[1] __attribute__((aligned(8)));
extern const gm_k7kk46pp0jh_t gm_k7kk46pp0jh[1] __attribute__((aligned(8)));
extern const gm_k8dmoq8md82_t gm_k8dmoq8md82[1] __attribute__((aligned(8)));
extern const gm_kc70899lq6o_t gm_kc70899lq6o[1] __attribute__((aligned(8)));
extern const gm_kce4fe0gaus_t gm_kce4fe0gaus[1] __attribute__((aligned(8)));
extern const gm_ke178bocvsk_t gm_ke178bocvsk[1] __attribute__((aligned(8)));
extern const gm_kifue1f6r1h_t gm_kifue1f6r1h[1] __attribute__((aligned(8)));
extern const gm_kjkuevct1f7_t gm_kjkuevct1f7[1] __attribute__((aligned(8)));
extern const gm_kk1slciupfb_t gm_kk1slciupfb[1] __attribute__((aligned(8)));
extern const gm_km3j4oudi9q_t gm_km3j4oudi9q[1] __attribute__((aligned(8)));
extern const gm_kn8hdnj2l6l_t gm_kn8hdnj2l6l[1] __attribute__((aligned(8)));
extern const gm_knf3q4t272v_t gm_knf3q4t272v[1] __attribute__((aligned(8)));
extern const gm_koi7tji8th6_t gm_koi7tji8th6[1] __attribute__((aligned(8)));
extern const gm_koj9d40hk9h_t gm_koj9d40hk9h[1] __attribute__((aligned(8)));
extern const gm_kokqjn8bicr_t gm_kokqjn8bicr[1] __attribute__((aligned(8)));
extern const gm_koppb8p0sr4_t gm_koppb8p0sr4[1] __attribute__((aligned(8)));
extern const gm_koq1fec7o7c_t gm_koq1fec7o7c[1] __attribute__((aligned(8)));
extern const gm_krqndqjm3aq_t gm_krqndqjm3aq[1] __attribute__((aligned(8)));
extern const gm_ks377mio4lg_t gm_ks377mio4lg[1] __attribute__((aligned(8)));
extern const gm_ks8uc9groec_t gm_ks8uc9groec[1] __attribute__((aligned(8)));
extern const gm_ksf28ih9po7_t gm_ksf28ih9po7[1] __attribute__((aligned(8)));
extern const gm_kt9q4ej0ohh_t gm_kt9q4ej0ohh[1] __attribute__((aligned(8)));
extern const gm_ktf9u7pvqna_t gm_ktf9u7pvqna[1] __attribute__((aligned(8)));
extern const gm_ktlhnahslvt_t gm_ktlhnahslvt[1] __attribute__((aligned(8)));
extern const gm_kuj8c90m0p6_t gm_kuj8c90m0p6[1] __attribute__((aligned(8)));
extern const gm_kupfgni7mgp_t gm_kupfgni7mgp[1] __attribute__((aligned(8)));
extern const gm_kv68sf5221h_t gm_kv68sf5221h[1] __attribute__((aligned(8)));
extern const gm_kvep4ch2i5q_t gm_kvep4ch2i5q[1] __attribute__((aligned(8)));
extern const uint8_t gm_s014h3o6j2aj2[21];
extern const uint8_t gm_s01kpv06m7g4n[66];
extern const uint8_t gm_s01ofvj3chukm[10];
extern const uint8_t gm_s021pqnhopt43[5];
extern const uint8_t gm_s02419ud122hi[8];
extern const uint8_t gm_s026u6q948evn[5];
extern const uint8_t gm_s05c73jqfofl4[10];
extern const uint8_t gm_s05nac71n4vio[24];
extern const uint8_t gm_s064stgnpegia[23];
extern const uint8_t gm_s06m3met1mb9v[3];
extern const uint8_t gm_s08mr7037nglf[5];
extern const uint8_t gm_s09r5jslo2reb[13];
extern const uint8_t gm_s0c2823k4ul3o[17];
extern const uint8_t gm_s0d1hchv6cdbo[11];
extern const uint8_t gm_s0ekdv2e29auo[58];
extern const uint8_t gm_s0f5cdeg7p1hf[26];
extern const uint8_t gm_s0g6c2mg1vd79[39];
extern const uint8_t gm_s0iditmthmvpu[21];
extern const uint8_t gm_s0j2j9kdc2obh[17];
extern const uint8_t gm_s0k8snlvukl86[66];
extern const uint8_t gm_s0kbmt1jdfkkg[14];
extern const uint8_t gm_s0kvnv9teor3q[4];
extern const uint8_t gm_s0m07bui94rjq[8];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0nnk79up541r[32];
extern const uint8_t gm_s0pk9hes3k3ft[22];
extern const uint8_t gm_s0qfhsu29ohf6[14];
extern const uint8_t gm_s0utnufighdg5[6];
extern const uint8_t gm_s0vltqrmpakvk[17];
extern const uint8_t gm_s1084tnhppkas[9];
extern const uint8_t gm_s16dlpkbbl1iu[10];
extern const uint8_t gm_s1757p1g7h4me[42];
extern const uint8_t gm_s17ni4sgeebq4[14];
extern const uint8_t gm_s18c1qug5migb[16];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1b629p19p3qq[4];
extern const uint8_t gm_s1bpuqd44lur7[7];
extern const uint8_t gm_s1ctgkvj02ag0[34];
extern const uint8_t gm_s1fcd4t8vd2g5[30];
extern const uint8_t gm_s1fgdl7ip6gho[48];
extern const uint8_t gm_s1hqit71cp587[9];
extern const uint8_t gm_s1ibrsd5chnot[21];
extern const uint8_t gm_s1ika2tkjqt8k[46];
extern const uint8_t gm_s1jaan454qth6[19];
extern const uint8_t gm_s1jr736ro7ss3[4];
extern const uint8_t gm_s1lkj4ccibj5h[21];
extern const uint8_t gm_s1ok4m4mie9lk[6];
extern const uint8_t gm_s1pvh8pfrs3ir[7];
extern const uint8_t gm_s1vi9t33kmlrf[42];
extern const uint8_t gm_s20qcu4sv6mcn[19];
extern const uint8_t gm_s221m8qkvkf71[23];
extern const uint8_t gm_s24a8crr10uks[74];
extern const uint8_t gm_s24s9g8r9gc0v[7];
extern const uint8_t gm_s26crtotu14pn[3];
extern const uint8_t gm_s26emr7fhbmjr[22];
extern const uint8_t gm_s2aj4fqmgmn1n[67];
extern const uint8_t gm_s2aj89r6sdims[28];
extern const uint8_t gm_s2buj1uhvd9a3[12];
extern const uint8_t gm_s2e0u34gjtsqn[11];
extern const uint8_t gm_s2esb38j7hkqv[31];
extern const uint8_t gm_s2g22j1o1t23e[4];
extern const uint8_t gm_s2gnpj7k4l22n[2];
extern const uint8_t gm_s2haaj13v41fd[25];
extern const uint8_t gm_s2ht50jletjjv[23];
extern const uint8_t gm_s2iprgandb78l[8];
extern const uint8_t gm_s2k1sgfic8339[28];
extern const uint8_t gm_s2kc17j0uoe9m[23];
extern const uint8_t gm_s2ke5iso9cho7[18];
extern const uint8_t gm_s2mtoab140jp6[4];
extern const uint8_t gm_s2n2lt307s79e[40];
extern const uint8_t gm_s2q18esn6v4q4[17];
extern const uint8_t gm_s2r03t2n892pm[27];
extern const uint8_t gm_s310nl8k9dnl2[59];
extern const uint8_t gm_s31ag3l5et116[14];
extern const uint8_t gm_s3231a310mran[10];
extern const uint8_t gm_s32428dkdndn7[141];
extern const uint8_t gm_s32rhj249n222[10];
extern const uint8_t gm_s33ck0515nnu9[163];
extern const uint8_t gm_s34hhp1ucrags[12];
extern const uint8_t gm_s34o1ojfv2p3d[17];
extern const uint8_t gm_s36ugqba56le0[18];
extern const uint8_t gm_s379mj953qdjg[5];
extern const uint8_t gm_s38tls6kgrac3[19];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3ajneg0jdfi2[15];
extern const uint8_t gm_s3bif01ngrukj[3];
extern const uint8_t gm_s3brj349ts8fs[9];
extern const uint8_t gm_s3d0v42kavhv7[19];
extern const uint8_t gm_s3d91jdjen8gc[8];
extern const uint8_t gm_s3e9133b3pasn[3];
extern const uint8_t gm_s3hg5go4uihat[52];
extern const uint8_t gm_s3hk0qho201np[110];
extern const uint8_t gm_s3i94v2v4ifm3[17];
extern const uint8_t gm_s3jd29q0jj31m[71];
extern const uint8_t gm_s3jpgh4kdh4qh[15];
extern const uint8_t gm_s3k1sno8a2ipv[70];
extern const uint8_t gm_s3kfdt7s6c0hi[15];
extern const uint8_t gm_s3m02f8qohfqg[11];
extern const uint8_t gm_s3m3ekib8p27b[8];
extern const uint8_t gm_s3ml7p21f55q7[14];
extern const uint8_t gm_s3o5gaeteeggu[5];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3qkaiilgfm84[8];
extern const uint8_t gm_s3rph20cdvn0u[16];
extern const uint8_t gm_s3tqkqetpkgjr[84];
extern const uint8_t gm_s3vfg72f8aupk[20];
extern const uint8_t gm_s41bap0m04tt9[12];
extern const uint8_t gm_s41h7dv6tes4i[57];
extern const uint8_t gm_s42h828lb45uf[19];
extern const uint8_t gm_s42leeefoh88f[77];
extern const uint8_t gm_s43cq4krigs2b[10];
extern const uint8_t gm_s45ldp85kgo52[69];
extern const uint8_t gm_s4672be3dhb96[11];
extern const uint8_t gm_s4873mb1qbjh2[5];
extern const uint8_t gm_s487q6bd4pfu3[50];
extern const uint8_t gm_s495dkaeenato[9];
extern const uint8_t gm_s49bn4rn2il7d[26];
extern const uint8_t gm_s4a0fg71fp1qi[43];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4bovq0eevpad[23];
extern const uint8_t gm_s4ceg2s9rcn7a[8];
extern const uint8_t gm_s4dgh055v8im1[43];
extern const uint8_t gm_s4du6i4h6s7qo[32];
extern const uint8_t gm_s4dun9lv4h66e[4];
extern const uint8_t gm_s4e3q3n6msi6m[6];
extern const uint8_t gm_s4hj0beu8p6ao[27];
extern const uint8_t gm_s4i1bqj6ocsn8[42];
extern const uint8_t gm_s4ica9th0h3pb[54];
extern const uint8_t gm_s4j1eg5g5a64h[5];
extern const uint8_t gm_s4nhl7vcks0p4[7];
extern const uint8_t gm_s4odmq2thgja3[39];
extern const uint8_t gm_s4pv32nkh7r2r[11];
extern const uint8_t gm_s4qg9pu9r16jq[7];
extern const uint8_t gm_s4t1alq7juu7a[67];
extern const uint8_t gm_s4v8j7s5sr5c1[66];
extern const uint8_t gm_s504h3n407ncq[15];
extern const uint8_t gm_s50pmptf3idds[2];
extern const uint8_t gm_s52od60hi0cpi[21];
extern const uint8_t gm_s53ccf6bilp0b[4];
extern const uint8_t gm_s542rn9shphg8[16];
extern const uint8_t gm_s55bilge3vko0[13];
extern const uint8_t gm_s56n05s0kn0p9[27];
extern const uint8_t gm_s5a2m41g390kg[54];
extern const uint8_t gm_s5c1hnl87iu5m[9];
extern const uint8_t gm_s5c2dq7jchqnm[9];
extern const uint8_t gm_s5ejk09ngvect[3];
extern const uint8_t gm_s5fdm0n0s8bq4[30];
extern const uint8_t gm_s5fr2d95c9bu3[4];
extern const uint8_t gm_s5gn6cmh4thug[38];
extern const uint8_t gm_s5hiiva1kjs0f[27];
extern const uint8_t gm_s5iamgb8je65k[69];
extern const uint8_t gm_s5j2jdmako4im[37];
extern const uint8_t gm_s5j8t1cg2erp9[8];
extern const uint8_t gm_s5k0s6vffccsf[9];
extern const uint8_t gm_s5lk0utb9h01t[3];
extern const uint8_t gm_s5lrfo6g7933d[50];
extern const uint8_t gm_s5m5egkp3rutu[118];
extern const uint8_t gm_s5n2fcc13shk3[7];
extern const uint8_t gm_s5oj5tt98lg5o[17];
extern const uint8_t gm_s5oqt1mft8410[53];
extern const uint8_t gm_s5pgobtluqp1f[29];
extern const uint8_t gm_s5qoh8o6sn63e[24];
extern const uint8_t gm_s5u1jd4mc0941[32];
extern const uint8_t gm_s5ujsjbtr77bt[14];
extern const uint8_t gm_s5v9d9i0gsl8c[8];
extern const uint8_t gm_s5v9muv1jh89m[75];
extern const uint8_t gm_s65aicqb626jk[54];
extern const uint8_t gm_s65ir5du2gd8b[9];
extern const uint8_t gm_s677r76pa1oks[7];
extern const uint8_t gm_s6alu7163hn95[42];
extern const uint8_t gm_s6dtn4tje3j7q[9];
extern const uint8_t gm_s6edba3m7mc9a[6];
extern const uint8_t gm_s6edv34i5303h[15];
extern const uint8_t gm_s6fmmm148r6o3[12];
extern const uint8_t gm_s6hq50r4rk7e6[26];
extern const uint8_t gm_s6jlko9gsl7im[26];
extern const uint8_t gm_s6juej7e0fhbb[8];
extern const uint8_t gm_s6kovajv9bgg3[24];
extern const uint8_t gm_s6m1a6s4q8cuh[50];
extern const uint8_t gm_s6m48vdr7h6mr[77];
extern const uint8_t gm_s6mimndcv0cge[4];
extern const uint8_t gm_s6ndq95t0dvlp[7];
extern const uint8_t gm_s6o30d8d984s9[8];
extern const uint8_t gm_s6p6u3ogotq4f[50];
extern const uint8_t gm_s6peoato8pau5[13];
extern const uint8_t gm_s6qop16borqmo[16];
extern const uint8_t gm_s6rbdi4l8b3ii[18];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6tc15kuvnm0c[26];
extern const uint8_t gm_s6uis6ovn881c[9];
extern const uint8_t gm_s6vbuup5g3o56[87];
extern const uint8_t gm_s728r94nhd6fa[14];
extern const uint8_t gm_s73vhpsrl3o41[31];
extern const uint8_t gm_s75rmejnjuk6f[24];
extern const uint8_t gm_s75snq6p722c8[19];
extern const uint8_t gm_s77fi68iu5q6n[5];
extern const uint8_t gm_s78hhb68gttgj[62];
extern const uint8_t gm_s78lhtg84qh95[9];
extern const uint8_t gm_s7bpkc0l992tl[17];
extern const uint8_t gm_s7c48l6el9tbd[12];
extern const uint8_t gm_s7c8ep4trp7bk[7];
extern const uint8_t gm_s7cks7bv4b1j4[28];
extern const uint8_t gm_s7ddabri39fvk[9];
extern const uint8_t gm_s7dkth8ij4dnh[19];
extern const uint8_t gm_s7ekc2mcasshc[10];
extern const uint8_t gm_s7gn3e1ig1avf[9];
extern const uint8_t gm_s7h5sk98p4bgn[17];
extern const uint8_t gm_s7hc5dru68qbt[15];
extern const uint8_t gm_s7j04h96r4716[18];
extern const uint8_t gm_s7j2u3ofu66j8[5];
extern const uint8_t gm_s7jrfced6k76b[32];
extern const uint8_t gm_s7kt2bei71pgo[4];
extern const uint8_t gm_s7l9fi1pqlcp5[4];
extern const uint8_t gm_s7mc3uqhc5a41[14];
extern const uint8_t gm_s7mie2m30h1s9[28];
extern const uint8_t gm_s7n79dja87bqg[28];
extern const uint8_t gm_s7nelggmsos42[27];
extern const uint8_t gm_s7ntlu0vonte9[12];
extern const uint8_t gm_s7o77br0n6i77[8];
extern const uint8_t gm_s7o8vapurd6a7[12];
extern const uint8_t gm_s7s5thcg1q6e2[26];
extern const uint8_t gm_s7suf3349hm4t[13];
extern const uint8_t gm_s7ui29rhp3vg3[24];
extern const uint8_t gm_s7ulscihp75vl[73];
extern const uint8_t gm_s8075t766i1f0[50];
extern const uint8_t gm_s80o04ikf129d[10];
extern const uint8_t gm_s816ceel7tvfh[18];
extern const uint8_t gm_s8575j3cip1vh[36];
extern const uint8_t gm_s87cn2r2lvr9o[11];
extern const uint8_t gm_s88u2nt2tl9hi[11];
extern const uint8_t gm_s898uefj5c9k6[28];
extern const uint8_t gm_s8a33u6s5sjkv[20];
extern const uint8_t gm_s8bhtqu29n7b4[39];
extern const uint8_t gm_s8c4bejqsu1da[48];
extern const uint8_t gm_s8cfqegc6giqu[53];
extern const uint8_t gm_s8dbdqj1sqibj[3];
extern const uint8_t gm_s8do3iqjvck3j[45];
extern const uint8_t gm_s8gf7bnv27fi9[7];
extern const uint8_t gm_s8lkplgn6m7u9[8];
extern const uint8_t gm_s8ovik98r39ct[13];
extern const uint8_t gm_s8p032eorpf80[3];
extern const uint8_t gm_s8pfpkocrh9h6[4];
extern const uint8_t gm_s8pjuqfuormq3[51];
extern const uint8_t gm_s8rh9gnquvhpc[94];
extern const uint8_t gm_s8s03uo3h8dsp[9];
extern const uint8_t gm_s8ukphi4920cc[11];
extern const uint8_t gm_s8uvhki57nqp6[30];
extern const uint8_t gm_s91c3em0lmpov[37];
extern const uint8_t gm_s927f9s6klgc5[4];
extern const uint8_t gm_s966nqk7bt67q[19];
extern const uint8_t gm_s97bho1civrt3[16];
extern const uint8_t gm_s985n04e0mov8[16];
extern const uint8_t gm_s989kd388iles[5];
extern const uint8_t gm_s993c5b6eq922[54];
extern const uint8_t gm_s99d8nbbgh68j[15];
extern const uint8_t gm_s99ll9oc7rh5u[15];
extern const uint8_t gm_s9a8dkouqsfgp[9];
extern const uint8_t gm_s9ap8gk0oj12e[73];
extern const uint8_t gm_s9b81q4kouna6[11];
extern const uint8_t gm_s9cg9729snds3[14];
extern const uint8_t gm_s9flr68o71d88[9];
extern const uint8_t gm_s9hqndl9se5nc[31];
extern const uint8_t gm_s9j0jokaa6cqi[113];
extern const uint8_t gm_s9j4gjjc4pmge[41];
extern const uint8_t gm_s9jtoomo5qca0[14];
extern const uint8_t gm_s9k17qebmh5k3[9];
extern const uint8_t gm_s9lpec5ab0tsm[111];
extern const uint8_t gm_s9pknf9g05okt[3];
extern const uint8_t gm_s9qh8a4q89apd[18];
extern const uint8_t gm_s9s0gbnmtpvjl[4];
extern const uint8_t gm_s9scq8a60n125[74];
extern const uint8_t gm_s9uc7or8diipg[35];
extern const uint8_t gm_s9um3j04r7jaj[7];
extern const uint8_t gm_s9vfcoh7jj30b[17];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa08ng4iak8eo[20];
extern const uint8_t gm_sa0amdcmvej1l[14];
extern const uint8_t gm_sa0e1uvamqopv[28];
extern const uint8_t gm_sa1d17thk38ms[10];
extern const uint8_t gm_sa5kad76tohle[3];
extern const uint8_t gm_sa64nb2j51s60[19];
extern const uint8_t gm_sa7ftmqbpnt8o[28];
extern const uint8_t gm_sa91t1vl6p044[34];
extern const uint8_t gm_sa954a25u62up[46];
extern const uint8_t gm_sa97217q83ake[31];
extern const uint8_t gm_sab0u2o0ip808[40];
extern const uint8_t gm_sabhgcltm0thi[8];
extern const uint8_t gm_saccghshg4m96[45];
extern const uint8_t gm_saco8uvrm6fd3[4];
extern const uint8_t gm_sacs352aeakr8[18];
extern const uint8_t gm_sacu50km66bn7[4];
extern const uint8_t gm_saean4ms0g52k[8];
extern const uint8_t gm_saempncqkf91r[3];
extern const uint8_t gm_sagtv6bs2sviu[111];
extern const uint8_t gm_sahhdqu3892em[17];
extern const uint8_t gm_saj4ijvbmtohg[9];
extern const uint8_t gm_sajefbn69vf76[12];
extern const uint8_t gm_sajfarek3i4jp[44];
extern const uint8_t gm_sal83f6sn6m3n[78];
extern const uint8_t gm_sam9fkukm3juk[13];
extern const uint8_t gm_sannl4idt68d4[42];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_saoefkitveng3[29];
extern const uint8_t gm_sape9vso1m5fa[2];
extern const uint8_t gm_saqo50iv9jjmk[9];
extern const uint8_t gm_sar4n0d7fnemh[16];
extern const uint8_t gm_sarg6gasjucg2[36];
extern const uint8_t gm_sas0hkqll4io0[10];
extern const uint8_t gm_sasea0sobfkrs[8];
extern const uint8_t gm_sat7ifv94mb2p[40];
extern const uint8_t gm_sauf6ibu7mnba[5];
extern const uint8_t gm_saun3upgtbqfk[12];
extern const uint8_t gm_savnf0pcaokd0[24];
extern const uint8_t gm_sb0fu128u868p[27];
extern const uint8_t gm_sb1h6t2fu2p5k[163];
extern const uint8_t gm_sb1skofqksjcc[16];
extern const uint8_t gm_sb2nno7n67rvd[4];
extern const uint8_t gm_sb54ui2amic32[2];
extern const uint8_t gm_sb6j3egm9oljk[5];
extern const uint8_t gm_sb7e7uf3pvdko[26];
extern const uint8_t gm_sb8bm71lgsqi0[6];
extern const uint8_t gm_sb8cbp8k8r9vo[11];
extern const uint8_t gm_sb9ccvcdlp6nm[25];
extern const uint8_t gm_sbabklk1lp75f[30];
extern const uint8_t gm_sbabl2k3pvk5p[11];
extern const uint8_t gm_sbb9s6r01b7r1[10];
extern const uint8_t gm_sbbk3og5c53a0[8];
extern const uint8_t gm_sbbo8a6m9u2ic[16];
extern const uint8_t gm_sbeoq5iu4cto8[11];
extern const uint8_t gm_sbfkk6vhbbtks[13];
extern const uint8_t gm_sbfpg6hac36v9[19];
extern const uint8_t gm_sbg96utvan892[34];
extern const uint8_t gm_sbgcf6rjaqh5h[8];
extern const uint8_t gm_sbj0273u8beka[7];
extern const uint8_t gm_sbj6flp3i82cp[32];
extern const uint8_t gm_sbkdguo8k1k9v[19];
extern const uint8_t gm_sbkdsdb6p9kk7[4];
extern const uint8_t gm_sblc8khk4n1ob[24];
extern const uint8_t gm_sbm4560lv1lt5[25];
extern const uint8_t gm_sbolq9au959ov[24];
extern const uint8_t gm_sbpq7bsks48nf[21];
extern const uint8_t gm_sbqq5iijjahf9[5];
extern const uint8_t gm_sbsurq5b3g8na[22];
extern const uint8_t gm_sbtq9nj91tefv[10];
extern const uint8_t gm_sbtu2jjvr1amb[23];
extern const uint8_t gm_sbu4asq8trfta[26];
extern const uint8_t gm_sbvet41ukod2k[16];
extern const uint8_t gm_sbvsnnbg6vc88[23];
extern const uint8_t gm_sbvutvpa8pe3d[3];
extern const uint8_t gm_sc1koosenhpns[43];
extern const uint8_t gm_sc6nsutadoi3n[11];
extern const uint8_t gm_sc6tt6m4t2a3b[32];
extern const uint8_t gm_sc8o4oaph9gbr[2];
extern const uint8_t gm_sc8v94psr8v3s[21];
extern const uint8_t gm_sc96am1bplmoh[80];
extern const uint8_t gm_sc9u21orrlttr[7];
extern const uint8_t gm_scaoagismk27j[18];
extern const uint8_t gm_scd8m51mtmjv9[19];
extern const uint8_t gm_sce9ak22luehr[27];
extern const uint8_t gm_scfl995gsjrop[58];
extern const uint8_t gm_sck9nihohhsb7[15];
extern const uint8_t gm_sclhssivsh27a[37];
extern const uint8_t gm_scmob1k27904r[25];
extern const uint8_t gm_scnb9tl13g4lt[8];
extern const uint8_t gm_scr08b2q68vji[8];
extern const uint8_t gm_scs1evojsik8q[4];
extern const uint8_t gm_scsl23nf1o7fu[13];
extern const uint8_t gm_scul3jrbk8ki7[27];
extern const uint8_t gm_sd09d4op5bh3f[94];
extern const uint8_t gm_sd1ldutuv1qfu[12];
extern const uint8_t gm_sd2govamr7pc4[76];
extern const uint8_t gm_sd3a17sd7gp5u[9];
extern const uint8_t gm_sd3gk7vifsfgq[12];
extern const uint8_t gm_sd54gq3ia7sgl[41];
extern const uint8_t gm_sd5imeip8klsb[40];
extern const uint8_t gm_sd5vi98jbevdj[66];
extern const uint8_t gm_sd70ob31745fn[4];
extern const uint8_t gm_sd7ar5jm4rru0[48];
extern const uint8_t gm_sd7hg1lsdu11b[15];
extern const uint8_t gm_sdaa8126ol6i3[25];
extern const uint8_t gm_sdahvc1997d01[14];
extern const uint8_t gm_sdbtbup89cn84[19];
extern const uint8_t gm_sdbvaa960ee0f[5];
extern const uint8_t gm_sdd9sds4mgn8p[6];
extern const uint8_t gm_sdgqla1nhnp8n[34];
extern const uint8_t gm_sdh1dnevn1j10[8];
extern const uint8_t gm_sdide75tsakl8[66];
extern const uint8_t gm_sdjp1iiokf034[25];
extern const uint8_t gm_sdk5n6a42f7nl[3];
extern const uint8_t gm_sdle4vcf3dhti[3];
extern const uint8_t gm_sdnh9bi444ml9[14];
extern const uint8_t gm_sdo8qcbf74mp0[7];
extern const uint8_t gm_sdo9t6m49dsco[5];
extern const uint8_t gm_sdqn7n16togpr[29];
extern const uint8_t gm_sdrg69bmlm0tm[30];
extern const uint8_t gm_sdriahok6illd[12];
extern const uint8_t gm_sds03accef1j8[6];
extern const uint8_t gm_sdskn4nn8f7q0[5];
extern const uint8_t gm_sdtlgdl6ed52a[14];
extern const uint8_t gm_sdugj3qbhl84q[5];
extern const uint8_t gm_sdupocj1qjnur[7];
extern const uint8_t gm_sdvp5f4riom9f[3];
extern const uint8_t gm_se08n5d1gngu7[5];
extern const uint8_t gm_se0cqtnfss5el[9];
extern const uint8_t gm_se1krm9tn2oaa[3];
extern const uint8_t gm_se3b4jalim8at[6];
extern const uint8_t gm_se61bv3cn2p2r[18];
extern const uint8_t gm_se7ecnl2agot9[12];
extern const uint8_t gm_se7gs48u9l3d7[10];
extern const uint8_t gm_seb1p7qlbq9p0[39];
extern const uint8_t gm_secrjke11f3ph[13];
extern const uint8_t gm_sedri0b8br265[47];
extern const uint8_t gm_seglpsc899j08[11];
extern const uint8_t gm_seh91qmsr2tfr[8];
extern const uint8_t gm_sejinh96g1530[26];
extern const uint8_t gm_sejjhjco6f61p[8];
extern const uint8_t gm_sejjhtlr11ojd[60];
extern const uint8_t gm_sejqabkgvk3eh[12];
extern const uint8_t gm_sekdm5lqg7176[43];
extern const uint8_t gm_sel0tu7gvv1na[4];
extern const uint8_t gm_sel1fj24qk32p[15];
extern const uint8_t gm_seno3sej6pod2[34];
extern const uint8_t gm_seo2gq6ouvlf6[59];
extern const uint8_t gm_seplj9699cert[10];
extern const uint8_t gm_seq2fgefb2ppo[29];
extern const uint8_t gm_seqji52qmi3ea[4];
extern const uint8_t gm_setcl7798ov89[4];
extern const uint8_t gm_setnqjs5cth99[45];
extern const uint8_t gm_setofg57no9qt[34];
extern const uint8_t gm_sevf8q26aov70[6];
extern const uint8_t gm_sevm6b5otfta5[21];
extern const uint8_t gm_sf0p9o7g7fr6l[7];
extern const uint8_t gm_sf1qb0mllbs1p[34];
extern const uint8_t gm_sf1v2j94ne72t[16];
extern const uint8_t gm_sf2q41s2qvtbf[8];
extern const uint8_t gm_sf2sbdem0iotj[5];
extern const uint8_t gm_sf4pu10dkcjd3[8];
extern const uint8_t gm_sf76hs71uqrav[11];
extern const uint8_t gm_sf9hl2ppv6mim[8];
extern const uint8_t gm_sfag3nu74qn7r[31];
extern const uint8_t gm_sfd64654t3mov[63];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfg1v6bqcbbav[10];
extern const uint8_t gm_sfh7t0gvf9bnt[5];
extern const uint8_t gm_sfm6l8cjfpngl[16];
extern const uint8_t gm_sfm8ps2e26dh1[3];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfmna3qgfshki[9];
extern const uint8_t gm_sfmofjj2ftrjd[23];
extern const uint8_t gm_sfne4e7hfo6ag[51];
extern const uint8_t gm_sfpj3olkqtr66[5];
extern const uint8_t gm_sfplrdppnb8cn[23];
extern const uint8_t gm_sfq3o7cad07rv[14];
extern const uint8_t gm_sfqmvjqk1sdmt[6];
extern const uint8_t gm_sfqr2pc72qt8e[23];
extern const uint8_t gm_sft2smqlktfvo[19];
extern const uint8_t gm_sfurr787jvkcg[6];
extern const uint8_t gm_sfvlma33khle8[11];
extern const uint8_t gm_sg0d2oq6ikvj8[28];
extern const uint8_t gm_sg0ns322676oc[26];
extern const uint8_t gm_sg1h22ve4uqmq[4];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg7868mp42ecp[29];
extern const uint8_t gm_sg85284eckce2[25];
extern const uint8_t gm_sg9f7nkpuurvt[74];
extern const uint8_t gm_sgc0gatbmtea3[13];
extern const uint8_t gm_sgc7crh43q9tj[6];
extern const uint8_t gm_sge9mrih5euc5[13];
extern const uint8_t gm_sgehvnothf8ha[14];
extern const uint8_t gm_sgei68hmngev0[6];
extern const uint8_t gm_sgemqs85b1iol[9];
extern const uint8_t gm_sghbvso9tgr95[12];
extern const uint8_t gm_sgjci31f2rs96[49];
extern const uint8_t gm_sgk14ir7dv1gf[6];
extern const uint8_t gm_sgmqtrfjl8vp3[52];
extern const uint8_t gm_sgn4b569h4fbi[9];
extern const uint8_t gm_sgnue6os4vmvd[29];
extern const uint8_t gm_sgnvdmoebn4i7[16];
extern const uint8_t gm_sgpr1l6rnrmel[20];
extern const uint8_t gm_sgrdu6jn9jtpr[35];
extern const uint8_t gm_sgsm5p4jqmf3k[43];
extern const uint8_t gm_sh0j2ggs1vvoa[2];
extern const uint8_t gm_sh1bhfq1aiqkg[6];
extern const uint8_t gm_sh540objcvln0[25];
extern const uint8_t gm_sh630b08j7vfk[84];
extern const uint8_t gm_sh6h8rdicu443[23];
extern const uint8_t gm_sh74p5jjd1e00[4];
extern const uint8_t gm_sh9g09icusqpu[14];
extern const uint8_t gm_sh9j083o80vrk[8];
extern const uint8_t gm_shbtdicfd8lcc[12];
extern const uint8_t gm_shciqla3d0quk[14];
extern const uint8_t gm_shde4bsckk9mt[4];
extern const uint8_t gm_shdnhcpvptc1q[5];
extern const uint8_t gm_shduoffa5u7ug[4];
extern const uint8_t gm_shegjaqlm0lfo[7];
extern const uint8_t gm_shem79vgdue54[5];
extern const uint8_t gm_shi7nidbc64qf[4];
extern const uint8_t gm_shi8tp63iofo0[32];
extern const uint8_t gm_shmsiqao0jnvn[42];
extern const uint8_t gm_shntnl6m6g3am[27];
extern const uint8_t gm_sho8l3vae133f[8];
extern const uint8_t gm_shol80fqem8c6[48];
extern const uint8_t gm_shqja2jbdo2o0[58];
extern const uint8_t gm_shr4oir69c7p9[28];
extern const uint8_t gm_shrelr880pj0m[7];
extern const uint8_t gm_sht1158338t3d[11];
extern const uint8_t gm_shv3ttlq9l359[15];
extern const uint8_t gm_si02j04acod04[19];
extern const uint8_t gm_si1j2hanh22ll[16];
extern const uint8_t gm_si3r4kcu7q6os[8];
extern const uint8_t gm_si62ejtp0vbct[3];
extern const uint8_t gm_si7fe9i76cdgb[13];
extern const uint8_t gm_si7q8ca92ce9b[41];
extern const uint8_t gm_si82ti7ep94be[11];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_siapf4ssb1jv4[5];
extern const uint8_t gm_sidk0bupbfuvu[11];
extern const uint8_t gm_siho9h2ssfvv9[62];
extern const uint8_t gm_siisa3jb2ksa3[4];
extern const uint8_t gm_silkhtktn0gk0[16];
extern const uint8_t gm_sinhrs6lngf5r[58];
extern const uint8_t gm_sio5n0k35hfb4[65];
extern const uint8_t gm_sipl3sadnsplu[8];
extern const uint8_t gm_siscc5ella8ma[4];
extern const uint8_t gm_sivh46n0690a4[4];
extern const uint8_t gm_sj21lfdl9q0t4[6];
extern const uint8_t gm_sj2a9rjbqmk4h[8];
extern const uint8_t gm_sj3fn9etjoihf[116];
extern const uint8_t gm_sj590i96vb5mc[78];
extern const uint8_t gm_sj5ke3qalt8me[9];
extern const uint8_t gm_sj696i9uo1a9s[14];
extern const uint8_t gm_sj9krj49k3580[10];
extern const uint8_t gm_sja47toue436q[17];
extern const uint8_t gm_sjbhp9l7seful[7];
extern const uint8_t gm_sjcm18p35o9rq[4];
extern const uint8_t gm_sjdbk1ada1ddm[8];
extern const uint8_t gm_sjijer52q1op6[7];
extern const uint8_t gm_sjiqaj2pet9ol[65];
extern const uint8_t gm_sjka3s70jagi5[37];
extern const uint8_t gm_sjkqdj35ksd9p[3];
extern const uint8_t gm_sjl5suq6gkeii[7];
extern const uint8_t gm_sjmccqdb90fnl[3];
extern const uint8_t gm_sjmngec2on365[5];
extern const uint8_t gm_sjndugdkuh68b[58];
extern const uint8_t gm_sjnkguo0atpm5[3];
extern const uint8_t gm_sjnv3p8t49clu[9];
extern const uint8_t gm_sjolhijlvc0ju[6];
extern const uint8_t gm_sjp4ps1gkcjl1[8];
extern const uint8_t gm_sjq55q61p743j[3];
extern const uint8_t gm_sjqjrfqdmp9ao[7];
extern const uint8_t gm_sjsb0lbgdebd6[45];
extern const uint8_t gm_sjvtpaes95ji4[27];
extern const uint8_t gm_sk09uplg1v4qc[16];
extern const uint8_t gm_sk0nmb4pv74eb[96];
extern const uint8_t gm_sk2jb5rv3689k[34];
extern const uint8_t gm_sk4bpl5a3cqoi[23];
extern const uint8_t gm_sk5io2prd3lum[48];
extern const uint8_t gm_sk6k62bfi6ka6[19];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_sk8kb6i47rud8[44];
extern const uint8_t gm_sk9lr5soqpgtv[78];
extern const uint8_t gm_skagf3vj30re5[17];
extern const uint8_t gm_skaj7alg7fv7e[49];
extern const uint8_t gm_skau91fmi0eei[42];
extern const uint8_t gm_skcnjc7ag36dm[28];
extern const uint8_t gm_skdgk7g9hikg0[25];
extern const uint8_t gm_skets70bmo3ur[176];
extern const uint8_t gm_skf4n3tc7nif9[5];
extern const uint8_t gm_skgir5knhpsin[9];
extern const uint8_t gm_skhs0ffupj1to[30];
extern const uint8_t gm_skiffh4urhl7e[14];
extern const uint8_t gm_skiqr6ckq7kq3[12];
extern const uint8_t gm_skissj10nclhr[6];
extern const uint8_t gm_skksgqim0hrum[27];
extern const uint8_t gm_sklc2sp6q671p[5];
extern const uint8_t gm_skm1g73974f87[4];
extern const uint8_t gm_skn25h7mjcuvp[84];
extern const uint8_t gm_skn9hk67h347k[8];
extern const uint8_t gm_sknpneumdgqfs[38];
extern const uint8_t gm_skp2amifebhq6[41];
extern const uint8_t gm_skpgi6v1lj8m9[19];
extern const uint8_t gm_skqas99ada0fa[26];
extern const uint8_t gm_skti0sb80pmgp[12];
extern const uint8_t gm_sktk629v7lnuq[5];
extern const uint8_t gm_sktnfpvsdatf3[22];
extern const uint8_t gm_skvak5nkmd757[5];
extern const uint8_t gm_skvko85ql2e6c[62];
extern const uint8_t gm_skvqiv7no78c2[9];
extern const uint8_t gm_sl18ijvhkhm7m[8];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl439hggqojfk[15];
extern const uint8_t gm_sl7pe4skltkbu[9];
extern const uint8_t gm_sl802incsej58[19];
extern const uint8_t gm_sl85di9lce6ej[128];
extern const uint8_t gm_sl8f239872ea5[12];
extern const uint8_t gm_sl92v4ta4dspe[14];
extern const uint8_t gm_sl9bj93djc5da[38];
extern const uint8_t gm_sl9h8e795pkr4[29];
extern const uint8_t gm_sl9lfbtpkvut4[40];
extern const uint8_t gm_slacfld1shfsa[8];
extern const uint8_t gm_slcnede7c2i4t[34];
extern const uint8_t gm_slfk6iuc3d2pa[14];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slgrfk23llffe[13];
extern const uint8_t gm_slh8704bfprt7[7];
extern const uint8_t gm_slhpgan94a7og[28];
extern const uint8_t gm_sli8l97jsr7f0[7];
extern const uint8_t gm_slipvb5272ocn[4];
extern const uint8_t gm_sljtp3bnskrj2[10];
extern const uint8_t gm_sllaecjankikg[63];
extern const uint8_t gm_slmeqnp27emg7[9];
extern const uint8_t gm_slogre7vmagad[35];
extern const uint8_t gm_slphk0n858mv9[13];
extern const uint8_t gm_slprvoonnu2j2[5];
extern const uint8_t gm_slqgr0k308e4c[30];
extern const uint8_t gm_slqq08j0fro21[31];
extern const uint8_t gm_slstf59uevcv9[9];
extern const uint8_t gm_sltjg0sbhbo73[13];
extern const uint8_t gm_slu92ianijdhp[7];
extern const uint8_t gm_slv0rdrsocvrt[111];
extern const uint8_t gm_slvl53mfmnd0p[43];
extern const uint8_t gm_sm08k35r8tv0e[26];
extern const uint8_t gm_sm0gqinn3n1e9[15];
extern const uint8_t gm_sm294gmh9789j[39];
extern const uint8_t gm_sm54129hqmnsd[16];
extern const uint8_t gm_sm5be4659ulci[2];
extern const uint8_t gm_sm8koj69v1cfv[5];
extern const uint8_t gm_sm8ts7ft09f8h[27];
extern const uint8_t gm_sm96fpfccvuk8[12];
extern const uint8_t gm_sm9i8cvoma5i7[8];
extern const uint8_t gm_sm9ij4qld7msj[25];
extern const uint8_t gm_smg3p90in08sb[10];
extern const uint8_t gm_smgioupbmjajr[14];
extern const uint8_t gm_smgk1lc42at8s[7];
extern const uint8_t gm_smidq0067e6d6[7];
extern const uint8_t gm_smigg1aipbdcm[37];
extern const uint8_t gm_smikni2v4ab3d[4];
extern const uint8_t gm_smjmbu09uoast[7];
extern const uint8_t gm_smk9p6gbbjn5j[9];
extern const uint8_t gm_smms0tkjusago[24];
extern const uint8_t gm_smn3oh253jlna[10];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smovtms5ssgir[88];
extern const uint8_t gm_smpg2ulm74cim[9];
extern const uint8_t gm_smqa4hslv346f[70];
extern const uint8_t gm_smraeij5q6ubc[11];
extern const uint8_t gm_smt0v9p72f507[42];
extern const uint8_t gm_smu4n91ve4e0v[4];
extern const uint8_t gm_smu7pgtq1jgcb[54];
extern const uint8_t gm_smuiobhjc3kll[30];
extern const uint8_t gm_sn1sp4f9hibg6[10];
extern const uint8_t gm_sn2reiijc21en[43];
extern const uint8_t gm_sn46ieaokgrck[10];
extern const uint8_t gm_sn5pv7k63ni4c[11];
extern const uint8_t gm_sn6kdlfrvokdu[7];
extern const uint8_t gm_sn6ucl67nc68t[56];
extern const uint8_t gm_sn88c2jg5b9gv[4];
extern const uint8_t gm_sn9h18hshc2p3[60];
extern const uint8_t gm_snbihmvq8hfip[29];
extern const uint8_t gm_snch62us408pn[22];
extern const uint8_t gm_sne1lgqg4j81f[27];
extern const uint8_t gm_snie66eoi110n[22];
extern const uint8_t gm_sniol5ip67k9b[15];
extern const uint8_t gm_snj8kbefit27t[14];
extern const uint8_t gm_snoai0j6d9u36[7];
extern const uint8_t gm_snomh93h7tumv[14];
extern const uint8_t gm_snqmbfl2fr85m[17];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_snsjku84kassi[17];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_snv0i92n56sv0[11];
extern const uint8_t gm_so2blaqutst8g[53];
extern const uint8_t gm_so2dhrd52m05k[49];
extern const uint8_t gm_so2ndad9jadqb[68];
extern const uint8_t gm_so2okcd9d9cgi[53];
extern const uint8_t gm_so31m6feg820p[4];
extern const uint8_t gm_so4il7qv5abqc[18];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so6pn4351gvl0[9];
extern const uint8_t gm_so71vi5k36o6d[22];
extern const uint8_t gm_so8aucu8dsqis[33];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_so9fl7jecsmrb[27];
extern const uint8_t gm_soa9mnl4ahjud[8];
extern const uint8_t gm_sobma8mhfoeul[6];
extern const uint8_t gm_sod98slk3vnra[20];
extern const uint8_t gm_sof77pc3u6m60[25];
extern const uint8_t gm_soft3ordeghp1[17];
extern const uint8_t gm_sog1crmvcid87[59];
extern const uint8_t gm_sogev0d3re2th[11];
extern const uint8_t gm_soh8b8t1v3pmj[56];
extern const uint8_t gm_soibsbms7vaeh[27];
extern const uint8_t gm_soim4k70n6bc7[3];
extern const uint8_t gm_sojpbm4f7rq5f[29];
extern const uint8_t gm_sokiqvrhumq2m[26];
extern const uint8_t gm_solagrm41ggme[33];
extern const uint8_t gm_solksblcvl3qp[11];
extern const uint8_t gm_sombnbe01pd71[10];
extern const uint8_t gm_son8q7pl3pv8g[72];
extern const uint8_t gm_sonl5k4jilrbc[13];
extern const uint8_t gm_sono5n5lrjd7h[10];
extern const uint8_t gm_sonrpqr05q208[14];
extern const uint8_t gm_sos62dipmhb8k[6];
extern const uint8_t gm_sossjrdikhejf[22];
extern const uint8_t gm_southrlg4k72m[6];
extern const uint8_t gm_sp02qqgucmpt7[3];
extern const uint8_t gm_sp0doh9njf7i3[27];
extern const uint8_t gm_sp0l171g2m7ho[25];
extern const uint8_t gm_sp20qfi70dn0k[33];
extern const uint8_t gm_sp33bek143l58[23];
extern const uint8_t gm_sp3k6emq42nh4[10];
extern const uint8_t gm_sp55ov14fpupk[28];
extern const uint8_t gm_sp6ona76fn0di[13];
extern const uint8_t gm_sp6v7m39nim1k[5];
extern const uint8_t gm_sp7cdd0n91vli[8];
extern const uint8_t gm_sp96cl9g832qe[3];
extern const uint8_t gm_sp9jtqh284d6q[10];
extern const uint8_t gm_spf9vt6jl27r3[102];
extern const uint8_t gm_spg4ktuno2hf7[51];
extern const uint8_t gm_spi406027g4jo[19];
extern const uint8_t gm_spit8mdn0781q[26];
extern const uint8_t gm_spjaqm9fsqshq[67];
extern const uint8_t gm_splq0kkmd3hj2[31];
extern const uint8_t gm_spm0cds2upaql[7];
extern const uint8_t gm_spm59q6pp4dtc[6];
extern const uint8_t gm_spmhk8jcpdrb0[41];
extern const uint8_t gm_spnr89edksdqp[4];
extern const uint8_t gm_spo1m07h1ml30[24];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_spp0f644is6jb[12];
extern const uint8_t gm_sprj2pveuq1p8[13];
extern const uint8_t gm_spsa2s2u3gd3f[5];
extern const uint8_t gm_spsm6pt8hfeqv[8];
extern const uint8_t gm_spt7rbjl7ucc9[8];
extern const uint8_t gm_sptnm8c6c52dr[7];
extern const uint8_t gm_sq17986ir1cd2[41];
extern const uint8_t gm_sq7ohh8h77bn7[26];
extern const uint8_t gm_sq8qkmb2jr755[7];
extern const uint8_t gm_sq9f8k00ocil6[35];
extern const uint8_t gm_sqa5gdfklkjii[39];
extern const uint8_t gm_sqadouunp729f[67];
extern const uint8_t gm_sqalimuc6s35k[32];
extern const uint8_t gm_sqb33oobvt73q[11];
extern const uint8_t gm_sqdfr4k3vea5p[4];
extern const uint8_t gm_sqdv9jbtf4ujj[46];
extern const uint8_t gm_sqf3cuedcn484[21];
extern const uint8_t gm_sqhtkmjf7oi52[24];
extern const uint8_t gm_sqjlosotosjfp[18];
extern const uint8_t gm_sqk4661sbnjsv[66];
extern const uint8_t gm_sqmomruhb75c5[8];
extern const uint8_t gm_sqnjfco90a96l[7];
extern const uint8_t gm_sqp133sovb148[25];
extern const uint8_t gm_sqrv3igf39742[6];
extern const uint8_t gm_sqtouugmg03b1[5];
extern const uint8_t gm_sr1fqieole5kr[9];
extern const uint8_t gm_sr244s00qj01d[3];
extern const uint8_t gm_sr249jcbafdbm[8];
extern const uint8_t gm_sr2i0hp71qc0v[6];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr4utq83odb88[8];
extern const uint8_t gm_sr5dv5eplgm5r[13];
extern const uint8_t gm_sr5mr0r3jci3n[12];
extern const uint8_t gm_sr7ga013iei9a[4];
extern const uint8_t gm_sr8m5cvuum3fb[5];
extern const uint8_t gm_sr9lljg4m84am[10];
extern const uint8_t gm_sragmmlrm20js[3];
extern const uint8_t gm_srav7444q331a[37];
extern const uint8_t gm_srbaplcuib5iq[89];
extern const uint8_t gm_srbp7aar5n2sa[14];
extern const uint8_t gm_srbq5qj276c59[30];
extern const char gm_src10tru552hn49[];
extern const char gm_src6d57grm686e3[];
extern const char gm_src7hlf32pj8vid[];
extern const char gm_src7ieebmie3l5n[];
extern const char gm_src7svim2n95chf[];
extern const char gm_src8gllqrkopso0[];
extern const char gm_srcb5s85si25i3o[];
extern const char gm_srcfpg6jsb3cfp6[];
extern const char gm_srchibrqtpmsqd9[];
extern const char gm_srci0j0m5vvnhk8[];
extern const char gm_srcidr1ltjni4ef[];
extern const char gm_srcij34jbkb4qlc[];
extern const char gm_srcipdstf654j8t[];
extern const char gm_srcjdp8sdklbijb[];
extern const char gm_srcn0mgmph5u0oo[];
extern const char gm_srcnhb827gevj6u[];
extern const char gm_srcp2qdr7uqsmui[];
extern const char gm_srcpafnhrjbrdqq[];
extern const char gm_srcphfcnc4mp8er[];
extern const char gm_srcppn2t3g9eo6g[];
extern const char gm_srct4c97p4hek1p[];
extern const uint8_t gm_srd2ukct5o1qh[6];
extern const uint8_t gm_srefpimq1sas7[4];
extern const uint8_t gm_sric20bq77i34[31];
extern const uint8_t gm_srjnkb77s24ld[7];
extern const uint8_t gm_srk5ceapd1q08[35];
extern const uint8_t gm_srlpdrobo1i0e[38];
extern const uint8_t gm_srlt17ne6o897[46];
extern const uint8_t gm_srnn7edb2gm48[42];
extern const uint8_t gm_sromjese8e416[14];
extern const uint8_t gm_srorgjlg51brd[26];
extern const uint8_t gm_srp5cji88najc[10];
extern const uint8_t gm_srri8c6al1v1g[5];
extern const uint8_t gm_srrjdhjujsp18[16];
extern const uint8_t gm_srsa6dr3d9ut4[41];
extern const uint8_t gm_srubab51u4fmk[34];
extern const uint8_t gm_srucsf9466hv7[5];
extern const uint8_t gm_srv4dcfccuset[3];
extern const uint8_t gm_srvjd672a5cf5[12];
extern const uint8_t gm_ss0655is3cth3[53];
extern const uint8_t gm_ss0dcgv0pfjfo[99];
extern const uint8_t gm_ss0fg79bi9l5f[6];
extern const uint8_t gm_ss1enqh0qsqn8[14];
extern const uint8_t gm_ss52pcn7gi1ca[25];
extern const uint8_t gm_ss6k80g3hocsv[6];
extern const uint8_t gm_ss7moisvq3l8h[6];
extern const uint8_t gm_ss7pu45qp7oic[6];
extern const uint8_t gm_ss8c96h4bt3ai[8];
extern const uint8_t gm_ss9rpos7stctm[34];
extern const uint8_t gm_ssce05hnjd595[32];
extern const uint8_t gm_ssd64a832nugc[89];
extern const uint8_t gm_ssdi9g220if8h[2];
extern const uint8_t gm_sse2eqafcn21v[16];
extern const uint8_t gm_sskf3okq81n04[11];
extern const uint8_t gm_ssoanllit6eus[6];
extern const uint8_t gm_ssou2pjir6lie[9];
extern const uint8_t gm_sspmmsm16lqb6[29];
extern const uint8_t gm_ssr91slt3ah1c[11];
extern const uint8_t gm_ssv5povjldd7c[3];
extern const uint8_t gm_ssvbolqr7ffp2[40];
extern const uint8_t gm_ssvnvjq0tn1qr[70];
extern const uint8_t gm_st0gojv6qbcuo[32];
extern const uint8_t gm_st1c10ieohbb4[34];
extern const uint8_t gm_st547kc8a6rg5[16];
extern const uint8_t gm_st61cilmhqbek[13];
extern const uint8_t gm_stcdo02knddjn[7];
extern const uint8_t gm_std40ghjh6qib[13];
extern const uint8_t gm_stehcnejvoo24[6];
extern const uint8_t gm_stfhv28imtfkb[6];
extern const uint8_t gm_stft4dc50tdce[8];
extern const uint8_t gm_stk9qd6rl9jdj[21];
extern const uint8_t gm_stl3t8ssqsv9u[13];
extern const uint8_t gm_stmsadvf54k73[3];
extern const uint8_t gm_stnvd7utltd45[14];
extern const uint8_t gm_stotuneqhj37e[36];
extern const uint8_t gm_stqjev4m440fr[46];
extern const uint8_t gm_strca8t49bpqu[2];
extern const uint8_t gm_su05q72c46qr3[14];
extern const uint8_t gm_su2m3cb0nts7p[3];
extern const uint8_t gm_su3j467gt9vk3[14];
extern const uint8_t gm_su4k3egqpe4el[24];
extern const uint8_t gm_su625mqe35g86[49];
extern const uint8_t gm_su6414ei8c1ir[10];
extern const uint8_t gm_su6n29b7mlgqj[11];
extern const uint8_t gm_su7tg2occn1k0[15];
extern const uint8_t gm_su9718bmbci33[4];
extern const uint8_t gm_su99evi25asg4[6];
extern const uint8_t gm_su9f800u9hms7[11];
extern const uint8_t gm_subcm6amchfvv[5];
extern const uint8_t gm_suchjkpnapepi[5];
extern const uint8_t gm_sucs0qmdapqe8[41];
extern const uint8_t gm_sueadt05fevtm[18];
extern const uint8_t gm_sufrd5lt6vpeh[62];
extern const uint8_t gm_sugavfshit856[10];
extern const uint8_t gm_suhlp72acbph4[43];
extern const uint8_t gm_sujpen8u5kmon[10];
extern const uint8_t gm_sum9vj65rg4jb[4];
extern const uint8_t gm_sumv38t63phct[14];
extern const uint8_t gm_suor7sr2pkoei[12];
extern const uint8_t gm_suqogp9sflci8[12];
extern const uint8_t gm_sutp11vt0fr4e[20];
extern const uint8_t gm_suu5j5c20v4ok[15];
extern const uint8_t gm_suuu1avbapfid[21];
extern const uint8_t gm_suvdbfrf7ic6c[10];
extern const uint8_t gm_sv12lv80frbvd[29];
extern const uint8_t gm_sv1b83kbht4av[29];
extern const uint8_t gm_sv1f0l9ks3lvu[25];
extern const uint8_t gm_sv3olmne7h13s[4];
extern const uint8_t gm_sv52eu837ea4c[5];
extern const uint8_t gm_svb4l7qho0a9o[16];
extern const uint8_t gm_svdospumf3o67[14];
extern const uint8_t gm_sves946fckobv[104];
extern const uint8_t gm_svghqphscbkj1[7];
extern const uint8_t gm_svgk3n4sk1uat[9];
extern const uint8_t gm_svhcjkdo3os0j[62];
extern const uint8_t gm_svhflm4d80ub1[62];
extern const uint8_t gm_svj5vmviieugq[9];
extern const uint8_t gm_svjl1hr0jvvbv[9];
extern const uint8_t gm_svlcdvcv2bp94[24];
extern const uint8_t gm_svli4h2db9erk[7];
extern const uint8_t gm_svn94halp7d1n[22];
extern const uint8_t gm_svnj200ergmu4[132];
extern const uint8_t gm_svnpflkpvd513[5];
extern const uint8_t gm_svov1cn84ftlm[66];
extern const uint8_t gm_svsvqi3460kci[20];
extern const uint8_t gm_svvr1nk7igqfd[7];
extern const gm_spec *const gm_tpl00cra9g0k45s_s[];
extern const uint32_t gm_tpl016q9eabhmjs_i[];
extern const gm_spec *const gm_tpl016q9eabhmjs_s[];
extern const gm_tmpl_piece gm_tpl01td1tko3qio_p[];
extern const uint32_t gm_tpl02lckpq8ae01_i[];
extern const gm_tmpl_piece gm_tpl051t251mssfu_p[];
extern const uint32_t gm_tpl05osb04qe3ad_i[];
extern const uint32_t gm_tpl06vq09a1bq44_i[];
extern const uint32_t gm_tpl07e4gjk0ub6d_i[];
extern const gm_tmpl_piece gm_tpl07mnbdjjl9l9_p[];
extern const gm_tmpl gm_tpl0cgce8migcnp;
extern const uint32_t gm_tpl0cgce8migcnp_i[];
extern const gm_tmpl_piece gm_tpl0cgce8migcnp_p[];
extern const gm_spec *const gm_tpl0cgce8migcnp_s[];
extern const gm_spec *const gm_tpl0djpliea0o38_s[];
extern const gm_tmpl_piece gm_tpl0e4rd6ag9tqa_p[];
extern const gm_tmpl gm_tpl0e9lsd9cbqaf;
extern const uint32_t gm_tpl0e9lsd9cbqaf_i[];
extern const gm_tmpl_piece gm_tpl0e9lsd9cbqaf_p[];
extern const gm_spec *const gm_tpl0e9lsd9cbqaf_s[];
extern const gm_tmpl_piece gm_tpl0ej2jrvho6u0_p[];
extern const gm_tmpl_piece gm_tpl0elencma14kh_p[];
extern const uint32_t gm_tpl0eumfheo3vtt_i[];
extern const gm_tmpl_piece gm_tpl0fdke0kkivcj_p[];
extern const gm_spec *const gm_tpl0i84pimg5s48_s[];
extern const uint32_t gm_tpl0j5bgvjcbn0u_i[];
extern const uint32_t gm_tpl0j5i33et5u62_i[];
extern const gm_spec *const gm_tpl0jj60jomb08c_s[];
extern const gm_tmpl_piece gm_tpl0l1eib2605up_p[];
extern const gm_spec *const gm_tpl0lbbjeb2vhti_s[];
extern const gm_tmpl_piece gm_tpl0n7kmejjk8it_p[];
extern const gm_tmpl gm_tpl0pd502nvjf7a;
extern const uint32_t gm_tpl0pd502nvjf7a_i[];
extern const gm_tmpl_piece gm_tpl0pd502nvjf7a_p[];
extern const gm_spec *const gm_tpl0pd502nvjf7a_s[];
extern const gm_tmpl_piece gm_tpl0qlvf3bfgtip_p[];
extern const gm_spec *const gm_tpl0qlvf3bfgtip_s[];
extern const gm_tmpl gm_tpl0vock46lp3ec;
extern const uint32_t gm_tpl0vock46lp3ec_i[];
extern const gm_tmpl_piece gm_tpl0vock46lp3ec_p[];
extern const gm_spec *const gm_tpl0vock46lp3ec_s[];
extern const uint32_t gm_tpl11g5872m2bht_i[];
extern const uint32_t gm_tpl15v8rvh46nek_i[];
extern const uint32_t gm_tpl160sil3aago7_i[];
extern const gm_tmpl_piece gm_tpl19m2mv1u5l7n_p[];
extern const uint32_t gm_tpl1avjsgn54rqb_i[];
extern const gm_tmpl gm_tpl1blafg62e77e;
extern const uint32_t gm_tpl1blafg62e77e_i[];
extern const gm_tmpl_piece gm_tpl1blafg62e77e_p[];
extern const gm_spec *const gm_tpl1blafg62e77e_s[];
extern const gm_tmpl gm_tpl1bno78mc58dl;
extern const uint32_t gm_tpl1bno78mc58dl_i[];
extern const gm_tmpl_piece gm_tpl1bno78mc58dl_p[];
extern const gm_spec *const gm_tpl1bno78mc58dl_s[];
extern const gm_tmpl_piece gm_tpl1c0b1s109fa4_p[];
extern const uint32_t gm_tpl1g7tc1f10noh_i[];
extern const gm_tmpl_piece gm_tpl1ige45obm306_p[];
extern const gm_tmpl_piece gm_tpl1kmako3cfauf_p[];
extern const gm_tmpl gm_tpl1u24a06iag0n;
extern const uint32_t gm_tpl1u24a06iag0n_i[];
extern const gm_tmpl_piece gm_tpl1u24a06iag0n_p[];
extern const gm_spec *const gm_tpl1u24a06iag0n_s[];
extern const gm_tmpl gm_tpl20lquokhrvrc;
extern const uint32_t gm_tpl20lquokhrvrc_i[];
extern const gm_tmpl_piece gm_tpl20lquokhrvrc_p[];
extern const gm_spec *const gm_tpl20lquokhrvrc_s[];
extern const gm_tmpl_piece gm_tpl20t94jlvdndv_p[];
extern const gm_tmpl_piece gm_tpl23tf2r4e24qa_p[];
extern const gm_spec *const gm_tpl29pahnav2feq_s[];
extern const gm_tmpl_piece gm_tpl2a8tmpvk11vt_p[];
extern const gm_tmpl_piece gm_tpl2aca96qot4p8_p[];
extern const gm_spec *const gm_tpl2aofg9dsfuds_s[];
extern const gm_spec *const gm_tpl2b904kc90480_s[];
extern const gm_tmpl gm_tpl2d8hdhnr24pd;
extern const uint32_t gm_tpl2d8hdhnr24pd_i[];
extern const gm_tmpl_piece gm_tpl2d8hdhnr24pd_p[];
extern const gm_spec *const gm_tpl2d8hdhnr24pd_s[];
extern const gm_tmpl_piece gm_tpl2n8jqp2rhn52_p[];
extern const uint32_t gm_tpl2sqtkpkf81in_i[];
extern const uint32_t gm_tpl2utldc2k4g4b_i[];
extern const gm_spec *const gm_tpl3072uo9s1dtn_s[];
extern const gm_tmpl_piece gm_tpl32a3esdpchum_p[];
extern const gm_tmpl gm_tpl34lim186g0fm;
extern const uint32_t gm_tpl34lim186g0fm_i[];
extern const gm_tmpl_piece gm_tpl34lim186g0fm_p[];
extern const gm_spec *const gm_tpl34lim186g0fm_s[];
extern const gm_tmpl_piece gm_tpl37uc86rluksa_p[];
extern const gm_tmpl_piece gm_tpl3b00264af9oi_p[];
extern const uint32_t gm_tpl3bdcsso3qmi0_i[];
extern const uint32_t gm_tpl3c9lssf4k186_i[];
extern const gm_tmpl_piece gm_tpl3c9lssf4k186_p[];
extern const gm_tmpl_piece gm_tpl3kt8q9c3ih5v_p[];
extern const uint32_t gm_tpl3lpe5kp3g9ir_i[];
extern const uint32_t gm_tpl3melp777ubs8_i[];
extern const gm_tmpl gm_tpl3pvc6fn0aqps;
extern const uint32_t gm_tpl3pvc6fn0aqps_i[];
extern const gm_tmpl_piece gm_tpl3pvc6fn0aqps_p[];
extern const gm_spec *const gm_tpl3pvc6fn0aqps_s[];
extern const gm_tmpl gm_tpl3q3m44l3pqqn;
extern const uint32_t gm_tpl3q3m44l3pqqn_i[];
extern const gm_tmpl_piece gm_tpl3q3m44l3pqqn_p[];
extern const gm_spec *const gm_tpl3q3m44l3pqqn_s[];
extern const gm_spec *const gm_tpl3qt6ss8l9cgf_s[];
extern const uint32_t gm_tpl3sg21sl0o56d_i[];
extern const gm_tmpl_piece gm_tpl3sg21sl0o56d_p[];
extern const gm_spec *const gm_tpl3sv6aqbksrr5_s[];
extern const gm_tmpl_piece gm_tpl3t5edr01qp5c_p[];
extern const uint32_t gm_tpl3ttr7njhqa54_i[];
extern const gm_spec *const gm_tpl46q9qc00shi4_s[];
extern const uint32_t gm_tpl4c2mfb3cngak_i[];
extern const gm_tmpl_piece gm_tpl4da5g6o10ghc_p[];
extern const gm_spec *const gm_tpl4da5g6o10ghc_s[];
extern const uint32_t gm_tpl4eg9pptom3ij_i[];
extern const uint32_t gm_tpl4g1h0tr3apfi_i[];
extern const gm_tmpl gm_tpl4iu2nfn1okgb;
extern const uint32_t gm_tpl4iu2nfn1okgb_i[];
extern const gm_tmpl_piece gm_tpl4iu2nfn1okgb_p[];
extern const gm_spec *const gm_tpl4iu2nfn1okgb_s[];
extern const gm_tmpl_piece gm_tpl4j60geuv9mvj_p[];
extern const uint32_t gm_tpl4l75up1u8gpg_i[];
extern const gm_spec *const gm_tpl4u6a7su34sch_s[];
extern const gm_tmpl gm_tpl4upfck3qu2er;
extern const uint32_t gm_tpl4upfck3qu2er_i[];
extern const gm_tmpl_piece gm_tpl4upfck3qu2er_p[];
extern const gm_spec *const gm_tpl4upfck3qu2er_s[];
extern const uint32_t gm_tpl52abrhccsn8n_i[];
extern const gm_tmpl_piece gm_tpl53ihvkdedd31_p[];
extern const gm_tmpl_piece gm_tpl5677p7i476ao_p[];
extern const gm_tmpl gm_tpl5cbugllfe764;
extern const uint32_t gm_tpl5cbugllfe764_i[];
extern const gm_tmpl_piece gm_tpl5cbugllfe764_p[];
extern const gm_spec *const gm_tpl5cbugllfe764_s[];
extern const gm_tmpl_piece gm_tpl5cgoa6ddohcv_p[];
extern const gm_spec *const gm_tpl5gi69k0u6g2j_s[];
extern const gm_tmpl gm_tpl5gsbuafad9iq;
extern const uint32_t gm_tpl5gsbuafad9iq_i[];
extern const gm_tmpl_piece gm_tpl5gsbuafad9iq_p[];
extern const gm_spec *const gm_tpl5gsbuafad9iq_s[];
extern const gm_spec *const gm_tpl5hraomijgptv_s[];
extern const gm_tmpl_piece gm_tpl5idbni8n88m7_p[];
extern const gm_spec *const gm_tpl5ikuibflsuu2_s[];
extern const gm_spec *const gm_tpl5lj49m6u83tb_s[];
extern const gm_spec *const gm_tpl5o8dcpa0ctot_s[];
extern const gm_tmpl_piece gm_tpl5pb2b05oa5sq_p[];
extern const gm_tmpl_piece gm_tpl5rd4283boomi_p[];
extern const uint32_t gm_tpl5t4mm96lhl1f_i[];
extern const gm_tmpl_piece gm_tpl5t4mm96lhl1f_p[];
extern const gm_tmpl gm_tpl5utcgga3g5km;
extern const uint32_t gm_tpl5utcgga3g5km_i[];
extern const gm_tmpl_piece gm_tpl5utcgga3g5km_p[];
extern const gm_spec *const gm_tpl5utcgga3g5km_s[];
extern const gm_tmpl gm_tpl6104ee3qfshr;
extern const uint32_t gm_tpl6104ee3qfshr_i[];
extern const gm_tmpl_piece gm_tpl6104ee3qfshr_p[];
extern const gm_spec *const gm_tpl6104ee3qfshr_s[];
extern const gm_spec *const gm_tpl642cf7k81lop_s[];
extern const gm_tmpl gm_tpl68ptcev1olm6;
extern const uint32_t gm_tpl68ptcev1olm6_i[];
extern const gm_tmpl_piece gm_tpl68ptcev1olm6_p[];
extern const gm_spec *const gm_tpl68ptcev1olm6_s[];
extern const gm_tmpl gm_tpl6getk9kgh5bo;
extern const uint32_t gm_tpl6getk9kgh5bo_i[];
extern const gm_tmpl_piece gm_tpl6getk9kgh5bo_p[];
extern const gm_spec *const gm_tpl6getk9kgh5bo_s[];
extern const uint32_t gm_tpl6gp425a13qgr_i[];
extern const uint32_t gm_tpl6lpvgmmqlalm_i[];
extern const gm_tmpl gm_tpl6m9kug8eghlg;
extern const uint32_t gm_tpl6m9kug8eghlg_i[];
extern const gm_tmpl_piece gm_tpl6m9kug8eghlg_p[];
extern const gm_spec *const gm_tpl6m9kug8eghlg_s[];
extern const uint32_t gm_tpl6pohii1e8pbg_i[];
extern const gm_spec *const gm_tpl6qj65gvm8vp3_s[];
extern const uint32_t gm_tpl6qn0lh1bihvs_i[];
extern const gm_tmpl gm_tpl6rsespo9a6nq;
extern const uint32_t gm_tpl6rsespo9a6nq_i[];
extern const gm_tmpl_piece gm_tpl6rsespo9a6nq_p[];
extern const gm_spec *const gm_tpl6rsespo9a6nq_s[];
extern const uint32_t gm_tpl6s7ufou2uts6_i[];
extern const uint32_t gm_tpl6tu8f1h1mg85_i[];
extern const uint32_t gm_tpl6u21hsinpli4_i[];
extern const gm_tmpl_piece gm_tpl6ue06erksjt1_p[];
extern const uint32_t gm_tpl725frec6ncea_i[];
extern const gm_tmpl_piece gm_tpl73dfrd33duqe_p[];
extern const gm_tmpl gm_tpl74rusad95v1v;
extern const uint32_t gm_tpl74rusad95v1v_i[];
extern const gm_tmpl_piece gm_tpl74rusad95v1v_p[];
extern const gm_spec *const gm_tpl74rusad95v1v_s[];
extern const gm_tmpl_piece gm_tpl75bcbum1ntsg_p[];
extern const gm_spec *const gm_tpl75h0vbo3vani_s[];
extern const uint32_t gm_tpl7aoj9fb7u714_i[];
extern const gm_spec *const gm_tpl7cjap0b34jjm_s[];
extern const uint32_t gm_tpl7gc0eivell79_i[];
extern const gm_spec *const gm_tpl7m8md9j81p2p_s[];
extern const gm_tmpl_piece gm_tpl7meurf74nbc1_p[];
extern const gm_tmpl gm_tpl7qfg883s3b97;
extern const uint32_t gm_tpl7qfg883s3b97_i[];
extern const gm_tmpl_piece gm_tpl7qfg883s3b97_p[];
extern const gm_spec *const gm_tpl7qfg883s3b97_s[];
extern const gm_tmpl_piece gm_tpl7sqjangpsngf_p[];
extern const gm_tmpl gm_tpl7ut0r685hcaa;
extern const uint32_t gm_tpl7ut0r685hcaa_i[];
extern const gm_tmpl_piece gm_tpl7ut0r685hcaa_p[];
extern const gm_spec *const gm_tpl7ut0r685hcaa_s[];
extern const gm_spec *const gm_tpl80avf3gokjno_s[];
extern const gm_tmpl gm_tpl80egqk8smgev;
extern const uint32_t gm_tpl80egqk8smgev_i[];
extern const gm_tmpl_piece gm_tpl80egqk8smgev_p[];
extern const gm_spec *const gm_tpl80egqk8smgev_s[];
extern const gm_tmpl_piece gm_tpl82mi3mv6t0is_p[];
extern const gm_tmpl gm_tpl83sl0ca60bu9;
extern const uint32_t gm_tpl83sl0ca60bu9_i[];
extern const gm_tmpl_piece gm_tpl83sl0ca60bu9_p[];
extern const gm_spec *const gm_tpl83sl0ca60bu9_s[];
extern const gm_tmpl_piece gm_tpl84r77qupuujj_p[];
extern const gm_spec *const gm_tpl87nh31l9js4u_s[];
extern const uint32_t gm_tpl896mu4np77il_i[];
extern const gm_spec *const gm_tpl8f6cfe0d46ku_s[];
extern const gm_tmpl_piece gm_tpl8gj5o7rmo2fl_p[];
extern const gm_tmpl gm_tpl8gtkip9ins8o;
extern const uint32_t gm_tpl8gtkip9ins8o_i[];
extern const gm_tmpl_piece gm_tpl8gtkip9ins8o_p[];
extern const gm_spec *const gm_tpl8gtkip9ins8o_s[];
extern const gm_spec *const gm_tpl8iuhrj726dhf_s[];
extern const uint32_t gm_tpl8ptl55ago227_i[];
extern const gm_spec *const gm_tpl8q4oglbimjm0_s[];
extern const gm_tmpl gm_tpl8s6ujt4ukpnr;
extern const uint32_t gm_tpl8s6ujt4ukpnr_i[];
extern const gm_tmpl_piece gm_tpl8s6ujt4ukpnr_p[];
extern const gm_spec *const gm_tpl8s6ujt4ukpnr_s[];
extern const uint32_t gm_tpl8un84v07fkn8_i[];
extern const gm_tmpl gm_tpl8v9uhia7uc1b;
extern const uint32_t gm_tpl8v9uhia7uc1b_i[];
extern const gm_tmpl_piece gm_tpl8v9uhia7uc1b_p[];
extern const gm_spec *const gm_tpl8v9uhia7uc1b_s[];
extern const gm_tmpl_piece gm_tpl90il9jd672g8_p[];
extern const uint32_t gm_tpl91a2oiuc6ot7_i[];
extern const uint32_t gm_tpl98as72l6ukas_i[];
extern const gm_spec *const gm_tpl98as72l6ukas_s[];
extern const gm_spec *const gm_tpl98etevndg0cj_s[];
extern const gm_tmpl_piece gm_tpl9900stiqclaj_p[];
extern const uint32_t gm_tpl99gkjqjgohl8_i[];
extern const gm_tmpl_piece gm_tpl99gkjqjgohl8_p[];
extern const gm_tmpl_piece gm_tpl9crsc58mdf1n_p[];
extern const uint32_t gm_tpl9d622ubds6jn_i[];
extern const gm_tmpl gm_tpl9gmvk2gm4l5h;
extern const uint32_t gm_tpl9gmvk2gm4l5h_i[];
extern const gm_tmpl_piece gm_tpl9gmvk2gm4l5h_p[];
extern const gm_spec *const gm_tpl9gmvk2gm4l5h_s[];
extern const gm_tmpl_piece gm_tpl9h9af6kus46t_p[];
extern const gm_tmpl_piece gm_tpl9jjhckj7f3cl_p[];
extern const gm_tmpl_piece gm_tpl9jr09voqi3gh_p[];
extern const gm_tmpl_piece gm_tpl9l9rgf8juo7o_p[];
extern const gm_spec *const gm_tpl9l9rgf8juo7o_s[];
extern const gm_spec *const gm_tpl9p5406jtlms7_s[];
extern const uint32_t gm_tpl9rp34se77v4o_i[];
extern const uint32_t gm_tpl9sifsarv7t06_i[];
extern const gm_tmpl gm_tpla6iguqiv4jat;
extern const uint32_t gm_tpla6iguqiv4jat_i[];
extern const gm_tmpl_piece gm_tpla6iguqiv4jat_p[];
extern const gm_spec *const gm_tpla6iguqiv4jat_s[];
extern const uint32_t gm_tpla74als5inv2i_i[];
extern const uint32_t gm_tpla9stdteeiicv_i[];
extern const gm_tmpl_piece gm_tplabkhlaogn35v_p[];
extern const gm_spec *const gm_tplacb81m1n6g9e_s[];
extern const uint32_t gm_tplad88kt6677ij_i[];
extern const gm_spec *const gm_tplae28pp9b49u1_s[];
extern const uint32_t gm_tplah312uj860uu_i[];
extern const uint32_t gm_tplaljstchd88ft_i[];
extern const gm_spec *const gm_tplalu8vhij0mma_s[];
extern const gm_tmpl_piece gm_tplamv2e4uailq7_p[];
extern const gm_spec *const gm_tplanqv6irfvtut_s[];
extern const uint32_t gm_tplaoelja80vfud_i[];
extern const uint32_t gm_tplaop1mt2b87qp_i[];
extern const uint32_t gm_tplap4dl087fd4l_i[];
extern const gm_tmpl_piece gm_tplar04pgor24ut_p[];
extern const uint32_t gm_tplarvc5ebbsegd_i[];
extern const gm_tmpl gm_tplb2ihdc8dbskd;
extern const uint32_t gm_tplb2ihdc8dbskd_i[];
extern const gm_tmpl_piece gm_tplb2ihdc8dbskd_p[];
extern const gm_spec *const gm_tplb2ihdc8dbskd_s[];
extern const gm_spec *const gm_tplb52vln6fobrq_s[];
extern const uint32_t gm_tplb86t2p96msdt_i[];
extern const gm_tmpl_piece gm_tplb86t2p96msdt_p[];
extern const gm_tmpl gm_tplbbsc15j8h2ga;
extern const uint32_t gm_tplbbsc15j8h2ga_i[];
extern const gm_tmpl_piece gm_tplbbsc15j8h2ga_p[];
extern const gm_spec *const gm_tplbbsc15j8h2ga_s[];
extern const gm_spec *const gm_tplbds86ojmcoik_s[];
extern const gm_tmpl gm_tplbg97dugo9otc;
extern const uint32_t gm_tplbg97dugo9otc_i[];
extern const gm_tmpl_piece gm_tplbg97dugo9otc_p[];
extern const gm_spec *const gm_tplbg97dugo9otc_s[];
extern const uint32_t gm_tplblrluopde8aq_i[];
extern const gm_tmpl_piece gm_tplbn5t5stpvru2_p[];
extern const gm_tmpl gm_tplbnm8984s77af;
extern const uint32_t gm_tplbnm8984s77af_i[];
extern const gm_tmpl_piece gm_tplbnm8984s77af_p[];
extern const gm_spec *const gm_tplbnm8984s77af_s[];
extern const uint32_t gm_tplbo11j4rgqkb3_i[];
extern const gm_tmpl gm_tplbo3vrh9egnst;
extern const uint32_t gm_tplbo3vrh9egnst_i[];
extern const gm_tmpl_piece gm_tplbo3vrh9egnst_p[];
extern const gm_spec *const gm_tplbo3vrh9egnst_s[];
extern const gm_spec *const gm_tplbog2sc0rf3ot_s[];
extern const gm_spec *const gm_tplbr0fi0201tmv_s[];
extern const gm_tmpl gm_tplbsca6gthghjf;
extern const uint32_t gm_tplbsca6gthghjf_i[];
extern const gm_tmpl_piece gm_tplbsca6gthghjf_p[];
extern const gm_spec *const gm_tplbsca6gthghjf_s[];
extern const uint32_t gm_tplbtqgdimqhkr1_i[];
extern const gm_tmpl_piece gm_tplbu8sthucqj1b_p[];
extern const gm_spec *const gm_tplc5cre0uqposd_s[];
extern const gm_tmpl gm_tplc65rc46hqohp;
extern const uint32_t gm_tplc65rc46hqohp_i[];
extern const gm_tmpl_piece gm_tplc65rc46hqohp_p[];
extern const gm_spec *const gm_tplc65rc46hqohp_s[];
extern const uint32_t gm_tplc70rik6173ge_i[];
extern const uint32_t gm_tplc809u7fr7kg6_i[];
extern const gm_spec *const gm_tplc90dj04km0n5_s[];
extern const gm_spec *const gm_tplc9tp23qd34hn_s[];
extern const gm_spec *const gm_tplcddb08maq348_s[];
extern const gm_spec *const gm_tplceemmmm7iuq6_s[];
extern const gm_tmpl_piece gm_tplceihv99elj2t_p[];
extern const gm_tmpl gm_tplchsi5ghu9772;
extern const uint32_t gm_tplchsi5ghu9772_i[];
extern const gm_tmpl_piece gm_tplchsi5ghu9772_p[];
extern const gm_spec *const gm_tplchsi5ghu9772_s[];
extern const gm_tmpl_piece gm_tplcjeg5mjcrb8d_p[];
extern const uint32_t gm_tplclks93pirumq_i[];
extern const gm_tmpl_piece gm_tplcn6kjl2krl42_p[];
extern const uint32_t gm_tplcseelhcfsg75_i[];
extern const gm_tmpl_piece gm_tplcseelhcfsg75_p[];
extern const gm_spec *const gm_tplcssa18c20t1h_s[];
extern const gm_tmpl gm_tplcttkqubjcaqf;
extern const uint32_t gm_tplcttkqubjcaqf_i[];
extern const gm_tmpl_piece gm_tplcttkqubjcaqf_p[];
extern const gm_spec *const gm_tplcttkqubjcaqf_s[];
extern const uint32_t gm_tplcvnbkkkji94u_i[];
extern const uint32_t gm_tpld4u3te7g9c5v_i[];
extern const gm_spec *const gm_tpld611fjclu2tb_s[];
extern const gm_tmpl gm_tpld76me7t4lkag;
extern const uint32_t gm_tpld76me7t4lkag_i[];
extern const gm_tmpl_piece gm_tpld76me7t4lkag_p[];
extern const gm_spec *const gm_tpld76me7t4lkag_s[];
extern const gm_tmpl_piece gm_tpld7ebjjnpmsr0_p[];
extern const gm_tmpl_piece gm_tpld8p6jllbv5ar_p[];
extern const uint32_t gm_tpldf3kp1n96ota_i[];
extern const uint32_t gm_tpldhof7u5v5b2c_i[];
extern const gm_tmpl_piece gm_tpldlrsentitfg3_p[];
extern const gm_tmpl_piece gm_tpldm28gt81dafq_p[];
extern const gm_tmpl gm_tpldn8tr7ddtik6;
extern const uint32_t gm_tpldn8tr7ddtik6_i[];
extern const gm_tmpl_piece gm_tpldn8tr7ddtik6_p[];
extern const gm_spec *const gm_tpldn8tr7ddtik6_s[];
extern const uint32_t gm_tpldpi521pvp06p_i[];
extern const gm_tmpl gm_tpldt4nur6h705h;
extern const uint32_t gm_tpldt4nur6h705h_i[];
extern const gm_tmpl_piece gm_tpldt4nur6h705h_p[];
extern const gm_spec *const gm_tpldt4nur6h705h_s[];
extern const gm_tmpl_piece gm_tpldtaonf5laaam_p[];
extern const gm_tmpl_piece gm_tplduhq10oq213m_p[];
extern const gm_tmpl_piece gm_tpldumo4kdlpj8p_p[];
extern const uint32_t gm_tpldvh3e1jcen1u_i[];
extern const gm_spec *const gm_tpldvh3e1jcen1u_s[];
extern const gm_tmpl gm_tple68gu1adcjq9;
extern const uint32_t gm_tple68gu1adcjq9_i[];
extern const gm_tmpl_piece gm_tple68gu1adcjq9_p[];
extern const gm_spec *const gm_tple68gu1adcjq9_s[];
extern const gm_tmpl_piece gm_tple7ukme0qchh6_p[];
extern const gm_tmpl_piece gm_tplearne4k3u61l_p[];
extern const gm_spec *const gm_tpleeuqgcr11ngn_s[];
extern const uint32_t gm_tplegk945imac1h_i[];
extern const gm_spec *const gm_tplegk945imac1h_s[];
extern const gm_spec *const gm_tpleie0q8nvjqch_s[];
extern const gm_tmpl gm_tpleiji4s5drk3o;
extern const uint32_t gm_tpleiji4s5drk3o_i[];
extern const gm_tmpl_piece gm_tpleiji4s5drk3o_p[];
extern const gm_spec *const gm_tpleiji4s5drk3o_s[];
extern const gm_tmpl gm_tpleiobdo4rm4hs;
extern const uint32_t gm_tpleiobdo4rm4hs_i[];
extern const gm_tmpl_piece gm_tpleiobdo4rm4hs_p[];
extern const gm_spec *const gm_tpleiobdo4rm4hs_s[];
extern const gm_tmpl_piece gm_tplemb9urr8jmq6_p[];
extern const uint32_t gm_tpleonu21sc9fi7_i[];
extern const gm_tmpl gm_tpleoop2177apvc;
extern const uint32_t gm_tpleoop2177apvc_i[];
extern const gm_tmpl_piece gm_tpleoop2177apvc_p[];
extern const gm_spec *const gm_tpleoop2177apvc_s[];
extern const gm_spec *const gm_tplesi2enviniss_s[];
extern const gm_tmpl gm_tplet6obcbkjbht;
extern const uint32_t gm_tplet6obcbkjbht_i[];
extern const gm_tmpl_piece gm_tplet6obcbkjbht_p[];
extern const gm_spec *const gm_tplet6obcbkjbht_s[];
extern const gm_tmpl gm_tplf0dvnr2mq4ft;
extern const uint32_t gm_tplf0dvnr2mq4ft_i[];
extern const gm_tmpl_piece gm_tplf0dvnr2mq4ft_p[];
extern const gm_spec *const gm_tplf0dvnr2mq4ft_s[];
extern const gm_tmpl gm_tplf11rsbkg9afs;
extern const uint32_t gm_tplf11rsbkg9afs_i[];
extern const gm_tmpl_piece gm_tplf11rsbkg9afs_p[];
extern const gm_spec *const gm_tplf11rsbkg9afs_s[];
extern const gm_tmpl_piece gm_tplf27d39e1vcer_p[];
extern const gm_tmpl_piece gm_tplf2ivserdf4ic_p[];
extern const gm_tmpl_piece gm_tplf4oacobin5qk_p[];
extern const gm_spec *const gm_tplf9434bnahqi1_s[];
extern const gm_tmpl gm_tplf9jp9gfh0eik;
extern const uint32_t gm_tplf9jp9gfh0eik_i[];
extern const gm_tmpl_piece gm_tplf9jp9gfh0eik_p[];
extern const gm_spec *const gm_tplf9jp9gfh0eik_s[];
extern const gm_tmpl_piece gm_tplfb67h0nat3pe_p[];
extern const gm_tmpl gm_tplfcj32ttpsd6a;
extern const uint32_t gm_tplfcj32ttpsd6a_i[];
extern const gm_tmpl_piece gm_tplfcj32ttpsd6a_p[];
extern const gm_spec *const gm_tplfcj32ttpsd6a_s[];
extern const gm_spec *const gm_tplfe53mjoakni4_s[];
extern const gm_tmpl gm_tplfe6giveqr9e1;
extern const uint32_t gm_tplfe6giveqr9e1_i[];
extern const gm_tmpl_piece gm_tplfe6giveqr9e1_p[];
extern const gm_spec *const gm_tplfe6giveqr9e1_s[];
extern const uint32_t gm_tplff72i6ku4gld_i[];
extern const gm_spec *const gm_tplff85tslj1ph5_s[];
extern const uint32_t gm_tplfft5kohcphn8_i[];
extern const gm_tmpl_piece gm_tplfgpjeqkl6ivg_p[];
extern const gm_spec *const gm_tplfkugp8hqqhvu_s[];
extern const gm_tmpl gm_tplfm1jmgsrn2ua;
extern const uint32_t gm_tplfm1jmgsrn2ua_i[];
extern const gm_tmpl_piece gm_tplfm1jmgsrn2ua_p[];
extern const gm_spec *const gm_tplfm1jmgsrn2ua_s[];
extern const gm_spec *const gm_tplfm527r729efa_s[];
extern const gm_spec *const gm_tplfpi7koctqa7b_s[];
extern const uint32_t gm_tplfqju53pb0vaj_i[];
extern const uint32_t gm_tplfsj0kbueolvv_i[];
extern const gm_tmpl_piece gm_tplfsj0kbueolvv_p[];
extern const gm_spec *const gm_tplfsj0kbueolvv_s[];
extern const uint32_t gm_tplfsmasr3tgalo_i[];
extern const gm_tmpl gm_tplfsrd1mgov7nd;
extern const uint32_t gm_tplfsrd1mgov7nd_i[];
extern const gm_tmpl_piece gm_tplfsrd1mgov7nd_p[];
extern const gm_spec *const gm_tplfsrd1mgov7nd_s[];
extern const gm_tmpl gm_tplft0ecs37svcn;
extern const uint32_t gm_tplft0ecs37svcn_i[];
extern const gm_tmpl_piece gm_tplft0ecs37svcn_p[];
extern const gm_spec *const gm_tplft0ecs37svcn_s[];
extern const uint32_t gm_tplft0gl34gb7ed_i[];
extern const uint32_t gm_tplft4ksaprlqfg_i[];
extern const uint32_t gm_tplftg0h8omro11_i[];
extern const gm_spec *const gm_tplg0lh6vujmm6o_s[];
extern const gm_tmpl_piece gm_tplg21ilonldhva_p[];
extern const gm_tmpl_piece gm_tplg45fl0f0qtll_p[];
extern const gm_tmpl gm_tplg4k0uitmfhf0;
extern const uint32_t gm_tplg4k0uitmfhf0_i[];
extern const gm_tmpl_piece gm_tplg4k0uitmfhf0_p[];
extern const gm_spec *const gm_tplg4k0uitmfhf0_s[];
extern const uint32_t gm_tplg7ocbg8djuig_i[];
extern const gm_tmpl_piece gm_tplg9fiebfrg07k_p[];
extern const gm_tmpl_piece gm_tplgcrr0tu9874k_p[];
extern const gm_spec *const gm_tplgfhhtcka09o4_s[];
extern const gm_spec *const gm_tplggs57b0p2or4_s[];
extern const gm_spec *const gm_tplgl79fs8kklen_s[];
extern const uint32_t gm_tplgm9vv1vtdqi9_i[];
extern const gm_tmpl gm_tplgnbsn2vgdohk;
extern const uint32_t gm_tplgnbsn2vgdohk_i[];
extern const gm_tmpl_piece gm_tplgnbsn2vgdohk_p[];
extern const gm_spec *const gm_tplgnbsn2vgdohk_s[];
extern const gm_tmpl gm_tplgp08d1iih1si;
extern const uint32_t gm_tplgp08d1iih1si_i[];
extern const gm_tmpl_piece gm_tplgp08d1iih1si_p[];
extern const gm_spec *const gm_tplgp08d1iih1si_s[];
extern const gm_tmpl_piece gm_tplgr8ep9alj0ph_p[];
extern const gm_tmpl gm_tplgvbr3vejj74c;
extern const uint32_t gm_tplgvbr3vejj74c_i[];
extern const gm_tmpl_piece gm_tplgvbr3vejj74c_p[];
extern const gm_spec *const gm_tplgvbr3vejj74c_s[];
extern const gm_tmpl gm_tplgvqtt867s0f6;
extern const uint32_t gm_tplgvqtt867s0f6_i[];
extern const gm_tmpl_piece gm_tplgvqtt867s0f6_p[];
extern const gm_spec *const gm_tplgvqtt867s0f6_s[];
extern const uint32_t gm_tplh05i67kfcnal_i[];
extern const uint32_t gm_tplhc78l95r8lfq_i[];
extern const gm_spec *const gm_tplhde3h0j19bik_s[];
extern const gm_tmpl gm_tplhi0fd9nctd4b;
extern const uint32_t gm_tplhi0fd9nctd4b_i[];
extern const gm_tmpl_piece gm_tplhi0fd9nctd4b_p[];
extern const gm_spec *const gm_tplhi0fd9nctd4b_s[];
extern const gm_tmpl gm_tplhjefu2ek0n21;
extern const uint32_t gm_tplhjefu2ek0n21_i[];
extern const gm_tmpl_piece gm_tplhjefu2ek0n21_p[];
extern const gm_spec *const gm_tplhjefu2ek0n21_s[];
extern const uint32_t gm_tplhksbien67lqe_i[];
extern const uint32_t gm_tplhnpn03800fme_i[];
extern const gm_tmpl_piece gm_tplhonv8g349dv9_p[];
extern const gm_spec *const gm_tplhos3sjrj7v9v_s[];
extern const gm_spec *const gm_tplhq496kul059l_s[];
extern const gm_spec *const gm_tplhr052mejl71h_s[];
extern const gm_spec *const gm_tplhrqv5p3pfbh5_s[];
extern const gm_tmpl gm_tplhs7ofk4c8qgg;
extern const uint32_t gm_tplhs7ofk4c8qgg_i[];
extern const gm_tmpl_piece gm_tplhs7ofk4c8qgg_p[];
extern const gm_spec *const gm_tplhs7ofk4c8qgg_s[];
extern const gm_spec *const gm_tplhsmbcv8t80v3_s[];
extern const uint32_t gm_tplhtkhdjclkudk_i[];
extern const gm_spec *const gm_tplhv087vo2q53g_s[];
extern const uint32_t gm_tpli1qpa76dm073_i[];
extern const gm_spec *const gm_tpli2ivqo4qj5ok_s[];
extern const gm_tmpl_piece gm_tpli2vu74n9ss6f_p[];
extern const gm_tmpl gm_tpli3i5m2srtl1a;
extern const uint32_t gm_tpli3i5m2srtl1a_i[];
extern const gm_tmpl_piece gm_tpli3i5m2srtl1a_p[];
extern const gm_spec *const gm_tpli3i5m2srtl1a_s[];
extern const gm_tmpl_piece gm_tpli3v24a6u14sa_p[];
extern const uint32_t gm_tpli7ci7u4snr8b_i[];
extern const gm_tmpl gm_tpli9foo8ib8qrk;
extern const uint32_t gm_tpli9foo8ib8qrk_i[];
extern const gm_tmpl_piece gm_tpli9foo8ib8qrk_p[];
extern const gm_spec *const gm_tpli9foo8ib8qrk_s[];
extern const gm_tmpl_piece gm_tpli9uflldtkfq3_p[];
extern const gm_tmpl_piece gm_tplibsdn3f4sfh0_p[];
extern const uint32_t gm_tplicg84n3os024_i[];
extern const gm_tmpl gm_tplicuqpjvsak60;
extern const uint32_t gm_tplicuqpjvsak60_i[];
extern const gm_tmpl_piece gm_tplicuqpjvsak60_p[];
extern const gm_spec *const gm_tplicuqpjvsak60_s[];
extern const uint32_t gm_tplidajav2hoc6k_i[];
extern const gm_tmpl_piece gm_tplidcjkf79g8le_p[];
extern const gm_tmpl_piece gm_tplie81jau63n6g_p[];
extern const gm_tmpl gm_tplim7pg0q4u4tg;
extern const uint32_t gm_tplim7pg0q4u4tg_i[];
extern const gm_tmpl_piece gm_tplim7pg0q4u4tg_p[];
extern const gm_spec *const gm_tplim7pg0q4u4tg_s[];
extern const gm_tmpl gm_tplio7v2odie8p1;
extern const uint32_t gm_tplio7v2odie8p1_i[];
extern const gm_tmpl_piece gm_tplio7v2odie8p1_p[];
extern const gm_spec *const gm_tplio7v2odie8p1_s[];
extern const gm_tmpl_piece gm_tplip1v4sd2477s_p[];
extern const gm_tmpl_piece gm_tplipqn9urt53l3_p[];
extern const gm_tmpl gm_tplir6i0jod9ogg;
extern const uint32_t gm_tplir6i0jod9ogg_i[];
extern const gm_tmpl_piece gm_tplir6i0jod9ogg_p[];
extern const gm_spec *const gm_tplir6i0jod9ogg_s[];
extern const gm_tmpl_piece gm_tplivckk5jvcluc_p[];
extern const uint32_t gm_tplj0kco52pjdd3_i[];
extern const gm_tmpl gm_tplj2fkvs2pglcq;
extern const uint32_t gm_tplj2fkvs2pglcq_i[];
extern const gm_tmpl_piece gm_tplj2fkvs2pglcq_p[];
extern const gm_spec *const gm_tplj2fkvs2pglcq_s[];
extern const uint32_t gm_tplj3vfuklvht3e_i[];
extern const gm_tmpl_piece gm_tplj451rojbvr15_p[];
extern const gm_tmpl gm_tplj57b11lvidge;
extern const uint32_t gm_tplj57b11lvidge_i[];
extern const gm_tmpl_piece gm_tplj57b11lvidge_p[];
extern const gm_spec *const gm_tplj57b11lvidge_s[];
extern const gm_tmpl_piece gm_tplj5oj2b2mgc1e_p[];
extern const gm_tmpl gm_tplj9vh1qm5m031;
extern const uint32_t gm_tplj9vh1qm5m031_i[];
extern const gm_tmpl_piece gm_tplj9vh1qm5m031_p[];
extern const gm_spec *const gm_tplj9vh1qm5m031_s[];
extern const uint32_t gm_tplja7aur1oiv70_i[];
extern const gm_tmpl gm_tpljbk2s8tv7r8m;
extern const uint32_t gm_tpljbk2s8tv7r8m_i[];
extern const gm_tmpl_piece gm_tpljbk2s8tv7r8m_p[];
extern const gm_spec *const gm_tpljbk2s8tv7r8m_s[];
extern const gm_tmpl_piece gm_tpljbuiab632ij7_p[];
extern const gm_tmpl_piece gm_tpljclhasnf2sgk_p[];
extern const gm_tmpl gm_tpljdnrgbsps94k;
extern const uint32_t gm_tpljdnrgbsps94k_i[];
extern const gm_tmpl_piece gm_tpljdnrgbsps94k_p[];
extern const gm_spec *const gm_tpljdnrgbsps94k_s[];
extern const uint32_t gm_tpljepepmhj12uk_i[];
extern const gm_tmpl_piece gm_tpljf9iocqf0fr6_p[];
extern const gm_tmpl_piece gm_tpljg9idve5dgca_p[];
extern const gm_spec *const gm_tpljp2husef3b2l_s[];
extern const gm_spec *const gm_tpljq1be78i0ptp_s[];
extern const gm_tmpl_piece gm_tpljqhtbatb6393_p[];
extern const uint32_t gm_tpljtd2ora02kne_i[];
extern const gm_tmpl_piece gm_tpljtosegjj37da_p[];
extern const gm_tmpl_piece gm_tpljubfenqh4454_p[];
extern const gm_spec *const gm_tpljueetjft1ril_s[];
extern const gm_tmpl_piece gm_tplk25d3iiaamil_p[];
extern const gm_tmpl gm_tplk2nk1v0q7fq6;
extern const uint32_t gm_tplk2nk1v0q7fq6_i[];
extern const gm_tmpl_piece gm_tplk2nk1v0q7fq6_p[];
extern const gm_spec *const gm_tplk2nk1v0q7fq6_s[];
extern const gm_tmpl_piece gm_tplk5aa8gu60p68_p[];
extern const gm_tmpl_piece gm_tplk66j4h09rih6_p[];
extern const gm_spec *const gm_tplka0n288r3ccr_s[];
extern const uint32_t gm_tplkd4irlmplk3e_i[];
extern const gm_tmpl gm_tplkg3pomogcrsa;
extern const uint32_t gm_tplkg3pomogcrsa_i[];
extern const gm_tmpl_piece gm_tplkg3pomogcrsa_p[];
extern const gm_spec *const gm_tplkg3pomogcrsa_s[];
extern const uint32_t gm_tplkinjhvj7vqlj_i[];
extern const gm_tmpl_piece gm_tplkinjhvj7vqlj_p[];
extern const uint32_t gm_tplkj8cf8psv8p6_i[];
extern const uint32_t gm_tplkk98947i5b3i_i[];
extern const gm_tmpl gm_tplkm7hvhnk1mpd;
extern const uint32_t gm_tplkm7hvhnk1mpd_i[];
extern const gm_tmpl_piece gm_tplkm7hvhnk1mpd_p[];
extern const gm_spec *const gm_tplkm7hvhnk1mpd_s[];
extern const uint32_t gm_tplknu1chv781cc_i[];
extern const gm_spec *const gm_tplkpmnsso79v4r_s[];
extern const gm_spec *const gm_tplkqsnkpnsqknj_s[];
extern const uint32_t gm_tplktj7cco9lq40_i[];
extern const gm_tmpl_piece gm_tplktj7cco9lq40_p[];
extern const uint32_t gm_tplkvqpieru7v5v_i[];
extern const gm_spec *const gm_tplkvqpieru7v5v_s[];
extern const gm_tmpl gm_tpll1g8iua2gpdb;
extern const uint32_t gm_tpll1g8iua2gpdb_i[];
extern const gm_tmpl_piece gm_tpll1g8iua2gpdb_p[];
extern const gm_spec *const gm_tpll1g8iua2gpdb_s[];
extern const gm_tmpl_piece gm_tpll1ot8bjie65s_p[];
extern const uint32_t gm_tpll1qgtsa3fmcg_i[];
extern const gm_tmpl gm_tpll1t63hmppo21;
extern const uint32_t gm_tpll1t63hmppo21_i[];
extern const gm_tmpl_piece gm_tpll1t63hmppo21_p[];
extern const gm_spec *const gm_tpll1t63hmppo21_s[];
extern const uint32_t gm_tpll598l7v772rm_i[];
extern const gm_tmpl gm_tpll738pfnpjq8c;
extern const uint32_t gm_tpll738pfnpjq8c_i[];
extern const gm_tmpl_piece gm_tpll738pfnpjq8c_p[];
extern const gm_spec *const gm_tpll738pfnpjq8c_s[];
extern const uint32_t gm_tpll8q455cp9mhi_i[];
extern const gm_tmpl gm_tpll9g0ell7ocpk;
extern const uint32_t gm_tpll9g0ell7ocpk_i[];
extern const gm_tmpl_piece gm_tpll9g0ell7ocpk_p[];
extern const gm_spec *const gm_tpll9g0ell7ocpk_s[];
extern const gm_tmpl_piece gm_tpllaqikqjbb69k_p[];
extern const gm_tmpl gm_tpllddo4nlukosd;
extern const uint32_t gm_tpllddo4nlukosd_i[];
extern const gm_tmpl_piece gm_tpllddo4nlukosd_p[];
extern const gm_spec *const gm_tpllddo4nlukosd_s[];
extern const uint32_t gm_tpllfhth9mee4q8_i[];
extern const gm_tmpl gm_tpllg6ik7v6st8g;
extern const uint32_t gm_tpllg6ik7v6st8g_i[];
extern const gm_tmpl_piece gm_tpllg6ik7v6st8g_p[];
extern const gm_spec *const gm_tpllg6ik7v6st8g_s[];
extern const uint32_t gm_tpllij295ucsdin_i[];
extern const uint32_t gm_tpllktp07diubcq_i[];
extern const gm_tmpl gm_tpllktsmjqc70bb;
extern const uint32_t gm_tpllktsmjqc70bb_i[];
extern const gm_tmpl_piece gm_tpllktsmjqc70bb_p[];
extern const gm_spec *const gm_tpllktsmjqc70bb_s[];
extern const gm_spec *const gm_tpllm484u6fuiq3_s[];
extern const uint32_t gm_tpllmk6lj8ru3s2_i[];
extern const gm_tmpl gm_tpllmofqkiu75lh;
extern const uint32_t gm_tpllmofqkiu75lh_i[];
extern const gm_tmpl_piece gm_tpllmofqkiu75lh_p[];
extern const gm_spec *const gm_tpllmofqkiu75lh_s[];
extern const uint32_t gm_tpllpopiint29pt_i[];
extern const gm_tmpl_piece gm_tpllpopiint29pt_p[];
extern const uint32_t gm_tplls1lesito750_i[];
extern const gm_tmpl gm_tpllsaus03ne167;
extern const uint32_t gm_tpllsaus03ne167_i[];
extern const gm_tmpl_piece gm_tpllsaus03ne167_p[];
extern const gm_spec *const gm_tpllsaus03ne167_s[];
extern const uint32_t gm_tplm0hmbm6de8ke_i[];
extern const gm_tmpl_piece gm_tplm3dvc32djhr7_p[];
extern const gm_spec *const gm_tplm6g8a9odsasi_s[];
extern const gm_spec *const gm_tplm8j5ofcfkkns_s[];
extern const gm_tmpl_piece gm_tplm8s7gnb70j1j_p[];
extern const gm_tmpl gm_tplmaqqdmni75bf;
extern const uint32_t gm_tplmaqqdmni75bf_i[];
extern const gm_tmpl_piece gm_tplmaqqdmni75bf_p[];
extern const gm_spec *const gm_tplmaqqdmni75bf_s[];
extern const gm_spec *const gm_tplmb77tke0r7gp_s[];
extern const gm_tmpl gm_tplmjku4vg3eupf;
extern const uint32_t gm_tplmjku4vg3eupf_i[];
extern const gm_tmpl_piece gm_tplmjku4vg3eupf_p[];
extern const gm_spec *const gm_tplmjku4vg3eupf_s[];
extern const gm_tmpl_piece gm_tplmjp2t6uo60tb_p[];
extern const gm_tmpl_piece gm_tplmnat7396cfm2_p[];
extern const gm_tmpl gm_tplmo458jpb0n1e;
extern const uint32_t gm_tplmo458jpb0n1e_i[];
extern const gm_tmpl_piece gm_tplmo458jpb0n1e_p[];
extern const gm_spec *const gm_tplmo458jpb0n1e_s[];
extern const gm_tmpl_piece gm_tplmoo8v17lb0ql_p[];
extern const gm_tmpl gm_tplmtg92v4cesud;
extern const uint32_t gm_tplmtg92v4cesud_i[];
extern const gm_tmpl_piece gm_tplmtg92v4cesud_p[];
extern const gm_spec *const gm_tplmtg92v4cesud_s[];
extern const gm_spec *const gm_tplmueh9mdvaqub_s[];
extern const gm_tmpl gm_tpln1ol2o7bp7d9;
extern const uint32_t gm_tpln1ol2o7bp7d9_i[];
extern const gm_tmpl_piece gm_tpln1ol2o7bp7d9_p[];
extern const gm_spec *const gm_tpln1ol2o7bp7d9_s[];
extern const gm_tmpl gm_tpln2bfb96sbsnj;
extern const uint32_t gm_tpln2bfb96sbsnj_i[];
extern const gm_tmpl_piece gm_tpln2bfb96sbsnj_p[];
extern const gm_spec *const gm_tpln2bfb96sbsnj_s[];
extern const gm_spec *const gm_tpln38mjgenps81_s[];
extern const uint32_t gm_tpln4i290aeoim9_i[];
extern const gm_tmpl gm_tpln4t06vgusdj4;
extern const uint32_t gm_tpln4t06vgusdj4_i[];
extern const gm_tmpl_piece gm_tpln4t06vgusdj4_p[];
extern const gm_spec *const gm_tpln4t06vgusdj4_s[];
extern const uint32_t gm_tpln5ioe1q518f0_i[];
extern const gm_tmpl_piece gm_tpln7alt1hrab2m_p[];
extern const gm_tmpl_piece gm_tplnf26gla7mdtp_p[];
extern const gm_tmpl_piece gm_tplnfcleo92vmvj_p[];
extern const uint32_t gm_tplnko388ar3ptd_i[];
extern const uint32_t gm_tplnmufhmou1ie5_i[];
extern const uint32_t gm_tplno0m596p67h3_i[];
extern const gm_spec *const gm_tplnr2qhie4t5ta_s[];
extern const uint32_t gm_tplns4e3al0r331_i[];
extern const uint32_t gm_tplntk567ck43t8_i[];
extern const gm_tmpl gm_tplnv17naljkeai;
extern const uint32_t gm_tplnv17naljkeai_i[];
extern const gm_tmpl_piece gm_tplnv17naljkeai_p[];
extern const gm_spec *const gm_tplnv17naljkeai_s[];
extern const gm_spec *const gm_tplo12j44trajdm_s[];
extern const gm_tmpl gm_tplo12k9ajl5nes;
extern const uint32_t gm_tplo12k9ajl5nes_i[];
extern const gm_tmpl_piece gm_tplo12k9ajl5nes_p[];
extern const gm_spec *const gm_tplo12k9ajl5nes_s[];
extern const gm_tmpl_piece gm_tplo481o6n7og1g_p[];
extern const gm_spec *const gm_tplodlbfsp8tfu3_s[];
extern const gm_spec *const gm_tplofbca76togmi_s[];
extern const uint32_t gm_tploh2305pu3svo_i[];
extern const gm_tmpl gm_tploj5r79v5kirr;
extern const uint32_t gm_tploj5r79v5kirr_i[];
extern const gm_tmpl_piece gm_tploj5r79v5kirr_p[];
extern const gm_spec *const gm_tploj5r79v5kirr_s[];
extern const gm_tmpl gm_tplokoueqaolfmt;
extern const uint32_t gm_tplokoueqaolfmt_i[];
extern const gm_tmpl_piece gm_tplokoueqaolfmt_p[];
extern const gm_spec *const gm_tplokoueqaolfmt_s[];
extern const uint32_t gm_tplom6fga2t4kfv_i[];
extern const uint32_t gm_tplon7jjdagu30i_i[];
extern const gm_spec *const gm_tplon7jjdagu30i_s[];
extern const uint32_t gm_tplop2uhngiv88m_i[];
extern const gm_tmpl_piece gm_tplopbg40ai4id4_p[];
extern const gm_tmpl gm_tplopnhfma5is23;
extern const uint32_t gm_tplopnhfma5is23_i[];
extern const gm_tmpl_piece gm_tplopnhfma5is23_p[];
extern const gm_spec *const gm_tplopnhfma5is23_s[];
extern const gm_tmpl_piece gm_tplorj2ck0ovl7t_p[];
extern const gm_spec *const gm_tplovio05rtno6h_s[];
extern const uint32_t gm_tplovoda71kp04v_i[];
extern const gm_spec *const gm_tplp3856qa72vhf_s[];
extern const uint32_t gm_tplp7srseh4nakh_i[];
extern const gm_tmpl gm_tplp93m8c6u3nrp;
extern const uint32_t gm_tplp93m8c6u3nrp_i[];
extern const gm_tmpl_piece gm_tplp93m8c6u3nrp_p[];
extern const gm_spec *const gm_tplp93m8c6u3nrp_s[];
extern const gm_tmpl gm_tplpa402pkgji4o;
extern const uint32_t gm_tplpa402pkgji4o_i[];
extern const gm_tmpl_piece gm_tplpa402pkgji4o_p[];
extern const gm_spec *const gm_tplpa402pkgji4o_s[];
extern const gm_tmpl gm_tplpcqqtntqphus;
extern const uint32_t gm_tplpcqqtntqphus_i[];
extern const gm_tmpl_piece gm_tplpcqqtntqphus_p[];
extern const gm_spec *const gm_tplpcqqtntqphus_s[];
extern const gm_tmpl gm_tplpdnopu1p8235;
extern const uint32_t gm_tplpdnopu1p8235_i[];
extern const gm_tmpl_piece gm_tplpdnopu1p8235_p[];
extern const gm_spec *const gm_tplpdnopu1p8235_s[];
extern const gm_tmpl gm_tplpilpt4lu4sgv;
extern const uint32_t gm_tplpilpt4lu4sgv_i[];
extern const gm_tmpl_piece gm_tplpilpt4lu4sgv_p[];
extern const gm_spec *const gm_tplpilpt4lu4sgv_s[];
extern const gm_tmpl_piece gm_tplpisv4chqaruo_p[];
extern const gm_tmpl gm_tplpjsmktfrt57b;
extern const uint32_t gm_tplpjsmktfrt57b_i[];
extern const gm_tmpl_piece gm_tplpjsmktfrt57b_p[];
extern const gm_spec *const gm_tplpjsmktfrt57b_s[];
extern const gm_tmpl_piece gm_tplpntqck8i8f5b_p[];
extern const gm_tmpl_piece gm_tplpoe8f3eln4m2_p[];
extern const gm_spec *const gm_tplpr87249imr2e_s[];
extern const gm_tmpl_piece gm_tplptfb9kvaaidf_p[];
extern const gm_tmpl gm_tplptk7v9d6qojh;
extern const uint32_t gm_tplptk7v9d6qojh_i[];
extern const gm_tmpl_piece gm_tplptk7v9d6qojh_p[];
extern const gm_spec *const gm_tplptk7v9d6qojh_s[];
extern const gm_tmpl_piece gm_tplptu6sgqf50o0_p[];
extern const gm_tmpl_piece gm_tplpuv9c7er9lrc_p[];
extern const gm_spec *const gm_tplq0mvos8lisnf_s[];
extern const gm_tmpl_piece gm_tplq11qqgpg1tv1_p[];
extern const gm_tmpl_piece gm_tplq12pt4e53uj3_p[];
extern const gm_tmpl gm_tplq22c8v3q90vp;
extern const uint32_t gm_tplq22c8v3q90vp_i[];
extern const gm_tmpl_piece gm_tplq22c8v3q90vp_p[];
extern const gm_spec *const gm_tplq22c8v3q90vp_s[];
extern const uint32_t gm_tplq5eond7ctc71_i[];
extern const gm_tmpl_piece gm_tplqc6j3ejcoft6_p[];
extern const uint32_t gm_tplqfd6psgbs9nh_i[];
extern const gm_spec *const gm_tplqfu63ajpo70a_s[];
extern const gm_spec *const gm_tplqg9a6t74ffg7_s[];
extern const uint32_t gm_tplqgt00aqumuje_i[];
extern const gm_spec *const gm_tplqhs9rq8p7che_s[];
extern const gm_tmpl_piece gm_tplqs444tiucf98_p[];
extern const uint32_t gm_tplqt9e8rihgogv_i[];
extern const gm_tmpl_piece gm_tplr1l6j6lijfer_p[];
extern const gm_tmpl_piece gm_tplr56bnbeufpod_p[];
extern const uint32_t gm_tplr658bpp0dnar_i[];
extern const gm_tmpl_piece gm_tplr6gpvg4qprtn_p[];
extern const gm_tmpl gm_tplr87ajinlifq9;
extern const uint32_t gm_tplr87ajinlifq9_i[];
extern const gm_tmpl_piece gm_tplr87ajinlifq9_p[];
extern const gm_spec *const gm_tplr87ajinlifq9_s[];
extern const gm_tmpl gm_tplr976guo57cat;
extern const uint32_t gm_tplr976guo57cat_i[];
extern const gm_tmpl_piece gm_tplr976guo57cat_p[];
extern const gm_spec *const gm_tplr976guo57cat_s[];
extern const gm_tmpl gm_tplr9kq0pku58q3;
extern const uint32_t gm_tplr9kq0pku58q3_i[];
extern const gm_tmpl_piece gm_tplr9kq0pku58q3_p[];
extern const gm_spec *const gm_tplr9kq0pku58q3_s[];
extern const gm_spec *const gm_tplrcqo0t095bsv_s[];
extern const gm_spec *const gm_tplrd8stfk49gik_s[];
extern const gm_tmpl_piece gm_tplrffp652tkgo2_p[];
extern const uint32_t gm_tplrfnb607u5hvd_i[];
extern const gm_spec *const gm_tplrgo7romk0g20_s[];
extern const gm_spec *const gm_tplrlqq48dtu7p5_s[];
extern const gm_spec *const gm_tplrp4haaemeqja_s[];
extern const gm_tmpl gm_tplrpouqnnj8vo1;
extern const uint32_t gm_tplrpouqnnj8vo1_i[];
extern const gm_tmpl_piece gm_tplrpouqnnj8vo1_p[];
extern const gm_spec *const gm_tplrpouqnnj8vo1_s[];
extern const gm_tmpl_piece gm_tplrpvalpqjvipe_p[];
extern const uint32_t gm_tplrq1qj3euarkk_i[];
extern const gm_tmpl gm_tplrsu0pn6pbour;
extern const uint32_t gm_tplrsu0pn6pbour_i[];
extern const gm_tmpl_piece gm_tplrsu0pn6pbour_p[];
extern const gm_spec *const gm_tplrsu0pn6pbour_s[];
extern const uint32_t gm_tpls19nuda8st36_i[];
extern const uint32_t gm_tpls2fio2pf4rdq_i[];
extern const gm_spec *const gm_tpls2fio2pf4rdq_s[];
extern const gm_spec *const gm_tpls2ou5a11vcn7_s[];
extern const uint32_t gm_tpls3402qmr7otb_i[];
extern const gm_spec *const gm_tpls4ecclriepmb_s[];
extern const gm_spec *const gm_tpls5b11sf5gq9o_s[];
extern const uint32_t gm_tpls5kpq7mskrde_i[];
extern const gm_tmpl_piece gm_tpls77qni9k09vc_p[];
extern const gm_spec *const gm_tpls92cg1g1s0vs_s[];
extern const gm_tmpl gm_tplsb0p88vlp4a0;
extern const uint32_t gm_tplsb0p88vlp4a0_i[];
extern const gm_tmpl_piece gm_tplsb0p88vlp4a0_p[];
extern const gm_spec *const gm_tplsb0p88vlp4a0_s[];
extern const gm_tmpl_piece gm_tplsc9pqkp31v7e_p[];
extern const gm_spec *const gm_tplsc9pqkp31v7e_s[];
extern const gm_tmpl_piece gm_tplscq8dbtjfamh_p[];
extern const gm_tmpl gm_tplsf1c5t6qt3u3;
extern const uint32_t gm_tplsf1c5t6qt3u3_i[];
extern const gm_tmpl_piece gm_tplsf1c5t6qt3u3_p[];
extern const gm_spec *const gm_tplsf1c5t6qt3u3_s[];
extern const gm_tmpl_piece gm_tplsgc0lnghs9b6_p[];
extern const gm_tmpl gm_tplsh15opdodgmp;
extern const uint32_t gm_tplsh15opdodgmp_i[];
extern const gm_tmpl_piece gm_tplsh15opdodgmp_p[];
extern const gm_spec *const gm_tplsh15opdodgmp_s[];
extern const gm_tmpl_piece gm_tplsjufktgf4o1v_p[];
extern const gm_tmpl_piece gm_tplsk61arhvk7g4_p[];
extern const gm_spec *const gm_tplska2t1f86rr8_s[];
extern const uint32_t gm_tplslqhr3ac3ilc_i[];
extern const gm_spec *const gm_tplsnlr78cvfrao_s[];
extern const uint32_t gm_tplsnmu9a7htqov_i[];
extern const gm_tmpl_piece gm_tplsns868vihk0u_p[];
extern const gm_tmpl gm_tplso4fjesdi372;
extern const uint32_t gm_tplso4fjesdi372_i[];
extern const gm_tmpl_piece gm_tplso4fjesdi372_p[];
extern const gm_spec *const gm_tplso4fjesdi372_s[];
extern const gm_spec *const gm_tplspgpn4qu6rd4_s[];
extern const gm_tmpl gm_tplspkvoi1o9of6;
extern const uint32_t gm_tplspkvoi1o9of6_i[];
extern const gm_tmpl_piece gm_tplspkvoi1o9of6_p[];
extern const gm_spec *const gm_tplspkvoi1o9of6_s[];
extern const gm_tmpl gm_tplsr04d24s66dg;
extern const uint32_t gm_tplsr04d24s66dg_i[];
extern const gm_tmpl_piece gm_tplsr04d24s66dg_p[];
extern const gm_spec *const gm_tplsr04d24s66dg_s[];
extern const gm_tmpl_piece gm_tplsrr43aau9tgs_p[];
extern const uint32_t gm_tplsvdv91ohcdg6_i[];
extern const gm_spec *const gm_tplsvdv91ohcdg6_s[];
extern const gm_tmpl_piece gm_tplt129oa9ve3j7_p[];
extern const gm_tmpl gm_tplt2babpet96ij;
extern const uint32_t gm_tplt2babpet96ij_i[];
extern const gm_tmpl_piece gm_tplt2babpet96ij_p[];
extern const gm_spec *const gm_tplt2babpet96ij_s[];
extern const gm_tmpl gm_tplt56hco5v1mvf;
extern const uint32_t gm_tplt56hco5v1mvf_i[];
extern const gm_tmpl_piece gm_tplt56hco5v1mvf_p[];
extern const gm_spec *const gm_tplt56hco5v1mvf_s[];
extern const gm_tmpl_piece gm_tplt5hu85fc8epn_p[];
extern const gm_tmpl_piece gm_tplt7tm5142l0mh_p[];
extern const gm_tmpl gm_tplt8ovlno67b55;
extern const uint32_t gm_tplt8ovlno67b55_i[];
extern const gm_tmpl_piece gm_tplt8ovlno67b55_p[];
extern const gm_spec *const gm_tplt8ovlno67b55_s[];
extern const gm_spec *const gm_tpltag76st48j6c_s[];
extern const gm_spec *const gm_tpltdh9l4qjtpek_s[];
extern const gm_tmpl gm_tplteu0ijrjjsvv;
extern const uint32_t gm_tplteu0ijrjjsvv_i[];
extern const gm_tmpl_piece gm_tplteu0ijrjjsvv_p[];
extern const gm_spec *const gm_tplteu0ijrjjsvv_s[];
extern const uint32_t gm_tpltfirffnkp263_i[];
extern const gm_tmpl_piece gm_tpltfmla691a6sp_p[];
extern const uint32_t gm_tplthg442mtbm34_i[];
extern const gm_tmpl_piece gm_tplthg442mtbm34_p[];
extern const gm_tmpl_piece gm_tpltj7umjd53udq_p[];
extern const gm_tmpl gm_tpltl0rfkesf8ms;
extern const uint32_t gm_tpltl0rfkesf8ms_i[];
extern const gm_tmpl_piece gm_tpltl0rfkesf8ms_p[];
extern const gm_spec *const gm_tpltl0rfkesf8ms_s[];
extern const gm_spec *const gm_tpltlq1bga4cgul_s[];
extern const gm_tmpl_piece gm_tpltvrl7dp7h9m1_p[];
extern const gm_spec *const gm_tplu0ijdfgp8vs3_s[];
extern const gm_tmpl gm_tplu0rdj3ds7u0l;
extern const uint32_t gm_tplu0rdj3ds7u0l_i[];
extern const gm_tmpl_piece gm_tplu0rdj3ds7u0l_p[];
extern const gm_spec *const gm_tplu0rdj3ds7u0l_s[];
extern const gm_tmpl gm_tplu4465vjgoqre;
extern const uint32_t gm_tplu4465vjgoqre_i[];
extern const gm_tmpl_piece gm_tplu4465vjgoqre_p[];
extern const gm_spec *const gm_tplu4465vjgoqre_s[];
extern const uint32_t gm_tplu65jn8nvmavg_i[];
extern const uint32_t gm_tplu67atara5p0u_i[];
extern const gm_tmpl gm_tplu9669cm9mqja;
extern const uint32_t gm_tplu9669cm9mqja_i[];
extern const gm_tmpl_piece gm_tplu9669cm9mqja_p[];
extern const gm_spec *const gm_tplu9669cm9mqja_s[];
extern const gm_tmpl gm_tplubod389iot6h;
extern const uint32_t gm_tplubod389iot6h_i[];
extern const gm_tmpl_piece gm_tplubod389iot6h_p[];
extern const gm_spec *const gm_tplubod389iot6h_s[];
extern const gm_spec *const gm_tplueje3nombrfc_s[];
extern const gm_tmpl gm_tpluetglub2muf2;
extern const uint32_t gm_tpluetglub2muf2_i[];
extern const gm_tmpl_piece gm_tpluetglub2muf2_p[];
extern const gm_spec *const gm_tpluetglub2muf2_s[];
extern const gm_spec *const gm_tpluldhqdblqoav_s[];
extern const gm_spec *const gm_tplupuvr4efpn1v_s[];
extern const gm_tmpl_piece gm_tplurkkmrij8g4f_p[];
extern const gm_tmpl_piece gm_tplurleasos6378_p[];
extern const gm_tmpl_piece gm_tpluttgpct24aib_p[];
extern const gm_tmpl_piece gm_tpluuts50bm11md_p[];
extern const gm_spec *const gm_tpluuvn3e79ch3o_s[];
extern const uint32_t gm_tplv05t19d54qoj_i[];
extern const gm_tmpl gm_tplv0flrfdqimb1;
extern const uint32_t gm_tplv0flrfdqimb1_i[];
extern const gm_tmpl_piece gm_tplv0flrfdqimb1_p[];
extern const gm_spec *const gm_tplv0flrfdqimb1_s[];
extern const gm_tmpl gm_tplvc9hnrt45n6d;
extern const uint32_t gm_tplvc9hnrt45n6d_i[];
extern const gm_tmpl_piece gm_tplvc9hnrt45n6d_p[];
extern const gm_spec *const gm_tplvc9hnrt45n6d_s[];
extern const gm_spec *const gm_tplvdf3kbq8rjbi_s[];
extern const gm_tmpl gm_tplveaglbhvc5ls;
extern const uint32_t gm_tplveaglbhvc5ls_i[];
extern const gm_tmpl_piece gm_tplveaglbhvc5ls_p[];
extern const gm_spec *const gm_tplveaglbhvc5ls_s[];
extern const gm_tmpl gm_tplvhqm2e81i4ob;
extern const uint32_t gm_tplvhqm2e81i4ob_i[];
extern const gm_tmpl_piece gm_tplvhqm2e81i4ob_p[];
extern const gm_spec *const gm_tplvhqm2e81i4ob_s[];
extern const gm_tmpl gm_tplvklr3jhlo8m3;
extern const uint32_t gm_tplvklr3jhlo8m3_i[];
extern const gm_tmpl_piece gm_tplvklr3jhlo8m3_p[];
extern const gm_spec *const gm_tplvklr3jhlo8m3_s[];
extern const uint32_t gm_tplvl934cbimi46_i[];
extern const gm_spec *const gm_tplvl934cbimi46_s[];
extern const uint32_t gm_tplvlqrdo11rh5u_i[];
extern const gm_spec *const gm_tplvm3qupt9dved_s[];
extern const gm_spec *const gm_tplvma8di86n64c_s[];
extern const gm_tmpl gm_tplvpehcchgo971;
extern const uint32_t gm_tplvpehcchgo971_i[];
extern const gm_tmpl_piece gm_tplvpehcchgo971_p[];
extern const gm_spec *const gm_tplvpehcchgo971_s[];
extern const gm_spec *const gm_tplvqa9kv7qt4oc_s[];
extern const gm_spec *const gm_tplvr86go2496c7_s[];
extern const gm_tmpl gm_tplvrmulr6rg858;
extern const uint32_t gm_tplvrmulr6rg858_i[];
extern const gm_tmpl_piece gm_tplvrmulr6rg858_p[];
extern const gm_spec *const gm_tplvrmulr6rg858_s[];
extern const gm_tmpl gm_tplvv610d042tt6;
extern const uint32_t gm_tplvv610d042tt6_i[];
extern const gm_tmpl_piece gm_tplvv610d042tt6_p[];
extern const gm_spec *const gm_tplvv610d042tt6_s[];
extern const uint32_t gm_tplvvic2bq8a97l_i[];
extern const gm_field gm_ty0lfe1s2pin_f[];
extern const gm_type gm_ty1ak5vhpqj4;
extern const gm_type gm_ty467d5cm1d5;
extern const gm_variant gm_tya1ut6jr0fc_v[];
extern const gm_type gm_tysgeom7733j;
extern const gm_variant gm_tysgeom7733j_v[];
const char gm_src10tru552hn49[] = "compiler/lint/syntax.gm";
const char gm_src6d57grm686e3[] = "compiler/check/template.gm";
const char gm_src7hlf32pj8vid[] = "compiler/cgen/constarg.gm";
const char gm_src7ieebmie3l5n[] = "compiler/lint/if_rules.gm";
const char gm_src7svim2n95chf[] = "compiler/native/macho.gm";
const char gm_src8gllqrkopso0[] = "compiler/lir/dump.gm";
const char gm_srcb5s85si25i3o[] = "compiler/check/share.gm";
const char gm_srcfpg6jsb3cfp6[] = "compiler/lsp/server.gm";
const char gm_srchibrqtpmsqd9[] = "compiler/native/lower_const.gm";
const char gm_srci0j0m5vvnhk8[] = "compiler/native/vectorize.gm";
const char gm_srcidr1ltjni4ef[] = "compiler/native/emit_a64.gm";
const char gm_srcij34jbkb4qlc[] = "compiler/load/semver.gm";
const char gm_srcipdstf654j8t[] = "lib/std/big/mul.gm";
const char gm_srcjdp8sdklbijb[] = "compiler/native/switch.gm";
const char gm_srcn0mgmph5u0oo[] = "compiler/check/handlers.gm";
const char gm_srcnhb827gevj6u[] = "compiler/check/codegen.gm";
const char gm_srcp2qdr7uqsmui[] = "compiler/types/display.gm";
const char gm_srcpafnhrjbrdqq[] = "compiler/lir/verify.gm";
const char gm_srcphfcnc4mp8er[] = "lib/std/math/bits.gm";
const char gm_srcppn2t3g9eo6g[] = "compiler/native/data.gm";
const char gm_srct4c97p4hek1p[] = "compiler/syntax/literal.gm";
const gm_c1erfstgsme_t gm_c1erfstgsme[1] __attribute__((aligned(8))) = {{(const void *)(gm_cdenlae5o5n), {4,0,0,0,0,0,0,0}, (const void *)(gm_cc75jp5hpbv), {4,0,0,0,0,0,0,0}, (const void *)(gm_cjf2gvuseof), {9,0,0,0,0,0,0,0}, (const void *)(gm_c9ipcrgg7b1), {4,0,0,0,0,0,0,0}, (const void *)(gm_cvdcuck4f17), {7,0,0,0,0,0,0,0}, (const void *)(gm_cunmn6cn3je), {11,0,0,0,0,0,0,0}, (const void *)(gm_cr70jibs5dt), {11,0,0,0,0,0,0,0}, (const void *)(gm_cm4l0jfiiu4), {14,0,0,0,0,0,0,0}, (const void *)(gm_cip1m933ees), {18,0,0,0,0,0,0,0}, (const void *)(gm_c23k1krmdun), {8,0,0,0,0,0,0,0}, (const void *)(gm_c4b5gel6971), {12,0,0,0,0,0,0,0}, (const void *)(gm_cuh831l01nh), {11,0,0,0,0,0,0,0}, (const void *)(gm_cgacq6m02em), {9,0,0,0,0,0,0,0}, (const void *)(gm_ck07ic6qkdb), {3,0,0,0,0,0,0,0}, (const void *)(gm_cs33p3chbq6), {3,0,0,0,0,0,0,0}, (const void *)(gm_ck19roh26aa), {13,0,0,0,0,0,0,0}, (const void *)(gm_cbrd7qaam49), {11,0,0,0,0,0,0,0}, (const void *)(gm_c1raaavlpm2), {10,0,0,0,0,0,0,0}, (const void *)(gm_c8eo4f724ve), {13,0,0,0,0,0,0,0}, (const void *)(gm_cpj4oe9o3oa), {7,0,0,0,0,0,0,0}, (const void *)(gm_cdkanebk3cv), {11,0,0,0,0,0,0,0}, (const void *)(gm_c9e90i436eq), {12,0,0,0,0,0,0,0}, (const void *)(gm_c8gbqs1el1o), {5,0,0,0,0,0,0,0}, (const void *)(gm_c52r1if5c0d), {9,0,0,0,0,0,0,0}, (const void *)(gm_ck9qpls5vrv), {9,0,0,0,0,0,0,0}, (const void *)(gm_crgi5vjt5vo), {12,0,0,0,0,0,0,0}, (const void *)(gm_ci303fjl6q3), {10,0,0,0,0,0,0,0}, (const void *)(gm_c7h71gauv3n), {6,0,0,0,0,0,0,0}}};
const gm_c20nmmudpfs_t gm_c20nmmudpfs[1] __attribute__((aligned(8))) = {{(const void *)(gm_cotu7er5dhe), {5,0,0,0,0,0,0,0}}};
const gm_c9cafgnsrud_t gm_c9cafgnsrud[1] __attribute__((aligned(8))) = {{(const void *)(gm_c97ddtbimgk), {20,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_4_t gm_cgsmfcq937e_4[1] __attribute__((aligned(8))) = {{(const void *)(gm_ci7lmabjiao), {0,0,0,0,0,0,0,0}}};
const gm_cka88d5t8lu_3_t gm_cka88d5t8lu_3[1] __attribute__((aligned(8))) = {{(const void *)(gm_ce9kahcvfp7), {0,0,0,0,0,0,0,0}}};
const gm_cnohofor2q6_t gm_cnohofor2q6[1] __attribute__((aligned(8))) = {{(const void *)(gm_cel0duaak22), {61,0,0,0,0,0,0,0}}};
const gm_cq0v3rhocjc_t gm_cq0v3rhocjc[1] __attribute__((aligned(8))) = {{(const void *)(gm_cpk106ndf0n), {5,0,0,0,0,0,0,0,32,0,0,96,0,0,0,0}, (const void *)(gm_cf5nhunqlle), {6,0,0,0,0,0,0,0,64,0,0,64,0,0,0,0}, (const void *)(gm_cd8jnvl8ujg), {10,0,0,0,0,0,0,0,64,0,0,64,0,0,0,0}, (const void *)(gm_cqth171db5e), {5,0,0,0,0,0,0,0,64,0,0,192,0,0,0,0}, (const void *)(gm_crisf10uaru), {4,0,0,0,0,0,0,0,128,0,0,192,0,0,0,0}, (const void *)(gm_cj6hocvs91c), {5,0,0,0,0,0,0,0,64,0,0,192,0,0,0,0}, (const void *)(gm_cfdpblf0a9k), {5,0,0,0,0,0,0,0,64,0,0,192,0,0,0,0}}};
const gm_csd3p6j3fi7_t gm_csd3p6j3fi7[1] __attribute__((aligned(8))) = {{(const void *)(gm_cajrm882b9k), {83,0,0,0,0,0,0,0}}};
const gm_cssal36m00k_t gm_cssal36m00k[1] __attribute__((aligned(8))) = {{(const void *)(gm_ccg980jkcrh), {27,5,0,0,0,0,0,0}}};
const gm_field gm_ty0lfe1s2pin_f[] = {{"outputs", 0, &gm_ty467d5cm1d5}, {"inputs", 4, &gm_ty467d5cm1d5}};
const gm_k0aq559hoc3_t gm_k0aq559hoc3[1] __attribute__((aligned(8))) = {{(const void *)(gm_sa7ftmqbpnt8o), {27,0,0,0,0,0,0,0,186,0,0,0,13,0,0,0}, (const void *)(gm_sdnh9bi444ml9), {13,0,0,0,0,0,0,0}}};
const gm_k2od9r55rik_t gm_k2od9r55rik[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,255,0,0,0,18,0,0,0}, (const void *)(gm_srucsf9466hv7), {4,0,0,0,0,0,0,0}}};
const gm_k3c218cno4u_t gm_k3c218cno4u[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,25,4,0,0,15,0,0,0}, (const void *)(gm_slh8704bfprt7), {6,0,0,0,0,0,0,0}}};
const gm_k4tm38v6sfg_t gm_k4tm38v6sfg[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,132,0,0,0,5,0,0,0}, (const void *)(gm_solksblcvl3qp), {10,0,0,0,0,0,0,0}}};
const gm_k51ttiui002_t gm_k51ttiui002[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,26,4,0,0,14,0,0,0}, (const void *)(gm_slh8704bfprt7), {6,0,0,0,0,0,0,0}}};
const gm_k5f5kjfl5dk_t gm_k5f5kjfl5dk[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6hq50r4rk7e6), {25,0,0,0,0,0,0,0,76,0,0,0,5,0,0,0}, (const void *)(gm_s32rhj249n222), {9,0,0,0,0,0,0,0}}};
const gm_k70n01rs29g_t gm_k70n01rs29g[1] __attribute__((aligned(8))) = {{(const void *)(gm_sdjp1iiokf034), {24,0,0,0,0,0,0,0,50,0,0,0,18,0,0,0}, (const void *)(gm_sl439hggqojfk), {14,0,0,0,0,0,0,0}}};
const gm_k7cjf51u3fi_t gm_k7cjf51u3fi[1] __attribute__((aligned(8))) = {{(const void *)(gm_svn94halp7d1n), {21,0,0,0,0,0,0,0,63,0,0,0,5,0,0,0}, (const void *)(gm_sn46ieaokgrck), {9,0,0,0,0,0,0,0}}};
const gm_k7kk46pp0jh_t gm_k7kk46pp0jh[1] __attribute__((aligned(8))) = {{(const void *)(gm_sh6h8rdicu443), {22,0,0,0,0,0,0,0,64,3,0,0,40,0,0,0}, (const void *)(gm_s3231a310mran), {9,0,0,0,0,0,0,0}}};
const gm_k8dmoq8md82_t gm_k8dmoq8md82[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,190,1,0,0,21,0,0,0}, (const void *)(gm_sfh7t0gvf9bnt), {4,0,0,0,0,0,0,0}}};
const gm_kc70899lq6o_t gm_kc70899lq6o[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,66,1,0,0,16,0,0,0}, (const void *)(gm_sp9jtqh284d6q), {9,0,0,0,0,0,0,0}}};
const gm_kce4fe0gaus_t gm_kce4fe0gaus[1] __attribute__((aligned(8))) = {{(const void *)(gm_sfmofjj2ftrjd), {22,0,0,0,0,0,0,0,48,0,0,0,14,0,0,0}, (const void *)(gm_s80o04ikf129d), {9,0,0,0,0,0,0,0}}};
const gm_ke178bocvsk_t gm_ke178bocvsk[1] __attribute__((aligned(8))) = {{(const void *)(gm_sqp133sovb148), {24,0,0,0,0,0,0,0,71,0,0,0,5,0,0,0}, (const void *)(gm_spt7rbjl7ucc9), {7,0,0,0,0,0,0,0}}};
const gm_kifue1f6r1h_t gm_kifue1f6r1h[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp33bek143l58), {22,0,0,0,0,0,0,0,240,2,0,0,27,0,0,0}, (const void *)(gm_sm96fpfccvuk8), {11,0,0,0,0,0,0,0}}};
const gm_kjkuevct1f7_t gm_kjkuevct1f7[1] __attribute__((aligned(8))) = {{(const void *)(gm_s3d0v42kavhv7), {18,0,0,0,0,0,0,0,55,1,0,0,12,0,0,0}, (const void *)(gm_srbp7aar5n2sa), {13,0,0,0,0,0,0,0}}};
const gm_kk1slciupfb_t gm_kk1slciupfb[1] __attribute__((aligned(8))) = {{(const void *)(gm_sod98slk3vnra), {19,0,0,0,0,0,0,0,117,2,0,0,80,0,0,0}, (const void *)(gm_s0kbmt1jdfkkg), {13,0,0,0,0,0,0,0}}};
const gm_km3j4oudi9q_t gm_km3j4oudi9q[1] __attribute__((aligned(8))) = {{(const void *)(gm_sokiqvrhumq2m), {25,0,0,0,0,0,0,0,82,0,0,0,15,0,0,0}, (const void *)(gm_slacfld1shfsa), {7,0,0,0,0,0,0,0}}};
const gm_kn8hdnj2l6l_t gm_kn8hdnj2l6l[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,63,1,0,0,12,0,0,0}, (const void *)(gm_sp9jtqh284d6q), {9,0,0,0,0,0,0,0}}};
const gm_knf3q4t272v_t gm_knf3q4t272v[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,177,1,0,0,14,0,0,0}, (const void *)(gm_sr5dv5eplgm5r), {12,0,0,0,0,0,0,0}}};
const gm_koi7tji8th6_t gm_koi7tji8th6[1] __attribute__((aligned(8))) = {{(const void *)(gm_skdgk7g9hikg0), {24,0,0,0,0,0,0,0,249,0,0,0,13,0,0,0}, (const void *)(gm_s2buj1uhvd9a3), {11,0,0,0,0,0,0,0}}};
const gm_koj9d40hk9h_t gm_koj9d40hk9h[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,91,0,0,0,13,0,0,0}, (const void *)(gm_sskf3okq81n04), {10,0,0,0,0,0,0,0}}};
const gm_kokqjn8bicr_t gm_kokqjn8bicr[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,232,0,0,0,18,0,0,0}, (const void *)(gm_s38tls6kgrac3), {18,0,0,0,0,0,0,0}}};
const gm_koppb8p0sr4_t gm_koppb8p0sr4[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp0l171g2m7ho), {24,0,0,0,0,0,0,0,10,2,0,0,28,0,0,0}, (const void *)(gm_skiqr6ckq7kq3), {11,0,0,0,0,0,0,0}}};
const gm_koq1fec7o7c_t gm_koq1fec7o7c[1] __attribute__((aligned(8))) = {{(const void *)(gm_spit8mdn0781q), {25,0,0,0,0,0,0,0,251,1,0,0,26,0,0,0}, (const void *)(gm_slu92ianijdhp), {6,0,0,0,0,0,0,0}}};
const gm_krqndqjm3aq_t gm_krqndqjm3aq[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,6,1,0,0,29,0,0,0}, (const void *)(gm_srucsf9466hv7), {4,0,0,0,0,0,0,0}}};
const gm_ks377mio4lg_t gm_ks377mio4lg[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbolq9au959ov), {23,0,0,0,0,0,0,0,5,1,0,0,16,0,0,0}, (const void *)(gm_sl18ijvhkhm7m), {7,0,0,0,0,0,0,0}}};
const gm_ks8uc9groec_t gm_ks8uc9groec[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbu4asq8trfta), {25,0,0,0,0,0,0,0,211,0,0,0,13,0,0,0}, (const void *)(gm_srvjd672a5cf5), {11,0,0,0,0,0,0,0}}};
const gm_ksf28ih9po7_t gm_ksf28ih9po7[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp55ov14fpupk), {27,0,0,0,0,0,0,0,29,4,0,0,16,0,0,0}, (const void *)(gm_slh8704bfprt7), {6,0,0,0,0,0,0,0}}};
const gm_kt9q4ej0ohh_t gm_kt9q4ej0ohh[1] __attribute__((aligned(8))) = {{(const void *)(gm_sg0ns322676oc), {25,0,0,0,0,0,0,0,1,1,0,0,12,0,0,0}, (const void *)(gm_se7ecnl2agot9), {11,0,0,0,0,0,0,0}}};
const gm_ktf9u7pvqna_t gm_ktf9u7pvqna[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,217,0,0,0,15,0,0,0}, (const void *)(gm_s38tls6kgrac3), {18,0,0,0,0,0,0,0}}};
const gm_ktlhnahslvt_t gm_ktlhnahslvt[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,211,1,0,0,18,0,0,0}, (const void *)(gm_siapf4ssb1jv4), {4,0,0,0,0,0,0,0}}};
const gm_kuj8c90m0p6_t gm_kuj8c90m0p6[1] __attribute__((aligned(8))) = {{(const void *)(gm_shntnl6m6g3am), {26,0,0,0,0,0,0,0,247,0,0,0,51,0,0,0}, (const void *)(gm_sr5mr0r3jci3n), {11,0,0,0,0,0,0,0}}};
const gm_kupfgni7mgp_t gm_kupfgni7mgp[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7nelggmsos42), {26,0,0,0,0,0,0,0,12,2,0,0,45,0,0,0}, (const void *)(gm_sf76hs71uqrav), {10,0,0,0,0,0,0,0}}};
const gm_kv68sf5221h_t gm_kv68sf5221h[1] __attribute__((aligned(8))) = {{(const void *)(gm_skqas99ada0fa), {25,0,0,0,0,0,0,0,71,1,0,0,10,0,0,0}, (const void *)(gm_se7gs48u9l3d7), {9,0,0,0,0,0,0,0}}};
const gm_kvep4ch2i5q_t gm_kvep4ch2i5q[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7ohh8h77bn7), {25,0,0,0,0,0,0,0,59,1,0,0,9,0,0,0}, (const void *)(gm_scsl23nf1o7fu), {12,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl00cra9g0k45s_s[] = {NULL, NULL};
const gm_spec *const gm_tpl016q9eabhmjs_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl0djpliea0o38_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl0i84pimg5s48_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl0jj60jomb08c_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0lbbjeb2vhti_s[] = {NULL};
const gm_spec *const gm_tpl0qlvf3bfgtip_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1blafg62e77e_s[] = {NULL, NULL};
const gm_spec *const gm_tpl29pahnav2feq_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl2aofg9dsfuds_s[] = {NULL, NULL};
const gm_spec *const gm_tpl2b904kc90480_s[] = {NULL};
const gm_spec *const gm_tpl3072uo9s1dtn_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl3qt6ss8l9cgf_s[] = {NULL};
const gm_spec *const gm_tpl3sv6aqbksrr5_s[] = {NULL};
const gm_spec *const gm_tpl46q9qc00shi4_s[] = {NULL};
const gm_spec *const gm_tpl4da5g6o10ghc_s[] = {NULL};
const gm_spec *const gm_tpl4u6a7su34sch_s[] = {NULL};
const gm_spec *const gm_tpl5gi69k0u6g2j_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5hraomijgptv_s[] = {NULL};
const gm_spec *const gm_tpl5ikuibflsuu2_s[] = {NULL};
const gm_spec *const gm_tpl5lj49m6u83tb_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5o8dcpa0ctot_s[] = {NULL, NULL};
const gm_spec *const gm_tpl642cf7k81lop_s[] = {NULL};
const gm_spec *const gm_tpl6qj65gvm8vp3_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl75h0vbo3vani_s[] = {NULL};
const gm_spec *const gm_tpl7cjap0b34jjm_s[] = {NULL};
const gm_spec *const gm_tpl7m8md9j81p2p_s[] = {NULL};
const gm_spec *const gm_tpl80avf3gokjno_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl80egqk8smgev_s[] = {NULL};
const gm_spec *const gm_tpl87nh31l9js4u_s[] = {NULL};
const gm_spec *const gm_tpl8f6cfe0d46ku_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl8iuhrj726dhf_s[] = {NULL};
const gm_spec *const gm_tpl8q4oglbimjm0_s[] = {NULL};
const gm_spec *const gm_tpl98as72l6ukas_s[] = {NULL, NULL};
const gm_spec *const gm_tpl98etevndg0cj_s[] = {NULL};
const gm_spec *const gm_tpl9gmvk2gm4l5h_s[] = {NULL};
const gm_spec *const gm_tpl9l9rgf8juo7o_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9p5406jtlms7_s[] = {NULL};
const gm_spec *const gm_tplacb81m1n6g9e_s[] = {NULL, NULL};
const gm_spec *const gm_tplae28pp9b49u1_s[] = {NULL};
const gm_spec *const gm_tplalu8vhij0mma_s[] = {NULL};
const gm_spec *const gm_tplanqv6irfvtut_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplb52vln6fobrq_s[] = {NULL};
const gm_spec *const gm_tplbds86ojmcoik_s[] = {NULL, NULL};
const gm_spec *const gm_tplbog2sc0rf3ot_s[] = {NULL};
const gm_spec *const gm_tplbr0fi0201tmv_s[] = {NULL};
const gm_spec *const gm_tplc5cre0uqposd_s[] = {NULL, NULL};
const gm_spec *const gm_tplc90dj04km0n5_s[] = {NULL, NULL};
const gm_spec *const gm_tplc9tp23qd34hn_s[] = {NULL};
const gm_spec *const gm_tplcddb08maq348_s[] = {NULL};
const gm_spec *const gm_tplceemmmm7iuq6_s[] = {NULL, NULL};
const gm_spec *const gm_tplcssa18c20t1h_s[] = {NULL, NULL};
const gm_spec *const gm_tpld611fjclu2tb_s[] = {NULL, NULL};
const gm_spec *const gm_tpld76me7t4lkag_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpldt4nur6h705h_s[] = {NULL, NULL};
const gm_spec *const gm_tpldvh3e1jcen1u_s[] = {NULL, &(gm_spec){32, 0, 0, 0, 0, 5, 0u, -1}};
const gm_spec *const gm_tple68gu1adcjq9_s[] = {NULL};
const gm_spec *const gm_tpleeuqgcr11ngn_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplegk945imac1h_s[] = {NULL};
const gm_spec *const gm_tpleie0q8nvjqch_s[] = {NULL};
const gm_spec *const gm_tplesi2enviniss_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplf9434bnahqi1_s[] = {NULL};
const gm_spec *const gm_tplfe53mjoakni4_s[] = {NULL};
const gm_spec *const gm_tplff85tslj1ph5_s[] = {NULL};
const gm_spec *const gm_tplfkugp8hqqhvu_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplfm527r729efa_s[] = {NULL};
const gm_spec *const gm_tplfpi7koctqa7b_s[] = {NULL};
const gm_spec *const gm_tplfsj0kbueolvv_s[] = {&(gm_spec){32, 0, 0, 0, 0, 1, 0u, -1}, NULL};
const gm_spec *const gm_tplg0lh6vujmm6o_s[] = {NULL};
const gm_spec *const gm_tplgfhhtcka09o4_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplggs57b0p2or4_s[] = {NULL};
const gm_spec *const gm_tplgl79fs8kklen_s[] = {NULL};
const gm_spec *const gm_tplhde3h0j19bik_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplhi0fd9nctd4b_s[] = {NULL, NULL};
const gm_spec *const gm_tplhos3sjrj7v9v_s[] = {NULL};
const gm_spec *const gm_tplhq496kul059l_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplhr052mejl71h_s[] = {NULL, NULL};
const gm_spec *const gm_tplhrqv5p3pfbh5_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplhsmbcv8t80v3_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplhv087vo2q53g_s[] = {NULL};
const gm_spec *const gm_tpli2ivqo4qj5ok_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpljp2husef3b2l_s[] = {NULL};
const gm_spec *const gm_tpljq1be78i0ptp_s[] = {NULL};
const gm_spec *const gm_tpljueetjft1ril_s[] = {NULL, NULL};
const gm_spec *const gm_tplka0n288r3ccr_s[] = {NULL};
const gm_spec *const gm_tplkpmnsso79v4r_s[] = {NULL};
const gm_spec *const gm_tplkqsnkpnsqknj_s[] = {NULL};
const gm_spec *const gm_tplkvqpieru7v5v_s[] = {NULL};
const gm_spec *const gm_tpllm484u6fuiq3_s[] = {NULL};
const gm_spec *const gm_tplm6g8a9odsasi_s[] = {NULL};
const gm_spec *const gm_tplm8j5ofcfkkns_s[] = {NULL, NULL};
const gm_spec *const gm_tplmb77tke0r7gp_s[] = {NULL};
const gm_spec *const gm_tplmueh9mdvaqub_s[] = {NULL};
const gm_spec *const gm_tpln38mjgenps81_s[] = {NULL, NULL};
const gm_spec *const gm_tpln4t06vgusdj4_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplnr2qhie4t5ta_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplo12j44trajdm_s[] = {NULL};
const gm_spec *const gm_tplodlbfsp8tfu3_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplofbca76togmi_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplon7jjdagu30i_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplovio05rtno6h_s[] = {NULL};
const gm_spec *const gm_tplp3856qa72vhf_s[] = {NULL, NULL};
const gm_spec *const gm_tplpr87249imr2e_s[] = {NULL};
const gm_spec *const gm_tplptk7v9d6qojh_s[] = {NULL};
const gm_spec *const gm_tplq0mvos8lisnf_s[] = {NULL};
const gm_spec *const gm_tplqfu63ajpo70a_s[] = {NULL};
const gm_spec *const gm_tplqg9a6t74ffg7_s[] = {NULL, NULL};
const gm_spec *const gm_tplqhs9rq8p7che_s[] = {NULL};
const gm_spec *const gm_tplrcqo0t095bsv_s[] = {NULL, NULL};
const gm_spec *const gm_tplrd8stfk49gik_s[] = {NULL};
const gm_spec *const gm_tplrgo7romk0g20_s[] = {NULL};
const gm_spec *const gm_tplrlqq48dtu7p5_s[] = {NULL};
const gm_spec *const gm_tplrp4haaemeqja_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpls2fio2pf4rdq_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpls2ou5a11vcn7_s[] = {NULL, NULL};
const gm_spec *const gm_tpls4ecclriepmb_s[] = {NULL, NULL};
const gm_spec *const gm_tpls5b11sf5gq9o_s[] = {NULL};
const gm_spec *const gm_tpls92cg1g1s0vs_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplsc9pqkp31v7e_s[] = {NULL};
const gm_spec *const gm_tplska2t1f86rr8_s[] = {NULL, NULL};
const gm_spec *const gm_tplsnlr78cvfrao_s[] = {NULL};
const gm_spec *const gm_tplspgpn4qu6rd4_s[] = {NULL};
const gm_spec *const gm_tplsvdv91ohcdg6_s[] = {NULL, NULL};
const gm_spec *const gm_tpltag76st48j6c_s[] = {NULL, NULL};
const gm_spec *const gm_tpltdh9l4qjtpek_s[] = {NULL};
const gm_spec *const gm_tpltlq1bga4cgul_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplu0ijdfgp8vs3_s[] = {NULL};
const gm_spec *const gm_tplueje3nombrfc_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpluldhqdblqoav_s[] = {NULL};
const gm_spec *const gm_tplupuvr4efpn1v_s[] = {NULL};
const gm_spec *const gm_tpluuvn3e79ch3o_s[] = {NULL};
const gm_spec *const gm_tplvdf3kbq8rjbi_s[] = {NULL, NULL};
const gm_spec *const gm_tplvklr3jhlo8m3_s[] = {NULL};
const gm_spec *const gm_tplvl934cbimi46_s[] = {NULL, NULL};
const gm_spec *const gm_tplvm3qupt9dved_s[] = {NULL};
const gm_spec *const gm_tplvma8di86n64c_s[] = {NULL, NULL};
const gm_spec *const gm_tplvqa9kv7qt4oc_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplvr86go2496c7_s[] = {NULL};
const gm_tmpl gm_tpl0cgce8migcnp = {1u, gm_tpl0cgce8migcnp_p, gm_tpl0cgce8migcnp_i, gm_tpl0cgce8migcnp_s};
const gm_tmpl gm_tpl0e9lsd9cbqaf = {2u, gm_tpl0e9lsd9cbqaf_p, gm_tpl0e9lsd9cbqaf_i, gm_tpl0e9lsd9cbqaf_s};
const gm_tmpl gm_tpl0pd502nvjf7a = {1u, gm_tpl0pd502nvjf7a_p, gm_tpl0pd502nvjf7a_i, gm_tpl0pd502nvjf7a_s};
const gm_tmpl gm_tpl0vock46lp3ec = {2u, gm_tpl0vock46lp3ec_p, gm_tpl0vock46lp3ec_i, gm_tpl0vock46lp3ec_s};
const gm_tmpl gm_tpl1blafg62e77e = {2u, gm_tpl1blafg62e77e_p, gm_tpl1blafg62e77e_i, gm_tpl1blafg62e77e_s};
const gm_tmpl gm_tpl1bno78mc58dl = {1u, gm_tpl1bno78mc58dl_p, gm_tpl1bno78mc58dl_i, gm_tpl1bno78mc58dl_s};
const gm_tmpl gm_tpl1u24a06iag0n = {1u, gm_tpl1u24a06iag0n_p, gm_tpl1u24a06iag0n_i, gm_tpl1u24a06iag0n_s};
const gm_tmpl gm_tpl20lquokhrvrc = {1u, gm_tpl20lquokhrvrc_p, gm_tpl20lquokhrvrc_i, gm_tpl20lquokhrvrc_s};
const gm_tmpl gm_tpl2d8hdhnr24pd = {5u, gm_tpl2d8hdhnr24pd_p, gm_tpl2d8hdhnr24pd_i, gm_tpl2d8hdhnr24pd_s};
const gm_tmpl gm_tpl34lim186g0fm = {1u, gm_tpl34lim186g0fm_p, gm_tpl34lim186g0fm_i, gm_tpl34lim186g0fm_s};
const gm_tmpl gm_tpl3pvc6fn0aqps = {1u, gm_tpl3pvc6fn0aqps_p, gm_tpl3pvc6fn0aqps_i, gm_tpl3pvc6fn0aqps_s};
const gm_tmpl gm_tpl3q3m44l3pqqn = {2u, gm_tpl3q3m44l3pqqn_p, gm_tpl3q3m44l3pqqn_i, gm_tpl3q3m44l3pqqn_s};
const gm_tmpl gm_tpl4iu2nfn1okgb = {2u, gm_tpl4iu2nfn1okgb_p, gm_tpl4iu2nfn1okgb_i, gm_tpl4iu2nfn1okgb_s};
const gm_tmpl gm_tpl4upfck3qu2er = {2u, gm_tpl4upfck3qu2er_p, gm_tpl4upfck3qu2er_i, gm_tpl4upfck3qu2er_s};
const gm_tmpl gm_tpl5cbugllfe764 = {3u, gm_tpl5cbugllfe764_p, gm_tpl5cbugllfe764_i, gm_tpl5cbugllfe764_s};
const gm_tmpl gm_tpl5gsbuafad9iq = {8u, gm_tpl5gsbuafad9iq_p, gm_tpl5gsbuafad9iq_i, gm_tpl5gsbuafad9iq_s};
const gm_tmpl gm_tpl5utcgga3g5km = {2u, gm_tpl5utcgga3g5km_p, gm_tpl5utcgga3g5km_i, gm_tpl5utcgga3g5km_s};
const gm_tmpl gm_tpl6104ee3qfshr = {1u, gm_tpl6104ee3qfshr_p, gm_tpl6104ee3qfshr_i, gm_tpl6104ee3qfshr_s};
const gm_tmpl gm_tpl68ptcev1olm6 = {2u, gm_tpl68ptcev1olm6_p, gm_tpl68ptcev1olm6_i, gm_tpl68ptcev1olm6_s};
const gm_tmpl gm_tpl6getk9kgh5bo = {2u, gm_tpl6getk9kgh5bo_p, gm_tpl6getk9kgh5bo_i, gm_tpl6getk9kgh5bo_s};
const gm_tmpl gm_tpl6m9kug8eghlg = {3u, gm_tpl6m9kug8eghlg_p, gm_tpl6m9kug8eghlg_i, gm_tpl6m9kug8eghlg_s};
const gm_tmpl gm_tpl6rsespo9a6nq = {1u, gm_tpl6rsespo9a6nq_p, gm_tpl6rsespo9a6nq_i, gm_tpl6rsespo9a6nq_s};
const gm_tmpl gm_tpl74rusad95v1v = {1u, gm_tpl74rusad95v1v_p, gm_tpl74rusad95v1v_i, gm_tpl74rusad95v1v_s};
const gm_tmpl gm_tpl7qfg883s3b97 = {1u, gm_tpl7qfg883s3b97_p, gm_tpl7qfg883s3b97_i, gm_tpl7qfg883s3b97_s};
const gm_tmpl gm_tpl7ut0r685hcaa = {1u, gm_tpl7ut0r685hcaa_p, gm_tpl7ut0r685hcaa_i, gm_tpl7ut0r685hcaa_s};
const gm_tmpl gm_tpl80egqk8smgev = {1u, gm_tpl80egqk8smgev_p, gm_tpl80egqk8smgev_i, gm_tpl80egqk8smgev_s};
const gm_tmpl gm_tpl83sl0ca60bu9 = {2u, gm_tpl83sl0ca60bu9_p, gm_tpl83sl0ca60bu9_i, gm_tpl83sl0ca60bu9_s};
const gm_tmpl gm_tpl8gtkip9ins8o = {1u, gm_tpl8gtkip9ins8o_p, gm_tpl8gtkip9ins8o_i, gm_tpl8gtkip9ins8o_s};
const gm_tmpl gm_tpl8s6ujt4ukpnr = {1u, gm_tpl8s6ujt4ukpnr_p, gm_tpl8s6ujt4ukpnr_i, gm_tpl8s6ujt4ukpnr_s};
const gm_tmpl gm_tpl8v9uhia7uc1b = {1u, gm_tpl8v9uhia7uc1b_p, gm_tpl8v9uhia7uc1b_i, gm_tpl8v9uhia7uc1b_s};
const gm_tmpl gm_tpl9gmvk2gm4l5h = {1u, gm_tpl9gmvk2gm4l5h_p, gm_tpl9gmvk2gm4l5h_i, gm_tpl9gmvk2gm4l5h_s};
const gm_tmpl gm_tpla6iguqiv4jat = {4u, gm_tpla6iguqiv4jat_p, gm_tpla6iguqiv4jat_i, gm_tpla6iguqiv4jat_s};
const gm_tmpl gm_tplb2ihdc8dbskd = {2u, gm_tplb2ihdc8dbskd_p, gm_tplb2ihdc8dbskd_i, gm_tplb2ihdc8dbskd_s};
const gm_tmpl gm_tplbbsc15j8h2ga = {1u, gm_tplbbsc15j8h2ga_p, gm_tplbbsc15j8h2ga_i, gm_tplbbsc15j8h2ga_s};
const gm_tmpl gm_tplbg97dugo9otc = {1u, gm_tplbg97dugo9otc_p, gm_tplbg97dugo9otc_i, gm_tplbg97dugo9otc_s};
const gm_tmpl gm_tplbnm8984s77af = {1u, gm_tplbnm8984s77af_p, gm_tplbnm8984s77af_i, gm_tplbnm8984s77af_s};
const gm_tmpl gm_tplbo3vrh9egnst = {2u, gm_tplbo3vrh9egnst_p, gm_tplbo3vrh9egnst_i, gm_tplbo3vrh9egnst_s};
const gm_tmpl gm_tplbsca6gthghjf = {1u, gm_tplbsca6gthghjf_p, gm_tplbsca6gthghjf_i, gm_tplbsca6gthghjf_s};
const gm_tmpl gm_tplc65rc46hqohp = {1u, gm_tplc65rc46hqohp_p, gm_tplc65rc46hqohp_i, gm_tplc65rc46hqohp_s};
const gm_tmpl gm_tplchsi5ghu9772 = {2u, gm_tplchsi5ghu9772_p, gm_tplchsi5ghu9772_i, gm_tplchsi5ghu9772_s};
const gm_tmpl gm_tplcttkqubjcaqf = {1u, gm_tplcttkqubjcaqf_p, gm_tplcttkqubjcaqf_i, gm_tplcttkqubjcaqf_s};
const gm_tmpl gm_tpld76me7t4lkag = {8u, gm_tpld76me7t4lkag_p, gm_tpld76me7t4lkag_i, gm_tpld76me7t4lkag_s};
const gm_tmpl gm_tpldn8tr7ddtik6 = {2u, gm_tpldn8tr7ddtik6_p, gm_tpldn8tr7ddtik6_i, gm_tpldn8tr7ddtik6_s};
const gm_tmpl gm_tpldt4nur6h705h = {2u, gm_tpldt4nur6h705h_p, gm_tpldt4nur6h705h_i, gm_tpldt4nur6h705h_s};
const gm_tmpl gm_tple68gu1adcjq9 = {1u, gm_tple68gu1adcjq9_p, gm_tple68gu1adcjq9_i, gm_tple68gu1adcjq9_s};
const gm_tmpl gm_tpleiji4s5drk3o = {4u, gm_tpleiji4s5drk3o_p, gm_tpleiji4s5drk3o_i, gm_tpleiji4s5drk3o_s};
const gm_tmpl gm_tpleiobdo4rm4hs = {2u, gm_tpleiobdo4rm4hs_p, gm_tpleiobdo4rm4hs_i, gm_tpleiobdo4rm4hs_s};
const gm_tmpl gm_tpleoop2177apvc = {2u, gm_tpleoop2177apvc_p, gm_tpleoop2177apvc_i, gm_tpleoop2177apvc_s};
const gm_tmpl gm_tplet6obcbkjbht = {1u, gm_tplet6obcbkjbht_p, gm_tplet6obcbkjbht_i, gm_tplet6obcbkjbht_s};
const gm_tmpl gm_tplf0dvnr2mq4ft = {2u, gm_tplf0dvnr2mq4ft_p, gm_tplf0dvnr2mq4ft_i, gm_tplf0dvnr2mq4ft_s};
const gm_tmpl gm_tplf11rsbkg9afs = {2u, gm_tplf11rsbkg9afs_p, gm_tplf11rsbkg9afs_i, gm_tplf11rsbkg9afs_s};
const gm_tmpl gm_tplf9jp9gfh0eik = {1u, gm_tplf9jp9gfh0eik_p, gm_tplf9jp9gfh0eik_i, gm_tplf9jp9gfh0eik_s};
const gm_tmpl gm_tplfcj32ttpsd6a = {2u, gm_tplfcj32ttpsd6a_p, gm_tplfcj32ttpsd6a_i, gm_tplfcj32ttpsd6a_s};
const gm_tmpl gm_tplfe6giveqr9e1 = {1u, gm_tplfe6giveqr9e1_p, gm_tplfe6giveqr9e1_i, gm_tplfe6giveqr9e1_s};
const gm_tmpl gm_tplfm1jmgsrn2ua = {2u, gm_tplfm1jmgsrn2ua_p, gm_tplfm1jmgsrn2ua_i, gm_tplfm1jmgsrn2ua_s};
const gm_tmpl gm_tplfsrd1mgov7nd = {3u, gm_tplfsrd1mgov7nd_p, gm_tplfsrd1mgov7nd_i, gm_tplfsrd1mgov7nd_s};
const gm_tmpl gm_tplft0ecs37svcn = {2u, gm_tplft0ecs37svcn_p, gm_tplft0ecs37svcn_i, gm_tplft0ecs37svcn_s};
const gm_tmpl gm_tplg4k0uitmfhf0 = {2u, gm_tplg4k0uitmfhf0_p, gm_tplg4k0uitmfhf0_i, gm_tplg4k0uitmfhf0_s};
const gm_tmpl gm_tplgnbsn2vgdohk = {1u, gm_tplgnbsn2vgdohk_p, gm_tplgnbsn2vgdohk_i, gm_tplgnbsn2vgdohk_s};
const gm_tmpl gm_tplgp08d1iih1si = {5u, gm_tplgp08d1iih1si_p, gm_tplgp08d1iih1si_i, gm_tplgp08d1iih1si_s};
const gm_tmpl gm_tplgvbr3vejj74c = {2u, gm_tplgvbr3vejj74c_p, gm_tplgvbr3vejj74c_i, gm_tplgvbr3vejj74c_s};
const gm_tmpl gm_tplgvqtt867s0f6 = {3u, gm_tplgvqtt867s0f6_p, gm_tplgvqtt867s0f6_i, gm_tplgvqtt867s0f6_s};
const gm_tmpl gm_tplhi0fd9nctd4b = {2u, gm_tplhi0fd9nctd4b_p, gm_tplhi0fd9nctd4b_i, gm_tplhi0fd9nctd4b_s};
const gm_tmpl gm_tplhjefu2ek0n21 = {1u, gm_tplhjefu2ek0n21_p, gm_tplhjefu2ek0n21_i, gm_tplhjefu2ek0n21_s};
const gm_tmpl gm_tplhs7ofk4c8qgg = {1u, gm_tplhs7ofk4c8qgg_p, gm_tplhs7ofk4c8qgg_i, gm_tplhs7ofk4c8qgg_s};
const gm_tmpl gm_tpli3i5m2srtl1a = {1u, gm_tpli3i5m2srtl1a_p, gm_tpli3i5m2srtl1a_i, gm_tpli3i5m2srtl1a_s};
const gm_tmpl gm_tpli9foo8ib8qrk = {3u, gm_tpli9foo8ib8qrk_p, gm_tpli9foo8ib8qrk_i, gm_tpli9foo8ib8qrk_s};
const gm_tmpl gm_tplicuqpjvsak60 = {4u, gm_tplicuqpjvsak60_p, gm_tplicuqpjvsak60_i, gm_tplicuqpjvsak60_s};
const gm_tmpl gm_tplim7pg0q4u4tg = {1u, gm_tplim7pg0q4u4tg_p, gm_tplim7pg0q4u4tg_i, gm_tplim7pg0q4u4tg_s};
const gm_tmpl gm_tplio7v2odie8p1 = {2u, gm_tplio7v2odie8p1_p, gm_tplio7v2odie8p1_i, gm_tplio7v2odie8p1_s};
const gm_tmpl gm_tplir6i0jod9ogg = {5u, gm_tplir6i0jod9ogg_p, gm_tplir6i0jod9ogg_i, gm_tplir6i0jod9ogg_s};
const gm_tmpl gm_tplj2fkvs2pglcq = {3u, gm_tplj2fkvs2pglcq_p, gm_tplj2fkvs2pglcq_i, gm_tplj2fkvs2pglcq_s};
const gm_tmpl gm_tplj57b11lvidge = {2u, gm_tplj57b11lvidge_p, gm_tplj57b11lvidge_i, gm_tplj57b11lvidge_s};
const gm_tmpl gm_tplj9vh1qm5m031 = {1u, gm_tplj9vh1qm5m031_p, gm_tplj9vh1qm5m031_i, gm_tplj9vh1qm5m031_s};
const gm_tmpl gm_tpljbk2s8tv7r8m = {2u, gm_tpljbk2s8tv7r8m_p, gm_tpljbk2s8tv7r8m_i, gm_tpljbk2s8tv7r8m_s};
const gm_tmpl gm_tpljdnrgbsps94k = {2u, gm_tpljdnrgbsps94k_p, gm_tpljdnrgbsps94k_i, gm_tpljdnrgbsps94k_s};
const gm_tmpl gm_tplk2nk1v0q7fq6 = {1u, gm_tplk2nk1v0q7fq6_p, gm_tplk2nk1v0q7fq6_i, gm_tplk2nk1v0q7fq6_s};
const gm_tmpl gm_tplkg3pomogcrsa = {6u, gm_tplkg3pomogcrsa_p, gm_tplkg3pomogcrsa_i, gm_tplkg3pomogcrsa_s};
const gm_tmpl gm_tplkm7hvhnk1mpd = {1u, gm_tplkm7hvhnk1mpd_p, gm_tplkm7hvhnk1mpd_i, gm_tplkm7hvhnk1mpd_s};
const gm_tmpl gm_tpll1g8iua2gpdb = {2u, gm_tpll1g8iua2gpdb_p, gm_tpll1g8iua2gpdb_i, gm_tpll1g8iua2gpdb_s};
const gm_tmpl gm_tpll1t63hmppo21 = {1u, gm_tpll1t63hmppo21_p, gm_tpll1t63hmppo21_i, gm_tpll1t63hmppo21_s};
const gm_tmpl gm_tpll738pfnpjq8c = {1u, gm_tpll738pfnpjq8c_p, gm_tpll738pfnpjq8c_i, gm_tpll738pfnpjq8c_s};
const gm_tmpl gm_tpll9g0ell7ocpk = {8u, gm_tpll9g0ell7ocpk_p, gm_tpll9g0ell7ocpk_i, gm_tpll9g0ell7ocpk_s};
const gm_tmpl gm_tpllddo4nlukosd = {1u, gm_tpllddo4nlukosd_p, gm_tpllddo4nlukosd_i, gm_tpllddo4nlukosd_s};
const gm_tmpl gm_tpllg6ik7v6st8g = {1u, gm_tpllg6ik7v6st8g_p, gm_tpllg6ik7v6st8g_i, gm_tpllg6ik7v6st8g_s};
const gm_tmpl gm_tpllktsmjqc70bb = {2u, gm_tpllktsmjqc70bb_p, gm_tpllktsmjqc70bb_i, gm_tpllktsmjqc70bb_s};
const gm_tmpl gm_tpllmofqkiu75lh = {3u, gm_tpllmofqkiu75lh_p, gm_tpllmofqkiu75lh_i, gm_tpllmofqkiu75lh_s};
const gm_tmpl gm_tpllsaus03ne167 = {1u, gm_tpllsaus03ne167_p, gm_tpllsaus03ne167_i, gm_tpllsaus03ne167_s};
const gm_tmpl gm_tplmaqqdmni75bf = {2u, gm_tplmaqqdmni75bf_p, gm_tplmaqqdmni75bf_i, gm_tplmaqqdmni75bf_s};
const gm_tmpl gm_tplmjku4vg3eupf = {2u, gm_tplmjku4vg3eupf_p, gm_tplmjku4vg3eupf_i, gm_tplmjku4vg3eupf_s};
const gm_tmpl gm_tplmo458jpb0n1e = {3u, gm_tplmo458jpb0n1e_p, gm_tplmo458jpb0n1e_i, gm_tplmo458jpb0n1e_s};
const gm_tmpl gm_tplmtg92v4cesud = {1u, gm_tplmtg92v4cesud_p, gm_tplmtg92v4cesud_i, gm_tplmtg92v4cesud_s};
const gm_tmpl gm_tpln1ol2o7bp7d9 = {2u, gm_tpln1ol2o7bp7d9_p, gm_tpln1ol2o7bp7d9_i, gm_tpln1ol2o7bp7d9_s};
const gm_tmpl gm_tpln2bfb96sbsnj = {1u, gm_tpln2bfb96sbsnj_p, gm_tpln2bfb96sbsnj_i, gm_tpln2bfb96sbsnj_s};
const gm_tmpl gm_tpln4t06vgusdj4 = {3u, gm_tpln4t06vgusdj4_p, gm_tpln4t06vgusdj4_i, gm_tpln4t06vgusdj4_s};
const gm_tmpl gm_tplnv17naljkeai = {2u, gm_tplnv17naljkeai_p, gm_tplnv17naljkeai_i, gm_tplnv17naljkeai_s};
const gm_tmpl gm_tplo12k9ajl5nes = {2u, gm_tplo12k9ajl5nes_p, gm_tplo12k9ajl5nes_i, gm_tplo12k9ajl5nes_s};
const gm_tmpl gm_tploj5r79v5kirr = {1u, gm_tploj5r79v5kirr_p, gm_tploj5r79v5kirr_i, gm_tploj5r79v5kirr_s};
const gm_tmpl gm_tplokoueqaolfmt = {1u, gm_tplokoueqaolfmt_p, gm_tplokoueqaolfmt_i, gm_tplokoueqaolfmt_s};
const gm_tmpl gm_tplopnhfma5is23 = {2u, gm_tplopnhfma5is23_p, gm_tplopnhfma5is23_i, gm_tplopnhfma5is23_s};
const gm_tmpl gm_tplp93m8c6u3nrp = {2u, gm_tplp93m8c6u3nrp_p, gm_tplp93m8c6u3nrp_i, gm_tplp93m8c6u3nrp_s};
const gm_tmpl gm_tplpa402pkgji4o = {5u, gm_tplpa402pkgji4o_p, gm_tplpa402pkgji4o_i, gm_tplpa402pkgji4o_s};
const gm_tmpl gm_tplpcqqtntqphus = {3u, gm_tplpcqqtntqphus_p, gm_tplpcqqtntqphus_i, gm_tplpcqqtntqphus_s};
const gm_tmpl gm_tplpdnopu1p8235 = {4u, gm_tplpdnopu1p8235_p, gm_tplpdnopu1p8235_i, gm_tplpdnopu1p8235_s};
const gm_tmpl gm_tplpilpt4lu4sgv = {2u, gm_tplpilpt4lu4sgv_p, gm_tplpilpt4lu4sgv_i, gm_tplpilpt4lu4sgv_s};
const gm_tmpl gm_tplpjsmktfrt57b = {4u, gm_tplpjsmktfrt57b_p, gm_tplpjsmktfrt57b_i, gm_tplpjsmktfrt57b_s};
const gm_tmpl gm_tplptk7v9d6qojh = {1u, gm_tplptk7v9d6qojh_p, gm_tplptk7v9d6qojh_i, gm_tplptk7v9d6qojh_s};
const gm_tmpl gm_tplq22c8v3q90vp = {1u, gm_tplq22c8v3q90vp_p, gm_tplq22c8v3q90vp_i, gm_tplq22c8v3q90vp_s};
const gm_tmpl gm_tplr87ajinlifq9 = {6u, gm_tplr87ajinlifq9_p, gm_tplr87ajinlifq9_i, gm_tplr87ajinlifq9_s};
const gm_tmpl gm_tplr976guo57cat = {5u, gm_tplr976guo57cat_p, gm_tplr976guo57cat_i, gm_tplr976guo57cat_s};
const gm_tmpl gm_tplr9kq0pku58q3 = {3u, gm_tplr9kq0pku58q3_p, gm_tplr9kq0pku58q3_i, gm_tplr9kq0pku58q3_s};
const gm_tmpl gm_tplrpouqnnj8vo1 = {1u, gm_tplrpouqnnj8vo1_p, gm_tplrpouqnnj8vo1_i, gm_tplrpouqnnj8vo1_s};
const gm_tmpl gm_tplrsu0pn6pbour = {2u, gm_tplrsu0pn6pbour_p, gm_tplrsu0pn6pbour_i, gm_tplrsu0pn6pbour_s};
const gm_tmpl gm_tplsb0p88vlp4a0 = {3u, gm_tplsb0p88vlp4a0_p, gm_tplsb0p88vlp4a0_i, gm_tplsb0p88vlp4a0_s};
const gm_tmpl gm_tplsf1c5t6qt3u3 = {1u, gm_tplsf1c5t6qt3u3_p, gm_tplsf1c5t6qt3u3_i, gm_tplsf1c5t6qt3u3_s};
const gm_tmpl gm_tplsh15opdodgmp = {2u, gm_tplsh15opdodgmp_p, gm_tplsh15opdodgmp_i, gm_tplsh15opdodgmp_s};
const gm_tmpl gm_tplso4fjesdi372 = {1u, gm_tplso4fjesdi372_p, gm_tplso4fjesdi372_i, gm_tplso4fjesdi372_s};
const gm_tmpl gm_tplspkvoi1o9of6 = {2u, gm_tplspkvoi1o9of6_p, gm_tplspkvoi1o9of6_i, gm_tplspkvoi1o9of6_s};
const gm_tmpl gm_tplsr04d24s66dg = {1u, gm_tplsr04d24s66dg_p, gm_tplsr04d24s66dg_i, gm_tplsr04d24s66dg_s};
const gm_tmpl gm_tplt2babpet96ij = {1u, gm_tplt2babpet96ij_p, gm_tplt2babpet96ij_i, gm_tplt2babpet96ij_s};
const gm_tmpl gm_tplt56hco5v1mvf = {1u, gm_tplt56hco5v1mvf_p, gm_tplt56hco5v1mvf_i, gm_tplt56hco5v1mvf_s};
const gm_tmpl gm_tplt8ovlno67b55 = {3u, gm_tplt8ovlno67b55_p, gm_tplt8ovlno67b55_i, gm_tplt8ovlno67b55_s};
const gm_tmpl gm_tplteu0ijrjjsvv = {1u, gm_tplteu0ijrjjsvv_p, gm_tplteu0ijrjjsvv_i, gm_tplteu0ijrjjsvv_s};
const gm_tmpl gm_tpltl0rfkesf8ms = {2u, gm_tpltl0rfkesf8ms_p, gm_tpltl0rfkesf8ms_i, gm_tpltl0rfkesf8ms_s};
const gm_tmpl gm_tplu0rdj3ds7u0l = {2u, gm_tplu0rdj3ds7u0l_p, gm_tplu0rdj3ds7u0l_i, gm_tplu0rdj3ds7u0l_s};
const gm_tmpl gm_tplu4465vjgoqre = {1u, gm_tplu4465vjgoqre_p, gm_tplu4465vjgoqre_i, gm_tplu4465vjgoqre_s};
const gm_tmpl gm_tplu9669cm9mqja = {9u, gm_tplu9669cm9mqja_p, gm_tplu9669cm9mqja_i, gm_tplu9669cm9mqja_s};
const gm_tmpl gm_tplubod389iot6h = {1u, gm_tplubod389iot6h_p, gm_tplubod389iot6h_i, gm_tplubod389iot6h_s};
const gm_tmpl gm_tpluetglub2muf2 = {1u, gm_tpluetglub2muf2_p, gm_tpluetglub2muf2_i, gm_tpluetglub2muf2_s};
const gm_tmpl gm_tplv0flrfdqimb1 = {1u, gm_tplv0flrfdqimb1_p, gm_tplv0flrfdqimb1_i, gm_tplv0flrfdqimb1_s};
const gm_tmpl gm_tplvc9hnrt45n6d = {2u, gm_tplvc9hnrt45n6d_p, gm_tplvc9hnrt45n6d_i, gm_tplvc9hnrt45n6d_s};
const gm_tmpl gm_tplveaglbhvc5ls = {1u, gm_tplveaglbhvc5ls_p, gm_tplveaglbhvc5ls_i, gm_tplveaglbhvc5ls_s};
const gm_tmpl gm_tplvhqm2e81i4ob = {1u, gm_tplvhqm2e81i4ob_p, gm_tplvhqm2e81i4ob_i, gm_tplvhqm2e81i4ob_s};
const gm_tmpl gm_tplvklr3jhlo8m3 = {1u, gm_tplvklr3jhlo8m3_p, gm_tplvklr3jhlo8m3_i, gm_tplvklr3jhlo8m3_s};
const gm_tmpl gm_tplvpehcchgo971 = {1u, gm_tplvpehcchgo971_p, gm_tplvpehcchgo971_i, gm_tplvpehcchgo971_s};
const gm_tmpl gm_tplvrmulr6rg858 = {1u, gm_tplvrmulr6rg858_p, gm_tplvrmulr6rg858_i, gm_tplvrmulr6rg858_s};
const gm_tmpl gm_tplvv610d042tt6 = {3u, gm_tplvv610d042tt6_p, gm_tplvv610d042tt6_i, gm_tplvv610d042tt6_s};
const gm_tmpl_piece gm_tpl01td1tko3qio_p[] = {{gm_sa0e1uvamqopv, 27}, {gm_s6alu7163hn95, 41}, {gm_sm8ts7ft09f8h, 26}};
const gm_tmpl_piece gm_tpl051t251mssfu_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s4873mb1qbjh2, 4}};
const gm_tmpl_piece gm_tpl07mnbdjjl9l9_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_sr4qbrk6tlgaa, 0}, {gm_siscc5ella8ma, 3}};
const gm_tmpl_piece gm_tpl0e4rd6ag9tqa_p[] = {{gm_sk4bpl5a3cqoi, 22}, {gm_sk0nmb4pv74eb, 95}, {gm_slgmqgkioa4u6, 2}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl0e9lsd9cbqaf_p[] = {{gm_s1ika2tkjqt8k, 45}, {gm_sp7cdd0n91vli, 7}, {gm_sjiqaj2pet9ol, 64}};
const gm_tmpl_piece gm_tpl0ej2jrvho6u0_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_shol80fqem8c6, 47}};
const gm_tmpl_piece gm_tpl0elencma14kh_p[] = {{gm_sclhssivsh27a, 36}, {gm_s4ica9th0h3pb, 53}};
const gm_tmpl_piece gm_tpl0fdke0kkivcj_p[] = {{gm_sbbk3og5c53a0, 7}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl0l1eib2605up_p[] = {{gm_ssoanllit6eus, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl0n7kmejjk8it_p[] = {{gm_s2esb38j7hkqv, 30}, {gm_skn25h7mjcuvp, 83}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl0qlvf3bfgtip_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sao4mumvadoct, 3}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl19m2mv1u5l7n_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sejqabkgvk3eh, 11}};
const gm_tmpl_piece gm_tpl1c0b1s109fa4_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_srp5cji88najc, 9}, {gm_s3d91jdjen8gc, 7}};
const gm_tmpl_piece gm_tpl1ige45obm306_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s966nqk7bt67q, 18}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl1kmako3cfauf_p[] = {{gm_s75snq6p722c8, 18}, {gm_sannl4idt68d4, 41}};
const gm_tmpl_piece gm_tpl20t94jlvdndv_p[] = {{gm_strca8t49bpqu, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl23tf2r4e24qa_p[] = {{gm_slqq08j0fro21, 30}, {gm_s41bap0m04tt9, 11}, {gm_svgk3n4sk1uat, 8}, {gm_ssvbolqr7ffp2, 39}, {gm_s3p0rbs9hc3lg, 1}, {gm_so2blaqutst8g, 52}};
const gm_tmpl_piece gm_tpl2a8tmpvk11vt_p[] = {{gm_s0nnk79up541r, 31}, {gm_shciqla3d0quk, 13}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2aca96qot4p8_p[] = {{gm_s8ukphi4920cc, 10}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl2n8jqp2rhn52_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_scaoagismk27j, 17}, {gm_s0qfhsu29ohf6, 13}};
const gm_tmpl_piece gm_tpl32a3esdpchum_p[] = {{gm_so9fi6r28770a, 2}, {gm_s1asl1e1tvb0k, 1}, {gm_srv4dcfccuset, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl37uc86rluksa_p[] = {{gm_s5j8t1cg2erp9, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3b00264af9oi_p[] = {{gm_sbj0273u8beka, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3c9lssf4k186_p[] = {{gm_sum9vj65rg4jb, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl3kt8q9c3ih5v_p[] = {{gm_soa9mnl4ahjud, 7}, {gm_s3p0rbs9hc3lg, 1}, {gm_smooaouqmm8dj, 1}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tpl3sg21sl0o56d_p[] = {{gm_s6peoato8pau5, 12}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl3t5edr01qp5c_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_s8575j3cip1vh, 35}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl4da5g6o10ghc_p[] = {{gm_sfpj3olkqtr66, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl4j60geuv9mvj_p[] = {{gm_sf1v2j94ne72t, 15}, {gm_s52od60hi0cpi, 20}};
const gm_tmpl_piece gm_tpl53ihvkdedd31_p[] = {{gm_sv52eu837ea4c, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl5677p7i476ao_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sdbtbup89cn84, 18}, {gm_slphk0n858mv9, 12}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl5cgoa6ddohcv_p[] = {{gm_sape9vso1m5fa, 1}, {gm_svb4l7qho0a9o, 15}};
const gm_tmpl_piece gm_tpl5idbni8n88m7_p[] = {{gm_sahhdqu3892em, 16}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5pb2b05oa5sq_p[] = {{gm_spo1m07h1ml30, 23}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl5rd4283boomi_p[] = {{gm_s5fdm0n0s8bq4, 29}, {gm_s6m1a6s4q8cuh, 49}};
const gm_tmpl_piece gm_tpl5t4mm96lhl1f_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sfd64654t3mov, 62}, {gm_sfvlma33khle8, 10}};
const gm_tmpl_piece gm_tpl6m9kug8eghlg_p[] = {{gm_s34hhp1ucrags, 11}, {gm_shi7nidbc64qf, 3}, {gm_sejjhjco6f61p, 7}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl6ue06erksjt1_p[] = {{gm_secrjke11f3ph, 12}, {gm_sbgcf6rjaqh5h, 7}, {gm_sd5vi98jbevdj, 65}, {gm_smigg1aipbdcm, 36}, {gm_smu7pgtq1jgcb, 53}, {gm_si3r4kcu7q6os, 7}, {gm_st1c10ieohbb4, 33}};
const gm_tmpl_piece gm_tpl73dfrd33duqe_p[] = {{gm_shegjaqlm0lfo, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl75bcbum1ntsg_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_spsm6pt8hfeqv, 7}};
const gm_tmpl_piece gm_tpl7meurf74nbc1_p[] = {{gm_sge9mrih5euc5, 12}, {gm_s542rn9shphg8, 15}};
const gm_tmpl_piece gm_tpl7sqjangpsngf_p[] = {{gm_suor7sr2pkoei, 11}, {gm_se1krm9tn2oaa, 2}, {gm_sao4mumvadoct, 3}, {gm_s4pv32nkh7r2r, 10}, {gm_sjcm18p35o9rq, 3}, {gm_sbtq9nj91tefv, 9}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl82mi3mv6t0is_p[] = {{gm_smooaouqmm8dj, 1}, {gm_skhs0ffupj1to, 29}, {gm_sjp4ps1gkcjl1, 7}};
const gm_tmpl_piece gm_tpl83sl0ca60bu9_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_srd2ukct5o1qh, 5}, {gm_s8p032eorpf80, 2}};
const gm_tmpl_piece gm_tpl84r77qupuujj_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_so2okcd9d9cgi, 52}};
const gm_tmpl_piece gm_tpl8gj5o7rmo2fl_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sao4mumvadoct, 3}, {gm_scs1evojsik8q, 3}, {gm_snukl6jqep6jf, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl90il9jd672g8_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_smqa4hslv346f, 69}};
const gm_tmpl_piece gm_tpl9900stiqclaj_p[] = {{gm_s9lpec5ab0tsm, 110}, {gm_sp0doh9njf7i3, 26}};
const gm_tmpl_piece gm_tpl99gkjqjgohl8_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s0m0qaokk51g0, 3}, {gm_sk754mj3p1el6, 1}, {gm_sa5kad76tohle, 2}};
const gm_tmpl_piece gm_tpl9crsc58mdf1n_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl9h9af6kus46t_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sbfkk6vhbbtks, 12}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl9jjhckj7f3cl_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_saccghshg4m96, 44}};
const gm_tmpl_piece gm_tpl9jr09voqi3gh_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_shde4bsckk9mt, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl9l9rgf8juo7o_p[] = {{gm_s487q6bd4pfu3, 49}, {gm_s24s9g8r9gc0v, 6}, {gm_sqalimuc6s35k, 31}};
const gm_tmpl_piece gm_tplabkhlaogn35v_p[] = {{gm_sar4n0d7fnemh, 15}, {gm_sr244s00qj01d, 2}};
const gm_tmpl_piece gm_tplamv2e4uailq7_p[] = {{gm_sbm4560lv1lt5, 24}, {gm_sfm9elkq6bn2e, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplar04pgor24ut_p[] = {{gm_saqo50iv9jjmk, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplb86t2p96msdt_p[] = {{gm_sj21lfdl9q0t4, 5}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbn5t5stpvru2_p[] = {{gm_so8aucu8dsqis, 32}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplbsca6gthghjf_p[] = {{gm_solagrm41ggme, 32}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplbu8sthucqj1b_p[] = {{gm_stfhv28imtfkb, 5}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplceihv99elj2t_p[] = {{gm_sd3a17sd7gp5u, 8}, {gm_sl3q52ep6aa53, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplcjeg5mjcrb8d_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_svhcjkdo3os0j, 61}};
const gm_tmpl_piece gm_tplcn6kjl2krl42_p[] = {{gm_s87cn2r2lvr9o, 10}, {gm_so4il7qv5abqc, 17}, {gm_spnr89edksdqp, 3}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sr2i0hp71qc0v, 5}, {gm_smu4n91ve4e0v, 3}};
const gm_tmpl_piece gm_tplcseelhcfsg75_p[] = {{gm_stmsadvf54k73, 2}, {gm_so2dhrd52m05k, 48}, {gm_s99d8nbbgh68j, 14}};
const gm_tmpl_piece gm_tpld7ebjjnpmsr0_p[] = {{gm_s0g6c2mg1vd79, 38}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpld8p6jllbv5ar_p[] = {{gm_sgn4b569h4fbi, 8}, {gm_sf0p9o7g7fr6l, 6}, {gm_saempncqkf91r, 2}};
const gm_tmpl_piece gm_tpldlrsentitfg3_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sh0j2ggs1vvoa, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpldm28gt81dafq_p[] = {{gm_siamquc19uikr, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpldtaonf5laaam_p[] = {{gm_st547kc8a6rg5, 15}, {gm_sjsb0lbgdebd6, 44}};
const gm_tmpl_piece gm_tplduhq10oq213m_p[] = {{gm_sj9krj49k3580, 9}, {gm_slcnede7c2i4t, 33}};
const gm_tmpl_piece gm_tpldumo4kdlpj8p_p[] = {{gm_ss6k80g3hocsv, 5}, {gm_s2e0u34gjtsqn, 10}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tple7ukme0qchh6_p[] = {{gm_sb0fu128u868p, 26}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplearne4k3u61l_p[] = {{gm_su6n29b7mlgqj, 10}, {gm_so6pn4351gvl0, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplemb9urr8jmq6_p[] = {{gm_sgsm5p4jqmf3k, 42}, {gm_sk6k62bfi6ka6, 18}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplf0dvnr2mq4ft_p[] = {{gm_s0pk9hes3k3ft, 21}, {gm_sbsurq5b3g8na, 21}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplf27d39e1vcer_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_srefpimq1sas7, 3}, {gm_s77fi68iu5q6n, 4}};
const gm_tmpl_piece gm_tplf2ivserdf4ic_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sgc7crh43q9tj, 5}, {gm_sdqn7n16togpr, 28}};
const gm_tmpl_piece gm_tplf4oacobin5qk_p[] = {{gm_sdvp5f4riom9f, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplfb67h0nat3pe_p[] = {{gm_ss7pu45qp7oic, 5}, {gm_sm5be4659ulci, 1}};
const gm_tmpl_piece gm_tplfgpjeqkl6ivg_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s6ndq95t0dvlp, 6}, {gm_s1asl1e1tvb0k, 1}, {gm_sp6v7m39nim1k, 4}, {gm_srv4dcfccuset, 2}, {gm_s3m3ekib8p27b, 7}};
const gm_tmpl_piece gm_tplfsj0kbueolvv_p[] = {{gm_sdk5n6a42f7nl, 2}, {gm_s39mljh669qgl, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplg21ilonldhva_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_se08n5d1gngu7, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplg45fl0f0qtll_p[] = {{gm_s56n05s0kn0p9, 26}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplg9fiebfrg07k_p[] = {{gm_sbabklk1lp75f, 29}, {gm_s55bilge3vko0, 12}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sqjlosotosjfp, 17}};
const gm_tmpl_piece gm_tplgcrr0tu9874k_p[] = {{gm_splq0kkmd3hj2, 30}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplgr8ep9alj0ph_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sjnv3p8t49clu, 8}, {gm_se61bv3cn2p2r, 17}};
const gm_tmpl_piece gm_tplgvbr3vejj74c_p[] = {{gm_srrjdhjujsp18, 15}, {gm_s1hqit71cp587, 8}, {gm_sqrv3igf39742, 5}};
const gm_tmpl_piece gm_tplhonv8g349dv9_p[] = {{gm_srlpdrobo1i0e, 37}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpli2vu74n9ss6f_p[] = {{gm_siisa3jb2ksa3, 3}, {gm_s8dbdqj1sqibj, 2}};
const gm_tmpl_piece gm_tpli3v24a6u14sa_p[] = {{gm_sasea0sobfkrs, 7}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpli9uflldtkfq3_p[] = {{gm_srbq5qj276c59, 29}, {gm_sqdfr4k3vea5p, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplibsdn3f4sfh0_p[] = {{gm_sm08k35r8tv0e, 25}, {gm_sn5pv7k63ni4c, 10}};
const gm_tmpl_piece gm_tplidcjkf79g8le_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sfplrdppnb8cn, 22}};
const gm_tmpl_piece gm_tplie81jau63n6g_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sg9f7nkpuurvt, 73}};
const gm_tmpl_piece gm_tplip1v4sd2477s_p[] = {{gm_sp02qqgucmpt7, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplipqn9urt53l3_p[] = {{gm_sd7hg1lsdu11b, 14}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplivckk5jvcluc_p[] = {{gm_suu5j5c20v4ok, 14}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplj451rojbvr15_p[] = {{gm_sbg96utvan892, 33}, {gm_s01ofvj3chukm, 9}};
const gm_tmpl_piece gm_tplj5oj2b2mgc1e_p[] = {{gm_s1bpuqd44lur7, 6}, {gm_su9f800u9hms7, 10}};
const gm_tmpl_piece gm_tpljbuiab632ij7_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sc6nsutadoi3n, 10}, {gm_sc1koosenhpns, 42}, {gm_sbbo8a6m9u2ic, 15}};
const gm_tmpl_piece gm_tpljclhasnf2sgk_p[] = {{gm_so9fi6r28770a, 2}, {gm_sbkdguo8k1k9v, 18}, {gm_sg5gdnrith2i6, 2}, {gm_sr2i0hp71qc0v, 5}, {gm_sr7ga013iei9a, 3}, {gm_sr4qbrk6tlgaa, 0}, {gm_sg5gdnrith2i6, 2}, {gm_shrelr880pj0m, 6}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpljf9iocqf0fr6_p[] = {{gm_s7ddabri39fvk, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljg9idve5dgca_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_saco8uvrm6fd3, 3}, {gm_sfm8ps2e26dh1, 2}};
const gm_tmpl_piece gm_tpljqhtbatb6393_p[] = {{gm_slfk6iuc3d2pa, 13}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljtosegjj37da_p[] = {{gm_s16dlpkbbl1iu, 9}, {gm_s1lkj4ccibj5h, 20}, {gm_s5oj5tt98lg5o, 16}, {gm_sg5gdnrith2i6, 2}, {gm_spnr89edksdqp, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpljubfenqh4454_p[] = {{gm_sqhtkmjf7oi52, 23}, {gm_skaj7alg7fv7e, 48}};
const gm_tmpl_piece gm_tplk25d3iiaamil_p[] = {{gm_smraeij5q6ubc, 10}, {gm_ss7moisvq3l8h, 5}, {gm_s3ajneg0jdfi2, 14}, {gm_s6p6u3ogotq4f, 49}};
const gm_tmpl_piece gm_tplk5aa8gu60p68_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_so9fi6r28770a, 2}, {gm_s1asl1e1tvb0k, 1}, {gm_s379mj953qdjg, 4}};
const gm_tmpl_piece gm_tplk66j4h09rih6_p[] = {{gm_suhlp72acbph4, 42}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplkinjhvj7vqlj_p[] = {{gm_suchjkpnapepi, 4}, {gm_sgrdu6jn9jtpr, 34}};
const gm_tmpl_piece gm_tplktj7cco9lq40_p[] = {{gm_smuiobhjc3kll, 29}, {gm_s9j4gjjc4pmge, 40}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpll1g8iua2gpdb_p[] = {{gm_sric20bq77i34, 30}, {gm_sipl3sadnsplu, 7}, {gm_s05c73jqfofl4, 9}};
const gm_tmpl_piece gm_tpll1ot8bjie65s_p[] = {{gm_shdnhcpvptc1q, 4}, {gm_s3p0rbs9hc3lg, 1}};
const gm_tmpl_piece gm_tpllaqikqjbb69k_p[] = {{gm_s927f9s6klgc5, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpllpopiint29pt_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_scs1evojsik8q, 3}, {gm_sdugj3qbhl84q, 4}, {gm_scs1evojsik8q, 3}, {gm_snukl6jqep6jf, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplm3dvc32djhr7_p[] = {{gm_s88u2nt2tl9hi, 10}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplm8s7gnb70j1j_p[] = {{gm_s7ui29rhp3vg3, 23}, {gm_sragmmlrm20js, 2}};
const gm_tmpl_piece gm_tplmjp2t6uo60tb_p[] = {{gm_sce9ak22luehr, 26}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplmnat7396cfm2_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_sr4qbrk6tlgaa, 0}, {gm_scul3jrbk8ki7, 26}, {gm_svvr1nk7igqfd, 6}};
const gm_tmpl_piece gm_tplmoo8v17lb0ql_p[] = {{gm_su3j467gt9vk3, 13}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplmtg92v4cesud_p[] = {{gm_sjkqdj35ksd9p, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpln7alt1hrab2m_p[] = {{gm_sblc8khk4n1ob, 23}, {gm_s2g22j1o1t23e, 3}, {gm_sr4qbrk6tlgaa, 0}, {gm_s5n2fcc13shk3, 6}};
const gm_tmpl_piece gm_tplnf26gla7mdtp_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sn6ucl67nc68t, 55}};
const gm_tmpl_piece gm_tplnfcleo92vmvj_p[] = {{gm_sa08ng4iak8eo, 19}, {gm_subcm6amchfvv, 4}};
const gm_tmpl_piece gm_tplo481o6n7og1g_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s9vfcoh7jj30b, 16}, {gm_stotuneqhj37e, 35}, {gm_sjnkguo0atpm5, 2}};
const gm_tmpl_piece gm_tplopbg40ai4id4_p[] = {{gm_s49bn4rn2il7d, 25}, {gm_sp3k6emq42nh4, 9}};
const gm_tmpl_piece gm_tplorj2ck0ovl7t_p[] = {{gm_sof77pc3u6m60, 24}, {gm_slipvb5272ocn, 3}};
const gm_tmpl_piece gm_tplpisv4chqaruo_p[] = {{gm_sltjg0sbhbo73, 12}, {gm_s6vbuup5g3o56, 86}};
const gm_tmpl_piece gm_tplpntqck8i8f5b_p[] = {{gm_s2ke5iso9cho7, 17}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplpoe8f3eln4m2_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s3tqkqetpkgjr, 83}};
const gm_tmpl_piece gm_tplptfb9kvaaidf_p[] = {{gm_so9fi6r28770a, 2}, {gm_shi7nidbc64qf, 3}, {gm_sh1bhfq1aiqkg, 5}};
const gm_tmpl_piece gm_tplptu6sgqf50o0_p[] = {{gm_svjl1hr0jvvbv, 8}, {gm_sjdbk1ada1ddm, 7}};
const gm_tmpl_piece gm_tplpuv9c7er9lrc_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sinhrs6lngf5r, 57}, {gm_suvdbfrf7ic6c, 9}};
const gm_tmpl_piece gm_tplq11qqgpg1tv1_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_srd2ukct5o1qh, 5}, {gm_sl3q52ep6aa53, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplq12pt4e53uj3_p[] = {{gm_sauf6ibu7mnba, 4}, {gm_s3e9133b3pasn, 2}, {gm_s542rn9shphg8, 15}};
const gm_tmpl_piece gm_tplqc6j3ejcoft6_p[] = {{gm_su7tg2occn1k0, 14}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplqs444tiucf98_p[] = {{gm_s05nac71n4vio, 23}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tplr1l6j6lijfer_p[] = {{gm_s50pmptf3idds, 1}, {gm_s6kovajv9bgg3, 23}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplr56bnbeufpod_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sr1fqieole5kr, 8}, {gm_srk5ceapd1q08, 34}};
const gm_tmpl_piece gm_tplr6gpvg4qprtn_p[] = {{gm_spf9vt6jl27r3, 101}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplrffp652tkgo2_p[] = {{gm_s7h5sk98p4bgn, 16}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplrpvalpqjvipe_p[] = {{gm_s3ml7p21f55q7, 13}, {gm_sm54129hqmnsd, 15}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplrsu0pn6pbour_p[] = {{gm_sdriahok6illd, 11}, {gm_s7c8ep4trp7bk, 6}, {gm_sq9f8k00ocil6, 34}};
const gm_tmpl_piece gm_tpls77qni9k09vc_p[] = {{gm_sarg6gasjucg2, 35}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsc9pqkp31v7e_p[] = {{gm_sn88c2jg5b9gv, 3}, {gm_soft3ordeghp1, 16}};
const gm_tmpl_piece gm_tplscq8dbtjfamh_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s6uis6ovn881c, 8}};
const gm_tmpl_piece gm_tplsgc0lnghs9b6_p[] = {{gm_slstf59uevcv9, 8}, {gm_sp02qqgucmpt7, 2}, {gm_s39mljh669qgl, 1}, {gm_s39mljh669qgl, 1}, {gm_ssv5povjldd7c, 2}};
const gm_tmpl_piece gm_tplsjufktgf4o1v_p[] = {{gm_sb6j3egm9oljk, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsk61arhvk7g4_p[] = {{gm_s7suf3349hm4t, 12}, {gm_sfurr787jvkcg, 5}, {gm_subcm6amchfvv, 4}};
const gm_tmpl_piece gm_tplsns868vihk0u_p[] = {{gm_savnf0pcaokd0, 23}, {gm_se0cqtnfss5el, 8}, {gm_sajefbn69vf76, 11}, {gm_spm0cds2upaql, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplspkvoi1o9of6_p[] = {{gm_ssr91slt3ah1c, 10}, {gm_svnpflkpvd513, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplsrr43aau9tgs_p[] = {{gm_sucs0qmdapqe8, 40}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplt129oa9ve3j7_p[] = {{gm_s677r76pa1oks, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplt5hu85fc8epn_p[] = {{gm_soa9mnl4ahjud, 7}, {gm_s8ovik98r39ct, 12}, {gm_sk754mj3p1el6, 1}, {gm_s6jlko9gsl7im, 25}, {gm_s4e3q3n6msi6m, 5}};
const gm_tmpl_piece gm_tplt7tm5142l0mh_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sl9h8e795pkr4, 28}, {gm_sfg1v6bqcbbav, 9}};
const gm_tmpl_piece gm_tpltfmla691a6sp_p[] = {{gm_s0f5cdeg7p1hf, 25}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplthg442mtbm34_p[] = {{gm_sjolhijlvc0ju, 5}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpltj7umjd53udq_p[] = {{gm_sq17986ir1cd2, 40}, {gm_s9a8dkouqsfgp, 8}};
const gm_tmpl_piece gm_tpltvrl7dp7h9m1_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_srav7444q331a, 36}, {gm_sh9g09icusqpu, 13}, {gm_sc8v94psr8v3s, 20}};
const gm_tmpl_piece gm_tplu0rdj3ds7u0l_p[] = {{gm_sbabklk1lp75f, 29}, {gm_sabhgcltm0thi, 7}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplurkkmrij8g4f_p[] = {{gm_snqmbfl2fr85m, 16}, {gm_s24s9g8r9gc0v, 6}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplurleasos6378_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s1ok4m4mie9lk, 5}};
const gm_tmpl_piece gm_tpluttgpct24aib_p[] = {{gm_s5lk0utb9h01t, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpluuts50bm11md_p[] = {{gm_s09r5jslo2reb, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplvhqm2e81i4ob_p[] = {{gm_seqji52qmi3ea, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_type gm_ty1ak5vhpqj4 = {.size = 16, .align = 16, .kind = GM_K_INT, .bits = 128, .is_signed = false};
const gm_type gm_ty1ak5vhpqj4;
const gm_type gm_tysgeom7733j = {.size = 1, .align = 1, .name = "Wrap", .kind = GM_K_UNION, .nvariants = 4, .variants = gm_tysgeom7733j_v, .tag_offset = 0, .payload_offset = 0, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tysgeom7733j;
const gm_variant gm_tya1ut6jr0fc_v[] = {{"Eq", 0, NULL}, {"Ne", 1, NULL}, {"Lt", 2, NULL}, {"Le", 3, NULL}, {"Gt", 4, NULL}, {"Ge", 5, NULL}, {"Ult", 6, NULL}, {"Ule", 7, NULL}, {"Ugt", 8, NULL}, {"Uge", 9, NULL}};
const uint32_t gm_tpl016q9eabhmjs_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tpl02lckpq8ae01_i[] = {0u, 1u};
const uint32_t gm_tpl05osb04qe3ad_i[] = {0u};
const uint32_t gm_tpl06vq09a1bq44_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl07e4gjk0ub6d_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl0eumfheo3vtt_i[] = {0u};
const uint32_t gm_tpl0j5bgvjcbn0u_i[] = {0u, 1u};
const uint32_t gm_tpl0j5i33et5u62_i[] = {0u};
const uint32_t gm_tpl11g5872m2bht_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl15v8rvh46nek_i[] = {0u};
const uint32_t gm_tpl160sil3aago7_i[] = {0u};
const uint32_t gm_tpl1avjsgn54rqb_i[] = {0u};
const uint32_t gm_tpl1g7tc1f10noh_i[] = {0u};
const uint32_t gm_tpl2sqtkpkf81in_i[] = {0u, 1u};
const uint32_t gm_tpl2utldc2k4g4b_i[] = {0u};
const uint32_t gm_tpl3bdcsso3qmi0_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl3c9lssf4k186_i[] = {0u};
const uint32_t gm_tpl3lpe5kp3g9ir_i[] = {0u};
const uint32_t gm_tpl3melp777ubs8_i[] = {0u};
const uint32_t gm_tpl3sg21sl0o56d_i[] = {0u};
const uint32_t gm_tpl3ttr7njhqa54_i[] = {0u};
const uint32_t gm_tpl4c2mfb3cngak_i[] = {0u};
const uint32_t gm_tpl4eg9pptom3ij_i[] = {0u, 1u};
const uint32_t gm_tpl4g1h0tr3apfi_i[] = {0u};
const uint32_t gm_tpl4l75up1u8gpg_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl52abrhccsn8n_i[] = {0u};
const uint32_t gm_tpl5t4mm96lhl1f_i[] = {0u, 1u};
const uint32_t gm_tpl6gp425a13qgr_i[] = {0u, 1u};
const uint32_t gm_tpl6lpvgmmqlalm_i[] = {0u};
const uint32_t gm_tpl6pohii1e8pbg_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl6qn0lh1bihvs_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl6s7ufou2uts6_i[] = {0u};
const uint32_t gm_tpl6tu8f1h1mg85_i[] = {0u};
const uint32_t gm_tpl6u21hsinpli4_i[] = {0u};
const uint32_t gm_tpl725frec6ncea_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl7aoj9fb7u714_i[] = {0u, 1u};
const uint32_t gm_tpl7gc0eivell79_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tpl896mu4np77il_i[] = {0u};
const uint32_t gm_tpl8ptl55ago227_i[] = {0u};
const uint32_t gm_tpl8un84v07fkn8_i[] = {0u, 1u};
const uint32_t gm_tpl91a2oiuc6ot7_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl98as72l6ukas_i[] = {0u, 1u};
const uint32_t gm_tpl99gkjqjgohl8_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl9d622ubds6jn_i[] = {0u};
const uint32_t gm_tpl9rp34se77v4o_i[] = {0u};
const uint32_t gm_tpl9sifsarv7t06_i[] = {0u};
const uint32_t gm_tpla74als5inv2i_i[] = {0u};
const uint32_t gm_tpla9stdteeiicv_i[] = {0u};
const uint32_t gm_tplad88kt6677ij_i[] = {0u};
const uint32_t gm_tplah312uj860uu_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplaljstchd88ft_i[] = {0u, 1u};
const uint32_t gm_tplaoelja80vfud_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplaop1mt2b87qp_i[] = {0u};
const uint32_t gm_tplap4dl087fd4l_i[] = {0u};
const uint32_t gm_tplarvc5ebbsegd_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplb86t2p96msdt_i[] = {0u, 1u};
const uint32_t gm_tplblrluopde8aq_i[] = {0u, 1u, 2u};
const uint32_t gm_tplbo11j4rgqkb3_i[] = {0u};
const uint32_t gm_tplbtqgdimqhkr1_i[] = {0u, 1u};
const uint32_t gm_tplc70rik6173ge_i[] = {0u, 1u, 2u};
const uint32_t gm_tplc809u7fr7kg6_i[] = {0u, 1u, 2u};
const uint32_t gm_tplclks93pirumq_i[] = {0u, 1u};
const uint32_t gm_tplcseelhcfsg75_i[] = {0u, 1u};
const uint32_t gm_tplcvnbkkkji94u_i[] = {0u, 1u};
const uint32_t gm_tpld4u3te7g9c5v_i[] = {0u};
const uint32_t gm_tpldf3kp1n96ota_i[] = {0u};
const uint32_t gm_tpldhof7u5v5b2c_i[] = {0u};
const uint32_t gm_tpldn8tr7ddtik6_i[] = {0u, 1u};
const uint32_t gm_tpldpi521pvp06p_i[] = {0u};
const uint32_t gm_tpldvh3e1jcen1u_i[] = {0u, 1u};
const uint32_t gm_tplegk945imac1h_i[] = {0u};
const uint32_t gm_tpleonu21sc9fi7_i[] = {0u, 1u};
const uint32_t gm_tplf11rsbkg9afs_i[] = {0u, 1u};
const uint32_t gm_tplff72i6ku4gld_i[] = {0u, 1u};
const uint32_t gm_tplfft5kohcphn8_i[] = {0u, 1u};
const uint32_t gm_tplfm1jmgsrn2ua_i[] = {0u, 1u};
const uint32_t gm_tplfqju53pb0vaj_i[] = {0u};
const uint32_t gm_tplfsj0kbueolvv_i[] = {0u, 1u};
const uint32_t gm_tplfsmasr3tgalo_i[] = {0u, 1u};
const uint32_t gm_tplft0gl34gb7ed_i[] = {0u};
const uint32_t gm_tplft4ksaprlqfg_i[] = {0u};
const uint32_t gm_tplftg0h8omro11_i[] = {0u};
const uint32_t gm_tplg7ocbg8djuig_i[] = {0u};
const uint32_t gm_tplgm9vv1vtdqi9_i[] = {0u};
const uint32_t gm_tplh05i67kfcnal_i[] = {0u, 1u};
const uint32_t gm_tplhc78l95r8lfq_i[] = {0u, 1u, 2u};
const uint32_t gm_tplhksbien67lqe_i[] = {0u};
const uint32_t gm_tplhnpn03800fme_i[] = {0u, 1u};
const uint32_t gm_tplhtkhdjclkudk_i[] = {0u, 1u};
const uint32_t gm_tpli1qpa76dm073_i[] = {0u};
const uint32_t gm_tpli7ci7u4snr8b_i[] = {0u};
const uint32_t gm_tplicg84n3os024_i[] = {0u, 1u};
const uint32_t gm_tplidajav2hoc6k_i[] = {0u, 1u, 2u};
const uint32_t gm_tplj0kco52pjdd3_i[] = {0u, 1u, 2u};
const uint32_t gm_tplj2fkvs2pglcq_i[] = {0u, 1u, 2u};
const uint32_t gm_tplj3vfuklvht3e_i[] = {0u, 1u};
const uint32_t gm_tplja7aur1oiv70_i[] = {0u, 1u};
const uint32_t gm_tpljepepmhj12uk_i[] = {0u};
const uint32_t gm_tpljtd2ora02kne_i[] = {0u, 1u};
const uint32_t gm_tplkd4irlmplk3e_i[] = {0u, 1u};
const uint32_t gm_tplkinjhvj7vqlj_i[] = {0u};
const uint32_t gm_tplkj8cf8psv8p6_i[] = {0u, 1u, 2u};
const uint32_t gm_tplkk98947i5b3i_i[] = {0u, 1u};
const uint32_t gm_tplknu1chv781cc_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplktj7cco9lq40_i[] = {0u, 1u};
const uint32_t gm_tplkvqpieru7v5v_i[] = {0u};
const uint32_t gm_tpll1qgtsa3fmcg_i[] = {0u, 1u, 2u};
const uint32_t gm_tpll598l7v772rm_i[] = {0u, 1u, 2u};
const uint32_t gm_tpll8q455cp9mhi_i[] = {0u, 1u};
const uint32_t gm_tpllfhth9mee4q8_i[] = {0u, 1u};
const uint32_t gm_tpllij295ucsdin_i[] = {0u, 1u};
const uint32_t gm_tpllktp07diubcq_i[] = {0u, 1u};
const uint32_t gm_tpllmk6lj8ru3s2_i[] = {0u};
const uint32_t gm_tpllpopiint29pt_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplls1lesito750_i[] = {0u};
const uint32_t gm_tplm0hmbm6de8ke_i[] = {0u, 1u};
const uint32_t gm_tpln4i290aeoim9_i[] = {0u, 1u};
const uint32_t gm_tpln5ioe1q518f0_i[] = {0u};
const uint32_t gm_tplnko388ar3ptd_i[] = {0u};
const uint32_t gm_tplnmufhmou1ie5_i[] = {0u};
const uint32_t gm_tplno0m596p67h3_i[] = {0u};
const uint32_t gm_tplns4e3al0r331_i[] = {0u};
const uint32_t gm_tplntk567ck43t8_i[] = {0u};
const uint32_t gm_tploh2305pu3svo_i[] = {0u};
const uint32_t gm_tplom6fga2t4kfv_i[] = {0u};
const uint32_t gm_tplon7jjdagu30i_i[] = {0u, 1u, 2u};
const uint32_t gm_tplop2uhngiv88m_i[] = {0u};
const uint32_t gm_tplovoda71kp04v_i[] = {0u, 1u};
const uint32_t gm_tplp7srseh4nakh_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplq5eond7ctc71_i[] = {0u};
const uint32_t gm_tplqfd6psgbs9nh_i[] = {0u};
const uint32_t gm_tplqgt00aqumuje_i[] = {0u, 1u};
const uint32_t gm_tplqt9e8rihgogv_i[] = {0u, 1u};
const uint32_t gm_tplr658bpp0dnar_i[] = {0u, 1u, 2u};
const uint32_t gm_tplrfnb607u5hvd_i[] = {0u, 1u};
const uint32_t gm_tplrq1qj3euarkk_i[] = {0u};
const uint32_t gm_tpls19nuda8st36_i[] = {0u};
const uint32_t gm_tpls2fio2pf4rdq_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpls3402qmr7otb_i[] = {0u, 1u};
const uint32_t gm_tpls5kpq7mskrde_i[] = {0u};
const uint32_t gm_tplslqhr3ac3ilc_i[] = {0u};
const uint32_t gm_tplsnmu9a7htqov_i[] = {0u};
const uint32_t gm_tplsvdv91ohcdg6_i[] = {0u, 1u};
const uint32_t gm_tpltfirffnkp263_i[] = {0u, 1u};
const uint32_t gm_tplthg442mtbm34_i[] = {0u, 1u};
const uint32_t gm_tplu65jn8nvmavg_i[] = {0u};
const uint32_t gm_tplu67atara5p0u_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplv05t19d54qoj_i[] = {0u, 1u};
const uint32_t gm_tplvl934cbimi46_i[] = {0u, 1u};
const uint32_t gm_tplvlqrdo11rh5u_i[] = {0u, 1u};
const uint32_t gm_tplvvic2bq8a97l_i[] = {0u, 1u};
const uint8_t gm_c040dhjtnqe[3] __attribute__((aligned(1))) = {117,49,54};
const uint8_t gm_c053o7qte86[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,111,98,106};
const uint8_t gm_c0qnbsji8r6[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,117,110,101,120,112,111,115,101};
const uint8_t gm_c0tggmkj5d0[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c1a7su7cl2q[797] __attribute__((aligned(1))) = {117,115,97,103,101,58,32,103,97,109,109,97,32,115,112,101,99,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,108,105,115,116,32,116,104,101,32,99,104,97,112,116,101,114,115,32,97,110,100,32,115,101,99,116,105,111,110,115,32,111,102,32,116,104,101,32,115,112,101,99,105,102,105,99,97,116,105,111,110,10,32,32,32,32,32,32,32,103,97,109,109,97,32,115,112,101,99,32,83,69,67,84,73,79,78,46,46,46,32,32,32,32,32,32,32,32,32,112,114,105,110,116,32,115,101,99,116,105,111,110,115,58,32,49,50,44,32,49,50,46,51,44,32,194,167,49,48,46,50,44,32,66,46,50,44,32,65,10,32,32,32,32,32,32,32,103,97,109,109,97,32,115,112,101,99,32,45,45,116,111,99,32,83,69,67,84,73,79,78,32,32,32,32,32,32,108,105,115,116,32,116,104,101,32,115,101,99,116,105,111,110,115,32,105,110,115,105,100,101,32,97,32,115,101,99,116,105,111,110,10,32,32,32,32,32,32,32,103,97,109,109,97,32,115,112,101,99,32,45,45,115,101,97,114,99,104,32,84,69,88,84,32,32,32,32,32,32,116,104,101,32,108,105,110,101,115,32,97,98,111,117,116,32,84,69,88,84,44,32,98,121,32,115,101,99,116,105,111,110,32,40,115,101,101,32,98,101,108,111,119,41,10,10,80,114,105,110,116,115,32,116,104,101,32,108,97,110,103,117,97,103,101,32,115,112,101,99,105,102,105,99,97,116,105,111,110,44,32,111,114,32,112,97,114,116,115,32,111,102,32,105,116,44,32,97,115,32,77,97,114,107,100,111,119,110,46,32,68,105,97,103,110,111,115,116,105,99,115,32,99,105,116,101,32,116,104,101,10,114,117,108,101,32,116,104,101,121,32,97,112,112,108,121,32,98,121,32,105,116,115,32,115,101,99,116,105,111,110,32,40,194,167,78,46,77,41,59,32,116,104,105,115,32,112,114,105,110,116,115,32,116,104,97,116,32,114,117,108,101,46,10,10,65,32,115,101,97,114,99,104,32,111,102,32,112,108,97,105,110,32,119,111,114,100,115,32,102,105,110,100,115,32,116,104,101,32,108,105,110,101,115,32,116,104,97,116,32,99,111,110,116,97,105,110,32,116,104,101,109,32,97,108,108,44,32,105,110,32,97,110,121,32,111,114,100,101,114,32,97,110,100,32,99,97,115,101,59,10,97,32,119,111,114,100,32,97,108,115,111,32,109,97,116,99,104,101,115,32,108,111,110,103,101,114,32,119,111,114,100,115,32,105,116,32,115,116,97,114,116,115,32,40,116,114,97,112,58,32,116,114,97,112,115,41,32,97,110,100,32,119,111,114,100,115,32,119,105,116,104,32,116,104,101,32,115,97,109,101,32,109,101,97,110,105,110,103,10,40,109,105,110,105,109,117,109,58,32,115,109,97,108,108,101,115,116,41,46,32,87,105,116,104,111,117,116,32,115,117,99,104,32,97,32,108,105,110,101,32,105,116,32,112,114,105,110,116,115,32,116,104,101,32,99,108,111,115,101,115,116,32,108,105,110,101,115,46,32,65,32,115,101,97,114,99,104,32,119,105,116,104,32,111,116,104,101,114,10,99,104,97,114,97,99,116,101,114,115,32,40,61,61,44,32,97,114,103,115,58,41,32,102,105,110,100,115,32,116,104,97,116,32,116,101,120,116,32,101,120,97,99,116,108,121,44,32,105,110,32,97,110,121,32,99,97,115,101,46,10};
const uint8_t gm_c1n1qv5oass[24] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,115,116,111,114,101,95,112,116,114};
const uint8_t gm_c2clu5qlo92[15] __attribute__((aligned(1))) = {103,109,95,104,101,97,112,95,114,101,108,101,97,115,101};
const uint8_t gm_c2huomk81ef[16] __attribute__((aligned(1))) = {48,49,50,51,52,53,54,55,56,57,65,66,67,68,69,70};
const uint8_t gm_c2lt8b4esfv[4] __attribute__((aligned(1))) = {116,121,112,101};
const uint8_t gm_c2n30o6p5rm[4] __attribute__((aligned(1))) = {105,105,105,58};
const uint8_t gm_c30av4qfbt9[23] __attribute__((aligned(1))) = {100,101,98,117,103,32,99,104,101,99,107,101,100,32,115,97,102,101,32,102,97,115,116};
const uint8_t gm_c3je9nctmkk[7] __attribute__((aligned(1))) = {103,109,95,117,110,105,116};
const uint8_t gm_c3kocbd3l5h[4] __attribute__((aligned(1))) = {98,111,111,108};
const uint8_t gm_c3v935br7l4[39] __attribute__((aligned(1))) = {97,110,32,96,105,102,96,32,119,104,111,115,101,32,98,114,97,110,99,104,101,115,32,97,114,101,32,97,108,108,32,116,104,101,32,115,97,109,101};
const uint8_t gm_c4bjacgqo1f[14] __attribute__((aligned(1))) = {103,109,95,102,115,95,116,114,117,110,99,97,116,101};
const uint8_t gm_c4kvb24l6bd[15] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,114,101,97,108,108,111,99};
const uint8_t gm_c56aucdvsfl[2] __attribute__((aligned(1))) = {116,111};
const uint8_t gm_c698icrakbf[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,109,105,110};
const uint8_t gm_c6fnt0nq7td[14] __attribute__((aligned(1))) = {103,109,95,114,116,95,97,114,103,115,95,99,97,112};
const uint8_t gm_c6g488uqdlc[11] __attribute__((aligned(1))) = {103,109,95,102,115,95,108,115,116,97,116};
const uint8_t gm_c6j8058db1d[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,98,121,116,101,115};
const uint8_t gm_c7t1lf9pblu[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,121,115,95,98,101,103,105,110};
const uint8_t gm_c7ujc81tb8d[14] __attribute__((aligned(1))) = {103,109,95,99,108,95,109,101,109,97,108,105,103,110};
const uint8_t gm_c8eo4f724ve[13] __attribute__((aligned(1))) = {115,101,108,101,99,116,95,110,116,104,95,98,121};
const uint8_t gm_c8md0vijr66[9] __attribute__((aligned(1))) = {99,111,112,121,95,102,114,111,109};
const uint8_t gm_c8rjrj2vn2v[10] __attribute__((aligned(1))) = {103,109,95,99,104,95,102,105,110,100};
const uint8_t gm_c8s6pvak3q8[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,114,111,111,109};
const uint8_t gm_c974hu6vu6h[11] __attribute__((aligned(1))) = {103,109,95,115,118,105,101,119,95,97,116};
const uint8_t gm_c976g7lfbn1[13] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,105,110,105,116};
const uint8_t gm_c9bddg2o6vl[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,116,97,99,107,95,112,111,112};
const uint8_t gm_c9ivqlrdgh5[12] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,110,101,120,116};
const uint8_t gm_c9jchaiv2ur[6] __attribute__((aligned(1))) = {105,108,108,105,105,58};
const uint8_t gm_ca5ign4gosf[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,119,104,111,108,101};
const uint8_t gm_can8b2cka31[21] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,108,111,119,95,108,111,97,100,95,112,116,114};
const uint8_t gm_capce5uk8b6[15] __attribute__((aligned(1))) = {103,109,95,97,116,111,109,105,99,95,108,101,97,118,101};
const uint8_t gm_caqh3u0blfn[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,109,101,109,95,118,105,101,119};
const uint8_t gm_cb99br80fsc[82] __attribute__((aligned(1))) = {97,32,96,112,117,98,96,32,102,117,110,99,116,105,111,110,32,119,104,111,115,101,32,114,101,115,117,108,116,32,109,97,121,32,112,111,105,110,116,32,105,110,116,111,32,97,32,112,97,114,97,109,101,116,101,114,39,115,32,109,101,109,111,114,121,44,32,119,105,116,104,111,117,116,32,96,35,116,105,101,100,96};
const uint8_t gm_cbjh9sk1tcb[175] __attribute__((aligned(1))) = {99,111,109,112,105,108,101,32,118,105,97,32,67,32,111,114,32,115,116,114,97,105,103,104,116,32,116,111,32,109,97,99,104,105,110,101,32,99,111,100,101,32,40,110,97,116,105,118,101,58,10,120,56,54,45,54,52,32,97,110,100,32,65,65,114,99,104,54,52,32,76,105,110,117,120,41,44,32,111,114,32,114,117,110,32,105,110,32,116,104,101,32,105,110,116,101,114,112,114,101,116,101,114,10,40,100,101,102,97,117,108,116,58,32,110,97,116,105,118,101,32,102,111,114,32,100,101,98,117,103,32,98,117,105,108,100,115,32,111,110,32,120,56,54,45,54,52,32,76,105,110,117,120,32,119,104,101,114,101,10,105,116,32,99,97,110,44,32,101,108,115,101,32,99,41};
const uint8_t gm_cbkngm2o96p[5] __attribute__((aligned(1))) = {67,108,111,99,107};
const uint8_t gm_cc3iks1lr9m[15] __attribute__((aligned(1))) = {103,109,95,115,99,114,97,116,99,104,95,103,114,111,119};
const uint8_t gm_cc4khc2rmpn[24] __attribute__((aligned(1))) = {103,109,95,97,115,121,110,99,105,102,121,95,115,116,97,114,116,95,117,110,119,105,110,100};
const uint8_t gm_ccab6khnhmn[51] __attribute__((aligned(1))) = {108,101,120,32,119,105,116,104,32,116,104,101,32,108,97,121,111,117,116,32,114,101,99,111,118,101,114,121,32,116,111,111,108,115,32,117,115,101,32,97,102,116,101,114,32,101,114,114,111,114,115};
const uint8_t gm_ccb8g03q3co[13] __attribute__((aligned(1))) = {115,116,97,116,105,99,95,97,115,115,101,114,116};
const uint8_t gm_cceqph0g3ub[4] __attribute__((aligned(1))) = {119,104,97,116};
const uint8_t gm_cdfbeebsfpe[8] __attribute__((aligned(1))) = {103,109,95,102,114,97,109,101};
const uint8_t gm_cdrhbmd9op5[15] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,105,110,115,116,97,108,108};
const uint8_t gm_ce6mj8s0n1p[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,108,111,97,100};
const uint8_t gm_cebrh712ku4[9] __attribute__((aligned(1))) = {45,45,111,102,102,108,105,110,101};
const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4))) = {255,255,255,255,0,0,0,0,0,0,0,0};
const uint8_t gm_cf43he6s9c4[3] __attribute__((aligned(1))) = {115,97,116};
const uint8_t gm_cfkvti2s7oq[12] __attribute__((aligned(1))) = {83,112,97,119,110,79,112,116,105,111,110,115};
const uint8_t gm_cflf9dvklnj[4] __attribute__((aligned(1))) = {98,111,111,108};
const uint8_t gm_cftil4g103c[5] __attribute__((aligned(1))) = {102,108,111,97,116};
const uint8_t gm_cfuaut7oa51[4] __attribute__((aligned(1))) = {78,85,76,76};
const uint8_t gm_cg8kccif0rg[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,49,54,95,103,101,116};
const uint8_t gm_ch01hdtnibn[13] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,98,121,116,101,115};
const uint8_t gm_ch4t1ng8gsj[10] __attribute__((aligned(1))) = {108,101,110,103,116,104,32,108,101,110};
const uint8_t gm_chaq9rl4vvu[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,101,110,116,101,114};
const uint8_t gm_chi829lc7qj[1] __attribute__((aligned(16))) = {0};
const uint8_t gm_cibj24dglm2[5] __attribute__((aligned(1))) = {48,46,55,46,48};
const uint8_t gm_cj2569turei[6] __attribute__((aligned(1))) = {45,45,109,111,100,101};
const uint8_t gm_cjau0k9jnb9[8] __attribute__((aligned(1))) = {103,109,95,115,116,95,118,95};
const uint8_t gm_ck1elso50jm[12] __attribute__((aligned(1))) = {103,109,95,115,109,97,108,108,95,112,117,116};
const uint8_t gm_ck3j0r2lm3c[586] __attribute__((aligned(1))) = {69,110,116,101,114,32,97,110,32,101,120,112,114,101,115,115,105,111,110,32,116,111,32,112,114,105,110,116,32,105,116,115,32,118,97,108,117,101,44,32,97,32,115,116,97,116,101,109,101,110,116,32,111,114,32,97,32,100,101,102,105,110,105,116,105,111,110,32,116,111,32,97,100,100,32,105,116,32,116,111,32,116,104,101,32,115,101,115,115,105,111,110,46,10,65,110,32,105,110,112,117,116,32,99,111,110,116,105,110,117,101,115,32,111,110,32,116,104,101,32,110,101,120,116,32,108,105,110,101,32,119,104,105,108,101,32,98,114,97,99,107,101,116,115,32,97,114,101,32,111,112,101,110,32,111,114,32,105,116,32,105,115,32,105,110,99,111,109,112,108,101,116,101,46,10,10,32,32,58,104,101,108,112,32,32,32,32,32,32,32,32,32,32,32,32,32,116,104,105,115,32,116,101,120,116,32,40,58,104,44,32,58,63,41,10,32,32,58,113,117,105,116,32,32,32,32,32,32,32,32,32,32,32,32,32,108,101,97,118,101,32,40,58,113,44,32,58,101,120,105,116,59,32,115,111,32,100,111,101,115,32,101,110,100,32,111,102,32,105,110,112,117,116,41,10,32,32,58,116,121,112,101,32,60,101,120,112,114,62,32,32,32,32,32,32,40,58,116,41,32,116,104,101,32,116,121,112,101,32,111,102,32,97,110,32,101,120,112,114,101,115,115,105,111,110,44,32,119,104,105,99,104,32,105,115,32,110,111,116,32,114,117,110,32,117,110,108,101,115,115,32,105,116,32,109,117,115,116,32,98,101,10,32,32,58,108,105,115,116,32,32,32,32,32,32,32,32,32,32,32,32,32,116,104,101,32,100,101,102,105,110,105,116,105,111,110,115,32,97,110,100,32,118,97,114,105,97,98,108,101,115,32,111,102,32,116,104,101,32,115,101,115,115,105,111,110,10,32,32,58,108,111,97,100,32,60,102,105,108,101,62,32,32,32,32,32,32,97,100,100,32,116,104,101,32,100,101,99,108,97,114,97,116,105,111,110,115,32,111,102,32,97,32,102,105,108,101,10,32,32,58,114,101,115,101,116,32,32,32,32,32,32,32,32,32,32,32,32,102,111,114,103,101,116,32,101,118,101,114,121,116,104,105,110,103,10,32,32,58,99,97,110,99,101,108,32,32,32,32,32,32,32,32,32,32,32,40,111,110,32,97,32,99,111,110,116,105,110,117,97,116,105,111,110,32,108,105,110,101,41,32,100,105,115,99,97,114,100,32,116,104,101,32,105,110,112,117,116,32,115,111,32,102,97,114,10};
const uint8_t gm_ck4pksg2re9[4] __attribute__((aligned(1))) = {101,110,117,109};
const uint8_t gm_ckh0dpcur7l[16] __attribute__((aligned(1))) = {103,109,95,110,116,95,102,108,105,103,104,116,95,115,101,116};
const uint8_t gm_ckunbsrn0q4[4] __attribute__((aligned(1))) = {115,111,114,116};
const uint8_t gm_ckv4b3b2vir[10] __attribute__((aligned(1))) = {103,109,95,104,98,95,115,108,111,116};
const uint8_t gm_cl068ilmmnn[12] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,99,108,111,115,101};
const uint8_t gm_cl5lsi5v3da[26] __attribute__((aligned(1))) = {97,32,112,108,97,99,101,32,97,115,115,105,103,110,101,100,32,116,111,32,105,116,115,101,108,102};
const uint8_t gm_clj5j4fe48r[28] __attribute__((aligned(1))) = {97,32,118,97,108,117,101,32,99,111,109,112,97,114,101,100,32,119,105,116,104,32,105,116,115,101,108,102};
const uint8_t gm_cllju3hn0st[10] __attribute__((aligned(1))) = {103,109,95,110,116,95,116,101,120,116};
const uint8_t gm_clqtohp2237[9] __attribute__((aligned(1))) = {103,109,95,104,98,95,116,97,98};
const uint8_t gm_cm4l0jfiiu4[14] __attribute__((aligned(1))) = {115,116,97,98,108,101,95,115,111,114,116,95,98,121};
const uint8_t gm_cmlbdu53mlm[15] __attribute__((aligned(1))) = {103,109,95,99,108,95,102,111,114,107,95,108,111,99,107};
const uint8_t gm_cmnvl4hv2j1[22] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,119,111,114,100,115,95,102,114,101,101};
const uint8_t gm_cmoa94k7or4[20] __attribute__((aligned(1))) = {103,109,95,114,117,110,95,101,120,112,111,114,116,95,102,105,98,101,114,115};
const uint8_t gm_cobl3ovkhve[6] __attribute__((aligned(1))) = {98,114,97,110,99,104};
const uint8_t gm_cobmatgahr2[12] __attribute__((aligned(1))) = {103,109,95,110,116,95,97,115,115,101,114,116};
const uint8_t gm_coriqdvruni[17] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,101,110,117,109,101,114,97,116,101};
const uint8_t gm_cos9sb6a9lb[23] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,114,101,102,114,101,115,104,95,111,117,116,95,112,116,114};
const uint8_t gm_cp32j5neo11[14] __attribute__((aligned(1))) = {103,109,95,111,118,101,114,102,108,111,119,105,110,103};
const uint8_t gm_cp35mgmo7du[10] __attribute__((aligned(1))) = {103,109,95,118,97,114,105,97,110,116};
const uint8_t gm_cpaqp63radj[12] __attribute__((aligned(1))) = {103,109,95,119,114,105,116,101,95,101,114,114};
const uint8_t gm_cpfds3vl5qm[11] __attribute__((aligned(1))) = {105,105,105,105,105,105,105,105,105,105,58};
const uint8_t gm_cprueqv60kg[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_cq65b0igde0[8] __attribute__((aligned(1))) = {0,1,2,3,4,5,6,7};
const uint8_t gm_cqcd73fk01j[17] __attribute__((aligned(1))) = {103,109,95,99,108,95,102,111,114,107,95,117,110,108,111,99,107};
const uint8_t gm_crddmct55sq[8] __attribute__((aligned(1))) = {45,45,101,109,105,116,45,99};
const uint8_t gm_credf759dhv[29] __attribute__((aligned(1))) = {110,117,108,108,32,110,105,108,32,110,111,110,101,32,97,98,115,101,110,116,32,111,112,116,105,111,110,97,108};
const uint8_t gm_crj72mh8evn[13] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,105,110,100,101,120};
const uint8_t gm_crku0dulnqt[11] __attribute__((aligned(1))) = {103,109,95,108,111,97,100,95,112,116,114};
const uint8_t gm_crri3fcfba6[86] __attribute__((aligned(1))) = {103,97,109,109,97,46,108,111,99,107,32,105,115,32,109,105,115,115,105,110,103,44,32,98,117,116,32,45,45,108,111,99,107,101,100,32,119,97,115,32,103,105,118,101,110,59,32,114,117,110,32,96,103,97,109,109,97,32,102,101,116,99,104,96,32,97,110,100,32,99,111,109,109,105,116,32,103,97,109,109,97,46,108,111,99,107};
const uint8_t gm_cs3bdjc9neb[11] __attribute__((aligned(1))) = {103,109,95,102,115,95,119,114,105,116,101};
const uint8_t gm_cs59p9rapuh[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,97,108,108,111,99};
const uint8_t gm_cs5feb7nj6r[3] __attribute__((aligned(1))) = {97,115,109};
const uint8_t gm_cs7mo4s633e[4] __attribute__((aligned(1))) = {105,105,58,105};
const uint8_t gm_cs8it3e9mec[11] __attribute__((aligned(1))) = {103,109,95,110,116,95,98,115,119,97,112};
const uint8_t gm_csd5760s0js[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_csrkjnntvpb[13] __attribute__((aligned(1))) = {103,109,95,114,116,95,114,101,108,101,97,115,101};
const uint8_t gm_csrs2siqj5e[7] __attribute__((aligned(1))) = {103,109,95,115,112,116,114};
const uint8_t gm_csu7k86qqgd[256] __attribute__((aligned(4))) = {152,47,138,66,145,68,55,113,207,251,192,181,165,219,181,233,91,194,86,57,241,17,241,89,164,130,63,146,213,94,28,171,152,170,7,216,1,91,131,18,190,133,49,36,195,125,12,85,116,93,190,114,254,177,222,128,167,6,220,155,116,241,155,193,193,105,155,228,134,71,190,239,198,157,193,15,204,161,12,36,111,44,233,45,170,132,116,74,220,169,176,92,218,136,249,118,82,81,62,152,109,198,49,168,200,39,3,176,199,127,89,191,243,11,224,198,71,145,167,213,81,99,202,6,103,41,41,20,133,10,183,39,56,33,27,46,252,109,44,77,19,13,56,83,84,115,10,101,187,10,106,118,46,201,194,129,133,44,114,146,161,232,191,162,75,102,26,168,112,139,75,194,163,81,108,199,25,232,146,209,36,6,153,214,133,53,14,244,112,160,106,16,22,193,164,25,8,108,55,30,76,119,72,39,181,188,176,52,179,12,28,57,74,170,216,78,79,202,156,91,243,111,46,104,238,130,143,116,111,99,165,120,20,120,200,132,8,2,199,140,250,255,190,144,235,108,80,164,247,163,249,190,242,120,113,198};
const uint8_t gm_csuk5s5ns14[9] __attribute__((aligned(1))) = {103,109,95,110,116,95,112,111,119};
const uint8_t gm_ct6asj8mekt[34] __attribute__((aligned(1))) = {115,116,114,101,97,109,32,100,105,100,32,110,111,116,32,99,111,110,116,97,105,110,32,118,97,108,105,100,32,85,84,70,45,56};
const uint8_t gm_cu04o97732p[7] __attribute__((aligned(1))) = {116,121,112,101,100,101,102};
const uint8_t gm_cuatq5eq33c[7] __attribute__((aligned(1))) = {103,109,95,119,105,100,101};
const uint8_t gm_cubqnpdse2d[4] __attribute__((aligned(1))) = {119,104,101,110};
const uint8_t gm_cv27davra86[15] __attribute__((aligned(1))) = {103,109,95,102,115,95,99,108,111,115,101,95,100,105,114};
const uint8_t gm_cv88avb349r[4] __attribute__((aligned(1))) = {117,49,50,56};
const uint8_t gm_cvri4sm2196[11] __attribute__((aligned(1))) = {103,109,95,98,117,102,95,112,117,115,104};
const uint8_t gm_s014h3o6j2aj2[21] = "\012[[package]]\012name = ";
const uint8_t gm_s01kpv06m7g4n[66] = "with `else e =>`, the condition may fail only on an error (\302\2478.2)";
const uint8_t gm_s021pqnhopt43[5] = ", {}";
const uint8_t gm_s02419ud122hi[8] = "checked";
const uint8_t gm_s026u6q948evn[5] = "None";
const uint8_t gm_s064stgnpegia[23] = " and is returned, but ";
const uint8_t gm_s06m3met1mb9v[3] = "`\012";
const uint8_t gm_s08mr7037nglf[5] = "not ";
const uint8_t gm_s0c2823k4ul3o[17] = "bad archive path";
const uint8_t gm_s0d1hchv6cdbo[11] = "`mode` in ";
const uint8_t gm_s0ekdv2e29auo[58] = "` is not needed: the struct embeds the slice with `using`";
const uint8_t gm_s0iditmthmvpu[21] = "unknown constraint `";
const uint8_t gm_s0j2j9kdc2obh[17] = " has no branch `";
const uint8_t gm_s0k8snlvukl86[66] = "; its elements in the order of the variants are the slice `a[..]`";
const uint8_t gm_s0kvnv9teor3q[4] = "Ctz";
const uint8_t gm_s0m07bui94rjq[8] = "gm_fret";
const uint8_t gm_s0utnufighdg5[6] = "{}:\012\012";
const uint8_t gm_s0vltqrmpakvk[17] = "package checkout";
const uint8_t gm_s1084tnhppkas[9] = "up{}.l{}";
const uint8_t gm_s1757p1g7h4me[42] = "{} must be parenthesized in this position";
const uint8_t gm_s17ni4sgeebq4[14] = "({} + {}[{}])";
const uint8_t gm_s18c1qug5migb[16] = "{{{}, {}, &{}}}";
const uint8_t gm_s1b629p19p3qq[4] = " ::";
const uint8_t gm_s1ctgkvj02ag0[34] = "cannot slice a value of type `{}`";
const uint8_t gm_s1fcd4t8vd2g5[30] = "the {} \"{}\" is declared twice";
const uint8_t gm_s1fgdl7ip6gho[48] = "`{}` is freed again after it was freed (\302\24715.6)";
const uint8_t gm_s1ibrsd5chnot[21] = ", (uintptr_t)fl); }\012";
const uint8_t gm_s1jaan454qth6[19] = "static {} {}({});\012";
const uint8_t gm_s1jr736ro7ss3[4] = ".b)";
const uint8_t gm_s1lkj4ccibj5h[21] = " = gm_safe_mem_view(";
const uint8_t gm_s1ok4m4mie9lk[6] = ".deps";
const uint8_t gm_s1pvh8pfrs3ir[7] = "a name";
const uint8_t gm_s1vi9t33kmlrf[42] = "v{}, read by v{} in b{}, is not set there";
const uint8_t gm_s20qcu4sv6mcn[19] = "-Wl,-z,stack-size=";
const uint8_t gm_s221m8qkvkf71[23] = "` has no declaration `";
const uint8_t gm_s24a8crr10uks[74] = "this value points into {}, which ends before `break` delivers it (\302\24715.6)";
const uint8_t gm_s26crtotu14pn[3] = "_t";
const uint8_t gm_s26emr7fhbmjr[22] = " besides the receiver";
const uint8_t gm_s2aj4fqmgmn1n[67] = "` takes `bool` values; on the lanes of a mask use `&`, `|` and `~`";
const uint8_t gm_s2aj89r6sdims[28] = " = gm_fiber_cont(inst->fw, ";
const uint8_t gm_s2e0u34gjtsqn[11] = "` failed: ";
const uint8_t gm_s2gnpj7k4l22n[2] = "c";
const uint8_t gm_s2haaj13v41fd[25] = "too many values for `{}`";
const uint8_t gm_s2ht50jletjjv[23] = "documentSymbolProvider";
const uint8_t gm_s2iprgandb78l[8] = "pat-err";
const uint8_t gm_s2k1sgfic8339[28] = " != 0) gm_safe_check_out(sp";
const uint8_t gm_s2kc17j0uoe9m[23] = "cannot read CFLAGS: {}";
const uint8_t gm_s2mtoab140jp6[4] = "max";
const uint8_t gm_s2n2lt307s79e[40] = "(..u)` spreads the bits of `u` (\302\2477.11)";
const uint8_t gm_s2q18esn6v4q4[17] = "), NULL, 0, 0);\012";
const uint8_t gm_s2r03t2n892pm[27] = "{}((void *){}, {}, NULL{})";
const uint8_t gm_s310nl8k9dnl2[59] = "`main` cannot be exported: it is the program's entry point";
const uint8_t gm_s31ag3l5et116[14] = " r = GM_ZERO(";
const uint8_t gm_s32428dkdndn7[141] = "an array length computed from a type parameter is not supported in a type; use a slice, or make the length a compile-time parameter (\302\24716.5)";
const uint8_t gm_s33ck0515nnu9[163] = "gm_node {} = {{.eff = {}, .kind = GM_LIT, .clauses = {}, .env = {}.env, .hctx = {}.cx, .with_frame = &F.h, .with_label = {}, .result = {}, .fw = {}, .next = {}}};";
const uint8_t gm_s34o1ojfv2p3d[17] = ", NULL, cx, NULL";
const uint8_t gm_s36ugqba56le0[18] = "repository mirror";
const uint8_t gm_s3bif01ngrukj[3] = "ln";
const uint8_t gm_s3brj349ts8fs[9] = "wildcard";
const uint8_t gm_s3hg5go4uihat[52] = "` is a method of `Instant` or `Duration`: write `x.";
const uint8_t gm_s3hk0qho201np[110] = "a pointer has no address at compile time; `s.index_of_ptr(p)` and `p.align_offset(align)` work there (\302\24717.1)";
const uint8_t gm_s3i94v2v4ifm3[17] = "textDocumentSync";
const uint8_t gm_s3jd29q0jj31m[71] = "#if defined(__clang__) && __has_builtin(__builtin_elementwise_add_sat)";
const uint8_t gm_s3jpgh4kdh4qh[15] = "gm_clz({}, {})";
const uint8_t gm_s3k1sno8a2ipv[70] = "`{}` is already declared in this function; locals may not be shadowed";
const uint8_t gm_s3kfdt7s6c0hi[15] = " > (uintptr_t)";
const uint8_t gm_s3m02f8qohfqg[11] = "`, which `";
const uint8_t gm_s3m3ekib8p27b[8] = " > 15);";
const uint8_t gm_s3o5gaeteeggu[5] = "Make";
const uint8_t gm_s3qkaiilgfm84[8] = "applied";
const uint8_t gm_s3rph20cdvn0u[16] = "\012gm_fprop:\012    ";
const uint8_t gm_s3vfg72f8aupk[20] = "error: cannot read ";
const uint8_t gm_s41h7dv6tes4i[57] = "` is permitted only in the body of a `ctl` clause (\302\24714)";
const uint8_t gm_s42h828lb45uf[19] = "__atomic_fetch_and";
const uint8_t gm_s42leeefoh88f[77] = "`#align` goes directly before a `struct`, `enum` or `union` literal (\302\24720.2)";
const uint8_t gm_s43cq4krigs2b[10] = "RangeIncl";
const uint8_t gm_s45ldp85kgo52[69] = "` needs a `bool`, an optional or a result on its left, but this is `";
const uint8_t gm_s4672be3dhb96[11] = "gm_xa{}_{}";
const uint8_t gm_s495dkaeenato[9] = "table {}";
const uint8_t gm_s4a0fg71fp1qi[43] = "duplicate variant {}: `{}` declares it too";
const uint8_t gm_s4bovq0eevpad[23] = "cannot convert from {}";
const uint8_t gm_s4ceg2s9rcn7a[8] = "swizzle";
const uint8_t gm_s4dgh055v8im1[43] = "expected a continuation `cont(R)`, found `";
const uint8_t gm_s4du6i4h6s7qo[32] = "{} cannot be compared with `is`";
const uint8_t gm_s4dun9lv4h66e[4] = "(&r";
const uint8_t gm_s4i1bqj6ocsn8[42] = "if (!{}) gm_trap_unwrap({}, {} + {}, {});";
const uint8_t gm_s4j1eg5g5a64h[5] = "rev=";
const uint8_t gm_s4nhl7vcks0p4[7] = "memcmp";
const uint8_t gm_s4odmq2thgja3[39] = "(); } return (gm_sptr){(uintptr_t)gm_g";
const uint8_t gm_s4qg9pu9r16jq[7] = "(void)";
const uint8_t gm_s4t1alq7juu7a[67] = "`--profile={}` needs a package, but no gamma.toml was found for {}";
const uint8_t gm_s4v8j7s5sr5c1[66] = ") is not in the cache, and --offline was given; run `gamma fetch`";
const uint8_t gm_s504h3n407ncq[15] = "(const void *)";
const uint8_t gm_s53ccf6bilp0b[4] = "i16";
const uint8_t gm_s5a2m41g390kg[54] = "size_t argn{}; const void *argp{} = gm_args(&argn{});";
const uint8_t gm_s5c1hnl87iu5m[9] = "->text[k";
const uint8_t gm_s5c2dq7jchqnm[9] = "check_fn";
const uint8_t gm_s5ejk09ngvect[3] = "CC";
const uint8_t gm_s5fr2d95c9bu3[4] = "lir";
const uint8_t gm_s5gn6cmh4thug[38] = "` is too large: an object is at most ";
const uint8_t gm_s5hiiva1kjs0f[27] = " && offsetof({}, {}) == {}";
const uint8_t gm_s5iamgb8je65k[69] = "if (sn{} != 0) gm_safe_check_out(sp{}, gm_safe_bytes(sn{}, {}), {});";
const uint8_t gm_s5j2jdmako4im[37] = "`is` is not defined for `{}` (\302\2477.6)";
const uint8_t gm_s5k0s6vffccsf[9] = "goto {};";
const uint8_t gm_s5lrfo6g7933d[50] = "comparison operators cannot be chained; use `and`";
const uint8_t gm_s5m5egkp3rutu[118] = "this performs `{}` inside a `with` that handles `{}`, which might be the same effect for some type arguments (\302\24716.6)";
const uint8_t gm_s5oqt1mft8410[53] = "static uint8_t {}[{}] __attribute__((aligned({})));\012";
const uint8_t gm_s5pgobtluqp1f[29] = "the URL `{}` starts with `-`";
const uint8_t gm_s5qoh8o6sn63e[24] = " = gm_resume(inst->fw, ";
const uint8_t gm_s5u1jd4mc0941[32] = "struct __attribute__((packed)) ";
const uint8_t gm_s5ujsjbtr77bt[14] = "    Fetching ";
const uint8_t gm_s5v9d9i0gsl8c[8] = "{}/{}{}";
const uint8_t gm_s5v9muv1jh89m[75] = "a handler is declared for `^{}`: install it from a variable with `with &x`";
const uint8_t gm_s65aicqb626jk[54] = "        case {}: return GM_RUN_MAIN(gm_entry{}, cx);\012";
const uint8_t gm_s65ir5du2gd8b[9] = "{}.p{}.o";
const uint8_t gm_s6dtn4tje3j7q[9] = "loop @{}";
const uint8_t gm_s6edba3m7mc9a[6] = "Right";
const uint8_t gm_s6edv34i5303h[15] = "; uintptr_t tl";
const uint8_t gm_s6fmmm148r6o3[12] = "command_run";
const uint8_t gm_s6juej7e0fhbb[8] = "mingw32";
const uint8_t gm_s6m48vdr7h6mr[77] = "invalid {} name `{}`: use letters, digits and `_`, not starting with a digit";
const uint8_t gm_s6mimndcv0cge[4] = "`; ";
const uint8_t gm_s6o30d8d984s9[8] = ", alt: ";
const uint8_t gm_s6qop16borqmo[16] = "{}({}, {}, {});";
const uint8_t gm_s6rbdi4l8b3ii[18] = "const uint8_t *ev";
const uint8_t gm_s6tc15kuvnm0c[26] = "attributes on expressions";
const uint8_t gm_s728r94nhd6fa[14] = ", gm_cap_gm_g";
const uint8_t gm_s73vhpsrl3o41[31] = "cannot slice a value of type `";
const uint8_t gm_s75rmejnjuk6f[24] = "needless-embedded-field";
const uint8_t gm_s78hhb68gttgj[62] = "` is a generic type: construct it applied to its arguments, `";
const uint8_t gm_s78lhtg84qh95[9] = "named = ";
const uint8_t gm_s7bpkc0l992tl[17] = "<core>/target.gm";
const uint8_t gm_s7c48l6el9tbd[12] = "), (double)";
const uint8_t gm_s7c8ep4trp7bk[7] = "` of `";
const uint8_t gm_s7dkth8ij4dnh[19] = "parse_pattern_atom";
const uint8_t gm_s7ekc2mcasshc[10] = ", column ";
const uint8_t gm_s7gn3e1ig1avf[9] = " {} a{};";
const uint8_t gm_s7hc5dru68qbt[15] = "->frame = &F; ";
const uint8_t gm_s7j04h96r4716[18] = "pat-range {} {}{}";
const uint8_t gm_s7j2u3ofu66j8[5] = "kind";
const uint8_t gm_s7jrfced6k76b[32] = "write the type as an annotation";
const uint8_t gm_s7kt2bei71pgo[4] = "Ord";
const uint8_t gm_s7l9fi1pqlcp5[4] = "fmt";
const uint8_t gm_s7mc3uqhc5a41[14] = "registrations";
const uint8_t gm_s7mie2m30h1s9[28] = "` is not an operator; use `";
const uint8_t gm_s7n79dja87bqg[28] = "(unsigned __int128)({})({})";
const uint8_t gm_s7nelggmsos42[27] = "compiler/interp/vm_slow.gm";
const uint8_t gm_s7ntlu0vonte9[12] = "tuple-field";
const uint8_t gm_s7o77br0n6i77[8] = "  at {}";
const uint8_t gm_s7o8vapurd6a7[12] = "    return ";
const uint8_t gm_s7s5thcg1q6e2[26] = "(uint8_t)__builtin_isnan(";
const uint8_t gm_s7ulscihp75vl[73] = "cannot rename `{}`: it is declared in a dependency, outside this package";
const uint8_t gm_s8075t766i1f0[50] = "this handler has no clause for the operation `{}`";
const uint8_t gm_s816ceel7tvfh[18] = "`-o` needs a path";
const uint8_t gm_s898uefj5c9k6[28] = "the archive of dependency `";
const uint8_t gm_s8a33u6s5sjkv[20] = "static int gm_entry";
const uint8_t gm_s8bhtqu29n7b4[39] = " given (in an instantiation used here)";
const uint8_t gm_s8c4bejqsu1da[48] = "` must be a relative path inside the repository";
const uint8_t gm_s8cfqegc6giqu[53] = "gm_fret:\012    return {};\012gm_fprop:\012    return {};\012}}\012";
const uint8_t gm_s8do3iqjvck3j[45] = "`{}` needs exactly {} elements, but {} given";
const uint8_t gm_s8gf7bnv27fi9[7] = "{}: {}";
const uint8_t gm_s8lkplgn6m7u9[8] = "gm_buf ";
const uint8_t gm_s8pfpkocrh9h6[4] = "w{}";
const uint8_t gm_s8pjuqfuormq3[51] = "the core library does not declare `SourceLocation`";
const uint8_t gm_s8rh9gnquvhpc[94] = "`/*` does not start a comment; Gamma's comments start with `//` and end with the line (\302\2472.2)";
const uint8_t gm_s8s03uo3h8dsp[9] = "{} {}{};";
const uint8_t gm_s8uvhki57nqp6[30] = "the server is not initialized";
const uint8_t gm_s91c3em0lmpov[37] = "`gamma lint --rules` lists the rules";
const uint8_t gm_s97bho1civrt3[16] = "intrinsic `@{}`";
const uint8_t gm_s985n04e0mov8[16] = "->inst = inst; ";
const uint8_t gm_s989kd388iles[5] = ")]);";
const uint8_t gm_s993c5b6eq922[54] = "this `match` never completes: each of its arms leaves";
const uint8_t gm_s99ll9oc7rh5u[15] = "` called with ";
const uint8_t gm_s9ap8gk0oj12e[73] = "the clause for `{}` takes {} parameters (the first is the handler value)";
const uint8_t gm_s9b81q4kouna6[11] = " < 0 || ((";
const uint8_t gm_s9cg9729snds3[14] = "` takes two `";
const uint8_t gm_s9flr68o71d88[9] = "TermSize";
const uint8_t gm_s9hqndl9se5nc[31] = "empty identifier segment in {}";
const uint8_t gm_s9j0jokaa6cqi[113] = "` is a constant, but a bare name in a pattern always binds a new name; compare with a guard instead (`x if x is ";
const uint8_t gm_s9jtoomo5qca0[14] = "gm_safe_leave";
const uint8_t gm_s9k17qebmh5k3[9] = "\017\037\204\000\000\000\000\000";
const uint8_t gm_s9pknf9g05okt[3] = "--";
const uint8_t gm_s9qh8a4q89apd[18] = "gm_safe_mem_view(";
const uint8_t gm_s9s0gbnmtpvjl[4] = "<<|";
const uint8_t gm_s9scq8a60n125[74] = "`.to(F)` converts numeric lanes to `f32` or `f64` lanes, not `{}` to `{}`";
const uint8_t gm_s9uc7or8diipg[35] = "`@prefetch` takes a pointer, not `";
const uint8_t gm_s9um3j04r7jaj[7] = "</ul>\012";
const uint8_t gm_sa0amdcmvej1l[14] = "foreign block";
const uint8_t gm_sa1d17thk38ms[10] = "vp{}[j{}]";
const uint8_t gm_sa64nb2j51s60[19] = "cannot list {}: {}";
const uint8_t gm_sa91t1vl6p044[34] = "`_` can only be assigned with `=`";
const uint8_t gm_sa954a25u62up[46] = "fmt: buffer too small for the formatted float";
const uint8_t gm_sa97217q83ake[31] = "{}{}, {}.b, {}.c, {}, {}, {});";
const uint8_t gm_sab0u2o0ip808[40] = "` first, so it is called by its name: `";
const uint8_t gm_sabhgcltm0thi[8] = "; i++) ";
const uint8_t gm_sacs352aeakr8[18] = "a dead allocation";
const uint8_t gm_sacu50km66bn7[4] = ": {";
const uint8_t gm_saean4ms0g52k[8] = "size_of";
const uint8_t gm_sagtv6bs2sviu[111] = "a handler of `{}` that applies to `{}` is already declared; a type may match only one declaration of an effect";
const uint8_t gm_saj4ijvbmtohg[9] = "<stdin>:";
const uint8_t gm_sajfarek3i4jp[44] = "`dependencies` in gamma.toml is not a table";
const uint8_t gm_sal83f6sn6m3n[78] = "this `break` gives a `with` a `{}`, but the `with` has the type `{}` (\302\24712.7)";
const uint8_t gm_sam9fkukm3juk[13] = "gm_nt_mul128";
const uint8_t gm_saoefkitveng3[29] = "if ({}({} + {}, {})) {} = 1;";
const uint8_t gm_sarg6gasjucg2[36] = "a bounds check of an index of type ";
const uint8_t gm_sas0hkqll4io0[10] = "[profile.";
const uint8_t gm_sat7ifv94mb2p[40] = "dependency cycle between declarations: ";
const uint8_t gm_saun3upgtbqfk[12] = "d:{} for {}";
const uint8_t gm_sb1h6t2fu2p5k[163] = "`, which a generic function does not know; a `#soa` of a type parameter has whole elements (`a[i]`), `len`, slicing, `copy_from`, `make_fill` and `free` (\302\2475.6.4)";
const uint8_t gm_sb1skofqksjcc[16] = "    return {};\012";
const uint8_t gm_sb2nno7n67rvd[4] = "u64";
const uint8_t gm_sb54ui2amic32[2] = "\"";
const uint8_t gm_sb6j3egm9oljk[5] = "argn";
const uint8_t gm_sb7e7uf3pvdko[26] = "compiler/lsp/workspace.gm";
const uint8_t gm_sb8bm71lgsqi0[6] = "gm_lt";
const uint8_t gm_sb8cbp8k8r9vo[11] = "GM_FFI_ALL";
const uint8_t gm_sb9ccvcdlp6nm[25] = "compiler/native/lower.gm";
const uint8_t gm_sbabl2k3pvk5p[11] = "effect {}\012";
const uint8_t gm_sbb9s6r01b7r1[10] = "write `\077`";
const uint8_t gm_sbbk3og5c53a0[8] = "resume ";
const uint8_t gm_sbeoq5iu4cto8[11] = "named = {}";
const uint8_t gm_sbfpg6hac36v9[19] = "`{}` is not a type";
const uint8_t gm_sbj6flp3i82cp[32] = "rename it, for example to `{}_`";
const uint8_t gm_sbkdsdb6p9kk7[4] = "'s ";
const uint8_t gm_sbpq7bsks48nf[21] = "`, which cannot fail";
const uint8_t gm_sbqq5iijjahf9[5] = "Auto";
const uint8_t gm_sbtu2jjvr1amb[23] = "struct {} {} = {{{}}};";
const uint8_t gm_sbvet41ukod2k[16] = "` mentions the ";
const uint8_t gm_sbvsnnbg6vc88[23] = "     Created package `";
const uint8_t gm_sbvutvpa8pe3d[3] = "()";
const uint8_t gm_sc6tt6m4t2a3b[32] = "native: a function is too large";
const uint8_t gm_sc8o4oaph9gbr[2] = ",";
const uint8_t gm_sc96am1bplmoh[80] = "((__int128)({}) >= {} && ((__int128)({}) < 0 || (unsigned __int128)({}) <= {}))";
const uint8_t gm_sc9u21orrlttr[7] = "--deny";
const uint8_t gm_scd8m51mtmjv9[19] = "identical-branches";
const uint8_t gm_scfl995gsjrop[58] = "the fields of a `#bits` struct have no address (\302\2475.10.5)";
const uint8_t gm_sck9nihohhsb7[15] = "{}.{}.tmp-{}.o";
const uint8_t gm_scmob1k27904r[25] = "to begin the struct body";
const uint8_t gm_scnb9tl13g4lt[8] = "Module ";
const uint8_t gm_scr08b2q68vji[8] = "lc_inst";
const uint8_t gm_sd09d4op5bh3f[94] = "gm_sptr np{} = {}; uintptr_t nn{} = {}; if (nn{} != 0) (void)gm_safe_check_r(np{}, nn{}, {});";
const uint8_t gm_sd1ldutuv1qfu[12] = "size_t argn";
const uint8_t gm_sd2govamr7pc4[76] = "unexpected character `\\`; a line of a raw string starts with `\\\\` (\302\2472.5.4)";
const uint8_t gm_sd3gk7vifsfgq[12] = "escape_stmt";
const uint8_t gm_sd54gq3ia7sgl[41] = "no handler for `{}` is declared for `{}`";
const uint8_t gm_sd5imeip8klsb[40] = "`.{}` needs {}, and `{}` has `{}` lanes";
const uint8_t gm_sd5vi98jbevdj[66] = " a; memset(&a, 0, sizeof a);\012    gm_safe_val_store_ptr(a.b, a.c, ";
const uint8_t gm_sd70ob31745fn[4] = "-{}";
const uint8_t gm_sd7ar5jm4rru0[48] = "this pattern is for `{}`, but the value is `{}`";
const uint8_t gm_sdaa8126ol6i3[25] = "    gm_with_clause(&{});";
const uint8_t gm_sdahvc1997d01[14] = "GAMMA_C_UNITS";
const uint8_t gm_sdbvaa960ee0f[5] = " -> ";
const uint8_t gm_sdd9sds4mgn8p[6] = "fence";
const uint8_t gm_sdgqla1nhnp8n[34] = "out of memory allocating {} bytes";
const uint8_t gm_sdh1dnevn1j10[8] = "LaneAbs";
const uint8_t gm_sdide75tsakl8[66] = "`.{}(T)` converts the lanes of `{}` to integer lanes, not to `{}`";
const uint8_t gm_sdle4vcf3dhti[3] = "rp";
const uint8_t gm_sdo8qcbf74mp0[7] = " given";
const uint8_t gm_sdo9t6m49dsco[5] = ") { ";
const uint8_t gm_sdrg69bmlm0tm[30] = "this constant at compile time";
const uint8_t gm_sds03accef1j8[6] = "IsNan";
const uint8_t gm_sdskn4nn8f7q0[5] = "{} \077";
const uint8_t gm_sdtlgdl6ed52a[14] = "proc_read_out";
const uint8_t gm_sdupocj1qjnur[7] = ")) >> ";
const uint8_t gm_se1krm9tn2oaa[3] = ") ";
const uint8_t gm_se3b4jalim8at[6] = " tag;";
const uint8_t gm_seb1p7qlbq9p0[39] = "gm_mix_float(h, (double)GM_LD({}, {}))";
const uint8_t gm_sedri0b8br265[47] = "control characters must be escaped in a string";
const uint8_t gm_seglpsc899j08[11] = "the type `";
const uint8_t gm_seh91qmsr2tfr[8] = "Mul({})";
const uint8_t gm_sejinh96g1530[26] = "compiler/lsp/transport.gm";
const uint8_t gm_sejjhtlr11ojd[60] = "a shift amount must have an unsigned integer type, not `{}`";
const uint8_t gm_sekdm5lqg7176[43] = ": source file is not valid UTF-8 (at byte ";
const uint8_t gm_sel0tu7gvv1na[4] = "LL)";
const uint8_t gm_sel1fj24qk32p[15] = "    return h;\012";
const uint8_t gm_seno3sej6pod2[34] = "an output needs a `^T` pointer to";
const uint8_t gm_seo2gq6ouvlf6[59] = "`add` needs `--path <dir>`, `--git <url>` or `--url <url>`";
const uint8_t gm_seplj9699cert[10] = "not found";
const uint8_t gm_seq2fgefb2ppo[29] = ") is not set at the end of b";
const uint8_t gm_setcl7798ov89[4] = "Opt";
const uint8_t gm_setnqjs5cth99[45] = "expected an integer literal or constant here";
const uint8_t gm_setofg57no9qt[34] = "element {} of `{}` is given twice";
const uint8_t gm_sevf8q26aov70[6] = "  at ";
const uint8_t gm_sevm6b5otfta5[21] = "duplicate field `{}`";
const uint8_t gm_sf1qb0mllbs1p[34] = "the template has {}, but {} given";
const uint8_t gm_sf1v2j94ne72t[16] = "the operation `";
const uint8_t gm_sf2q41s2qvtbf[8] = "Swizzle";
const uint8_t gm_sf2sbdem0iotj[5] = "&loc";
const uint8_t gm_sf4pu10dkcjd3[8] = "{} | {}";
const uint8_t gm_sf9hl2ppv6mim[8] = "--quiet";
const uint8_t gm_sfag3nu74qn7r[31] = "`dependencies` must be a table";
const uint8_t gm_sfm6l8cjfpngl[16] = "mutable-globals";
const uint8_t gm_sfmna3qgfshki[9] = " = load ";
const uint8_t gm_sfne4e7hfo6ag[51] = "; `v[..]` is a slice of its elements, which has `.";
const uint8_t gm_sfq3o7cad07rv[14] = "gm_mix64(h, (";
const uint8_t gm_sfqmvjqk1sdmt[6] = "cont(";
const uint8_t gm_sfqr2pc72qt8e[23] = "was ended by signal {}";
const uint8_t gm_sft2smqlktfvo[19] = "(uint8_t)({} != 0)";
const uint8_t gm_sg0d2oq6ikvj8[28] = "GM_LD(uintptr_t, {}.b + {})";
const uint8_t gm_sg1h22ve4uqmq[4] = "dot";
const uint8_t gm_sg7868mp42ecp[29] = "`--search` takes no sections";
const uint8_t gm_sg85284eckce2[25] = "memmove(gm_out, {}, {});";
const uint8_t gm_sgc0gatbmtea3[13] = "check_source";
const uint8_t gm_sgehvnothf8ha[14] = "gm_nt_check_w";
const uint8_t gm_sgei68hmngev0[6] = "}; }\012";
const uint8_t gm_sgemqs85b1iol[9] = "pow_wrap";
const uint8_t gm_sghbvso9tgr95[12] = "(uint8_t)((";
const uint8_t gm_sgjci31f2rs96[49] = "the core library's range types are not available";
const uint8_t gm_sgk14ir7dv1gf[6] = ":exit";
const uint8_t gm_sgmqtrfjl8vp3[52] = "`{}` is an effect set, not a single effect (\302\24716.6)";
const uint8_t gm_sgnvdmoebn4i7[16] = "calls of fields";
const uint8_t gm_sgpr1l6rnrmel[20] = "trailing characters";
const uint8_t gm_sgsm5p4jqmf3k[43] = "    gm_flush();\012    return (uint8_t)GM_LD(";
const uint8_t gm_sh540objcvln0[25] = ": c-sources of package `";
const uint8_t gm_sh630b08j7vfk[84] = "this performs the effect `{}`, which the function does not declare (add `needs {}`)";
const uint8_t gm_sh74p5jjd1e00[4] = "0{}";
const uint8_t gm_sh9j083o80vrk[8] = "%{:02X}";
const uint8_t gm_shbtdicfd8lcc[12] = "cannot run ";
const uint8_t gm_shduoffa5u7ug[4] = "if ";
const uint8_t gm_shem79vgdue54[5] = ")(((";
const uint8_t gm_shi7nidbc64qf[4] = " *)";
const uint8_t gm_shi8tp63iofo0[32] = "native: not a relocation of ELF";
const uint8_t gm_shmsiqao0jnvn[42] = "dependency `{}`: {} has no directory `{}`";
const uint8_t gm_sho8l3vae133f[8] = ":cancel";
const uint8_t gm_shqja2jbdo2o0[58] = "a handler parameter needs a type: `T: type` or `N: usize`";
const uint8_t gm_shr4oir69c7p9[28] = "compiler/native/emit_x64.gm";
const uint8_t gm_sht1158338t3d[11] = "(gm_spec){";
const uint8_t gm_shv3ttlq9l359[15] = "static inline ";
const uint8_t gm_si02j04acod04[19] = "gm_nt_flight_clear";
const uint8_t gm_si1j2hanh22ll[16] = "activeSignature";
const uint8_t gm_si62ejtp0vbct[3] = "<<";
const uint8_t gm_si7fe9i76cdgb[13] = "struct gm_dv";
const uint8_t gm_si7q8ca92ce9b[41] = "internal error: `cancel` without a frame";
const uint8_t gm_si82ti7ep94be[11] = "/bin/clang";
const uint8_t gm_siapf4ssb1jv4[5] = "zero";
const uint8_t gm_sidk0bupbfuvu[11] = "if ({}) {{";
const uint8_t gm_siho9h2ssfvv9[62] = "the continuation may be left unconsumed on this path (\302\24714.2)";
const uint8_t gm_silkhtktn0gk0[16] = "GM_FFI_SIZE({})";
const uint8_t gm_sio5n0k35hfb4[65] = "wildcard req ({}) must be the only comparator in the version req";
const uint8_t gm_sivh46n0690a4[4] = "new";
const uint8_t gm_sj2a9rjbqmk4h[8] = "cannot ";
const uint8_t gm_sj3fn9etjoihf[116] = "a second-class value (a function literal or handler) may only be bound with `::`, not stored in a variable (\302\24711.6)";
const uint8_t gm_sj590i96vb5mc[78] = "` is not known at compile time: it is computed when the program runs (\302\24717.2)";
const uint8_t gm_sj5ke3qalt8me[9] = "did_open";
const uint8_t gm_sj696i9uo1a9s[14] = "call indirect";
const uint8_t gm_sja47toue436q[17] = "type function {}";
const uint8_t gm_sjbhp9l7seful[7] = "FsSeek";
const uint8_t gm_sjijer52q1op6[7] = "let {}";
const uint8_t gm_sjka3s70jagi5[37] = "gm_ctl_perform({}->fw, {}, &{}, {});";
const uint8_t gm_sjl5suq6gkeii[7] = "fnptr|";
const uint8_t gm_sjmccqdb90fnl[3] = "u8";
const uint8_t gm_sjmngec2on365[5] = "SysV";
const uint8_t gm_sjndugdkuh68b[58] = "the type `{}` is too large: an object is at most {} bytes";
const uint8_t gm_sjnkguo0atpm5[3] = "`)";
const uint8_t gm_sjp4ps1gkcjl1[8] = ") - 1))";
const uint8_t gm_sjq55q61p743j[3] = "0.";
const uint8_t gm_sjqjrfqdmp9ao[7] = "ident ";
const uint8_t gm_sjvtpaes95ji4[27] = "(({})GM_PTR_UNTAG({}))({})";
const uint8_t gm_sk09uplg1v4qc[16] = "gm_alloc_check(";
const uint8_t gm_sk2jb5rv3689k[34] = "cannot find the module directory ";
const uint8_t gm_sk5io2prd3lum[48] = "gm_safe_atomic_cas_ptr({}, &{}, {}, {}, {}, {})";
const uint8_t gm_sk8kb6i47rud8[44] = "size_t argn; gm_sptr argp = gm_args(&argn);";
const uint8_t gm_sk9lr5soqpgtv[78] = "    GM_ST(uint32_t, loc.b + {}, line);\012    GM_ST(uint32_t, loc.b + {}, col);\012";
const uint8_t gm_skagf3vj30re5[17] = "uint8_t p{}[{}];";
const uint8_t gm_skau91fmi0eei[42] = "` is not a git dependency of this package";
const uint8_t gm_skcnjc7ag36dm[28] = " too, with `foreign = true`";
const uint8_t gm_skets70bmo3ur[176] = "    for (uintptr_t i = 0; i < na && i < nb; i++) {{ if (!{}(gm_sview_at(va, i * {}), gm_sview_at(vb, i * {}))) return {}(gm_sview_at(va, i * {}), gm_sview_at(vb, i * {})); }}\012";
const uint8_t gm_skf4n3tc7nif9[5] = "</a>";
const uint8_t gm_skgir5knhpsin[9] = "{} {} {}";
const uint8_t gm_skhs0ffupj1to[30] = " & (((unsigned __int128)1 << ";
const uint8_t gm_skiffh4urhl7e[14] = "duplicate key";
const uint8_t gm_skissj10nclhr[6] = "param";
const uint8_t gm_skksgqim0hrum[27] = "compiler/driver/machine.gm";
const uint8_t gm_sklc2sp6q671p[5] = "su{}";
const uint8_t gm_skm1g73974f87[4] = "-|=";
const uint8_t gm_skn9hk67h347k[8] = "))) = {";
const uint8_t gm_sknpneumdgqfs[38] = "field `{}` is supplied by two spreads";
const uint8_t gm_skp2amifebhq6[41] = "`debug-info` in {} must be true or false";
const uint8_t gm_skpgi6v1lj8m9[19] = "[] __asm__(GM_SYM(";
const uint8_t gm_skti0sb80pmgp[12] = "clock_sleep";
const uint8_t gm_sktk629v7lnuq[5] = "Fast";
const uint8_t gm_sktnfpvsdatf3[22] = "textDocument/didClose";
const uint8_t gm_skvak5nkmd757[5] = "keep";
const uint8_t gm_skvko85ql2e6c[62] = "` at an earlier use (\302\2476.1); annotate it, e.g. `n: usize = 0`";
const uint8_t gm_skvqiv7no78c2[9] = "returned";
const uint8_t gm_sl7pe4skltkbu[9] = ", .fw = ";
const uint8_t gm_sl802incsej58[19] = "for this operation";
const uint8_t gm_sl85di9lce6ej[128] = ": not every `{}` is a valid `{}`, since a field has a type with invalid bit patterns; build it with `{}(field: \342\200\246)` (\302\2475.10.5)";
const uint8_t gm_sl8f239872ea5[12] = "a type name";
const uint8_t gm_sl92v4ta4dspe[14] = "up{} label {}";
const uint8_t gm_sl9bj93djc5da[38] = "a `{:` placeholder has no closing `}`";
const uint8_t gm_sl9h8e795pkr4[29] = "` is private to the module `";
const uint8_t gm_sl9lfbtpkvut4[40] = "gm_safe_atomic_swap_ptr({}, {}, {}, {})";
const uint8_t gm_slgrfk23llffe[13] = "addr-of-temp";
const uint8_t gm_slhpgan94a7og[28] = "%{} = slice {} {}..{}{} *{}";
const uint8_t gm_sli8l97jsr7f0[7] = " *)&a[";
const uint8_t gm_sljtp3bnskrj2[10] = "uninit:{}";
const uint8_t gm_sllaecjankikg[63] = "the literal is too large for `{}` (it would round to infinity)";
const uint8_t gm_slmeqnp27emg7[9] = "gm_node ";
const uint8_t gm_slogre7vmagad[35] = "` is missing from the core library";
const uint8_t gm_slprvoonnu2j2[5] = " {}\012";
const uint8_t gm_slqgr0k308e4c[30] = "unsupported lockfile version ";
const uint8_t gm_slv0rdrsocvrt[111] = "a test returns no value, so `try` cannot propagate from it; write `ok(x)` to fail the test on an error (\302\2473.8)";
const uint8_t gm_slvl53mfmnd0p[43] = "gamma: the specification has no section \302\247";
const uint8_t gm_sm0gqinn3n1e9[15] = "value-param {}";
const uint8_t gm_sm294gmh9789j[39] = "the URL `{}` contains the character {}";
const uint8_t gm_sm8koj69v1cfv[5] = " = a";
const uint8_t gm_sm9i8cvoma5i7[8] = "success";
const uint8_t gm_sm9ij4qld7msj[25] = "(GM_LD(void *, {}) != 0)";
const uint8_t gm_smg3p90in08sb[10] = "_optional";
const uint8_t gm_smgioupbmjajr[14] = "FsSetModified";
const uint8_t gm_smgk1lc42at8s[7] = "break;";
const uint8_t gm_smidq0067e6d6[7] = "{}.ptr";
const uint8_t gm_smikni2v4ab3d[4] = "app";
const uint8_t gm_smjmbu09uoast[7] = "obj-{}";
const uint8_t gm_smk9p6gbbjn5j[9] = " warning";
const uint8_t gm_smms0tkjusago[24] = "gm_sptr ev; size_t evn;";
const uint8_t gm_smn3oh253jlna[10] = "elem = {}";
const uint8_t gm_smovtms5ssgir[88] = "a continuation can be consumed only by a clause of the `with` that produced it (\302\24714.2)";
const uint8_t gm_smpg2ulm74cim[9] = "));\012    ";
const uint8_t gm_smt0v9p72f507[42] = " is not a WebAssembly module I can read: ";
const uint8_t gm_sn1sp4f9hibg6[10] = "a pattern";
const uint8_t gm_sn2reiijc21en[43] = "gm_safe_val_store_ptr({}, {}, {}, {}, {});";
const uint8_t gm_sn6kdlfrvokdu[7] = "{}.env";
const uint8_t gm_sn9h18hshc2p3[60] = "this condition always succeeds; use a plain binding instead";
const uint8_t gm_snbihmvq8hfip[29] = ")(((unsigned __int128)GM_LD(";
const uint8_t gm_snch62us408pn[22] = "several are available";
const uint8_t gm_sne1lgqg4j81f[27] = "`{}` is a foreign function";
const uint8_t gm_snie66eoi110n[22] = "` (\302\24720.3 lists them)";
const uint8_t gm_sniol5ip67k9b[15] = "the address of";
const uint8_t gm_snj8kbefit27t[14] = "cached builds";
const uint8_t gm_snoai0j6d9u36[7] = "target";
const uint8_t gm_snomh93h7tumv[14] = "dependencies.";
const uint8_t gm_snsjku84kassi[17] = "specialize_calls";
const uint8_t gm_snv0i92n56sv0[11] = "parse_with";
const uint8_t gm_so2ndad9jadqb[68] = "this arm can never be chosen: no value matches its pattern (\302\2475.17)";
const uint8_t gm_so31m6feg820p[4] = "f{}";
const uint8_t gm_so514oj5nbhcu[2] = "\012";
const uint8_t gm_so71vi5k36o6d[22] = "gm_safe_val_store_sb(";
const uint8_t gm_so9fl7jecsmrb[27] = ") gm_trap_shift((uint64_t)";
const uint8_t gm_sobma8mhfoeul[6] = "[] = ";
const uint8_t gm_sog1crmvcid87[59] = "    switch (which) {{\012{}        default: return 2;\012    }}\012";
const uint8_t gm_sogev0d3re2th[11] = "call fn {}";
const uint8_t gm_soh8b8t1v3pmj[56] = "this conversion gives the literal's variable the type `";
const uint8_t gm_soibsbms7vaeh[27] = ", before its start (\302\2477.9)";
const uint8_t gm_soim4k70n6bc7[3] = "ok";
const uint8_t gm_sojpbm4f7rq5f[29] = "__atomic_compare_exchange_n(";
const uint8_t gm_sombnbe01pd71[10] = "enum body";
const uint8_t gm_son8q7pl3pv8g[72] = "` contains itself by value and would be infinitely large; use a pointer";
const uint8_t gm_sonl5k4jilrbc[13] = "SpawnOptions";
const uint8_t gm_sono5n5lrjd7h[10] = "gm_node *";
const uint8_t gm_sonrpqr05q208[14] = "{} {{ {} }};\012";
const uint8_t gm_sos62dipmhb8k[6] = "-xzmf";
const uint8_t gm_sossjrdikhejf[22] = "this operator on `{}`";
const uint8_t gm_southrlg4k72m[6] = " and ";
const uint8_t gm_sp20qfi70dn0k[33] = "` is bound twice in this pattern";
const uint8_t gm_sp6ona76fn0di[13] = "range bounds";
const uint8_t gm_sp7cdd0n91vli[8] = "` and `";
const uint8_t gm_sp96cl9g832qe[3] = "LL";
const uint8_t gm_spf9vt6jl27r3[102] = "`and` on an optional or a result chains another of its kind or a plain value, not a `bool`; this is `";
const uint8_t gm_spg4ktuno2hf7[51] = "snake_case, SCREAMING_SNAKE_CASE or UpperCamelCase";
const uint8_t gm_spi406027g4jo[19] = "kind = GM_K_OPAQUE";
const uint8_t gm_spjaqm9fsqshq[67] = "this frees the storage of {}, which no allocator provided (\302\24715.6)";
const uint8_t gm_spm59q6pp4dtc[6] = "gm_fe";
const uint8_t gm_spmhk8jcpdrb0[41] = "cannot run `curl` (is it installed\077): {}";
const uint8_t gm_spp0f644is6jb[12] = "tag_size = ";
const uint8_t gm_sprj2pveuq1p8[13] = " bytes, not ";
const uint8_t gm_spsa2s2u3gd3f[5] = "sv{}";
const uint8_t gm_sptnm8c6c52dr[7] = "global";
const uint8_t gm_sq8qkmb2jr755[7] = "mips64";
const uint8_t gm_sqa5gdfklkjii[39] = "a float literal cannot have the type `";
const uint8_t gm_sqadouunp729f[67] = "a clause of a `fn` operation can only produce a value; it cannot `";
const uint8_t gm_sqb33oobvt73q[11] = "this `try`";
const uint8_t gm_sqdv9jbtf4ujj[46] = "{} {} = ({})-__builtin_convertvector({}, {});";
const uint8_t gm_sqf3cuedcn484[21] = "gm_node *{} = {}.cx;";
const uint8_t gm_sqk4661sbnjsv[66] = "uint64_t gm_bc{} = gm_safe_stack_push(&gm_bf{}, {}.data, {}.len);";
const uint8_t gm_sqmomruhb75c5[8] = "passing";
const uint8_t gm_sqnjfco90a96l[7] = "gm_nt_";
const uint8_t gm_sqtouugmg03b1[5] = " */\012";
const uint8_t gm_sr249jcbafdbm[8] = "builtin";
const uint8_t gm_sr4utq83odb88[8] = "path = ";
const uint8_t gm_sr8m5cvuum3fb[5] = ".cx;";
const uint8_t gm_sr9lljg4m84am[10] = "GAMMA_STD";
const uint8_t gm_srbaplcuib5iq[89] = "gamma: `--package` needs the input to be in a package (a directory with a `gamma.toml`)\012";
const uint8_t gm_srjnkb77s24ld[7] = "fb->fn";
const uint8_t gm_srlt17ne6o897[46] = "{} is not a WebAssembly module I can read: {}";
const uint8_t gm_srnn7edb2gm48[42] = "another function is already exported as `";
const uint8_t gm_sromjese8e416[14] = "unwrap-result";
const uint8_t gm_srorgjlg51brd[26] = "compiler/check/generic.gm";
const uint8_t gm_srri8c6al1v1g[5] = "with";
const uint8_t gm_srsa6dr3d9ut4[41] = "`{}` does not apply to the lanes of `{}`";
const uint8_t gm_srubab51u4fmk[34] = "`@{}` takes one pointer: `@{}(p)`";
const uint8_t gm_srucsf9466hv7[5] = "eval";
const uint8_t gm_srvjd672a5cf5[12] = "lir_compile";
const uint8_t gm_ss0655is3cth3[53] = "gm_fiber *{} = gm_fiber_new(&{}, {}, {}, {}, 0, {});";
const uint8_t gm_ss0dcgv0pfjfo[99] = "`and` cannot chain an optional with a result; convert it first: `r or null` (\302\24710.4); this is `{}`";
const uint8_t gm_ss0fg79bi9l5f[6] = " + {}";
const uint8_t gm_ss1enqh0qsqn8[14] = "    Updating ";
const uint8_t gm_ss52pcn7gi1ca[25] = "`in` is not defined for ";
const uint8_t gm_ss8c96h4bt3ai[8] = "command";
const uint8_t gm_ss9rpos7stctm[34] = "the archive unpacks to more than ";
const uint8_t gm_ssce05hnjd595[32] = "after the patterns of the `for`";
const uint8_t gm_ssd64a832nugc[89] = "` on to the handler outside its `with`, which the function does not declare (add `needs ";
const uint8_t gm_ssdi9g220if8h[2] = "v";
const uint8_t gm_sse2eqafcn21v[16] = ", (uint32_t)(ts";
const uint8_t gm_ssou2pjir6lie[9] = "checksum";
const uint8_t gm_sspmmsm16lqb6[29] = "] != 0; h = gm_mix64(h, e);\012";
const uint8_t gm_ssvnvjq0tn1qr[70] = "only a `#soa` array variable (a place) can be sliced, not a temporary";
const uint8_t gm_st0gojv6qbcuo[32] = " != 0) (void)gm_safe_check_r(sp";
const uint8_t gm_st61cilmhqbek[13] = "{} {{ {} }}\012";
const uint8_t gm_stcdo02knddjn[7] = "{:.2}s";
const uint8_t gm_std40ghjh6qib[13] = "gm_bt *gm_Bp";
const uint8_t gm_stehcnejvoo24[6] = "FsCwd";
const uint8_t gm_stft4dc50tdce[8] = "Shuffle";
const uint8_t gm_stk9qd6rl9jdj[21] = " byte(s) at address ";
const uint8_t gm_stl3t8ssqsv9u[13] = "uintptr_t cn";
const uint8_t gm_stnvd7utltd45[14] = "((void *)&{})";
const uint8_t gm_stqjev4m440fr[46] = "static const gm_spec *const {}_s[] = {{{}}};\012";
const uint8_t gm_su05q72c46qr3[14] = "write `{}(e)`";
const uint8_t gm_su2m3cb0nts7p[3] = "db";
const uint8_t gm_su4k3egqpe4el[24] = " = gm_safe_reg_tls(gm_g";
const uint8_t gm_su625mqe35g86[49] = "a handler literal is second-class and cannot be ";
const uint8_t gm_su6414ei8c1ir[10] = "\"fixes\":[";
const uint8_t gm_su9718bmbci33[4] = ">>=";
const uint8_t gm_su99evi25asg4[6] = ".code";
const uint8_t gm_su9f800u9hms7[11] = ", cx->env)";
const uint8_t gm_sueadt05fevtm[18] = " to dependencies\012";
const uint8_t gm_sufrd5lt6vpeh[62] = "(\342\200\246)` is a conversion, which takes exactly one value (\302\2476.5)";
const uint8_t gm_sugavfshit856[10] = "; return ";
const uint8_t gm_sujpen8u5kmon[10] = " >> (int)";
const uint8_t gm_sumv38t63phct[14] = " uint8_t : 8;";
const uint8_t gm_suqogp9sflci8[12] = "(int64_t){}";
const uint8_t gm_sutp11vt0fr4e[20] = "#ifdef GM_MASK_BITS";
const uint8_t gm_suuu1avbapfid[21] = "uninitialized unions";
const uint8_t gm_sv12lv80frbvd[29] = "type `{}` has no column `{}`";
const uint8_t gm_sv1b83kbht4av[29] = "` if the byte value is meant";
const uint8_t gm_sv1f0l9ks3lvu[25] = "too many arguments: the ";
const uint8_t gm_sv3olmne7h13s[4] = "Sat";
const uint8_t gm_svdospumf3o67[14] = "      Adding ";
const uint8_t gm_sves946fckobv[104] = "the template must be a compile-time string: a literal, a constant, or a `string` compile-time parameter";
const uint8_t gm_svghqphscbkj1[7] = "{}__{}";
const uint8_t gm_svgk3n4sk1uat[9] = ", found ";
const uint8_t gm_svhflm4d80ub1[62] = "the continuation may already have been consumed here (\302\24714.2)";
const uint8_t gm_svj5vmviieugq[9] = "--verify";
const uint8_t gm_svlcdvcv2bp94[24] = "this compile-time slice";
const uint8_t gm_svli4h2db9erk[7] = "gm_g{}";
const uint8_t gm_svnj200ergmu4[132] = "`.to` converts a float to a float type, not to `{}`; use `.trunc`, `.round`, `.floor`, `.ceil`, `.checked` or `.sat` for an integer";
const uint8_t gm_svov1cn84ftlm[66] = "gm_fret:\012    memcpy(gm_out, &F.ret, sizeof F.ret);\012gm_fdone:\012    ";
const uint8_t gm_svsvqi3460kci[20] = ": the tag type of `";
void *const gm_hd3t1u951rul_sihmrkv[] = {(void *)gm_dt3t1u951rul_sihmrkv_0, (void *)gm_dt3t1u951rul_sihmrkv_1};
void *const gm_hl0rv6t1kjg3_sso7d0d[] = {(void *)gm_f_for_body_piee3rm_sso7d0d};
void *const gm_hla29ksgbbgu[] = {(void *)gm_f_for_body_rb4acgi};
void *const gm_hlcmc42shhek_sso7d0d[] = {(void *)gm_f_for_body_h3ujpb1_sso7d0d};
